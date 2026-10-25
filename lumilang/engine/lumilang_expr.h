#pragma once
/*
 * lumilang_expr — a small, embeddable arithmetic-expression evaluator: a
 * per-item property computed from a formula instead of N authored
 * literals. Evaluator only, no `each`/loop integration of its own -
 * `lumilang_build.inc`/`lumilang_style.inc` are the integration. @req UI-42
 *
 * `lumiexpr_compile()` parses `src` into a `lumiexpr_t` right-sized to the
 * instructions/names actually used (UI-44 supersedes UI-42's no-heap
 * design; see that entry). `lumiexpr_eval()` walks the compiled instructions.
 *
 * OWNERSHIP: every successful compile needs exactly one `lumiexpr_free()`,
 * even a classify-then-discard one. Safe on a zeroed/already-freed `lumiexpr_t`.
 */
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Grammar: `+ - * / %`, `== != < > <= >=`, a right-associative `? :` at
 * the lowest precedence with mod/comparison beneath it, `cos`/`sin`/`atan2` in
 * degrees, `min`/`max`/`clamp`/`floor`/`ceil`/`round`/`abs`/`pow`/`hypot`/
 * `sqrt`/`sign`/`wrap`/`map`/`log10`, and a deterministic
 * `rand(seed)`. Out of a function's domain the result is a stated finite number
 * (UI-42), never NaN or infinity. A numeric literal may carry this schema's
 * `mm`/`%` size suffixes: `mm` resolves via `mm_to_px()` at eval time;
 * `%` becomes a plain fraction. See the PR description for the
 * unit-literal rationale. */

/* Compile-time bound only, since UI-44: the scratch buffer lumiexpr_compile()
 * parses into before right-sizing the real allocation, and the refusal
 * threshold lumiexpr.js's `EXPR_MAX_NODES` mirrors (restated there
 * because that file cannot read this one, exactly as VIRT_VIEW_LINES
 * already is for each_window()). No longer the size every compiled
 * expression pays for regardless of use - see UI-44's own `need` for why
 * that stopped being true. Keep both in sync. */
#define LUMIEXPR_MAX_INSTR 64
#define LUMIEXPR_MAX_NAMES 8
#define LUMIEXPR_NAME_LEN  16
/* Nesting: parentheses, call arguments and ternary middles, the top level counting one; lumiexpr.js's
 * EXPR_MAX_DEPTH restates it. Each level is one lumiexpr_parse_ternary() frame chain on the LVGL task
 * (tools/stackbound.json `levels`). @req DEV-21 */
#define LUMIEXPR_MAX_DEPTH 8
#define LUMILANG_LOCAL_KEY 32   /* a state key the device writes itself, instance prefix and all: "F63815ch3.fader.v" */

typedef enum {
    LUMIEXPR_OK = 0,
    LUMIEXPR_E_SYNTAX,       /* could not parse: bad token, missing operand,
                             unbalanced parens, unknown function/suffix */
    LUMIEXPR_E_TOO_BIG,      /* would need more than LUMIEXPR_MAX_INSTR instructions */
    LUMIEXPR_E_TOO_MANY_NAMES, /* more than LUMIEXPR_MAX_NAMES distinct named
                             bindings referenced */
    LUMIEXPR_E_NAME_TOO_LONG,  /* a named binding longer than LUMIEXPR_NAME_LEN-1 */
    LUMIEXPR_E_EMPTY,        /* the source string has no expression in it */
    LUMIEXPR_E_NOMEM,        /* the right-sized allocation failed (UI-44) -
                             a real possibility on an ESP32's heap; out is
                             left invalid, never a partially-owned struct */
    LUMIEXPR_E_TOO_DEEP,     /* nests more than LUMIEXPR_MAX_DEPTH levels */
} lumiexpr_err_t;

const char *lumiexpr_strerror(lumiexpr_err_t e);

/* One compiled instruction: an opcode and one byte of argument, an index into the expression's own literal table
 * (LUMIEXPR_OP_LIT_*) or into the expression's names (LUMIEXPR_OP_VAR_NAMED) - never a pointer. Two bytes where a float beside the
 * opcode made it eight. Defined here (not opaque) because `lumiexpr_t.instr` points at an array of these. */
typedef struct {
    uint8_t op;
    uint8_t arg;
} lumiexpr_instr_t;

/* A compiled expression: a refcounted template (code, then name ids) shared by every expression differing only in
 * literals, and its own literals (`lit_inline`: in its owner's block). Zero-init safe; of a by-value copy, exactly
 * one may be freed. @req UI-44 */
typedef struct {
    bool          valid : 1;          /* false: compile failed, do not eval */
    bool          wide : 1;           /* reads `tick` or a literal past 2^24: evaluates in double (lumiexpr_eval()) */
    /* Set at compile time: a caller classifying a compiled expression (continuous per-frame re-evaluation vs. only
     * on a named binding's own change vs. genuinely static) needs it without re-walking `instr[]`. @req UI-43 */
    bool          uses_tick : 1;
    bool          lit_inline : 1;     /* `lit` is the owner's: lumiexpr_free() leaves it */
    bool          exact : 1;          /* integers only, on a soft-float chip: tries the int32 tier first (#3312) */
    bool          negative_zero : 1;  /* a float could give its result as -0, which the int32 tier cannot */
    /* `uses_tick` and built entirely from ops the g.uptime fast path never serves (trig, pow, sqrt, log10,
     * atan2, hypot, rand, `mm`): skip trying it, straight to lumiexpr_run_d(), the same cost as before that tier
     * existed. False whenever !uses_tick (lumilang_expr.inc's lumiexpr_tickq_never()). */
    bool          tickq_never : 1;
    uint8_t       n_instr;
    uint8_t       n_names;
    const lumiexpr_instr_t *instr;       /* the template's code, then its n_names name ids */
    const float   *lit;               /* this expression's literals, NULL for none */
} lumiexpr_t;

/* Name `k` of `e` (< n_names), NUL-terminated, and its length; the pointer stays put while any expression names it. */
const char *lumiexpr_name(const lumiexpr_t *e, unsigned k, unsigned *len);

/* Compile `src` (need not be NUL-terminated; `len` bytes) into `out`, per
 * the grammar above, the `LUMIEXPR_MAX_INSTR`/`LUMIEXPR_MAX_NAMES` scratch bounds and `LUMIEXPR_MAX_DEPTH`
 * (LUMIEXPR_E_TOO_DEEP, logged as F109). Returns LUMIEXPR_OK and leaves `out->valid == true` on success,
 * `out` holding a template reference and its literals - never evaluate `out` on any other return. On failure
 * (including LUMIEXPR_E_NOMEM) `out` is zeroed and nothing is held; `out` is always safe to pass to `lumiexpr_free()`
 * either way. Never keeps a pointer into `src` past the call. */
lumiexpr_err_t lumiexpr_compile(const char *src, size_t len, lumiexpr_t *out);

/* Drops `e`'s template reference, frees its literals unless they are its owner's, and leaves `e` zeroed, so a second
 * `lumiexpr_free(e)` or an `lumiexpr_eval(e, ...)` afterward is defined and harmless. Safe on a zero-initialized or
 * already-freed `e`; `e` itself is never freed here - it is the caller's. */
void lumiexpr_free(lumiexpr_t *e);

/* Whether `e` evaluates to the same number on every read: no name, `i`, `total`, `tick`, `rand`, and no `mm` or
 * `%` literal (dpi, box). Such an expression may be replaced by one lumiexpr_eval() of it. */
bool lumiexpr_is_const(const lumiexpr_t *e);

/* How `e` varies over a repeat's instances: see lumiexpr_index_class(). */
enum { LUMIEXPR_VARIES, LUMIEXPR_SAME, LUMIEXPR_LINEAR };
int lumiexpr_index_class(const lumiexpr_t *code, uint8_t index, uint8_t total);

/* `code` with each of its names' values given, `named[k]` the k-th: lumiexpr_eval() without its lookups. */
double lumiexpr_evaluate_named(const lumiexpr_t *code, int32_t index, int32_t total, uint32_t tick, const double *named);

/* `src` evaluated, when it is a constant (lumiexpr_is_const()), into `*v`; false when not or when it does not parse.
 * Touches no shared template or name table, so any task may call it (luminode's fold runs on a transport's). */
bool lumiexpr_constant(const char *src, size_t len, double *v);

/* A named-binding lookup: `name`/`len` is the identifier as written in the
 * expression (no NUL). Set `*found` and return the value; `*found = false`
 * resolves to 0.0, the same "absent -> caller's default" shape lumilang.c's
 * own bound() already has. lumilang.c's supplies read state through its one
 * scope resolver; a callback keeps this file free of ctx_t/lumiv_t. */
typedef double (*lumiexpr_lookup_fn)(void *user, const char *name, unsigned len,
                                  bool *found);

/* The number an expression computes in: float on every tier, so a host render is a board's, and an esp32s3 does
 * it in hardware. -DFEXPR_NUM_DOUBLE makes every evaluation double. @req UI-42 */
#ifdef LUMIEXPR_NUM_DOUBLE
typedef double lumiexpr_num_t;
#else
typedef float lumiexpr_num_t;
#endif

/* Evaluate a compiled, `valid` expression in lumiexpr_num_t, or in double when it reads `g.uptime` (`tick`) or a
 * name, `i`, `total` or literal of magnitude 2^24 or more, past which a float skips integers (a `g.uptime` one
 * mostly still runs narrow, in lumilang_expr.inc's own int32 fast path, same number). `tick` is the clock
 * `g.uptime` reads (lv_tick_get()): reduce it with `%` before any trig. Each name resolves once through
 * `lookup` (NULL if none). Never fails: a /0 or unknown name is 0. */
double lumiexpr_eval(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick,
                  lumiexpr_lookup_fn lookup, void *user);

/* lumiexpr_eval() for a caller that keeps an lumiexpr_num_t (a point): no round trip through double. */
lumiexpr_num_t lumiexpr_eval_num(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick,
                           lumiexpr_lookup_fn lookup, void *user);

#ifdef __cplusplus
}
#endif
