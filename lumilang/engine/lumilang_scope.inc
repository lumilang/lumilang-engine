#pragma once
/* lumilang.c part: component scopes (SPEC 6, Components). A scope per instance
 * and per unrolled copy of a repeat of instances, found in the document as
 * sent; a read site resolves a name through its scope. Index 0 is the
 * document. @req UI-58 @req UI-77 */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_scope.inc is #included by lumilang.c, not compiled on its own"
#endif

#define XP_DEPTH  8     /* SPEC: components nest at most 8 deep */
#define XP_PREFIX 96    /* the longest scope prefix, "ch1.eq.lo." */
#define LUMIS_MAX    2047  /* an ease slot keys a scope in 11 bits */

typedef struct {                  /* 16 B; index 0 is the document scope */
    uint16_t node, def, params;   /* instance node, its definition's root and `params`; a copy: its repeat, 0, 0 */
    uint16_t classes;             /* its definition's `classes`, 0 none @req UI-69 */
    uint16_t caller, pre;         /* the enclosing scope; the prefix's offset in the table's text */
    uint8_t  plen;                /* < XP_PREFIX */
    uint8_t  sub, total;          /* an unrolled copy's index and count, valid only while `copy` */
    uint8_t  depth : 4;           /* <= XP_DEPTH */
    uint8_t  bare : 1;            /* made inside a param's default: its caller reads no param */
    uint8_t  copy : 1;            /* `sub`/`total` hold a repeat-of-instances' own copy: no sign bit is left to say so */
} lumilang_scope_t;
_Static_assert(sizeof(lumilang_scope_t) == 16, "lumilang_scope_t is 16 B on every target");  /* LUMILANG_REPEAT_MAX_COUNT's uint8_t fit is asserted once, at its #define (lumilang_internal.h) */

/* An `expr` compiled once per distinct text of the document - its pool offset `off`, as luminode interns equal strings -
 * and read by every template node with that text and every instance; its literals in its own block. */
#define LUMIS_TEXT_NONE 0xFFFFu   /* a text held in its node, not the pool: compiled for its node alone */
typedef struct { uint16_t off; lumiexpr_t e; lumiexpr_lit_t lit[]; } lumis_expr_t;
typedef struct { uint16_t h, k; } lumis_xref_t;   /* template node `h` reads compile `k`; sorted by `h` */

/* What a name read in a scope resolved to, kept once per (scope, name id) for every table expression that reads it:
 * a resolution depends on nothing else. Entries live in chunks that never move, so a slot handed out stays put across
 * a nested lookup that adds one; `idx` is an open-addressed index of entry number + 1. Every id here is held by a
 * template of this table's expressions, which the table outlives none of. @req UI-84 */
#define LUMIS_MEMO_CHUNK 4
typedef struct { lumis_pm_t pm; uint16_t s, id; } lumis_memo_t;
typedef struct { uint16_t n, n_chunk, cap; uint16_t *idx; lumis_memo_t **chunk; } lumis_memos_t;

/* One heap block per document: `n` scopes, then their prefixes from byte `text`;
 * `x` the expressions a shapes group compiled, shared by its instances (grown on
 * use, the one mutable part). `rewrites`: the document has `components`, so its
 * names are spelled by their scopes; else scope 0 alone and names read as written. */
typedef struct lumilang_scopes_s {
    uint16_t n, text, n_x, n_u;   /* x and u hold n_x and n_u rounded up to their step (lumis_grow()) */
    bool rewrites;
    bool sizes_own;               /* proven: no class of the document states a size (shapes_drop_defaults()) */
    uint32_t names;               /* the arena bytes the names its scopes compose take */
    lumiv_t globals;                 /* the document's `globals`: the host keys it reads (UI-89) */
    lumis_xref_t *x;                 /* node -> compile, n_x of them, by node */
    lumis_expr_t **u;                /* the compiles, n_u of them; each its own block: an eval in flight holds a pointer across a compile */
    lumis_memos_t *memo;             /* the name memo, made on first use */
    lumilang_scope_t s[];
} lumilang_scopes_t;

/* @cost O(compiles x tmpls + memos) per document; compiles = a table's compiled texts (turntable_house 124, 256 in the largest pattern), tmpls as lumiexpr_free (66 at most in 222 documents), memos = the name memo's entries; bounded: the template list is walked only when a template's last reference goes: 45 k instructions on turntable_house (0.02 frame), 3.7 M (1.5 frames) for 1,024 distinct expressions */
static void lumis_free(lumilang_scopes_t **t)
{
    for (uint16_t i = 0; *t && i < (*t)->n_u; i++) {
        lumiexpr_free(&(*t)->u[i]->e);
        free((*t)->u[i]);
    }
    if (*t) free((*t)->u);
    lumis_memos_t *m = *t ? (*t)->memo : NULL;
    for (uint16_t i = 0; m && i < m->n; i++) lumiexpr_name_drop(m->chunk[i / LUMIS_MEMO_CHUNK][i % LUMIS_MEMO_CHUNK].id);
    for (uint16_t i = 0; m && i < m->n_chunk; i++) free(m->chunk[i]);
    if (m) { free(m->chunk); free(m->idx); free(m); }
    if (*t) free((*t)->x);
    free(*t);
    *t = NULL;
}

/* Where node `h` is, or would go, in the table's node index. */
/* @cost O(log xrefs) per call; xrefs = a table's compiled expressions; bounded: binary search */
static uint16_t lumis_xref_at(const lumilang_scopes_t *t, uint16_t h)
{
    uint16_t lo = 0, hi = t->n_x;
    while (lo < hi) {
        uint16_t mid = (uint16_t) ((lo + hi) / 2u);
        if (t->x[mid].h < h) lo = (uint16_t) (mid + 1u);
        else hi = mid;
    }
    return lo;
}

/* The compiled `expr` of template node `h`, or NULL when none was. */
/* @cost O(log xrefs) per call; binary search */
LUMILANG_HOT static const lumiexpr_t *lumis_expr_find(const lumilang_scopes_t *t, uint16_t h)
{
    uint16_t i = lumis_xref_at(t, h);
    return i < t->n_x && t->x[i].h == h ? &t->u[t->x[i].k]->e : NULL;
}

/* `v`'s `expr`, compiled once for every instance that reads it; NULL when it cannot be kept. @req UI-58 */
static const lumiexpr_t *lumis_expr_compile_new(const lumilang_scopes_t *ct, lumiv_t v);
/* @cost O(texts) per call; texts = a scope table's compiled texts */
static const lumiexpr_t *lumis_expr_compile(const lumilang_scopes_t *ct, lumiv_t v)
{
    const lumiexpr_t *hit = lumis_expr_find(ct, v.h);
    return hit ? hit : lumis_expr_compile_new(ct, v);
}

/* Room for one more of `size` bytes in `*arr`, which holds `n` rounded up to `step`: no capacity is kept. False when
 * memory is short. */
static bool lumis_grow(void **arr, uint16_t n, size_t size, uint16_t step)
{
    if (n % step) return true;
    if (n > UINT16_MAX - step) return false;
    void *t = lumilang_realloc(*arr, (size_t) (n + step) * size);
    if (!t) return false;
    *arr = t;
    return true;
}

/* The compile of text `src` at pool offset `off`, made if this table has none; its index, or n_u when memory is short. */
/* @cost O(texts) per call; texts = a scope table's compiled texts, a linear search (turntable_house 124) */
static uint16_t lumis_text_compile(lumilang_scopes_t *t, uint16_t off, const char *src, unsigned len)
{
    uint16_t k = 0;
    while (off != LUMIS_TEXT_NONE && k < t->n_u && t->u[k]->off != off) k++;
    if (off != LUMIS_TEXT_NONE && k < t->n_u) return k;
    if (!lumis_grow((void **) &t->u, t->n_u, sizeof *t->u, 4)) return t->n_u;
    lumiexpr_t x;
    lumiexpr_compile(src, len, &x);   /* a failed compile is kept as such: its text is not compiled again */
    lumis_expr_t *e = lumilang_calloc(1, sizeof *e + lumiexpr_n_lit(&x) * sizeof(lumiexpr_lit_t));
    if (!e) { lumiexpr_free(&x); return t->n_u; }
    e->off = off;
    e->e = x;
    lumiexpr_lit_inline(&e->e, e->lit);
    t->u[t->n_u] = e;
    return t->n_u++;
}

/* An `{"expr": ...}`'s source as written, before any scope. */
static lumiv_t lumis_expr_src(lumiv_t v) { return lumiv_get(v, LUMIK_EXPR); }

/* @cost O(texts) per call; texts = a scope table's compiled texts */
static const lumiexpr_t *lumis_expr_compile_new(const lumilang_scopes_t *ct, lumiv_t v)
{
    unsigned len = 0;
    lumiv_t sv = lumis_expr_src(v);
    const char *src = lumiv_span(sv, &len);
    if (!src) return NULL;
    lumilang_scopes_t *t = (lumilang_scopes_t *) ct;   /* the shared table only grows */
    if (!lumis_grow((void **) &t->x, t->n_x, sizeof *t->x, 8)) return NULL;
    bool pooled = (luminode_meta(sv.d, sv.h) & LUMINODE_TYPE_MASK) == LUMIN_STRING;   /* its payload a pool offset: the key */
    uint16_t k = lumis_text_compile(t, pooled ? luminode_at(sv.d, sv.h)->pl : LUMIS_TEXT_NONE, src, len);
    if (k == t->n_u) return NULL;
    uint16_t at = lumis_xref_at(t, v.h);
    memmove(&t->x[at + 1u], &t->x[at], (size_t) (t->n_x - at) * sizeof *t->x);
    t->x[at] = (lumis_xref_t) { v.h, k };
    t->n_x++;
    return &t->u[k]->e;
}

static unsigned lumis_memo_hash(uint16_t s, uint16_t id) { return ((uint32_t) s << 16 | id) * 2654435761u >> 16; }

/* Room for one more entry in the index, grown (and rebuilt) past three quarters full; false when memory is short. */
/* @cost O(memos) per grow; memos <= 32768 (the cap); bounded: rehash, amortised O(1) per add */
static bool lumis_memo_room(lumis_memos_t *m)
{
    if ((unsigned) (m->n + 1) * 4u <= (unsigned) m->cap * 3u) return true;
    unsigned cap = m->cap ? m->cap * 2u : 8u;
    if (cap > 32768u) return false;
    uint16_t *idx = lumilang_calloc(cap, sizeof *idx);
    if (!idx) return false;
    for (uint16_t i = 0; i < m->n; i++) {
        const lumis_memo_t *e = &m->chunk[i / LUMIS_MEMO_CHUNK][i % LUMIS_MEMO_CHUNK];
        unsigned h = lumis_memo_hash(e->s, e->id) & (cap - 1u);
        while (idx[h]) h = (h + 1u) & (cap - 1u);
        idx[h] = (uint16_t) (i + 1u);
    }
    free(m->idx);
    m->idx = idx;
    m->cap = (uint16_t) cap;
    return true;
}

/* Entry `m->n`, its chunk made when it starts one; NULL when memory is short. */
static lumis_memo_t *lumis_memo_new(lumis_memos_t *m)
{
    if (m->n % LUMIS_MEMO_CHUNK == 0) {
        lumis_memo_t **ch = lumilang_realloc(m->chunk, (m->n_chunk + 1u) * sizeof *ch);
        if (!ch) return NULL;
        m->chunk = ch;
        if (!(ch[m->n_chunk] = lumilang_malloc(LUMIS_MEMO_CHUNK * sizeof **ch))) return NULL;
        m->n_chunk++;
    }
    return &m->chunk[m->n / LUMIS_MEMO_CHUNK][m->n % LUMIS_MEMO_CHUNK];
}

/* A new entry for (`s`, `id`), indexed; NULL when memory is short. */
/* @cost O(1) per add; bounded: lumis_memo_room amortised and one probe run */
static lumis_pm_t *lumis_memo_add(lumis_memos_t *m, uint16_t s, uint16_t id)
{
    lumis_memo_t *e = m->n < UINT16_MAX - 1u && lumis_memo_room(m) ? lumis_memo_new(m) : NULL;
    if (!e || !lumiexpr_name_hold(id)) return NULL;   /* a pool expression's name: its id stays this name's while the memo is */
    *e = (lumis_memo_t) { .s = s, .id = id };
    unsigned h = lumis_memo_hash(s, id) & (m->cap - 1u);
    while (m->idx[h]) h = (h + 1u) & (m->cap - 1u);
    m->idx[h] = (uint16_t) (++m->n);
    return &e->pm;
}

/* The memo slot of name `name` of table expression `x` read in scope `s`, or NULL when `name` is not one of its
 * names or memory is short. @req UI-84 */
/* @cost O(1) per lookup; bounded: xnames <= 8 and one open-addressed probe run */
static lumis_pm_t *lumis_pm_slot(const lumilang_scopes_t *ct, const lumiexpr_t *x, uint16_t s, const char *name)
{
    unsigned k = 0;
    while (k < x->n_names && lumiexpr_name(x, k, NULL) != name) k++;   /* the name table's pointer, as the lookup got it */
    if (!ct || k == x->n_names) return NULL;
    uint16_t id = lumiexpr_name_id(x, k);
    lumilang_scopes_t *t = (lumilang_scopes_t *) ct;   /* the memo is the table's one mutable part, with `x` */
    lumis_memos_t *m = t->memo;
    if (!m && !(m = t->memo = lumilang_calloc(1, sizeof *m))) return NULL;
    for (unsigned h = m->cap ? lumis_memo_hash(s, id) & (m->cap - 1u) : 0; m->cap && m->idx[h]; h = (h + 1u) & (m->cap - 1u)) {
        lumis_memo_t *e = &m->chunk[(m->idx[h] - 1u) / LUMIS_MEMO_CHUNK][(m->idx[h] - 1u) % LUMIS_MEMO_CHUNK];
        if (e->s == s && e->id == id) return &e->pm;
    }
    return lumis_memo_add(m, s, id);
}

/* The instance scope a copy was unrolled in, where its params are read; copies never nest. */
static uint16_t lumis_owner(const lumilang_scope_t *s, uint16_t at)
{
    return at && s[at].copy ? s[at].caller : at;
}

/* Param `p` of the instance owning scope `at`, and the scope it is read in:
 * the instance's own value in the instance's caller, else the definition's
 * default in `at`, which reads no other param (`*bare`). */
/* @cost O(1) per call; bounded: an instance's params, <= 11 in every example (pages_sheet tile) */
static lumiv_t lumis_member(const luminode_doc_t *d, const lumilang_scope_t *s, uint16_t at,
                      const char *p, unsigned n, uint16_t *in, bool *bare)
{
    uint16_t o = lumis_owner(s, at);
    lumiv_t v = lumiv_get_name(lumiv_of(d, s[o].node), p, n);
    if (o && lumiv_ok(v)) { *in = s[o].caller; *bare = s[o].bare; return v; }
    v = lumiv_get_name(lumiv_of(d, s[o].params), p, n);
    *in = at;
    *bare = true;
    return v;   /* a null default reads as the null the written-out copy holds */
}

/* Style `ref` names in scope `s`: its component's own first, then the document's `styles`. @req UI-69 */
/* A `classes` object's names hashed by their pooled span, so a lookup costs the same wherever the class stands (#1647).
 * A few objects are kept, each for the parse it was built from; one of under 32 classes is walked. @req UI-8 */
#define CLS_IX_N   4
#define CLS_IX_MIN 32
typedef struct { uint32_t serial; uint16_t obj, mask; uint16_t *slot; } cls_ix_t;
static cls_ix_t s_cls_ix[CLS_IX_N];
static uint8_t s_cls_ix_next;

/* A pool offset, not an address: the probe count then follows the document, not where the heap put it (#1710). */
static uint32_t off_hash(uint16_t off) { return (uint32_t) off * 2654435761u; }

/* The first member of `obj` named by the pool string at `off`, as lumiv_get_ref() walks to it: 0 when none. */
/* @cost O(1) per call; bounded: one probe run, the index is at most half full */
static uint16_t cls_ix_find(const cls_ix_t *ix, const luminode_doc_t *d, uint16_t off)
{
    for (uint32_t h = off_hash(off) >> 16 & ix->mask; ix->slot[h]; h = (h + 1u) & ix->mask) {
        s_name_probes++;
        uint16_t o;
        if (luminode_key_off(d, ix->slot[h], &o) && o == off) return ix->slot[h];
    }
    return 0;
}

/* `obj`'s index, built on its first lookup; one with no `slot` says the object is small enough to walk. */
/* @cost O(classes) per document; classes = the classes table (voxel 130); bounded: built once, then a 4-slot cache */
static const cls_ix_t *cls_ix_of(lumiv_t obj)
{
    for (int i = 0; i < CLS_IX_N; i++)
        if (s_cls_ix[i].serial == obj.d->serial && s_cls_ix[i].obj == obj.h) return &s_cls_ix[i];
    unsigned n = luminode_type(obj.d, obj.h) == LUMIN_OBJECT ? luminode_len(obj.d, obj.h) : 0, cap = 16;
    while (cap < 2u * n) cap <<= 1;
    cls_ix_t ix = { obj.d->serial, obj.h, (uint16_t) (cap - 1u), NULL };
    if (n >= CLS_IX_MIN && n <= 0x7FFFu && (ix.slot = lumilang_calloc(cap, sizeof(uint16_t)))) {
        for (uint16_t k = luminode_first(obj.d, obj.h); k; k = luminode_next(obj.d, k)) {
            uint16_t off;
            if (!luminode_key_off(obj.d, k, &off) || cls_ix_find(&ix, obj.d, off)) continue;   /* a later duplicate: the walk stops at the first */
            uint32_t h = off_hash(off) >> 16 & ix.mask;
            while (ix.slot[h]) h = (h + 1u) & ix.mask;
            ix.slot[h] = k;
        }
    }
    cls_ix_t *slot = &s_cls_ix[s_cls_ix_next];
    s_cls_ix_next = (uint8_t) ((s_cls_ix_next + 1u) % CLS_IX_N);
    free(slot->slot);
    *slot = ix;
    return slot;
}

/* lumiv_get_ref() for a `classes` object: the index holds its members not named like a format key, the first of each
 * name, so a name it misses is walked for as lumiv_get_ref() does. */
/* @cost O(1) per lookup; bounded: indexed (#1682), a miss walks a small table (< CLS_IX_MIN) */
static lumiv_t class_get(lumiv_t obj, lumiv_t name)
{
    static const cls_ix_t *last;   /* most lookups are into the table the one before used */
    if (!lumiv_ok(obj) || name.d != obj.d) return lumiv_get_ref(obj, name);
    const cls_ix_t *ix = last && last->obj == obj.h && last->serial == obj.d->serial ? last : (last = cls_ix_of(obj));
    if (!ix->slot) return lumiv_get_ref(obj, name);
    /* A pooled name's payload is its pool offset; a vocabulary word's is its id, so lumiv_get_ref() walks for its bytes. */
    const luminode_t *n = luminode_at(name.d, name.h);
    bool pooled = lumiv_span(name, NULL) && (luminode_mt(n) & LUMINODE_TYPE_MASK) != LUMINODE_STRING_WORD;
    uint16_t k = pooled && !(luminode_flags(name.d, name.h) & LUMINODE_F_ESCAPED) ? cls_ix_find(ix, obj.d, n->pl) : 0;
    return k ? lumiv_in(obj, k) : lumiv_get_ref(obj, name);
}

/* @cost O(1) per lookup; bounded: class_get is indexed */
static lumiv_t lumis_style_at(const lumilang_scopes_t *t, uint16_t s, lumiv_t styles, lumiv_t ref)
{
    s = s < t->n ? lumis_owner(t->s, s) : 0;
    if (s && t->s[s].classes) {
        lumiv_t own = class_get(lumiv_of(ref.d, t->s[s].classes), ref);
        if (lumiv_ok(own)) return own;
    }
    return class_get(styles, ref);
}

/* The prefix names in scope `s` take, `ch1.eq.`; "" at the document. */
LUMILANG_HOT static const char *lumis_prefix(const lumilang_scopes_t *t, uint16_t s, unsigned *len)
{
    *len = s < t->n ? t->s[s].plen : 0u;
    return *len ? (const char *) t + t->text + t->s[s].pre : "";
}

/* The scope instance node `node` has, built in scope `caller`; 0 when it has none. */
/* @cost O(scopes) per call; scopes = component instances in a document (<= 2047, LUMIS_MAX) */
static __attribute__((noinline)) uint16_t lumis_find(const lumilang_scopes_t *t, uint16_t node, uint16_t caller)
{
    for (uint16_t i = 1; i < t->n; i++)
        if (t->s[i].node == node && t->s[i].caller == caller && !t->s[i].copy) return i;
    return 0;
}

/* Copy `i` of repeat `rep` unrolled in scope `caller`; 0 when it has none. */
/* @cost O(scopes) per call; scopes <= 2047 */
static __attribute__((noinline)) uint16_t lumis_copy(const lumilang_scopes_t *t, uint16_t rep, uint16_t caller, int32_t i)
{
    for (uint16_t k = 1; k < t->n; k++)
        if (t->s[k].copy && t->s[k].node == rep && t->s[k].caller == caller && t->s[k].sub == i) return k;
    return 0;
}

/* Whether `s` is an unrolled copy, whose `i` and `total` are its own numbers. */
LUMILANG_HOT static bool lumis_counted(const lumilang_scopes_t *t, uint16_t s, int32_t *i, int32_t *total)
{
    if (!s || !t->s[s].copy) return false;
    *i = t->s[s].sub;
    *total = t->s[s].total;
    return true;
}

/* This build's `repeat` instance and count, or the unrolled copy's; 0 and 0 outside both. */
static void repeat_numbers(const ctx_t *c, int32_t *i, int32_t *total)
{
    *i = *total = 0;
    if (c->in_repeat) {
        *i = c->repeat_i;
        *total = c->repeat_total;
    } else {
        lumis_counted(c->scopes, c->fs, i, total);
    }
}

LUMILANG_HOT static int32_t repeat_i_of(const ctx_t *c) { int32_t i, t; repeat_numbers(c, &i, &t); return i; }
LUMILANG_HOT static int32_t repeat_total_of(const ctx_t *c) { int32_t i, t; repeat_numbers(c, &i, &t); return t; }

/* The scope a state key or verb `*p` read in scope `s` takes its prefix from:
 * the document for `/k` (the slash dropped), `.k` (an item's) and a `local`
 * binding name, neither of which a verb is. Without `components`, `s` as written. */
static uint16_t lumis_name(const lumilang_scopes_t *t, uint16_t s, const char **p, unsigned *n,
                        bool verb, bool local)
{
    if (!t->rewrites) return 0;
    if (*n && **p == '/') { (*p)++; (*n)--; return 0; }
    return !verb && (local || (*n && **p == '.')) ? 0 : s;
}

/* How a string names something in its scope. */
typedef enum { LUMIS_ID, LUMIS_VERB, LUMIS_REF, LUMIS_KEY } lumis_kind_t;

/* `sp` (`n` bytes) as the document written out would spell it in scope `s`: an id
 * takes the prefix and, in an unrolled copy, `_<i>`; a verb the prefix unless
 * `/verb`; a route end the prefix; a `set` key as lumis_name() reads a state key.
 * Into `out`; its length, or -1 when it does not fit `cap`. @req UI-58 */
static int lumis_compose(const lumilang_scopes_t *t, uint16_t s, lumis_kind_t kind, const char *sp, unsigned n,
                      char *out, size_t cap)
{
    if (kind == LUMIS_VERB || kind == LUMIS_KEY) s = lumis_name(t, s, &sp, &n, kind == LUMIS_VERB, false);
    unsigned plen;
    const char *pre = lumis_prefix(t, s, &plen);
    int w = snprintf(out, cap, "%.*s%.*s", (int) plen, pre, (int) n, sp);
    if (kind == LUMIS_ID && s && t->s[s].copy && w >= 0 && (size_t) w < cap)
        w += snprintf(out + w, cap - (size_t) w, "_%d", t->s[s].sub);
    return w >= 0 && (size_t) w < cap ? w : -1;
}

/* A member of object `obj` named prefix `pre` then `name`: two compares, no copy. */
/* @cost O(plen + len) per call at a root past LUMINODE_NAMES_MIN nodes (luminode_find_name()), else O(members); members < LUMINODE_NAMES_MIN, or an instance's params <= 11 */
static lumiv_t lumiv_get_name2(lumiv_t obj, const char *pre, unsigned plen, const char *name, unsigned len)
{
    if (!lumiv_ok(obj) || !name) return lumiv_none();
    if (obj.h == luminode_root(obj.d) && obj.d->n > LUMINODE_NAMES_MIN) {   /* a root that can be big enough to index */
        uint16_t k = luminode_find_name(obj.d, obj.h, pre, plen, name, len);
        return k ? lumiv_of(obj.d, k) : lumiv_none();
    }
    if (luminode_type(obj.d, obj.h) != LUMIN_OBJECT) return lumiv_none();
    for (uint16_t k = luminode_first(obj.d, obj.h); k; k = luminode_next(obj.d, k)) {
        unsigned klen = 0;
        const char *ks = luminode_key_span(obj.d, k, &klen);
        if (ks && klen == plen + len && !memcmp(ks, pre, plen) && !memcmp(ks + plen, name, len)) return lumiv_of(obj.d, k);
    }
    return lumiv_none();
}

/* The document's `globals` (UI-89). */
static lumiv_t lumis_globals(const lumilang_scopes_t *t) { return t ? t->globals : lumiv_none(); }

/* THE reader of a state key: `name` read in scope `s` (a `/k`, `.k` or `local` name
 * takes the document's), as the written-out key: the device's own value, then the server's.
 * A declared global is neither, and never scoped: the host's (lumilang_global.inc). */
static uint32_t s_state_reads;   /* test-only: lumilang_eval_debug_counts() */
static uint8_t s_rd_last = KEY_NO_BUCKET;   /* the bucket lumis_state() last read, for the memo slot it fills */

/* A read key falls in bucket 0 when the device wrote it itself (`v` came from the local document, a finger's among them),
 * and otherwise in a hash of the written-out key `pre` then `name`, so a finger's step reads again only what reads a device
 * key. A key becoming or ceasing to be a device key counts as a write of every bucket (local_put, local_drop). */
/* @cost O(prefix_length + length) per read; a written-out key */
static inline uint8_t key_hash_bucket(const char *prefix, unsigned prefix_length, const char *name, unsigned length)
{
    return (uint8_t) (1 + lumim_fnv(lumim_fnv(LUMIM_FNV0, prefix, prefix_length), name, length) % (KEY_BUCKETS - 1));
}

/* @cost O(plen + len) per read; as key_hash_bucket */
static uint8_t key_bucket(lumiv_t state, lumiv_t v, const char *pre, unsigned plen, const char *name, unsigned len)
{
    return v.d && v.d != state.d ? 0 : key_hash_bucket(pre, plen, name, len);
}

/* The state keys one evaluation has read and what each read, held on its outermost lumiexpr_read_names()'s stack
 * (lumilang_expr.inc) while it reads its names, a param's own expression's among them; NULL outside one, and on any
 * task but the UI's (a constant reads no name). A template can name one key twice where its written-out text names
 * it once (`p0 + n`, p0 `$n`, is `i7.n + i7.n`): each is read once, as the written-out one reads it. @req UI-58 */
#define LUMIS_XR_KEYS LUMIEXPR_MAX_NAMES   /* the written-out expression's own bound */
#define LUMIS_XR_BYTES 160               /* the keys' text, copied: a param's expression frees its names before the
                                       * evaluation ends; a key past it is read again */
typedef struct { uint8_t n, used, off[LUMIS_XR_KEYS], len[LUMIS_XR_KEYS]; lumiv_t v[LUMIS_XR_KEYS]; char buf[LUMIS_XR_BYTES]; } lumis_xr_t;
static lumis_xr_t *s_xr;

/* The key `pre` then `name` as this evaluation already read it, into `*v`; false when it has not. */
/* @cost O(keys x key) per read; keys <= 8 (LUMIS_XR_KEYS), a written-out key */
static bool lumis_xr_get(const char *pre, unsigned plen, const char *name, unsigned len, lumiv_t *v)
{
    for (uint8_t i = 0; i < s_xr->n; i++) {
        const char *k = s_xr->buf + s_xr->off[i];
        if (s_xr->len[i] == plen + len && !memcmp(k, pre, plen) && !memcmp(k + plen, name, len)) {
            *v = s_xr->v[i];
            return true;
        }
    }
    return false;
}

/* `v`, kept as what this evaluation read for the key. */
/* @cost O(key) per read; a written-out key */
static lumiv_t lumis_xr_put(const char *pre, unsigned plen, const char *name, unsigned len, lumiv_t v)
{
    if (s_xr->n >= LUMIS_XR_KEYS || plen + len > (unsigned) LUMIS_XR_BYTES - s_xr->used) return v;
    char *k = s_xr->buf + s_xr->used;
    memcpy(k, pre, plen);
    memcpy(k + plen, name, len);
    s_xr->off[s_xr->n] = s_xr->used;
    s_xr->len[s_xr->n] = (uint8_t) (plen + len);
    s_xr->v[s_xr->n++] = v;
    s_xr->used = (uint8_t) (s_xr->used + plen + len);
    return v;
}

/* @cost O(names) per call; names = a document's state names (turntable 22) */
LUMILANG_HOT static lumiv_t lumis_state(lumiv_t state, const lumilang_scopes_t *t, uint16_t s, const char *name, unsigned len, bool local)
{
    lumiv_t g;
    s_state_reads++;
    s_rd_last = KEY_NO_BUCKET;
    if (s_tr_g) s_trace_key_read(s, name, len, local);
    if (global_of(lumis_globals(t), name, len, &g)) {
        if (s_rd_on) s_rd_keys = LUMIP_KEYS_ALL;   /* the host moves a global, never a finger: read every time */
        return g;
    }
    s = lumis_name(t, LUMIS_INDEX(s), &name, &len, false, local);
    unsigned plen;
    const char *pre = lumis_prefix(t, s, &plen);
    LUMILANG_TRACE_READ(pre, plen, name, len);
    lumiv_t v = lumiv_none();
    if (!plen) {
        v = local_get(name, len);
    } else if (plen + len < LUMILANG_LOCAL_KEY) {   /* a local key is short: composed only when it could be one */
        char k[LUMILANG_LOCAL_KEY];
        memcpy(k, pre, plen);
        memcpy(k + plen, name, len);
        v = local_get(k, plen + len);
    }
    if (!lumiv_ok(v)) v = lumiv_get_name2(state, pre, plen, name, len);
    if (s_rd_on) rd_bucket(s_rd_last = key_bucket(state, v, pre, plen, name, len));
    return v;
}

/* A state key read for an expression: inside an evaluation reading its names, a key it already read answers from
 * s_xr, unread and untraced. Out of line, so a build level does not carry it (DEV-21). */
/* @cost O(names) per call; as lumis_state; bounded: keys read <= 8 (LUMIS_XR_KEYS) */
static __attribute__((noinline)) lumiv_t lumis_state_kept(lumiv_t state, const lumilang_scopes_t *t, uint16_t s, const char *name,
                                                    unsigned len, bool local)
{
    lumiv_t v;
    unsigned plen = 0, nlen = len;
    const char *nm = name, *pre = NULL;
    if (s_xr && !global_is(lumis_globals(t), name, len)) {
        pre = lumis_prefix(t, lumis_name(t, LUMIS_INDEX(s), &nm, &nlen, false, local), &plen);
        if (lumis_xr_get(pre, plen, nm, nlen, &v)) {
            if (s_tr_g) s_trace_key_read(s, name, len, local);
            s_rd_last = s_rd_on ? key_bucket(state, v, pre, plen, nm, nlen) : KEY_NO_BUCKET;
            if (s_rd_on) rd_bucket(s_rd_last);
            return v;
        }
    }
    v = lumis_state(state, t, s, name, len, local);
    return pre ? lumis_xr_put(pre, plen, nm, nlen, v) : v;
}

#ifndef LUMILANG_READ_TRACE
/* The memo slot keeps `node`, read at `epoch`, and the bucket the last state read noted for it. */
LUMIV_INLINE void lumis_memo_keep(lumis_pm_t *memo, lumiv_t state, lumiv_t node, uint32_t epoch, bool local)
{
    memo->ep = epoch;
    memo->loc = local;
    memo->bk = s_rd_last;
    memo->inl = lumiv_ok(node) && node.d != state.d;
    memo->sh = lumiv_ok(node) ? node.h : 0;
}
#endif

/* The state key read as a number for an expression: `*v` is 0.0 and false when it is not one. Through the
 * memo slot `pm` (NULL: none), the key's node is kept until another state or device-key parse is read; not
 * for a global, nor in a host test tracing reads. @req UI-84 */
/* @cost O(names) per call; names = a document's state names (turntable 22) */
LUMILANG_HOT static bool lumis_state_num(lumiv_t state, const lumilang_scopes_t *t, uint16_t s, const char *name, unsigned len, bool local,
                         lumis_pm_t *pm, double *v)
{
    lumiv_t n = lumiv_none();
#ifndef LUMILANG_READ_TRACE
    bool memo = pm && lumiv_ok(state) && !global_is(lumis_globals(t), name, len);   /* the memo holds a state or device-key node */
    const luminode_doc_t *ld = local_doc();
    uint32_t ep = memo ? lumis_read_epoch(state.d, ld) : 0u;
    if (memo && pm->ep == ep && pm->loc == local) {
        if (s_tr_g) s_trace_key_read(s, name, len, local);   /* a memo hit reads no key */
        if (s_rd_on) rd_bucket(pm->bk);
        n = lumis_memo_node(pm, state, ld);
    } else
#endif
    {
        n = lumis_state_kept(state, t, s, name, len, local);
#ifndef LUMILANG_READ_TRACE
        if (memo) lumis_memo_keep(pm, state, n, ep, local);
#else
        (void) pm;
#endif
    }
    *v = lumiv_is_num(n) ? lumiv_dbl(n) : 0.0;
    return lumiv_is_num(n);
}

/* --------------------------------------------------- what an instance is -- */

/* A string's span; NULL for anything else and for a length held in the node. */
static const char *lumis_text(lumiv_t v, unsigned *len)
{
    *len = 0;
    return lumiv_is_str(v) && !luminode_is_value(v.d, v.h) ? lumiv_span(v, len) : NULL;
}

/* The definition in `comps` node `v` names; none for a core node. */
/* @cost O(comps) per call; comps = a document's component definitions */
static __attribute__((noinline)) lumiv_t lumis_def_of(lumiv_t comps, lumiv_t v)
{
    unsigned n;
    lumiv_t t = lumiv_get(v, LUMIK_TYPE);
    const char *s = lumiv_is_obj(v) && lumiv_vocab(t) == LUMIVV_FREE ? lumis_text(t, &n) : NULL;
    return s ? lumiv_get_name(comps, s, n) : lumiv_none();
}

/* @cost O(comps) per call; comps = a document's component definitions */
static bool lumis_holds(lumiv_t comps, lumiv_t v)
{
    if (lumiv_ok(lumis_def_of(comps, v))) return true;
    LUMIV_FOREACH(k, v) if (lumis_holds(comps, k)) return true;
    return false;
}

static bool lumis_is_param_ref(lumiv_t v)
{
    lumiv_t k = lumiv_first(v);
    return lumiv_is_obj(v) && lumiv_key(k) == LUMIK_PARAM && !lumiv_ok(lumiv_next(k));
}

/* lumis_is_param_ref() for a level's frame (LEVEL_PART). */
static __attribute__((noinline)) bool lumis_is_param_ref_out(lumiv_t v) { return lumis_is_param_ref(v); }

/* --------------------------------------------------- params, resolved -- */

/* Whether `node` is the definition root instance scope `s` builds: it takes the instance's id. */
static bool lumis_is_root(const lumilang_scopes_t *t, uint16_t s, uint16_t node)
{
    return s && !t->s[s].copy && t->s[s].def == node;
}

/* An instance's keys that place its root rather than name a param. */
LUMIV_INLINE bool lumis_placement(int k)
{
    return k == LUMIK_WIDTH || k == LUMIK_HEIGHT || k == LUMIK_MIN_WIDTH || k == LUMIK_MIN_HEIGHT
        || k == LUMIK_MAX_WIDTH || k == LUMIK_MAX_HEIGHT || k == LUMIK_GROW || k == LUMIK_SPAN
        || k == LUMIK_AT || k == LUMIK_HIDDEN || k == LUMIK_WHEN;
}


/* The value `v` names when it is `{"param": name}` read in an instance: the
 * instance's own, read in its caller, else the default, which reads no other
 * param. @req UI-58 */
/* @cost O(1) per call; bounded: hops <= 8 (XP_DEPTH) over an instance's <= 11 params */
static lumiv_t lumis_param_in(const lumilang_scopes_t *t, lumiv_t v)
{
    for (int hop = 0; t && hop < XP_DEPTH && !(v.s & LUMIS_BARE) && lumis_is_param_ref(v); hop++) {
        uint16_t at = LUMIS_INDEX(v.s), in;
        bool bare;
        unsigned n;
        const char *p = at < t->n && lumis_owner(t->s, at) ? lumis_text(lumiv_first(v), &n) : NULL;
        if (!p) break;
        lumiv_t pv = lumis_member(v.d, t->s, at, p, n, &in, &bare);
        if (!lumiv_ok(pv)) return lumiv_none();
        v = lumiv_at_scope(pv.d, pv.h, (uint16_t) (in | (bare ? LUMIS_BARE : 0u)));
    }
    return v;
}

/* lumis_param_in() the table of `v`'s document: the screen's or a sheet's. */
/* @cost O(1) per call; bounded: as lumis_param_in */
static lumiv_t lumis_param(lumiv_t v)
{
    return lumis_param_in(lumis_table_of(v.d), v);
}

/* Placement key `key` of `node` when it is an instance's definition root: the
 * instance's own, read in its caller; none otherwise. @req UI-58 */
static lumiv_t lumis_placed(lumiv_t node, int key)
{
    const lumilang_scopes_t *t = lumis_table_of(node.d);
    uint16_t s = LUMIS_INDEX(node.s);
    if (!lumis_is_root(t, s, node.h) || !lumis_placement(key)) return lumiv_none();
    const lumilang_scope_t *sc = &t->s[s];
    return lumiv_get(lumiv_at_scope(node.d, sc->node, (uint16_t) (sc->caller | (sc->bare ? LUMIS_BARE : 0u))), key);
}

/* Param `name` of the instance owning scope `s`, when its definition declares
 * it, into `*out` read in its own scope. */
/* @cost O(1) per call; bounded: an instance's params */
LUMILANG_HOT static bool lumis_expr_param_at(const lumilang_scopes_t *t, const luminode_doc_t *d, uint16_t s, const char *name,
                             unsigned len, lumiv_t *out)
{
    uint16_t at = LUMIS_INDEX(s), o, in;
    bool bare;
    if ((s & LUMIS_BARE) || at >= t->n || !(o = lumis_owner(t->s, at))) return false;
    if (!lumiv_ok(lumiv_get_name(lumiv_of(d, t->s[o].params), name, len))) return false;
    lumiv_t pv = lumis_member(d, t->s, at, name, len, &in, &bare);
    *out = lumiv_ok(pv) ? lumiv_val(lumiv_at_scope(d, pv.h, (uint16_t) (in | (bare ? LUMIS_BARE : 0u)))) : lumiv_none();
    return true;
}

/* lumis_expr_param_at() through the memo slot `pm` (NULL: unmemoised). */
/* @cost O(1) per call; bounded: scope hops <= 8 over an instance's params */
static bool lumis_expr_param(const lumilang_scopes_t *t, const luminode_doc_t *d, uint16_t s, const char *name,
                          unsigned len, lumiv_t *out, lumis_pm_t *pm)
{
    if (pm && pm->st) {
        if (pm->st == 2) return false;
        *out = pm->h ? lumiv_at_scope(d, pm->h, pm->s) : lumiv_none();
        return true;
    }
    bool is = lumis_expr_param_at(t, d, s, name, len, out);
    if (pm) { pm->st = !is ? 2 : out->h && luminode_type(d, out->h) == LUMIN_INT ? 3 : 1; pm->h = out->h; pm->s = out->s; }
    return is;
}

/* A param an expression names in scope `s`, as the written-out text spells it:
 * a number, a state key, a nested expression read in its own scope, else 0.
 * False when `name` is no param the definition declares. @req UI-58 */
/* @cost O(texts + instr) per call; texts as expr_compiled, instr <= 64 */
static bool expr_param(const ctx_t *c, uint16_t s, const char *name, unsigned len, double *v, bool *found,
                       lumis_pm_t *pm)
{
    static uint8_t depth;
    lumiv_t pv;
    if (depth < LUMIS_EXPR_DEPTH && pm && pm->st == 3) {   /* a whole number: no key, no nested read */
        *v = (double) luminode_int(c->doc, pm->h);
        *found = true;
        return true;
    }
    if (depth >= LUMIS_EXPR_DEPTH || !lumis_expr_param(c->scopes, c->doc, s, name, len, &pv, pm)) return false;
    *v = 0.0;
    *found = true;
    unsigned klen;
    const char *k = binding_key(pv, &klen);
    if (lumiv_is_num(pv)) {
        *v = lumiv_dbl(pv);
    } else if (k) {
        *found = lumis_state_num(c->state, c->scopes, pv.s, k, klen, false, pm, v);
    } else if (lumiv_is_expr_binding(pv)) {
        int32_t i = repeat_i_of(c), total = repeat_total_of(c);
        lumis_counted(c->scopes, LUMIS_INDEX(pv.s), &i, &total);
        depth++;
        *found = expr_binding_eval(c, pv, i, total, v, NULL);
        depth--;
    }
    return true;
}

/* READ_STATE | READ_TICK for `x` read in scope `s`, as its written-out text reads. */
/* @cost O(texts) per call; texts as expr_compiled; bounded: xnames <= 8, recursion <= 8 deep (LUMIS_EXPR_DEPTH) */
static unsigned expr_reads_in(const ctx_t *c, const lumiexpr_t *x, uint16_t s, int depth)
{
    unsigned r = x->uses_tick ? READ_TICK : 0u;
    for (uint8_t k = 0; k < x->n_names && depth < LUMIS_EXPR_DEPTH; k++) {
        lumiv_t pv;
        unsigned len = 0;
        const char *nm = lumiexpr_name(x, k, &len);
        if (!lumis_expr_param(c->scopes, c->doc, s, nm, len, &pv, NULL)) {
            r |= READ_STATE;
        } else if (lumiv_is_obj(pv) && lumiv_ok(lumiv_get(pv, LUMIK__))) {
            r |= READ_STATE;
        } else if (lumiv_is_expr_binding(pv)) {
            lumiexpr_t e = {0};
            const lumiexpr_t *nx = expr_compiled(c, pv, &e);
            if (nx) r |= expr_reads_in(c, nx, pv.s, depth + 1);
            lumiexpr_free(&e);
        }
    }
    return r;
}

/* ------------------------------------------------------ the table, built -- */

/* What a definition's (or a repeat's) names take in a scope: `n` strings, each also taking that
 * scope's prefix and a `_<i>`, and `bytes` in all; inferred once per handle `h`, read by every scope. */
typedef struct { uint16_t h; uint16_t n; uint32_t bytes; } lumis_room_t;

typedef struct {
    const luminode_doc_t *d;
    lumiv_t comps;
    lumilang_scope_t *s;
    char *pre;
    lumis_room_t *room_of;
    size_t names;
    unsigned n, cap, used, room, n_room, cap_room;
    unsigned level, deepest;   /* JSON levels open in the written-out document, the document's own 1 @req DEV-21 */
    char seg[XP_PREFIX];       /* lumis_instance()'s scope segment, dead before it recurses: off the walk's stack */
    int err;
} lumis_builder_t;

/* Where the walk reads: scope `s`; `bare` inside a param's default. */
typedef struct { uint16_t s; bool bare; } lumis_at_t;

static void lumis_value(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk);

/* THE rule of which strings are names: an id, an `emit`, an `on` verb but not a `nav`, a route end. */
static bool lumis_spelled(int key, int pk)
{
    return key == LUMIK_ID || key == LUMIK_EMIT || (pk == LUMIK_ON && key != LUMIK_NAV)
        || (pk == LUMIK_ROUTE && (key == LUMIK_FROM || key == LUMIK_TO));
}

/* One string member counted as a name, with the `nav.` it may gain. */
static void lumis_count_one(const luminode_doc_t *document, uint16_t member, int key, int parent_key, bool params, lumis_room_t *room)
{
    unsigned len = 0;
    if (luminode_type(document, member) != LUMIN_STRING || !(params || lumis_spelled(key, parent_key)) || !luminode_span(document, member, &len)) return;
    room->n++;
    room->bytes += len + (params ? sizeof "nav." : 0);
}

/* The names under `h` (a string member of a param object counts as one, a `nav.` verb at most). A loop with
 * its own stack: the parser held the document to LUMINODE_MAX_DEPTH levels, and this runs at the bottom of
 * lumis_value()'s (DEV-21). */
/* @cost O(nodes) per call; nodes = the subtree under h; bounded: the inner loop advances the one cursor k, a stack of LUMINODE_MAX_DEPTH levels */
static void lumis_count_names(const luminode_doc_t *d, uint16_t h, int pk, bool params, lumis_room_t *r)
{
    struct { uint16_t k; int16_t pk; } up[LUMINODE_MAX_DEPTH];
    unsigned sp = 0;
    uint16_t k = h ? luminode_first(d, h) : 0;
    for (;;) {
        for (; k; k = luminode_next(d, k)) {
            int key = luminode_key(d, k);
            lumis_count_one(d, k, key, pk, params, r);
            uint16_t in = params ? 0 : luminode_first(d, k);
            if (in && sp < LUMINODE_MAX_DEPTH) {
                up[sp].k = luminode_next(d, k);
                up[sp++].pk = (int16_t) pk;
                pk = key;
                k = in;
                break;
            }
        }
        if (k) continue;
        if (!sp) return;
        k = up[--sp].k;
        pk = up[sp].pk;
    }
}

/* The scope just appended adds the names it composes to the arena's need. */
/* @cost O(defs + nodes) per scope; defs = the heads searched (<= LUMIS_MAX, 2047), nodes = one head's subtree, counted once per head by lumis_count_names */
static void lumis_room(lumis_builder_t *builder, const lumilang_scope_t *scope)
{
    uint16_t head = scope->copy ? scope->node : scope->def;
    lumis_room_t *room = NULL;
    for (unsigned index = 0; index < builder->n_room && !room; index++)
        if (builder->room_of[index].h == head) room = &builder->room_of[index];
    if (!room) {
        if (builder->n_room == builder->cap_room) {
            lumis_room_t *grown = lumilang_realloc(builder->room_of, (builder->cap_room + 8) * sizeof *grown);
            if (!grown) { builder->err = LUMINODE_E_NOMEM; return; }
            builder->room_of = grown;
            builder->cap_room += 8;
        }
        lumis_room_t one = { head, 0, 0 };
        lumis_count_names(builder->d, head, LUMIK_NONE, false, &one);
        lumis_count_names(builder->d, scope->params, LUMIK_NONE, true, &one);
        room = &builder->room_of[builder->n_room++];
        *room = one;
    }
    lumis_room_t own = { 0, 0, 0 };
    if (!scope->copy) lumis_count_names(builder->d, scope->node, LUMIK_NONE, true, &own);   /* a string param can name a verb, an id or a `nav` target wherever it lands */
    builder->names += scope->plen + 1u + (size_t) (room->n + own.n) * (scope->plen + 6u) + room->bytes + own.bytes;
}

/* A scope appended, `seg` (`id` or `id_2`, or none for a copy) and a dot after its caller's prefix. */
/* @cost O(defs + nodes) per scope; as lumis_room */
static uint16_t lumis_push(lumis_builder_t *b, lumilang_scope_t sc, const char *seg, unsigned sn)
{
    unsigned cpre = b->s[sc.caller].pre, cplen = b->s[sc.caller].plen;
    unsigned plen = seg ? cplen + sn + 1u : cplen;
    if (b->n >= LUMIS_MAX || b->used + plen > UINT16_MAX) { b->err = LUMINODE_E_TOO_BIG; return 0; }
    if (b->n == b->cap) {
        unsigned cap = b->cap ? b->cap * 2 : 16;
        lumilang_scope_t *s = lumilang_realloc(b->s, cap * sizeof *s);
        if (!s) { b->err = LUMINODE_E_NOMEM; return 0; }
        b->s = s;
        b->cap = cap;
    }
    if (seg && b->used + plen > b->room) {
        unsigned room = (b->used + plen) * 2;
        char *pre = lumilang_realloc(b->pre, room);
        if (!pre) { b->err = LUMINODE_E_NOMEM; return 0; }
        b->pre = pre;
        b->room = room;
    }
    sc.plen = (uint8_t) plen;
    sc.pre = (uint16_t) cpre;
    if (seg) {
        sc.pre = (uint16_t) b->used;
        memcpy(b->pre + b->used, b->pre + cpre, cplen);
        memcpy(b->pre + b->used + cplen, seg, sn);
        b->pre[b->used + plen - 1] = '.';
        b->used += plen;
    }
    b->s[b->n] = sc;
    lumis_room(b, &sc);
    return (uint16_t) b->n++;
}

/* Member `m` of an object under `pk`; a `set` action's keys are names, its values values. */
/* @cost O(members) per object; members = a `set` action's keys, each value read once by lumis_value() */
static __attribute__((noinline)) void lumis_visit(lumis_builder_t *b, lumis_at_t at, lumiv_t m, int pk)
{
    if (lumiv_key(m) == LUMIK_SET && lumiv_is_obj(m) && !lumis_is_param_ref_out(m)) {
        if (b->level + 1 > LUMINODE_MAX_DEPTH) { b->err = LUMINODE_E_TOO_DEEP; return; }   /* the `set` object's own level */
        if (b->level + 1 > b->deepest) b->deepest = b->level + 1;
        b->level++;
        LEVEL_FOREACH(e, m) lumis_value(b, at, e, LUMIK_NONE, LUMIK_SET);
        b->level--;
    } else {
        lumis_value(b, at, m, lumiv_key(m), pk);
    }
}

/* Instance `v`'s scope pushed, `*root` its definition's root walked in `*in`; false when it has none and is
 * drawn as the unknown type it is. */
/* @cost O(defs x nodes) per instance; lumis_push(): defs = the definitions lumis_room() searches, nodes = one's, counted once */
static __attribute__((noinline)) bool lumis_instance_scope(lumis_builder_t *b, lumis_at_t at, lumiv_t v, lumiv_t def,
                                                        lumiv_t *root, lumis_at_t *in)
{
    unsigned idn;
    lumiv_t id = lumiv_get(v, LUMIK_ID);
    const char *ids = lumis_text(id, &idn);
    const lumilang_scope_t up = b->s[at.s];
    *root = lumiv_get(def, LUMIK_ROOT);
    if (!lumiv_is_obj(*root) || !ids || up.depth >= XP_DEPTH) return false;
    if (up.plen + idn + 5u >= XP_PREFIX) { b->err = LUMINODE_E_TOO_BIG; return true; }
    char *seg = b->seg;
    int sn = snprintf(seg, sizeof b->seg, "%.*s", (int) idn, ids);
    if (up.copy) sn += snprintf(seg + sn, sizeof b->seg - (size_t) sn, "_%d", up.sub);
    lumilang_scope_t sc = { .node = v.h, .def = root->h, .params = lumiv_get(def, LUMIK_PARAMS).h,
                         .classes = lumiv_get(def, LUMIK_CLASSES).h, .caller = at.s,
                         .depth = (uint8_t) (up.depth + 1), .bare = at.bare };
    *in = (lumis_at_t) { lumis_push(b, sc, seg, (unsigned) sn), false };
    return true;
}

/* Whether the definition root's member `m` is walked: not its `id`, nor a placement instance `v` sets itself. */
static __attribute__((noinline)) bool lumis_root_member(lumiv_t v, lumiv_t m)
{
    int k = lumiv_key(m);
    return k != LUMIK_ID && !(lumis_placement(k) && lumiv_ok(lumiv_get(v, k)));
}

/* An instance: its definition's root walked in a scope of its own, its placement in the caller's. */
/* @cost O(members + defs x nodes) per instance; members = the instance's and its definition root's, each read once, defs x nodes as lumis_instance_scope */
static __attribute__((noinline)) void lumis_instance(lumis_builder_t *b, lumis_at_t at, lumiv_t v, lumiv_t def)
{
    lumiv_t root;
    lumis_at_t in;
    if (!lumis_instance_scope(b, at, v, def, &root, &in)) {
        LEVEL_FOREACH(m, v) lumis_visit(b, at, m, LUMIK_NONE);
        return;
    }
    if (b->err) return;
    LEVEL_FOREACH(m, root) if (lumis_root_member(v, m)) lumis_visit(b, in, m, LUMIK_ROOT);
    LEVEL_FOREACH(m, v) if (lumis_placement(lumiv_key(m))) lumis_value(b, at, m, lumiv_key(m), LUMIK_NONE);
}

/* Copy `i` of repeat `rep` pushed into `*at`, its children returned; false past its count or on a refusal. */
/* @cost O(defs x nodes) per copy; as lumis_instance_scope */
static __attribute__((noinline)) bool lumis_copy_scope(lumis_builder_t *b, lumis_at_t *at, lumiv_t rep, int32_t i, lumiv_t *kids)
{
    int32_t total = repeat_count(rep);
    if (i >= total || b->err) return false;
    lumilang_scope_t scope = { .node = rep.h, .caller = at->s, .sub = (uint8_t) i, .total = (uint8_t) total, .copy = true,
                            .depth = b->s[at->s].depth };
    *at = (lumis_at_t) { lumis_push(b, scope, NULL, 0), at->bare };
    *kids = b->err ? lumiv_none() : lumiv_get(rep, LUMIK_CHILDREN);
    return true;
}

/* A repeat of instances: a copy scope per `i`, its instances' ids ending `_<i>`. */
/* @cost O(count x (kids + defs x nodes)) per repeat; count <= 255 (LUMILANG_REPEAT_MAX_COUNT), kids = the repeat's children, each walked by lumis_value, defs x nodes as lumis_copy_scope */
static __attribute__((noinline)) void lumis_unroll(lumis_builder_t *b, lumis_at_t at, lumiv_t rep)
{
    lumiv_t kids;
    for (int32_t i = 0;; i++) {
        lumis_at_t copy = at;
        if (!lumis_copy_scope(b, &copy, rep, i, &kids)) return;
        LEVEL_FOREACH(k, kids) lumis_value(b, copy, k, LUMIK_NONE, LUMIK_CHILDREN);
    }
}

/* Whether element `e` of children read in `at` is a repeat of instances, which unrolls. */
/* @cost O(nodes) per repeat; nodes = the repeat's subtree, which lumis_holds() searches for an instance */
static __attribute__((noinline)) bool lumis_unrolls(const lumis_builder_t *b, lumis_at_t at, lumiv_t e)
{
    return !b->s[at.s].copy && lumiv_vocab(lumiv_get(e, LUMIK_TYPE)) == LUMIVV_REPEAT && lumis_holds(b->comps, lumiv_get(e, LUMIK_CHILDREN));
}

/* An array under `key`: a repeat of instances among children unrolls, outside a copy only. */
/* @cost O(elements x nodes) per array; nodes = a repeat's subtree, which lumis_unrolls() searches once per element; the unroll itself is lumis_unroll's */
LEVEL_PART void lumis_array(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk)
{
    LEVEL_FOREACH(e, v) {
        if (key == LUMIK_CHILDREN && lumis_unrolls(b, at, e)) lumis_unroll(b, at, e);
        else lumis_value(b, at, e, LUMIK_NONE, key == LUMIK_NONE ? pk : key);
    }
}

/* The value param reference `v` reads, and the scope it is read in, `*in`; none when it reads nothing.
 * Out of line: its log call's frame stays off lumis_value()'s, which the walk repeats once a JSON level. */
static __attribute__((noinline)) lumiv_t lumis_param_value(lumis_builder_t *b, lumis_at_t *in, lumiv_t v)
{
    unsigned n;
    const char *p = lumis_text(lumiv_first(v), &n);
    lumiv_t pv = p ? lumis_member(b->d, b->s, in->s, p, n, &in->s, &in->bare) : lumiv_none();
    if (p && !lumiv_ok(pv)) LUMILOG(W, 67, "param '%.*s' is neither set nor given a default: it reads as nothing", (int) n, p);
    return lumiv_ok(pv) && lumiv_type(pv) != LUMIN_NULL ? pv : lumiv_none();
}

/* `v` under member `key` of an object under `pk`. */
/* @cost O(written) per document; written = the nodes of the document written out, a definition's once per instance (as lumis_build); bounded: a param chain is <= XP_DEPTH (8) links */
static void lumis_value(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk)
{
    lumiv_t def;
    if (b->err) return;
    /* `v` sits one level inside what is open: the written-out document's JSON depth, lumilangcheck's
     * jsonDepth(), refused past the parser's own bound before the walk goes deeper. @req DEV-21 */
    if (b->level + 1 > LUMINODE_MAX_DEPTH) { b->err = LUMINODE_E_TOO_DEEP; return; }
    if (b->level + 1 > b->deepest) b->deepest = b->level + 1;
    /* A param reads as its value, at the same level: a loop, so a chain of them costs no frames. */
    while (!at.bare && lumis_owner(b->s, at.s) && lumis_is_param_ref_out(v))
        if (!lumiv_ok(v = lumis_param_value(b, &at, v))) return;
    if ((pk == LUMIK_CHILDREN || key == LUMIK_ROOT) && lumiv_ok(def = lumis_def_of(b->comps, v))) {
        b->level++;
        lumis_instance(b, at, v, def);
        b->level--;
    } else if (lumiv_is_obj(v)) {
        b->level++;
        LEVEL_FOREACH(m, v) lumis_visit(b, at, m, key);
        b->level--;
    } else if (lumiv_is_arr(v)) {
        b->level++;
        lumis_array(b, at, v, key, pk);
        b->level--;
    }
}

/* The scopes of `d` into `*t`, one block: the document's, then an instance's
 * and a copy's; a document with no `components` has the first alone, its names
 * read as written. LUMINODE_OK, or the refusal: too deep, too long a prefix, no memory. */
/* @cost O(nodes + instances x defs x nodes) per document; nodes = the document's, each visited once by lumis_visit(), instances <= 2047 (LUMIS_MAX), the rest as lumis_instance_scope */
static int lumis_build(const luminode_doc_t *d, lumilang_scopes_t **t, unsigned *deepest)
{
    *t = NULL;
    lumiv_t doc = lumiv_of(d, luminode_root(d));
    lumis_builder_t b = { .d = d, .comps = lumiv_is_obj(doc) ? lumiv_get(doc, LUMIK_COMPONENTS) : lumiv_none(), .level = 1, .deepest = 1 };
    b.s = lumilang_malloc(16 * sizeof *b.s);
    if (!b.s) return LUMINODE_E_NOMEM;
    b.cap = 16;
    b.s[b.n++] = (lumilang_scope_t) { 0 };
    if (lumiv_ok(b.comps)) LUMIV_FOREACH(m, doc) if (lumiv_key(m) != LUMIK_COMPONENTS) lumis_visit(&b, (lumis_at_t) { 0, false }, m, LUMIK_NONE);
    size_t text = sizeof(lumilang_scopes_t) + b.n * sizeof *b.s;
    lumilang_scopes_t *blk = b.err ? NULL : lumilang_malloc(text + b.used);
    if (blk) {
        *blk = (lumilang_scopes_t) { .n = (uint16_t) b.n, .text = (uint16_t) text, .rewrites = lumiv_ok(b.comps),
                                  .names = (uint32_t) b.names,
                                  .globals = lumiv_is_obj(doc) ? lumiv_get(doc, LUMIK_GLOBALS) : lumiv_none() };
        memcpy(blk->s, b.s, b.n * sizeof *b.s);
        if (b.used) memcpy((char *) blk + text, b.pre, b.used);
        *t = blk;
    } else if (!b.err) {
        b.err = LUMINODE_E_NOMEM;
    }
    if (deepest) *deepest = b.deepest;
    free(b.s);
    free(b.pre);
    free(b.room_of);
    return b.err;
}

/* A document a widget writes for itself and builds from, and its table: a scale's ticks and numbers (lumilang_scale.inc).
 * One for every widget that wrote the same text, its compiled expressions with it; freed with the last. @req UI-31 */
typedef struct lumilang_fragment_entry {
    luminode_doc_t *doc;
    lumilang_scopes_t *scopes;
    struct lumilang_fragment_entry *next;
    uint64_t print;                /* the text's fingerprint() */
    uint32_t length;               /* and its length */
    uint16_t holders;
} lumilang_fragment_t;
static lumilang_fragment_t *s_fragments;

#ifndef LUMILANG_LVGL_MOCK   /* lvmock writes no scale */
/* The document already made of a text of fingerprint() `print`, `length` bytes long, held once more; NULL if none. */
/* @cost O(fragments) per call; fragments = the distinct scales on screen, a linked list */
static lumilang_fragment_t *fragment_find(uint64_t print, size_t length)
{
    for (lumilang_fragment_t *fragment = s_fragments; fragment; fragment = fragment->next) {
        if (fragment->print != print || fragment->length != length || fragment->holders == UINT16_MAX) continue;
        fragment->holders++;
        return fragment;
    }
    return NULL;
}

/* `doc` made of a text of fingerprint() `print` and its table, held by one; NULL when memory is short, and the caller
 * frees them. */
static lumilang_fragment_t *fragment_hold(luminode_doc_t *doc, lumilang_scopes_t *scopes, uint64_t print, size_t length)
{
    lumilang_fragment_t *fragment = lumilang_calloc(1, sizeof *fragment);
    if (!fragment) return NULL;
    *fragment = (lumilang_fragment_t) { .doc = doc, .scopes = scopes, .next = s_fragments, .print = print,
                             .length = (uint32_t) length, .holders = 1 };
    s_fragments = fragment;
    return fragment;
}

/* The fragment of `text` with fingerprint() `print`: held once more if made, else parsed and indexed; NULL with `*error` why. */
/* @cost O(len + lumis_build) per call; bounded: the text, parsed and indexed once for every scale that writes it */
static lumilang_fragment_t *fragment_make(const char *text, size_t length, uint64_t print, luminode_err_t *error)
{
    lumilang_fragment_t *fragment = fragment_find(print, length);
    if (fragment) return fragment;
    luminode_doc_t *doc = luminode_parse(text, length, error);
    lumilang_scopes_t *scopes = NULL;
    if (doc && (*error = lumis_build(doc, &scopes, NULL)) == LUMINODE_OK && !(fragment = fragment_hold(doc, scopes, print, length)))
        *error = LUMINODE_E_NOMEM;
    if (!fragment) {
        lumis_free(&scopes);
        luminode_free(doc);
    }
    return fragment;
}

/* One holder fewer: the last frees the document and its table. */
/* @cost O(fragments + lumis_free) per call; bounded: the last holder frees the table once, at lumis_free()'s cost */
static void fragment_drop(lumilang_fragment_t *fragment)
{
    if (--fragment->holders) return;
    for (lumilang_fragment_t **at = &s_fragments; *at; at = &(*at)->next) {
        if (*at != fragment) continue;
        *at = fragment->next;
        break;
    }
    lumis_free(&fragment->scopes);
    luminode_free(fragment->doc);
    free(fragment);
}
#endif

/* Test-only (test_lumilang_scope): the JSON depth of `d` written out, as lumis_build() walks it, or minus its
 * refusal; 1 when `d` has no components, which lumis_build() does not walk. No production caller. @req DEV-21 */
/* @cost O(nodes + instances x defs x nodes) per call; as lumis_build; test-only */
int lumilang_scope_depth(const luminode_doc_t *d)
{
    lumilang_scopes_t *t;
    unsigned deepest;
    int err = lumis_build(d, &t, &deepest);
    if (err) return -err;
    lumis_free(&t);
    return (int) deepest;
}

/* Test-only (test_lumilang_scope): `d`'s scopes, one line each after the first,
 * "<I|C> <caller> <sub> <total> <depth> <prefix>"; with `name`, only the value
 * `name` reads in scope `at` (lumis_name, then lumis_state). Returns the bytes written,
 * or minus lumis_build()'s refusal. No production caller. */
/* @cost O(nodes + instances x defs x nodes + scopes) per call; as lumis_build, then a line per scope (<= 2047); test-only */
int lumilang_scope_debug(const luminode_doc_t *d, const luminode_doc_t *state, unsigned at,
                      const char *name, char *out, size_t cap)
{
    lumilang_scopes_t *t;
    int err = lumis_build(d, &t, NULL), w = 0;
    if (err) return -err;
    if (name) {
        unsigned n = (unsigned) strlen(name);
        lumiv_t v = lumis_state(lumiv_of(state, state ? luminode_root(state) : 0), t, (uint16_t) at, name, n, false);
        w = lumiv_is_num(v) ? snprintf(out, cap, "%g", lumiv_dbl(v)) : snprintf(out, cap, "-");
    }
    for (unsigned i = 1; !name && i < t->n && (size_t) w < cap; i++) {
        unsigned plen;
        const char *pre = lumis_prefix(t, (uint16_t) i, &plen);
        const lumilang_scope_t *s = &t->s[i];
        w += snprintf(out + w, cap - (size_t) w, "%c %u %d %d %u %.*s\n", s->copy ? 'C' : 'I',
                      s->caller, s->sub, s->total, (unsigned) s->depth, (int) plen, pre);
    }
    lumis_free(&t);
    return (size_t) w < cap ? w : (int) cap - 1;   /* snprintf counts what a full buffer cut */
}

/* A node's own `id` when it is in document scope, where an id is the document's (lumilazy.h's screens); NULL in a
 * component's scope, whose ids are the instance's. @req FMT-15 */
static const char *lumis_document_id(lumiv_t node, unsigned *len)
{
    return LUMIS_INDEX(node.s) ? NULL : lumiv_span(lumiv_get(node, LUMIK_ID), len);
}
