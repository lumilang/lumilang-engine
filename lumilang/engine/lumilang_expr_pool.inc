/* The lumiexpr interning pool a line's point expressions share (UI-44). A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_expr_pool.inc is a part of lumilang.c, not a unit of its own"
#endif

/* One refcounted entry per distinct compile, keyed on the compile (no text copy: an entry outlives its document);
 * `serial`/`off` (parse, pool offset) hit without a compile. Both are hashed, so a lookup costs the same however
 * many entries a document made (#1649). Never reset: only expr_pool_release() frees. UI-44. */
typedef struct expr_pool_entry_s {
    struct expr_pool_entry_s *next;      /* its bucket of s_pool.same: compiles hashing alike */
    struct expr_pool_entry_s *next_at;   /* its bucket of s_pool.at: (serial, off) hashing alike */
    uint32_t    serial;    /* a parse's serial, never a pointer: unique per parse, so a freed document cannot match */
    uint16_t    off, refcount;
    lumiexpr_t     expr;      /* its code a shared template, its literals in `lit` */
    float       lit[];
} expr_pool_entry_t;

/* Two tables of mask + 1 buckets each, about two entries a bucket; freed when the last entry goes. */
static struct { expr_pool_entry_t **same, **at; uint32_t mask, n; } s_pool;
static uint32_t s_pool_probes;   /* test-only: entries a lookup compared, lumilang_expr_pool_debug_probes() */
static uint8_t s_pool_hold;      /* > 0: an entry released to 0 stays, for the build under way to take again */

static uint32_t pool_mix(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

/* Every input bit into the low ones a bucket mask keeps (murmur3's finaliser): a float's low bits are mostly 0. */
static uint32_t pool_fin(uint32_t h)
{
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    return h ^ h >> 16;
}

/* @cost O(lits) per call; lits <= 64 (an expression's literals) */
static uint32_t same_hash(const lumiexpr_t *x)
{
    uint32_t h = pool_mix(pool_mix(2166136261u, (uint32_t) (uintptr_t) x->instr), x->valid);
    unsigned n = lumiexpr_n_lit(x);
    for (unsigned i = 0; i < n; i++) {
        uint32_t v;
        memcpy(&v, &x->lit[i], sizeof v);
        h = pool_mix(h, v);
    }
    return pool_fin(h);
}

static uint32_t at_hash(uint32_t serial, uint16_t off) { return pool_fin(pool_mix(pool_mix(2166136261u, serial), off)); }

static expr_pool_entry_t **at_bucket(uint32_t serial, uint16_t off) { return &s_pool.at[at_hash(serial, off) & s_pool.mask]; }

/* @cost O(1) per release; bounded: one hash bucket, the table doubles at load 1 */
static void at_unlink(expr_pool_entry_t *e)
{
    for (expr_pool_entry_t **p = at_bucket(e->serial, e->off); *p; p = &(*p)->next_at)
        if (*p == e) { *p = e->next_at; return; }
}

/* Both tables at 2 * `buckets`, every entry rehashed; false (the old ones kept) when there is no memory. */
/* @cost O(exprs) per grow; exprs = pool entries (turntable 1033); bounded: rehash, amortised O(1) per intern */
static bool pool_grow(uint32_t buckets)
{
    expr_pool_entry_t **same = lumilang_calloc(buckets, sizeof *same), **at = lumilang_calloc(buckets, sizeof *at);
    if (!same || !at) {
        free(same);
        free(at);
        return false;
    }
    for (uint32_t b = 0; s_pool.same && b <= s_pool.mask; b++) {
        for (expr_pool_entry_t *e = s_pool.same[b], *nx; e; e = nx) {
            nx = e->next;
            expr_pool_entry_t **q = &same[same_hash(&e->expr) & (buckets - 1u)];
            e->next = *q;
            *q = e;
            q = &at[at_hash(e->serial, e->off) & (buckets - 1u)];
            e->next_at = *q;
            *q = e;
        }
    }
    free(s_pool.same);
    free(s_pool.at);
    s_pool.same = same;
    s_pool.at = at;
    s_pool.mask = buckets - 1u;
    return true;
}

static void pool_drop(void)
{
    free(s_pool.same);
    free(s_pool.at);
    s_pool.same = s_pool.at = NULL;
    s_pool.mask = 0;
}

/* Tables to insert one more entry into: grown past two entries a bucket, kept as they are when that fails. */
/* @cost O(1) per intern; bounded: pool_grow amortised */
static bool pool_room(void)
{
    if (!s_pool.same) return pool_grow(4);
    if (s_pool.n >= 2u * (s_pool.mask + 1u) && s_pool.mask < 0xFFFFu) pool_grow(2u * (s_pool.mask + 1u));
    return true;
}

/* The entry that evaluates as `x` does: same template, same literals. */
/* @cost O(1) per intern; bounded: one hash bucket */
static expr_pool_entry_t *expr_pool_find_same(const lumiexpr_t *x)
{
    for (expr_pool_entry_t *e = s_pool.same ? s_pool.same[same_hash(x) & s_pool.mask] : NULL; e; e = e->next, s_pool_probes++)
        if (lumiexpr_same(&e->expr, x)) return e;
    return NULL;
}

/* The entry the text at pool offset `off` of the parse `serial` last interned, one more reference taken; NULL when none. */
/* @cost O(1) per call; bounded: one hash bucket */
static expr_pool_entry_t *expr_pool_hit(uint32_t serial, uint16_t off)
{
    for (expr_pool_entry_t *e = serial && s_pool.at ? *at_bucket(serial, off) : NULL; e; e = e->next_at, s_pool_probes++)
        if (e->serial == serial && e->off == off && e->refcount < UINT16_MAX) { e->refcount++; return e; }
    return NULL;
}

/* Intern the compile of `desugared`, the text at pool offset `off` of the parse `serial`, after expr_pool_hit() missed.
 * An equal compile bumps refcount, a new one inserts at refcount 1; every successful call hands the caller exactly one
 * reference, released by `expr_pool_release()`. NULL on a compile error or no memory, `*err_out` saying which. Serial 0: no text key. */
/* @cost O(1) per intern; bounded: one hash bucket (#1687) */
static expr_pool_entry_t *expr_pool_intern(uint32_t serial, uint16_t off, const char *desugared, unsigned desugared_len,
                                           lumiexpr_err_t *err_out)
{
    if (err_out) *err_out = LUMIEXPR_OK;
    lumiexpr_t x;
    lumiexpr_err_t err = lumiexpr_compile(desugared, desugared_len, &x);
    if (err_out) *err_out = err;
    if (err != LUMIEXPR_OK) return NULL;
    expr_pool_entry_t *e = expr_pool_find_same(&x);
    if (e && e->refcount < UINT16_MAX) {
        lumiexpr_free(&x);
        e->refcount++;
        at_unlink(e);
    } else if (pool_room() && (e = lumilang_calloc(1, sizeof *e + lumiexpr_n_lit(&x) * sizeof(float)))) {
        e->expr = x;
        lumiexpr_lit_inline(&e->expr, e->lit);
        e->refcount = 1;
        expr_pool_entry_t **q = &s_pool.same[same_hash(&e->expr) & s_pool.mask];
        e->next = *q;
        *q = e;
        s_pool.n++;
    } else {
        lumiexpr_free(&x);
        if (!s_pool.n) pool_drop();
        if (err_out) *err_out = LUMIEXPR_E_NOMEM;
        return NULL;
    }
    e->serial = serial;   /* the newest parse to read it hits next time */
    e->off = off;
    expr_pool_entry_t **q = at_bucket(serial, off);
    e->next_at = *q;
    *q = e;
    return e;
}

/* `e`, already out of its `same` bucket, out of `at` and freed; the tables too with the last entry. */
/* @cost O(1) per release; bounded: one hash bucket and one compile's arrays */
static void pool_free(expr_pool_entry_t *e)
{
    at_unlink(e);
    lumiexpr_free(&e->expr);
    free(e);
    if (!--s_pool.n) pool_drop();
}

/* Drops one reference; frees the entry at zero unless a hold keeps it. A
 * NULL entry is a no-op, matching lumiexpr_free()'s own "safe on nothing"
 * contract. */
/* @cost O(1) per release; bounded: one hash bucket */
static void expr_pool_release(expr_pool_entry_t *e)
{
    if (!e) return;
    if (--e->refcount > 0 || s_pool_hold) return;
    for (expr_pool_entry_t **at = &s_pool.same[same_hash(&e->expr) & s_pool.mask]; *at; at = &(*at)->next) {
        if (*at != e) continue;
        *at = e->next;
        break;
    }
    pool_free(e);
}

/* A build, or a gate's teardown and build, takes again what it lets go of without a compile (a point is classified,
 * then seeded; a quarter's corners are the next quarter's): released entries stay until the outer unhold. */
static void expr_pool_hold(void) { s_pool_hold++; }

/* @cost O(exprs) per build; exprs = pool entries (turntable 1033), once a build or gate flip; bounded: pool_free is O(1) */
static __attribute__((noinline)) void expr_pool_unhold(void)
{
    if (--s_pool_hold) return;
    for (uint32_t b = 0; s_pool.same && b <= s_pool.mask; b++) {
        for (expr_pool_entry_t **p = &s_pool.same[b]; s_pool.same && *p;) {
            expr_pool_entry_t *e = *p;
            if (e->refcount) {
                p = &e->next;
                continue;
            }
            *p = e->next;
            pool_free(e);
        }
    }
}
