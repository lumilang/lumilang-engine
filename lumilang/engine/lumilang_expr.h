#pragma once
/*
 * lumilang_expr — a small, embeddable arithmetic-expression evaluator: a
 * future per-item property computed from a formula instead of N authored
 * literals. Evaluator only, no `each`/loop integration. @req UI-42
 *
 * `lumiexpr_compile()` parses a source string once into a `lumiexpr_t`: fixed
 * size, no heap, no pointers, embedded BY VALUE in a future per-item
 * struct and freed with it - nothing else can hold a reference into it
 * independently (the #739/#742 bug class). `lumiexpr_eval()` then only walks
 * the compiled instructions. Hand-rolled rather than a TinyExpr fork; see
 * the PR description.
 */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Grammar: `+ - * / %`, `== != < > <= >=`, a right-associative `? :` at
 * the lowest precedence with mod/comparison beneath it, `cos`/`sin` in
 * degrees, `min`/`max`/`clamp`/`floor`/`ceil`/`round`/`abs`/`pow`, and a
 * deterministic `rand(seed)`. A numeric literal may carry this schema's
 * `mm`/`%` size suffixes: `mm` resolves via `mm_to_px()` at eval time;
 * `%` becomes a plain fraction. See the PR description for the
 * unit-literal rationale. */

/* Compiled-form limits. Restated in lumilang/lumilangcheck.py's expr_node_count()
 * docstring because that file cannot read this one - exactly as
 * VIRT_VIEW_LINES already is for count_nodes(). Keep both in sync. */
#define LUMIEXPR_MAX_INSTR 24
#define LUMIEXPR_MAX_NAMES 4
#define LUMIEXPR_NAME_LEN  16

typedef enum {
    LUMIEXPR_OK = 0,
    LUMIEXPR_E_SYNTAX,       /* could not parse: bad token, missing operand,
                             unbalanced parens, unknown function/suffix */
    LUMIEXPR_E_TOO_BIG,      /* would need more than LUMIEXPR_MAX_INSTR instructions */
    LUMIEXPR_E_TOO_MANY_NAMES, /* more than LUMIEXPR_MAX_NAMES distinct named
                             bindings referenced */
    LUMIEXPR_E_NAME_TOO_LONG,  /* a named binding longer than LUMIEXPR_NAME_LEN-1 */
    LUMIEXPR_E_EMPTY,        /* the source string has no expression in it */
} lumiexpr_err_t;

const char *lumiexpr_strerror(lumiexpr_err_t e);

/* One compiled instruction: an opcode, and its own literal or a name-table
 * index - never a pointer, so a lumiexpr_t has no address anything else can
 * outlive. Defined here (not opaque) because it is meant to be embedded by
 * value; lumilang_expr.inc is the only place that reads `op`/`v` directly. */
typedef struct {
    uint8_t op;
    union {
        float   num;      /* LUMIEXPR_OP_LIT_* */
        uint8_t name_idx; /* LUMIEXPR_OP_VAR_NAMED: index into lumiexpr_t.names */
    } v;
} lumiexpr_instr_t;

/* The compiled expression. Fixed size, no heap, safe to copy or zero-init;
 * embed this BY VALUE in whatever struct a future caller builds once per
 * node/item, and it is torn down for free when that struct is. */
typedef struct {
    bool          valid;              /* false: compile failed, do not eval */
    /* Set at compile time, alongside `names`/`n_names`: a caller classifying
     * a compiled expression (continuous per-frame re-evaluation vs. only on
     * a named binding's own change vs. genuinely static) needs both without
     * re-walking `instr[]` itself. @req UI-43 */
    bool          uses_tick;
    uint8_t       n_instr;
    uint8_t       n_names;
    lumiexpr_instr_t instr[LUMIEXPR_MAX_INSTR];
    char          names[LUMIEXPR_MAX_NAMES][LUMIEXPR_NAME_LEN];
} lumiexpr_t;

/* Compile `src` (need not be NUL-terminated; `len` bytes) into `out`, per
 * the grammar above `LUMIEXPR_MAX_INSTR` states. Returns LUMIEXPR_OK and leaves
 * `out->valid == true` on success; on failure sets `out->valid = false`
 * and returns the reason - never evaluate it. Never allocates, never
 * keeps a pointer into `src` past the call. */
lumiexpr_err_t lumiexpr_compile(const char *src, size_t len, lumiexpr_t *out);

/* A named-binding lookup: `name`/`len` is the identifier as written in the
 * expression (no NUL). Set `*found` and return the value; `*found = false`
 * resolves to 0.0, the same "absent -> caller's default" shape lumilang.c's
 * own bound() already has. A future integration supplies one that
 * forwards to lumilang.c's own `bound()`/`lumiv_get_name(c->state, ...)`; kept
 * as a callback so this file has no dependency on ctx_t/lumiv_t. */
typedef double (*lumiexpr_lookup_fn)(void *user, const char *name, unsigned len,
                                  bool *found);

/* Evaluate a compiled, `valid` expression. `i`/`total` bind the loop index
 * and count; `tick` binds the render clock (`lv_tick_get()`'s uint32_t,
 * wrapping at ~49.7 days) - reduce it with `%` before any trig, e.g.
 * `sin((tick % period) / period * 360)`, never raw `tick` unbounded, the
 * same convention lumilang_style.inc's own flow animation uses. `lookup`/
 * `user` resolve any other name (NULL is fine if none are used). Never
 * fails: division/modulo by zero and an unresolved name both produce a
 * defined 0.0 rather than a crash. */
double lumiexpr_eval(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick,
                  lumiexpr_lookup_fn lookup, void *user);

#ifdef __cplusplus
}
#endif
