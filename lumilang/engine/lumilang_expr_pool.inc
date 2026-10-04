/* The lumiexpr interning pool a line's point expressions share (UI-44). A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_expr_pool.inc is a part of lumilang.c, not a unit of its own"
#endif

/* One refcounted entry per distinct compile, keyed on the compile (no text copy: an entry outlives its document);
 * `serial`/`off` (parse, pool offset) hit without a compile. Never reset: only expr_pool_release() frees. UI-44. */
typedef struct expr_pool_entry_s {
    struct expr_pool_entry_s *next;
    uint32_t    serial;    /* a parse's serial, never a pointer: unique per parse, so a freed document cannot match */
    uint16_t    off, refcount;
    lumiexpr_t     expr;      /* its code a shared template, its literals in `lit` */
    float       lit[];
} expr_pool_entry_t;

static expr_pool_entry_t *s_expr_pool;

/* The entry that evaluates as `x` does: same template, same literals. */
static expr_pool_entry_t *expr_pool_find_same(const lumiexpr_t *x)
{
    for (expr_pool_entry_t *e = s_expr_pool; e; e = e->next)
        if (lumiexpr_same(&e->expr, x)) return e;
    return NULL;
}

/* Intern the compile of `desugared`, the text at pool offset `off` of the parse `serial`. A hit bumps refcount, a
 * miss inserts at refcount 1; every successful call hands the caller exactly one reference, released by
 * `expr_pool_release()`. NULL on a compile error or no memory, `*err_out` saying which. Serial 0: no text key. */
static expr_pool_entry_t *expr_pool_intern(uint32_t serial, uint16_t off, const char *desugared, unsigned desugared_len,
                                           lumiexpr_err_t *err_out)
{
    if (err_out) *err_out = LUMIEXPR_OK;
    for (expr_pool_entry_t *e = s_expr_pool; e; e = e->next)
        if (serial && e->serial == serial && e->off == off && e->refcount < UINT16_MAX) { e->refcount++; return e; }
    lumiexpr_t x;
    lumiexpr_err_t err = lumiexpr_compile(desugared, desugared_len, &x);
    if (err_out) *err_out = err;
    if (err != LUMIEXPR_OK) return NULL;
    expr_pool_entry_t *e = expr_pool_find_same(&x);
    if (e && e->refcount < UINT16_MAX) {
        lumiexpr_free(&x);
        e->refcount++;
    } else if ((e = lumilang_calloc(1, sizeof *e + lumiexpr_n_lit(&x) * sizeof(float)))) {
        e->expr = x;
        lumiexpr_lit_inline(&e->expr, e->lit);
        e->refcount = 1;
        e->next = s_expr_pool;
        s_expr_pool = e;
    } else {
        lumiexpr_free(&x);
        if (err_out) *err_out = LUMIEXPR_E_NOMEM;
        return NULL;
    }
    e->serial = serial;   /* the newest parse to read it hits next time */
    e->off = off;
    return e;
}

/* Drops one reference; frees the entry (unlinking it first) at zero. A
 * NULL entry is a no-op, matching lumiexpr_free()'s own "safe on nothing"
 * contract. */
static void expr_pool_release(expr_pool_entry_t *e)
{
    if (!e) return;
    if (--e->refcount > 0) return;
    for (expr_pool_entry_t **at = &s_expr_pool; *at; at = &(*at)->next) {
        if (*at != e) continue;
        *at = e->next;
        break;
    }
    lumiexpr_free(&e->expr);
    free(e);
}
