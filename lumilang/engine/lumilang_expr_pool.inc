/* The lumiexpr interning pool a line's point expressions share (UI-44). A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "lumilang_expr_pool.inc is a part of lumilang.c, not a unit of its own"
#endif

/* --- lumiexpr interning pool (UI-44 part 2) ------------------------------
 * One compiled lumiexpr_t per distinct authored source string, refcounted,
 * freed at zero. Key is a COPY (a screen swap can build the replacement
 * document before the outgoing one's text is freed, so an entry may
 * outlive the text it matched). `s_route_head`'s own static-list shape,
 * but NO RESET: a sheet's render_tree() runs while the screen under it,
 * and its pool entries, are still live - only `expr_pool_release()`
 * (from `line_draw_free()`) may free one. Reasoning: UI-44.md. */
typedef struct expr_pool_entry_s {
    char       *src;      /* owned copy of the authored key, NUL-terminated */
    unsigned    src_len;
    lumiexpr_t     expr;      /* the one right-sized compile this entry owns */
    uint16_t    refcount;
    struct expr_pool_entry_s *next;
} expr_pool_entry_t;

static expr_pool_entry_t *s_expr_pool;

static expr_pool_entry_t *expr_pool_find(const char *src, unsigned len)
{
    for (expr_pool_entry_t *e = s_expr_pool; e; e = e->next)
        if (e->src_len == len && !memcmp(e->src, src, len)) return e;
    return NULL;
}

/* Intern `key`/`key_len` (the authored, pre-desugar source - the dedup
 * key) - `desugared`/`desugared_len` is compiled only on a miss. Returns
 * NULL on an allocation failure or a compile error (`*err_out` says
 * which, same enum `lumiexpr_compile()` already uses - LUMIEXPR_E_NOMEM covers
 * this entry's own allocation too, not just lumiexpr_compile()'s). A hit
 * bumps refcount and compiles nothing; a miss compiles once, inserts at
 * refcount 1. Every successful call - hit or miss - hands the caller
 * exactly one reference, released by `expr_pool_release()`. */
static expr_pool_entry_t *expr_pool_intern(const char *key, unsigned key_len,
                                           const char *desugared, unsigned desugared_len,
                                           lumiexpr_err_t *err_out)
{
    expr_pool_entry_t *e = expr_pool_find(key, key_len);
    if (e) {
        e->refcount++;
        if (err_out) *err_out = LUMIEXPR_OK;
        return e;
    }
    e = lumilang_calloc(1, sizeof *e);
    if (!e) {
        if (err_out) *err_out = LUMIEXPR_E_NOMEM;
        return NULL;
    }
    e->src = lumilang_malloc(key_len + 1u);
    if (!e->src) {
        free(e);
        if (err_out) *err_out = LUMIEXPR_E_NOMEM;
        return NULL;
    }
    memcpy(e->src, key, key_len);
    e->src[key_len] = '\0';
    e->src_len = key_len;
    lumiexpr_err_t err = lumiexpr_compile(desugared, desugared_len, &e->expr);
    if (err_out) *err_out = err;
    if (err != LUMIEXPR_OK) {
        free(e->src);
        free(e);
        return NULL;
    }
    e->refcount = 1;
    e->next = s_expr_pool;
    s_expr_pool = e;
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
    free(e->src);
    free(e);
}
