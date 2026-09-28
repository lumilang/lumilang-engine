#pragma once
/* lumilang.c part: component scopes (SPEC 6, Components). A scope per instance
 * and per unrolled copy of a repeat of instances, found in the document as
 * sent, by the rules lumilang_expand.inc writes instances out with; a read site
 * resolves a name through its scope. Index 0 is the document. @req UI-58 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define XP_DEPTH  8     /* SPEC: components nest at most 8 deep */
#define XP_PREFIX 96    /* the longest scope prefix, "ch1.eq.lo." */
#define LUMIS_MAX    2047  /* an ease slot keys a scope in 11 bits */
/* $defs/node_repeat's `count` maximum, restated: a build does not trust that
 * every document it is handed passed lumilangcheck. @req UI-51 */
#define LUMILANG_REPEAT_MAX_COUNT 16

typedef struct {                  /* 14 B; index 0 is the document scope */
    uint16_t node, def, params;   /* instance node, its definition's root and `params`; a copy: its repeat, 0, 0 */
    uint16_t caller, pre;         /* the enclosing scope; the prefix's offset in the table's text */
    uint8_t  plen;                /* < XP_PREFIX */
    int8_t   sub, total;          /* an unrolled copy and its count; sub -1 outside one */
    uint8_t  depth : 4;           /* <= XP_DEPTH */
    uint8_t  bare : 1;            /* made inside a param's default: its caller reads no param */
} lumilang_scope_t;
_Static_assert(sizeof(lumilang_scope_t) == 14, "lumilang_scope_t is 14 B on every target");

/* One heap block: `n` scopes, then their prefixes from byte `text`. None when
 * the document has no `components`. */
typedef struct lumilang_scopes_s {
    uint16_t n, text;
    lumilang_scope_t s[];
} lumilang_scopes_t;

static void lumis_free(lumilang_scopes_t **t)
{
    free(*t);
    *t = NULL;
}

/* The instance scope a copy was unrolled in, where its params are read; copies never nest. */
static uint16_t lumis_owner(const lumilang_scope_t *s, uint16_t at)
{
    return at && s[at].sub >= 0 ? s[at].caller : at;
}

/* Param `p` of the instance owning scope `at`, and the scope it is read in:
 * the instance's own value in the instance's caller, else the definition's
 * default in `at`, which reads no other param (`*bare`). */
static lumiv_t lumis_member(const luminode_doc_t *d, const lumilang_scope_t *s, uint16_t at,
                      const char *p, unsigned n, uint16_t *in, bool *bare)
{
    uint16_t o = lumis_owner(s, at);
    lumiv_t v = lumiv_get_name(lumiv_of(d, s[o].node), p, n);
    if (o && lumiv_ok(v)) { *in = s[o].caller; *bare = s[o].bare; return v; }
    v = lumiv_get_name(lumiv_of(d, s[o].params), p, n);
    *in = at;
    *bare = true;
    return lumiv_type(v) == LUMIN_NULL ? lumiv_none() : v;
}

/* The prefix names in scope `s` take, `ch1.eq.`; "" without a table. */
static const char *lumis_prefix(const lumilang_scopes_t *t, uint16_t s, unsigned *len)
{
    *len = t && s < t->n ? t->s[s].plen : 0u;
    return *len ? (const char *) t + t->text + t->s[s].pre : "";
}

/* The scope instance node `node` has, built in scope `caller`; 0 when it has none. */
static uint16_t lumis_find(const lumilang_scopes_t *t, uint16_t node, uint16_t caller)
{
    for (uint16_t i = 1; t && i < t->n; i++)
        if (t->s[i].node == node && t->s[i].caller == caller && t->s[i].sub < 0) return i;
    return 0;
}

/* Copy `i` of repeat `rep` unrolled in scope `caller`; 0 when it has none. */
static uint16_t lumis_copy(const lumilang_scopes_t *t, uint16_t rep, uint16_t caller, int32_t i)
{
    for (uint16_t k = 1; t && k < t->n; k++)
        if (t->s[k].node == rep && t->s[k].caller == caller && t->s[k].sub == i) return k;
    return 0;
}

/* Whether `s` is an unrolled copy, whose `i` and `total` are its own numbers. */
static bool lumis_counted(const lumilang_scopes_t *t, uint16_t s, int32_t *i, int32_t *total)
{
    if (!t || !s || t->s[s].sub < 0) return false;
    *i = t->s[s].sub;
    *total = t->s[s].total;
    return true;
}

/* The scope a state key or verb `*p` read in scope `s` takes its prefix from:
 * the document for `/k` (the slash dropped), `.k` (an item's) and a `local`
 * binding name, neither of which a verb is. Without a table, `s` as written. */
static uint16_t lumis_name(const lumilang_scopes_t *t, uint16_t s, const char **p, unsigned *n,
                        bool verb, bool local)
{
    if (!t || !t->n) return 0;
    if (*n && **p == '/') { (*p)++; (*n)--; return 0; }
    return !verb && (local || (*n && **p == '.')) ? 0 : s;
}

/* How a string names something in its scope, as lumilang_expand.inc's xp_kind() tells them apart. */
typedef enum { LUMIS_ID, LUMIS_VERB, LUMIS_REF, LUMIS_KEY } lumis_kind_t;

/* `sp` (`n` bytes) as the written-out document spells it in scope `s`: an id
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
    if (kind == LUMIS_ID && t && s && t->s[s].sub >= 0 && w >= 0 && (size_t) w < cap)
        w += snprintf(out + w, cap - (size_t) w, "_%d", t->s[s].sub);
    return w >= 0 && (size_t) w < cap ? w : -1;
}

/* Whether `node` is the definition root instance scope `s` builds: it takes the instance's id. */
static bool lumis_is_root(const lumilang_scopes_t *t, uint16_t s, uint16_t node)
{
    return t && s && t->s[s].sub < 0 && t->s[s].def == node;
}

/* A member of object `obj` named prefix `pre` then `name`: two compares, no copy. */
static lumiv_t lumiv_get_name2(lumiv_t obj, const char *pre, unsigned plen, const char *name, unsigned len)
{
    if (!lumiv_ok(obj) || luminode_type(obj.d, obj.h) != LUMIN_OBJECT || !name) return lumiv_none();
    for (uint16_t k = luminode_first(obj.d, obj.h); k; k = luminode_next(obj.d, k)) {
        unsigned klen = 0;
        const char *ks = luminode_key_span(obj.d, k, &klen);
        if (ks && klen == plen + len && !memcmp(ks, pre, plen) && !memcmp(ks + plen, name, len))
            return lumiv_of(obj.d, k);
    }
    return lumiv_none();
}

/* State key `name` read in scope `s`, as state_get() reads the written-out key. */
static lumiv_t lumis_state(lumiv_t state, const lumilang_scopes_t *t, uint16_t s, const char *name, unsigned len)
{
    unsigned plen;
    const char *pre = lumis_prefix(t, s, &plen);
    if (!plen) return state_get(state, name, len);
    LUMILANG_TRACE_READ(pre, plen, name, len);
    if (plen + len < LUMIEXPR_NAME_LEN) {   /* a local key is short: composed only when it could be one */
        char k[LUMIEXPR_NAME_LEN];
        memcpy(k, pre, plen);
        memcpy(k + plen, name, len);
        lumiv_t v = local_get(k, plen + len);
        if (lumiv_ok(v)) return v;
    }
    return lumiv_get_name2(state, pre, plen, name, len);
}

/* ------------------------------ what an instance is, lumilang_expand.inc's too -- */

/* A string's span; NULL for anything else and for a length held in the node. */
static const char *lumis_text(lumiv_t v, unsigned *len)
{
    *len = 0;
    return lumiv_is_str(v) && !luminode_is_value(v.d, v.h) ? lumiv_span(v, len) : NULL;
}

/* The definition in `comps` node `v` names; none for a core node. */
static lumiv_t lumis_def_of(lumiv_t comps, lumiv_t v)
{
    unsigned n;
    lumiv_t t = lumiv_get(v, LUMIK_TYPE);
    const char *s = lumiv_is_obj(v) && lumiv_vocab(t) == LUMIVV_FREE ? lumis_text(t, &n) : NULL;
    return s ? lumiv_get_name(comps, s, n) : lumiv_none();
}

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

/* An instance's keys that place its root rather than name a param. */
static bool lumis_placement(int k)
{
    return k == LUMIK_WIDTH || k == LUMIK_HEIGHT || k == LUMIK_MIN_WIDTH || k == LUMIK_MIN_HEIGHT
        || k == LUMIK_MAX_WIDTH || k == LUMIK_MAX_HEIGHT || k == LUMIK_GROW || k == LUMIK_SPAN
        || k == LUMIK_AT || k == LUMIK_HIDDEN || k == LUMIK_WHEN;
}

/* How many copies a repeat of instances unrolls into: its literal `count`, clamped. */
static int32_t lumis_copies(lumiv_t rep)
{
    lumiv_t count = lumiv_get(rep, LUMIK_COUNT);
    int32_t n = lumiv_type(count) == LUMIN_INT ? luminode_int(count.d, count.h) : 0;
    return n < 0 ? 0 : n > LUMILANG_REPEAT_MAX_COUNT ? LUMILANG_REPEAT_MAX_COUNT : n;
}

/* ------------------------------------------------------ the table, built -- */

typedef struct {
    const luminode_doc_t *d;
    lumiv_t comps;
    lumilang_scope_t *s;
    char *pre;
    unsigned n, cap, used, room;
    int err;
} lumis_builder_t;

/* Where the walk reads: scope `s`; `bare` inside a param's default. */
typedef struct { uint16_t s; bool bare; } lumis_at_t;

static void lumis_value(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk);

/* A scope appended, `seg` (`id` or `id_2`, or none for a copy) and a dot after its caller's prefix. */
static uint16_t lumis_push(lumis_builder_t *b, lumilang_scope_t sc, const char *seg, unsigned sn)
{
    unsigned cpre = b->s[sc.caller].pre, cplen = b->s[sc.caller].plen;
    unsigned plen = seg ? cplen + sn + 1u : cplen;
    if (b->n >= LUMIS_MAX || b->used + plen > UINT16_MAX) { b->err = LUMINODE_E_TOO_BIG; return 0; }
    if (b->n == b->cap) {
        unsigned cap = b->cap ? b->cap * 2 : 16;
        lumilang_scope_t *s = realloc(b->s, cap * sizeof *s);
        if (!s) { b->err = LUMINODE_E_NOMEM; return 0; }
        b->s = s;
        b->cap = cap;
    }
    if (seg && b->used + plen > b->room) {
        unsigned room = (b->used + plen) * 2;
        char *pre = realloc(b->pre, room);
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
    return (uint16_t) b->n++;
}

/* Member `m` of an object under `pk`; a `set` action's keys are names, its values values. */
static void lumis_visit(lumis_builder_t *b, lumis_at_t at, lumiv_t m, int pk)
{
    if (lumiv_key(m) == LUMIK_SET && lumiv_is_obj(m) && !lumis_is_param_ref(m)) {
        LUMIV_FOREACH(e, m) if (!lumiv_is_str(e)) lumis_value(b, at, e, LUMIK_NONE, LUMIK_SET);
    } else {
        lumis_value(b, at, m, lumiv_key(m), pk);
    }
}

/* An instance: its definition's root walked in a scope of its own, its placement in the caller's. */
static void lumis_instance(lumis_builder_t *b, lumis_at_t at, lumiv_t v, lumiv_t def)
{
    unsigned idn;
    lumiv_t root = lumiv_get(def, LUMIK_ROOT), id = lumiv_get(v, LUMIK_ID);
    const char *ids = lumis_text(id, &idn);
    const lumilang_scope_t up = b->s[at.s];
    if (!lumiv_is_obj(root) || !ids || up.depth >= XP_DEPTH) {   /* drawn as the unknown type it is */
        LUMIV_FOREACH(m, v) lumis_visit(b, at, m, LUMIK_NONE);
        return;
    }
    if (up.plen + idn + 5u >= XP_PREFIX) { b->err = LUMINODE_E_TOO_BIG; return; }
    char seg[XP_PREFIX];
    int sn = snprintf(seg, sizeof seg, "%.*s", (int) idn, ids);
    if (up.sub >= 0) sn += snprintf(seg + sn, sizeof seg - (size_t) sn, "_%d", up.sub);
    lumilang_scope_t sc = { .node = v.h, .def = root.h, .params = lumiv_get(def, LUMIK_PARAMS).h, .caller = at.s,
                         .sub = -1, .depth = (uint8_t) (up.depth + 1), .bare = at.bare };
    lumis_at_t in = { lumis_push(b, sc, seg, (unsigned) sn), false };
    if (b->err) return;
    LUMIV_FOREACH(m, root) {
        int k = lumiv_key(m);
        if (k != LUMIK_ID && !(lumis_placement(k) && lumiv_ok(lumiv_get(v, k)))) lumis_visit(b, in, m, LUMIK_ROOT);
    }
    LUMIV_FOREACH(m, v) if (lumis_placement(lumiv_key(m))) lumis_value(b, at, m, lumiv_key(m), LUMIK_NONE);
}

/* A repeat of instances: a copy scope per `i`, its instances' ids ending `_<i>`. */
static void lumis_unroll(lumis_builder_t *b, lumis_at_t at, lumiv_t rep)
{
    int32_t total = lumis_copies(rep);
    for (int32_t i = 0; i < total && !b->err; i++) {
        lumilang_scope_t sc = { .node = rep.h, .caller = at.s, .sub = (int8_t) i, .total = (int8_t) total,
                             .depth = b->s[at.s].depth };
        lumis_at_t copy = { lumis_push(b, sc, NULL, 0), at.bare };
        if (!b->err) LUMIV_FOREACH(k, lumiv_get(rep, LUMIK_CHILDREN)) lumis_value(b, copy, k, LUMIK_NONE, LUMIK_CHILDREN);
    }
}

/* An array under `key`: a repeat of instances among children unrolls, outside a copy only. */
static void lumis_array(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk)
{
    LUMIV_FOREACH(e, v) {
        if (key == LUMIK_CHILDREN && b->s[at.s].sub < 0 && lumiv_vocab(lumiv_get(e, LUMIK_TYPE)) == LUMIVV_REPEAT
            && lumis_holds(b->comps, lumiv_get(e, LUMIK_CHILDREN))) lumis_unroll(b, at, e);
        else lumis_value(b, at, e, LUMIK_NONE, key == LUMIK_NONE ? pk : key);
    }
}

/* `v` under member `key` of an object under `pk`, walked as xp_value() writes it. */
static void lumis_value(lumis_builder_t *b, lumis_at_t at, lumiv_t v, int key, int pk)
{
    lumiv_t def;
    if (b->err) return;
    if (!at.bare && lumis_owner(b->s, at.s) && lumis_is_param_ref(v)) {
        unsigned n;
        const char *p = lumis_text(lumiv_first(v), &n);
        lumis_at_t in = at;
        lumiv_t pv = p ? lumis_member(b->d, b->s, at.s, p, n, &in.s, &in.bare) : lumiv_none();
        if (lumiv_ok(pv)) lumis_value(b, in, pv, key, pk);
    } else if ((pk == LUMIK_CHILDREN || key == LUMIK_ROOT) && lumiv_ok(def = lumis_def_of(b->comps, v))) {
        lumis_instance(b, at, v, def);
    } else if (lumiv_is_obj(v)) {
        LUMIV_FOREACH(m, v) lumis_visit(b, at, m, key);
    } else if (lumiv_is_arr(v)) {
        lumis_array(b, at, v, key, pk);
    }
}

/* The scopes of `d` into `*t`, one block; none when it has no `components`
 * (names read as written), else at least the document's, which drops `/`.
 * LUMINODE_OK, or the refusal lumilang_expand() would give. */
static int lumis_build(const luminode_doc_t *d, lumilang_scopes_t **t)
{
    *t = NULL;
    lumiv_t doc = lumiv_of(d, luminode_root(d));
    lumis_builder_t b = { .d = d, .comps = lumiv_is_obj(doc) ? lumiv_get(doc, LUMIK_COMPONENTS) : lumiv_none() };
    if (!lumiv_ok(b.comps)) return LUMINODE_OK;
    b.s = malloc(16 * sizeof *b.s);
    if (!b.s) return LUMINODE_E_NOMEM;
    b.cap = 16;
    b.s[b.n++] = (lumilang_scope_t) { .sub = -1 };
    LUMIV_FOREACH(m, doc) if (lumiv_key(m) != LUMIK_COMPONENTS) lumis_visit(&b, (lumis_at_t) { 0, false }, m, LUMIK_NONE);
    size_t text = sizeof(lumilang_scopes_t) + b.n * sizeof *b.s;
    lumilang_scopes_t *blk = b.err ? NULL : malloc(text + b.used);
    if (blk) {
        blk->n = (uint16_t) b.n;
        blk->text = (uint16_t) text;
        memcpy(blk->s, b.s, b.n * sizeof *b.s);
        if (b.used) memcpy((char *) blk + text, b.pre, b.used);
        *t = blk;
    } else if (!b.err) {
        b.err = LUMINODE_E_NOMEM;
    }
    free(b.s);
    free(b.pre);
    return b.err;
}

/* Test-only (test_lumilang_scope): `d`'s scopes, one line each after the first,
 * "<I|C> <caller> <sub> <total> <depth> <prefix>"; with `name`, only the value
 * `name` reads in scope `at` (lumis_name, then lumis_state). Returns the bytes written,
 * or minus lumis_build()'s refusal. No production caller. */
int lumilang_scope_debug(const luminode_doc_t *d, const luminode_doc_t *state, unsigned at,
                      const char *name, char *out, size_t cap)
{
    lumilang_scopes_t *t;
    int err = lumis_build(d, &t), w = 0;
    if (err) return -err;
    if (name) {
        unsigned n = (unsigned) strlen(name);
        uint16_t s = lumis_name(t, (uint16_t) at, &name, &n, false, false);
        lumiv_t v = lumis_state(lumiv_of(state, state ? luminode_root(state) : 0), t, s, name, n);
        w = lumiv_is_num(v) ? snprintf(out, cap, "%g", lumiv_dbl(v)) : snprintf(out, cap, "-");
    }
    for (unsigned i = 1; !name && t && i < t->n && (size_t) w < cap; i++) {
        unsigned plen;
        const char *pre = lumis_prefix(t, (uint16_t) i, &plen);
        const lumilang_scope_t *s = &t->s[i];
        w += snprintf(out + w, cap - (size_t) w, "%c %u %d %d %u %.*s\n", s->sub >= 0 ? 'C' : 'I',
                      s->caller, s->sub, s->total, (unsigned) s->depth, (int) plen, pre);
    }
    lumis_free(&t);
    return (size_t) w < cap ? w : (int) cap - 1;   /* snprintf counts what a full buffer cut */
}
