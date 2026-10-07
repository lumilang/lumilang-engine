#pragma once
/* The arithmetic-expression evaluator lumilang_expr.h describes. A part of
 * lumilang.c, after lumilang_layout.inc: an `mm` literal resolves through mm_to_px(). @req UI-42 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_expr.h"

/* --------------------------------------------------------- opcodes ----- */

/* Internal to this file: lumiexpr_instr_t.op is a plain uint8_t in the public
 * header so a lumiexpr_t has no dependency on this enum's definition. Grouped
 * into CONTIGUOUS ranges on purpose - lumiexpr_eval() dispatches by range,
 * not by a per-op case label, to keep its own complexity low. */
enum {
    LUMIEXPR_OP_LIT_PX = 1, LUMIEXPR_OP_LIT_MM, LUMIEXPR_OP_LIT_PCT,        /* literal range */
    LUMIEXPR_OP_VAR_I, LUMIEXPR_OP_VAR_TOTAL, LUMIEXPR_OP_VAR_TICK,         /* var-triple range */
    LUMIEXPR_OP_VAR_NAMED,
    LUMIEXPR_OP_ADD, LUMIEXPR_OP_SUB, LUMIEXPR_OP_MUL, LUMIEXPR_OP_DIV, LUMIEXPR_OP_MOD,
    LUMIEXPR_OP_EQ, LUMIEXPR_OP_NE, LUMIEXPR_OP_LT, LUMIEXPR_OP_GT, LUMIEXPR_OP_LE, LUMIEXPR_OP_GE,
    LUMIEXPR_OP_MIN, LUMIEXPR_OP_MAX, LUMIEXPR_OP_POW,
    LUMIEXPR_OP_ATAN2, LUMIEXPR_OP_HYPOT, LUMIEXPR_OP_WRAP,                 /* binary range */
    LUMIEXPR_OP_NEG, LUMIEXPR_OP_COS, LUMIEXPR_OP_SIN, LUMIEXPR_OP_TAN, LUMIEXPR_OP_ASIN, LUMIEXPR_OP_ACOS,   /* the trig, COS..ACOS */
    LUMIEXPR_OP_FLOOR, LUMIEXPR_OP_CEIL, LUMIEXPR_OP_ROUND, LUMIEXPR_OP_ABS, LUMIEXPR_OP_SQRT, LUMIEXPR_OP_SIGN, LUMIEXPR_OP_LOG10,
    LUMIEXPR_OP_RAND,                                                 /* unary range */
    LUMIEXPR_OP_TERNARY,
    LUMIEXPR_OP_CLAMP,
    LUMIEXPR_OP_MAP,
};

/* ------------------------------------------------------- tokenizing ----- */

static bool lumiexpr_is_digit(char c) { return c >= '0' && c <= '9'; }
static bool lumiexpr_is_alpha(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}
static bool lumiexpr_is_alnum(char c) { return lumiexpr_is_digit(c) || lumiexpr_is_alpha(c); }
/* A name's end: letters, digits, `_`, and a `.` before a letter, which joins
 * a component's scoped name (UI-58). */
/* @cost O(len) per call; len <= 200 (an expression's source) */
static const char *lumiexpr_name_end(const char *p, const char *end)
{
    while (p < end && (lumiexpr_is_alnum(*p) || (*p == '.' && p + 1 < end && lumiexpr_is_alpha(p[1])))) p++;
    return p;
}
static bool lumiexpr_is_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

/* Manual digit accumulation, the same shape mm_of() (lumilang_layout.inc)
 * already uses - a span from the source string, never NUL-terminated, so
 * strtod() is not an option without a copy this file has no buffer for. */
/* @cost O(len) per call; len <= 200 (an expression's source) */
static double lumiexpr_accum(const char *start, const char *stop)
{
    double whole = 0, frac = 0, scale = 1;
    const char *p = start;
    for (; p < stop && lumiexpr_is_digit(*p); p++) whole = whole * 10 + (*p - '0');
    if (p < stop && *p == '.') {
        for (p++; p < stop && lumiexpr_is_digit(*p); p++) {
            frac = frac * 10 + (*p - '0');
            scale *= 10;
        }
    }
    return whole + frac / scale;
}

/* The parser's own working copy, shaped exactly like the pre-UI-44 lumiexpr_t
 * (fixed arrays at the LUMIEXPR_MAX_INSTR/LUMIEXPR_MAX_NAMES scratch bound) -
 * every lumiexpr_reserve()/lumiexpr_intern_name() below is unchanged from before
 * UI-44 because the field names match; only lumiexpr_compile_in()'s own epilogue
 * differs, copying this into a right-sized lumiexpr_t once compilation
 * succeeds. Never exposed outside this file - the public lumiexpr_t (lumilang_expr.h)
 * only ever holds the right-sized copy. @req UI-44 */
typedef struct {
    bool          uses_tick;
    uint8_t       n_instr;
    uint8_t       n_names, n_lit;
    lumiexpr_instr_t instr[LUMIEXPR_MAX_INSTR];
    float         lit[LUMIEXPR_MAX_INSTR];
    char          names[LUMIEXPR_MAX_NAMES][LUMIEXPR_NAME_LEN];
    uint16_t      code[LUMIEXPR_MAX_INSTR * sizeof(lumiexpr_instr_t) / sizeof(uint16_t) + LUMIEXPR_MAX_NAMES];   /* a template */
} lumiexpr_scratch_t;

typedef struct {
    const char       *p, *end;
    lumiexpr_scratch_t  *out;
    lumiexpr_err_t       err;
    uint8_t           depth;   /* lumiexpr_parse_ternary() calls in flight */
} lumiexpr_parser_t;

/* @cost O(len) per call; len <= 200 (an expression's source) */
static void lumiexpr_skip_ws(lumiexpr_parser_t *ps)
{
    while (ps->p < ps->end && lumiexpr_is_space(*ps->p)) ps->p++;
}

/* Skips whitespace and returns the char now at ps->p without consuming it -
 * '\0' at end of input. Every caller that matches this char is responsible
 * for its own `ps->p++`. */
/* @cost O(len) per call; len <= 200 (an expression's source) */
static char lumiexpr_peek(lumiexpr_parser_t *ps)
{
    lumiexpr_skip_ws(ps);
    return ps->p < ps->end ? *ps->p : '\0';
}

/* --------------------------------------------------------- emitting ----- */

/* The one place n_instr is checked against the cap and advanced; every
 * emit_* below reserves through this rather than repeating the check. */
static lumiexpr_instr_t *lumiexpr_reserve(lumiexpr_parser_t *ps)
{
    if (ps->out->n_instr >= LUMIEXPR_MAX_INSTR) {
        ps->err = LUMIEXPR_E_TOO_BIG;
        return NULL;
    }
    return &ps->out->instr[ps->out->n_instr++];
}

static bool lumiexpr_emit(lumiexpr_parser_t *ps, uint8_t op)
{
    lumiexpr_instr_t *ins = lumiexpr_reserve(ps);
    if (!ins) return false;
    ins->op = op;
    return true;
}

static bool lumiexpr_emit_num(lumiexpr_parser_t *ps, uint8_t op, float num)
{
    lumiexpr_instr_t *ins = lumiexpr_reserve(ps);
    if (!ins) return false;
    ins->op = op;
    ins->arg = ps->out->n_lit;
    ps->out->lit[ps->out->n_lit++] = num;   /* at most one per instruction, and those are capped */
    return true;
}

static bool lumiexpr_emit_var(lumiexpr_parser_t *ps, uint8_t name_idx)
{
    lumiexpr_instr_t *ins = lumiexpr_reserve(ps);
    if (!ins) return false;
    ins->op = LUMIEXPR_OP_VAR_NAMED;
    ins->arg = name_idx;
    return true;
}

/* ------------------------------------------------------------ parsing ---
 *
 * One pass, straight into lumiexpr_t.instr[] as postfix - no AST, nothing to
 * free if a later step refuses. Each parse_X() returns false and sets
 * ps->err on failure; the chain below is the grammar lumilang_expr.h states:
 * ternary (lowest) -> binary (equality, relational, additive,
 * multiplicative) -> unary -> primary. */

static bool lumiexpr_parse_ternary(lumiexpr_parser_t *ps);   /* forward: parens recurse into it */

/* The unit suffix, checked by ADJACENCY and not lumiexpr_peek(): "50 % 3"
 * (space before %) is the mod operator, "50%" (none) is a percent literal -
 * this reads ps->p directly, with no whitespace skip. */
static bool lumiexpr_number_suffix(lumiexpr_parser_t *ps, uint8_t *op_out)
{
    if (ps->p + 1 < ps->end && ps->p[0] == 'm' && ps->p[1] == 'm') {
        *op_out = LUMIEXPR_OP_LIT_MM;
        ps->p += 2;
        return true;
    }
    if (ps->p < ps->end && ps->p[0] == '%') {
        *op_out = LUMIEXPR_OP_LIT_PCT;
        ps->p += 1;
        return true;
    }
    if (ps->p < ps->end && lumiexpr_is_alpha(ps->p[0])) {
        ps->err = LUMIEXPR_E_SYNTAX;   /* an unknown suffix, e.g. "5cm" or "5px" -
                                      * this schema has no "px": bare is px */
        return false;
    }
    *op_out = LUMIEXPR_OP_LIT_PX;
    return true;
}

/* @cost O(len) per call; len <= 200 (an expression's source) */
static bool lumiexpr_parse_number(lumiexpr_parser_t *ps)
{
    const char *start = ps->p;
    while (ps->p < ps->end && lumiexpr_is_digit(*ps->p)) ps->p++;
    if (ps->p < ps->end && *ps->p == '.') {
        ps->p++;
        if (!(ps->p < ps->end && lumiexpr_is_digit(*ps->p))) {
            ps->err = LUMIEXPR_E_SYNTAX;   /* "5." with no digit after the dot */
            return false;
        }
        while (ps->p < ps->end && lumiexpr_is_digit(*ps->p)) ps->p++;
    }
    double val = lumiexpr_accum(start, ps->p);
    uint8_t op;
    if (!lumiexpr_number_suffix(ps, &op)) return false;
    return lumiexpr_emit_num(ps, op, (float) val);
}

typedef struct {
    const char *name;
    uint8_t     op;
    int         arity;
} lumiexpr_func_t;

static const lumiexpr_func_t LUMIEXPR_FUNCS[] = {
    { "cos",   LUMIEXPR_OP_COS,   1 },
    { "sin",   LUMIEXPR_OP_SIN,   1 },
    { "min",   LUMIEXPR_OP_MIN,   2 },
    { "max",   LUMIEXPR_OP_MAX,   2 },
    { "clamp", LUMIEXPR_OP_CLAMP, 3 },
    { "floor", LUMIEXPR_OP_FLOOR, 1 },
    { "ceil",  LUMIEXPR_OP_CEIL,  1 },
    { "round", LUMIEXPR_OP_ROUND, 1 },
    { "abs",   LUMIEXPR_OP_ABS,   1 },
    { "pow",   LUMIEXPR_OP_POW,   2 },
    { "rand",  LUMIEXPR_OP_RAND,  1 },
    { "atan2", LUMIEXPR_OP_ATAN2, 2 },
    { "hypot", LUMIEXPR_OP_HYPOT, 2 },
    { "sqrt",  LUMIEXPR_OP_SQRT,  1 },
    { "sign",  LUMIEXPR_OP_SIGN,  1 },
    { "wrap",  LUMIEXPR_OP_WRAP,  2 },
    { "map",   LUMIEXPR_OP_MAP,   5 },
    { "log10", LUMIEXPR_OP_LOG10, 1 },
    { "tan",   LUMIEXPR_OP_TAN,   1 },
    { "asin",  LUMIEXPR_OP_ASIN,  1 },
    { "acos",  LUMIEXPR_OP_ACOS,  1 },
};
#define LUMIEXPR_N_FUNCS (sizeof(LUMIEXPR_FUNCS) / sizeof(LUMIEXPR_FUNCS[0]))

static const lumiexpr_func_t *lumiexpr_find_func(const char *name, unsigned len)
{
    for (unsigned k = 0; k < LUMIEXPR_N_FUNCS; k++) {
        size_t fl = strlen(LUMIEXPR_FUNCS[k].name);
        if (fl == len && !strncmp(LUMIEXPR_FUNCS[k].name, name, len)) return &LUMIEXPR_FUNCS[k];
    }
    return NULL;
}

/* `ps->p` is at the '(' of a call to the already-matched function `f`. */
/* @cost O(len) per compile; len <= 200; bounded: the arguments and their whitespace share one cursor */
static bool lumiexpr_parse_call(lumiexpr_parser_t *ps, const lumiexpr_func_t *f)
{
    ps->p++;   /* '(' */
    int nargs = 0;
    if (lumiexpr_peek(ps) != ')') {
        for (;;) {
            if (!lumiexpr_parse_ternary(ps)) return false;
            nargs++;
            if (lumiexpr_peek(ps) == ',') {
                ps->p++;
                continue;
            }
            break;
        }
    }
    if (lumiexpr_peek(ps) != ')') {
        ps->err = LUMIEXPR_E_SYNTAX;
        return false;
    }
    ps->p++;
    if (nargs != f->arity) {
        ps->err = LUMIEXPR_E_SYNTAX;   /* wrong argument count for this function */
        return false;
    }
    return lumiexpr_emit(ps, f->op);
}

/* Find-or-add a named binding in the compiled expression's own table, and
 * emit a reference to it - the dedup means "gap+gap" (naming `gap` twice)
 * costs one table slot, not two. */
/* @cost O(xnames) per call; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
static bool lumiexpr_intern_name(lumiexpr_parser_t *ps, const char *start, unsigned len)
{
    if (len >= LUMIEXPR_NAME_LEN) {
        ps->err = LUMIEXPR_E_NAME_TOO_LONG;
        return false;
    }
    for (uint8_t k = 0; k < ps->out->n_names; k++) {
        if (strlen(ps->out->names[k]) == len && !strncmp(ps->out->names[k], start, len))
            return lumiexpr_emit_var(ps, k);
    }
    if (ps->out->n_names >= LUMIEXPR_MAX_NAMES) {
        ps->err = LUMIEXPR_E_TOO_MANY_NAMES;
        return false;
    }
    uint8_t idx = ps->out->n_names++;
    memcpy(ps->out->names[idx], start, len);
    ps->out->names[idx][len] = '\0';
    return lumiexpr_emit_var(ps, idx);
}

/* @cost O(len) per call; len <= 200 */
static bool lumiexpr_parse_ident(lumiexpr_parser_t *ps)
{
    const char *start = ps->p;
    ps->p = lumiexpr_name_end(ps->p, ps->end);
    unsigned len = (unsigned) (ps->p - start);

    if (lumiexpr_peek(ps) == '(') {
        const lumiexpr_func_t *f = lumiexpr_find_func(start, len);
        if (!f) {
            ps->err = LUMIEXPR_E_SYNTAX;   /* not in LUMIEXPR_FUNCS */
            return false;
        }
        return lumiexpr_parse_call(ps, f);
    }
    if (len == 1 && start[0] == 'i') return lumiexpr_emit(ps, LUMIEXPR_OP_VAR_I);
    if (len == 5 && !strncmp(start, "total", 5)) return lumiexpr_emit(ps, LUMIEXPR_OP_VAR_TOTAL);
    /* `g.uptime` is the panel's uptime in ms, never a state key; `tick` is its deprecated alias. @req UI-89 */
    if ((len == 8 && !strncmp(start, "g.uptime", 8)) || (len == 4 && !strncmp(start, "tick", 4))) {
        ps->out->uses_tick = true;
        return lumiexpr_emit(ps, LUMIEXPR_OP_VAR_TICK);
    }
    return lumiexpr_intern_name(ps, start, len);
}

/* @cost O(len) per call; len <= 200 */
static bool lumiexpr_parse_primary(lumiexpr_parser_t *ps)
{
    char c = lumiexpr_peek(ps);
    if (c == '(') {
        ps->p++;
        if (!lumiexpr_parse_ternary(ps)) return false;
        if (lumiexpr_peek(ps) != ')') {
            ps->err = LUMIEXPR_E_SYNTAX;
            return false;
        }
        ps->p++;
        return true;
    }
    if (lumiexpr_is_digit(c)) return lumiexpr_parse_number(ps);
    if (lumiexpr_is_alpha(c)) return lumiexpr_parse_ident(ps);
    if (c == '/' && ps->p + 1 < ps->end && lumiexpr_is_alpha(ps->p[1])) {   /* `/key`, whole: its lookup drops the slash (UI-58) */
        const char *start = ps->p;
        ps->p = lumiexpr_name_end(ps->p + 1, ps->end);
        return lumiexpr_intern_name(ps, start, (unsigned) (ps->p - start));
    }
    ps->err = LUMIEXPR_E_SYNTAX;
    return false;
}

/* The binary operators, two-character tokens first so "<=" wins over "<". `prec`: 1 equality, 2 relational,
 * 3 additive, 4 multiplicative, all left-associative. */
typedef struct {
    const char *tok;
    uint8_t     len, op, prec;
} lumiexpr_infix_t;

static const lumiexpr_infix_t LUMIEXPR_INFIX[] = {
    { "<=", 2, LUMIEXPR_OP_LE, 2 }, { ">=", 2, LUMIEXPR_OP_GE, 2 }, { "==", 2, LUMIEXPR_OP_EQ, 1 }, { "!=", 2, LUMIEXPR_OP_NE, 1 },
    { "*", 1, LUMIEXPR_OP_MUL, 4 }, { "/", 1, LUMIEXPR_OP_DIV, 4 }, { "%", 1, LUMIEXPR_OP_MOD, 4 },
    { "+", 1, LUMIEXPR_OP_ADD, 3 }, { "-", 1, LUMIEXPR_OP_SUB, 3 }, { "<", 1, LUMIEXPR_OP_LT, 2 }, { ">", 1, LUMIEXPR_OP_GT, 2 },
};

/* @cost O(len) per call; len <= 200; bounded: the infix table is fixed */
static const lumiexpr_infix_t *lumiexpr_match_infix(lumiexpr_parser_t *ps)
{
    lumiexpr_skip_ws(ps);
    for (unsigned k = 0; k < sizeof LUMIEXPR_INFIX / sizeof LUMIEXPR_INFIX[0]; k++) {
        const lumiexpr_infix_t *o = &LUMIEXPR_INFIX[k];
        if (ps->end - ps->p >= o->len && !memcmp(ps->p, o->tok, o->len)) return o;
    }
    return NULL;
}

/* Prefix signs, then a primary: a loop, so `- - - x` costs no stack; `-` emits NEG after its operand. */
/* @cost O(len) per call; len <= 200; bounded: signs and operand share one cursor */
static bool lumiexpr_parse_unary(lumiexpr_parser_t *ps)
{
    unsigned negs = 0;
    for (char c; (c = lumiexpr_peek(ps)) == '-' || c == '+'; ps->p++) negs += c == '-';
    if (!lumiexpr_parse_primary(ps)) return false;
    while (negs--) if (!lumiexpr_emit(ps, LUMIEXPR_OP_NEG)) return false;
    return true;
}

/* Every binary level at once, by operator precedence: the pending operators rise strictly in `prec`, so at most
 * four wait. The same postfix the four-level recursive descent wrote, with no recursion. */
/* @cost O(len) per compile; len <= 200; bounded: operands and the operator stack (<= 8) share one cursor */
static bool lumiexpr_parse_binary(lumiexpr_parser_t *ps)
{
    const lumiexpr_infix_t *wait[4];
    unsigned n = 0;
    if (!lumiexpr_parse_unary(ps)) return false;
    for (;;) {
        const lumiexpr_infix_t *o = lumiexpr_match_infix(ps);
        while (n && (!o || wait[n - 1]->prec >= o->prec))
            if (!lumiexpr_emit(ps, wait[--n]->op)) return false;
        if (!o) return true;
        ps->p += o->len;
        wait[n++] = o;
        if (!lumiexpr_parse_unary(ps)) return false;
    }
}

/* The one recursion: a parenthesis, a call's argument and a ternary's middle each nest one level, refused past
 * LUMIEXPR_MAX_DEPTH (DEV-21). Right-associative by a loop: `a?b:c?d:e` is `a?b:(c?d:e)`, emitting both TERNARYs
 * last. Both branches always evaluate (straight-line ops, lumilang_expr.h); each is pure arithmetic. */
/* @cost O(len) per compile; len <= 200; bounded: one cursor over the source */
static bool lumiexpr_parse_ternary(lumiexpr_parser_t *ps)
{
    if (++ps->depth > LUMIEXPR_MAX_DEPTH) {
        ps->err = LUMIEXPR_E_TOO_DEEP;
        return false;
    }
    unsigned pending = 0;
    if (!lumiexpr_parse_binary(ps)) return false;
    while (lumiexpr_peek(ps) == '?') {
        ps->p++;
        if (!lumiexpr_parse_ternary(ps)) return false;
        if (lumiexpr_peek(ps) != ':') {
            ps->err = LUMIEXPR_E_SYNTAX;
            return false;
        }
        ps->p++;
        if (!lumiexpr_parse_binary(ps)) return false;
        pending++;
    }
    while (pending--) if (!lumiexpr_emit(ps, LUMIEXPR_OP_TERNARY)) return false;
    ps->depth--;
    return true;
}

/* Every name a compiled expression reads, once, refcounted by the templates naming it: an id is 16 bits where a
 * name was 16 bytes in every template. A name is its own block, so its pointer holds while a lookup runs and a
 * document with one name pays for one. Templates and the pool outlive documents (a sheet over a screen), so a name
 * is the table's, never a document's text. */
typedef struct { uint16_t refs; uint8_t len; char s[LUMIEXPR_NAME_LEN]; } lumiexpr_name_t;
static lumiexpr_name_t **s_lumiexpr_names;   /* by id; NULL a free id */
static uint16_t s_lumiexpr_name_cap, s_lumiexpr_names_live;

static lumiexpr_name_t *lumiexpr_name_at(uint16_t id) { return s_lumiexpr_names[id]; }

/* `name`'s id, one reference taken; false with no memory. */
/* @cost O(names) per compile; names = distinct expression names live (turntable 18) */
static bool lumiexpr_name_take(const char *name, uint16_t *id)
{
    size_t len = strlen(name);
    uint16_t free_id = s_lumiexpr_name_cap;
    for (uint16_t k = 0; k < s_lumiexpr_name_cap; k++) {
        lumiexpr_name_t *n = s_lumiexpr_names[k];
        if (!n) { if (free_id == s_lumiexpr_name_cap) free_id = k; continue; }
        if (n->len != len || memcmp(n->s, name, len)) continue;
        if (n->refs == UINT16_MAX) return false;
        n->refs++;
        *id = k;
        return true;
    }
    if (free_id == s_lumiexpr_name_cap) {   /* no free id: the table doubles, from one */
        unsigned cap = s_lumiexpr_name_cap ? s_lumiexpr_name_cap * 2u : 1u;
        if (cap > UINT16_MAX) return false;
        lumiexpr_name_t **t = lumilang_realloc(s_lumiexpr_names, cap * sizeof *t);
        if (!t) return false;
        memset(t + s_lumiexpr_name_cap, 0, (cap - s_lumiexpr_name_cap) * sizeof *t);
        s_lumiexpr_names = t;
        s_lumiexpr_name_cap = (uint16_t) cap;
    }
    lumiexpr_name_t *n = lumilang_malloc(offsetof(lumiexpr_name_t, s) + len + 1u);
    if (!n) {
        if (!s_lumiexpr_names_live) { free(s_lumiexpr_names); s_lumiexpr_names = NULL; s_lumiexpr_name_cap = 0; }   /* holds nothing */
        return false;
    }
    n->refs = 1;
    n->len = (uint8_t) len;
    memcpy(n->s, name, len + 1u);
    s_lumiexpr_names[free_id] = n;
    s_lumiexpr_names_live++;
    *id = free_id;
    return true;
}

static bool lumiexpr_name_hold(uint16_t id)
{
    if (s_lumiexpr_names[id]->refs == UINT16_MAX) return false;
    s_lumiexpr_names[id]->refs++;
    return true;
}

/* One reference dropped; a name goes with its last, the table with the last name. */
static void lumiexpr_name_drop(uint16_t id)
{
    if (--s_lumiexpr_names[id]->refs) return;
    free(s_lumiexpr_names[id]);
    s_lumiexpr_names[id] = NULL;
    if (--s_lumiexpr_names_live) return;
    free(s_lumiexpr_names);
    s_lumiexpr_names = NULL;
    s_lumiexpr_name_cap = 0;
}

static const uint16_t *lumiexpr_ids(const lumiexpr_t *e) { return (const uint16_t *) (e->instr + e->n_instr); }

/* Name `k`'s id in the shared table: equal names, equal ids. */
static uint16_t lumiexpr_name_id(const lumiexpr_t *e, unsigned k) { return lumiexpr_ids(e)[k]; }

const char *lumiexpr_name(const lumiexpr_t *e, unsigned k, unsigned *len)
{
    const lumiexpr_name_t *n = lumiexpr_name_at(lumiexpr_ids(e)[k]);
    if (len) *len = n->len;
    return n->s;
}

/* A compiled expression's code and name ids, shared by every expression that differs from it only in its literals.
 * Refcounted; at zero it drops its names and is freed. */
typedef struct lumiexpr_tmpl_s {
    struct lumiexpr_tmpl_s *next;
    uint16_t refs, bytes;   /* bytes: the code and ids after this header */
    uint8_t n_names, n_lit; /* n_lit: its literal instructions, the floats an expression of it holds */
} lumiexpr_tmpl_t;
static lumiexpr_tmpl_t *s_lumiexpr_tmpl;
static uint16_t s_lumiexpr_tmpls;

static lumiexpr_tmpl_t *lumiexpr_tmpl_of(const lumiexpr_instr_t *instr)
{
    return (lumiexpr_tmpl_t *) ((char *) instr - sizeof(lumiexpr_tmpl_t));
}

/* The template holding `code`/`bytes` (its last `n_names` 16-bit words ids it holds a reference to each), made or
 * shared; NULL when there is no memory. A shared one keeps its own references, so the caller's are dropped. */
/* @cost O(tmpls) per compile; tmpls = distinct compiled expressions live, a linked list (turntable <= 1033); bounded: the name loop runs once, on the match */
static lumiexpr_tmpl_t *lumiexpr_tmpl_intern(const void *code, size_t bytes, uint8_t n_names, uint8_t n_lit)
{
    const uint16_t *ids = (const uint16_t *) ((const char *) code + bytes) - n_names;
    for (lumiexpr_tmpl_t *t = s_lumiexpr_tmpl; t; t = t->next) {
        if (t->bytes != bytes || t->refs == UINT16_MAX || memcmp(t + 1, code, bytes)) continue;
        for (uint8_t k = 0; k < n_names; k++) lumiexpr_name_drop(ids[k]);
        t->refs++;
        return t;
    }
    lumiexpr_tmpl_t *t = lumilang_malloc(sizeof *t + bytes);
    if (!t) return NULL;
    *t = (lumiexpr_tmpl_t) { .next = s_lumiexpr_tmpl, .refs = 1, .bytes = (uint16_t) bytes, .n_names = n_names, .n_lit = n_lit };
    memcpy(t + 1, code, bytes);
    s_lumiexpr_tmpl = t;
    s_lumiexpr_tmpls++;
    return t;
}

/* @cost O(tmpls) per release; tmpls = distinct compiled expressions live, a linked list */
static void lumiexpr_tmpl_release(const lumiexpr_instr_t *instr)
{
    if (!instr) return;
    lumiexpr_tmpl_t *t = lumiexpr_tmpl_of(instr);
    if (--t->refs) return;
    for (lumiexpr_tmpl_t **at = &s_lumiexpr_tmpl; *at; at = &(*at)->next)
        if (*at == t) { *at = t->next; break; }
    const uint16_t *ids = (const uint16_t *) ((const char *) (t + 1) + t->bytes) - t->n_names;
    for (uint8_t k = 0; k < t->n_names; k++) lumiexpr_name_drop(ids[k]);
    s_lumiexpr_tmpls--;
    free(t);
}

/* Whether float holds `v` and every integer up to it: a magnitude under 2^24, read off the exponent, as a compare
 * would be a soft-float call. NaN and the infinities are not. */
static bool lumiexpr_narrow(double v)
{
    uint64_t b;
    memcpy(&b, &v, sizeof b);
    return (b >> 52 & 0x7FFu) < 1023u + 24u;
}

/* Whether a literal is too large for a narrow evaluation (lumiexpr_t.wide). */
/* @cost O(lits) per compile; lits <= 64 (LUMIEXPR_MAX_INSTR) */
static bool lumiexpr_lits_wide(const float *lit, unsigned n)
{
    while (n--) if (!lumiexpr_narrow(lit[n])) return true;
    return false;
}

/* `src` parsed into `scratch`: LUMIEXPR_OK, or why not. Touches nothing shared. */
/* @cost O(len) per compile; len <= 200 */
static lumiexpr_err_t lumiexpr_parse_src(const char *src, size_t len, lumiexpr_scratch_t *scratch)
{
    lumiexpr_parser_t ps = { .p = src, .end = src + len, .out = scratch, .err = LUMIEXPR_OK };
    if (lumiexpr_peek(&ps) == '\0') return LUMIEXPR_E_EMPTY;
    if (!lumiexpr_parse_ternary(&ps)) {
        if (ps.err == LUMIEXPR_E_TOO_DEEP)
            LUMILOG(W, 109, "refusing an expression that nests more than %d deep: %.*s", LUMIEXPR_MAX_DEPTH, (int) len, src);
        return ps.err != LUMIEXPR_OK ? ps.err : LUMIEXPR_E_SYNTAX;
    }
    return lumiexpr_peek(&ps) != '\0' ? LUMIEXPR_E_SYNTAX : LUMIEXPR_OK;   /* trailing garbage */
}

/* Parses into a fixed-size scratch, then keeps the code and names in a shared template and the literals in a
 * right-sized block of this expression's own (UI-44). `out` is `memset` to all-zero on every path, so it is always
 * safe to `lumiexpr_free()` regardless of the return value; a failure holds nothing. */
/* @cost O(tmpls + names) per compile; tmpls <= 1033, names <= 18 on turntable; bounded: xnames <= 8 takes of O(names) each */
static lumiexpr_err_t lumiexpr_compile_in(const char *src, size_t len, lumiexpr_t *out, lumiexpr_scratch_t *sc)
{
    lumiexpr_err_t perr = lumiexpr_parse_src(src, len, sc);
    if (perr != LUMIEXPR_OK) return perr;

    /* sc->n_instr >= 1 here (LUMIEXPR_E_EMPTY returned otherwise). The template: the instructions, then the name
     * ids, so equal code compares equal byte for byte. */
    size_t instr_bytes = sc->n_instr * sizeof(lumiexpr_instr_t), bytes = instr_bytes + sc->n_names * sizeof(uint16_t);
    memcpy(sc->code, sc->instr, instr_bytes);
    uint16_t *ids = (uint16_t *) ((char *) sc->code + instr_bytes);
    uint8_t taken = 0;
    while (taken < sc->n_names && lumiexpr_name_take(sc->names[taken], &ids[taken])) taken++;
    float *lit = taken < sc->n_names || !sc->n_lit ? NULL : lumilang_malloc(sc->n_lit * sizeof(float));
    lumiexpr_tmpl_t *t = taken < sc->n_names || (sc->n_lit && !lit) ? NULL : lumiexpr_tmpl_intern(sc->code, bytes, sc->n_names, sc->n_lit);
    if (!t) {
        while (taken) lumiexpr_name_drop(ids[--taken]);
        free(lit);
        return LUMIEXPR_E_NOMEM;
    }
    if (lit) memcpy(lit, sc->lit, sc->n_lit * sizeof(float));
    out->uses_tick = sc->uses_tick;
    out->wide = sc->uses_tick || lumiexpr_lits_wide(sc->lit, sc->n_lit);
    out->n_instr = sc->n_instr;
    out->n_names = sc->n_names;
    out->instr = (const lumiexpr_instr_t *) (t + 1);
    out->lit = lit;
    out->valid = true;
    return LUMIEXPR_OK;
}

/* The scratch is heap for the call: a compile can run at the bottom of a deep build on the LVGL task (DEV-21).
 * `out` is zeroed on every path, so it is always safe to `lumiexpr_free()`. */
/* @cost O(tmpls + names) per compile; tmpls <= 1033, names <= 18 on turntable */
lumiexpr_err_t lumiexpr_compile(const char *src, size_t len, lumiexpr_t *out)
{
    memset(out, 0, sizeof(*out));
    lumiexpr_scratch_t *scratch = lumilang_calloc(1, sizeof *scratch);
    if (!scratch) return LUMIEXPR_E_NOMEM;
    lumiexpr_err_t err = lumiexpr_compile_in(src, len, out, scratch);
    free(scratch);
    return err;
}

/* How many literals `e` holds. */
static unsigned lumiexpr_n_lit(const lumiexpr_t *e)
{
    return e->valid ? lumiexpr_tmpl_of(e->instr)->n_lit : 0u;
}

/* Two compiles that evaluate alike: one template, equal literals. */
static bool lumiexpr_same(const lumiexpr_t *a, const lumiexpr_t *b)
{
    if (a->instr != b->instr || a->valid != b->valid) return false;
    unsigned n = lumiexpr_n_lit(a);
    return !n || !memcmp(a->lit, b->lit, n * sizeof(float));
}

/* `e`'s literals moved into `room` (lumiexpr_n_lit() floats in its owner's own block), which lumiexpr_free() then leaves:
 * one block fewer an expression. */
static void lumiexpr_lit_inline(lumiexpr_t *e, float *room)
{
    unsigned n = lumiexpr_n_lit(e);
    if (!n || e->lit_inline) return;
    memcpy(room, e->lit, n * sizeof *room);
    free((void *) e->lit);
    e->lit = room;
    e->lit_inline = true;
}

/* @cost O(tmpls) per free; tmpls <= 1033 on turntable */
void lumiexpr_free(lumiexpr_t *e)
{
    if (!e) return;
    lumiexpr_tmpl_release(e->instr);
    if (!e->lit_inline) free((void *) e->lit);
    memset(e, 0, sizeof *e);
}

void lumilang_expr_debug_counts(int *templates, int *names)
{
    *templates = s_lumiexpr_tmpls;
    *names = s_lumiexpr_names_live;
}

const char *lumiexpr_strerror(lumiexpr_err_t e)
{
    switch (e) {
    case LUMIEXPR_OK:                 return "ok";
    case LUMIEXPR_E_SYNTAX:           return "malformed expression syntax";
    case LUMIEXPR_E_TOO_BIG:          return "expression exceeds the node cap";
    case LUMIEXPR_E_TOO_MANY_NAMES:   return "expression names too many distinct bindings";
    case LUMIEXPR_E_NAME_TOO_LONG:    return "a named binding in the expression is too long";
    case LUMIEXPR_E_EMPTY:            return "expression is empty";
    case LUMIEXPR_E_NOMEM:            return "no memory for the compiled expression";
    case LUMIEXPR_E_TOO_DEEP:         return "expression nests too deep";
    }
    return "unknown expression error";
}

/* ------------------------------------------------------------ rand() -----
 *
 * Chris Wellons' "triple32" finalizer (public domain): a few multiply/xor
 * rounds, not a sin-based shader trick (known banding/correlation
 * artifacts) - pure integer arithmetic, so the same seed always hashes to
 * the same bits on any target. */
static uint32_t lumiexpr_hash_u32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

/* [0, 1) - a fraction, the same shape a `%` literal resolves to. `fmod`
 * FIRST: a double's exact-integer range (2^53) is far past uint32_t's, but
 * casting an out-of-range double straight to an integer type is undefined
 * behaviour in C - reducing mod 2^32 keeps the later cast always in range,
 * whatever `seed` itself evaluated to. */
static double lumiexpr_rand01(double seed)
{
    double m = fmod(seed, 4294967296.0);
    if (m < 0) m += 4294967296.0;
    uint32_t x = (uint32_t) m;
    return (double) lumiexpr_hash_u32(x) / 4294967296.0;   /* / 2^32 */
}

/* Not M_PI: glibc/POSIX, not strict C99, and this file builds under ESP-IDF's newlib too. */
#define LUMIEXPR_PI 3.14159265358979323846

/* ------------------------------------------------------- fast math ---
 *
 * The trig and roots an expression calls, without libm's double precision, which an esp32c3 (no FPU) and an esp32s3
 * (single precision only) pay about 3,000 instructions a cos for. sin and cos interpolate a whole-degree table at
 * 1/4096 degree, within 5.1e-5; atan2, sqrt and hypot are single precision. Each comes as _f (float, a narrow
 * evaluation) and _d (double, a wide one); every result is finite (UI-42's edge rules). @req UI-42 */
#define FX_STEPS 4096                               /* interpolation steps a degree */
#define FX_TURN  (360 * FX_STEPS)

/* round(sin(d degrees) * 32768), d 0..90: lv_trigo_sin()'s own table, restated so the evaluator needs no LVGL (UI-20). */
static const uint16_t FX_SIN90[91] = {
    0, 572, 1144, 1715, 2286, 2856, 3425, 3993, 4560, 5126, 5690, 6252, 6813, 7371, 7927, 8481, 9032, 9580, 10126,
    10668, 11207, 11743, 12275, 12803, 13328, 13848, 14365, 14876, 15384, 15886, 16384, 16877, 17364, 17847, 18324,
    18795, 19261, 19720, 20174, 20622, 21063, 21498, 21926, 22348, 22763, 23170, 23571, 23965, 24351, 24730, 25102,
    25466, 25822, 26170, 26510, 26842, 27166, 27482, 27789, 28088, 28378, 28660, 28932, 29197, 29452, 29698, 29935,
    30163, 30382, 30592, 30792, 30983, 31164, 31336, 31499, 31651, 31795, 31928, 32052, 32166, 32270, 32365, 32449,
    32524, 32588, 32643, 32688, 32723, 32748, 32763, 32768,
};

/* sin(d degrees) * 32768 for a whole d in 0..360. */
static int32_t fx_sin_deg(int32_t d)
{
    return d <= 90 ? FX_SIN90[d] : d <= 180 ? FX_SIN90[180 - d] : d <= 270 ? -FX_SIN90[d - 180] : -FX_SIN90[360 - d];
}

/* sin of `u` 1/4096 degrees, interpolated between whole degrees. */
static float fx_sin_u(int32_t u)
{
    u %= FX_TURN;
    if (u < 0) u += FX_TURN;
    int32_t d = u / FX_STEPS;
    int32_t f = u % FX_STEPS, s0 = fx_sin_deg(d), s1 = fx_sin_deg(d + 1);
    return (float) (s0 * FX_STEPS + (s1 - s0) * f) * (1.0f / (32768.0f * FX_STEPS));
}

/* sin of `a` degrees: single precision below 2048 degrees, where it holds a 1/4096 step exactly, double up to 2^18,
 * and past that (a `tick` not reduced first) the turn reduced in double first. */
static double fx_sin_d(double a)
{
    if (!(a > -1e15 && a < 1e15)) return 0.0;   /* NaN and the infinities: a stated 0, never NaN */
    int32_t u;
    if (a > -2048.0 && a < 2048.0) {
        float t = (float) a * FX_STEPS;
        u = (int32_t) (t + (t >= 0.0f ? 0.5f : -0.5f));
    } else {
        if (!(a > -262144.0 && a < 262144.0)) a = fmod(a, 360.0);
        double t = a * FX_STEPS;
        u = (int32_t) (t + (t >= 0.0 ? 0.5 : -0.5));
    }
    return (double) fx_sin_u(u);
}

/* fx_sin_d() of a float: the same step for the same input, and its result. */
static float fx_sin_f(float a)
{
    if (!(a > -2048.0f && a < 2048.0f)) return (float) fx_sin_d(a);
    float t = a * FX_STEPS;
    return fx_sin_u((int32_t) (t + (t >= 0.0f ? 0.5f : -0.5f)));
}

/* sin over cos; 0 where cos is 0, as `/` by zero is. */
static double fx_tan_d(double a)
{
    double c = fx_sin_d(a + 90.0);
    return c != 0.0 ? fx_sin_d(a) / c : 0.0;
}

/* atan(t) for t in [0, 1], radians: Cephes' atanf, one reduction about tan(pi/8). */
static float fx_atan01(float t)
{
    float base = 0.0f;
    if (t > 0.41421356f) {
        base = 0.78539816f;
        t = (t - 1.0f) / (t + 1.0f);
    }
    float z = t * t;
    return base + (((8.05374449538e-2f * z - 1.38776856032e-1f) * z + 1.99777106478e-1f) * z - 3.33329491539e-1f) * z * t + t;
}

/* The smaller magnitude over the larger, in [0, 1]: 1 for two infinities, and where both are below single precision
 * (0 there), 0 or 1 by which is the larger. */
static float fx_ratio(double ay, double ax)
{
    double mx = ay > ax ? ay : ax, mn = ay > ax ? ax : ay;
    if (isinf(mx)) return isinf(mn) ? 1.0f : 0.0f;
    float fmx = (float) mx;
    return fmx > 0.0f ? (float) mn / fmx : mn == mx ? 1.0f : 0.0f;
}

/* Degrees in (-180, 180]; 0 at the origin and for NaN; -0 reads as +0, so the half-turn is +180. Single precision
 * but for the octant, placed in double so the axes and the half-turn are exact. */
static double fx_atan2_d(double y, double x)
{
    if (y != y || x != x || (y == 0.0 && x == 0.0)) return 0.0;
    double ay = fabs(y), ax = fabs(x);
    double deg = (double) (fx_atan01(fx_ratio(ay, ax)) * 57.2957795f);
    if (ay > ax) deg = 90.0 - deg;
    if (x < 0.0) deg = 180.0 - deg;
    return y < 0.0 ? -deg : deg;
}

/* Degrees, [-90, 90] and [0, 180]; 0 outside [-1, 1], as sqrt and log10 give 0 outside theirs. */
static double fx_asin_d(double x)
{
    return x >= -1.0 && x <= 1.0 ? fx_atan2_d(x, (double) sqrtf((float) (1.0 - x * x))) : 0.0;
}

static double fx_acos_d(double x)
{
    return x >= -1.0 && x <= 1.0 ? fx_atan2_d((double) sqrtf((float) (1.0 - x * x)), x) : 0.0;
}

/* 0 for x <= 0 and NaN, as UI-42 states. */
static double fx_sqrt_d(double x) { return x > 0.0 ? (double) sqrtf((float) x) : 0.0; }

static double fx_hypot_d(double x, double y)
{
    double ax = fabs(x), ay = fabs(y), mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (!(mx > 0.0)) return 0.0;
    if (isinf(mx)) return mx;
    float r = (float) (mn / mx);
    return mx * (double) sqrtf(1.0f + r * r);
}

#ifndef LUMIEXPR_NUM_DOUBLE   /* the narrow evaluation's; fx_sin_f() is line_project()'s too */
static float fx_tan_f(float a)
{
    float c = fx_sin_f(a + 90.0f);
    return c != 0.0f ? fx_sin_f(a) / c : 0.0f;
}

static float fx_atan2_f(float y, float x)
{
    if (y != y || x != x || (y == 0.0f && x == 0.0f)) return 0.0f;
    float ay = fabsf(y), ax = fabsf(x), mx = ay > ax ? ay : ax, mn = ay > ax ? ax : ay;
    float deg = fx_atan01(isinf(mx) ? (isinf(mn) ? 1.0f : 0.0f) : mn / mx) * 57.2957795f;
    if (ay > ax) deg = 90.0f - deg;
    if (x < 0.0f) deg = 180.0f - deg;
    return y < 0.0f ? -deg : deg;
}

/* (1-x)(1+x), not 1-x*x: near |x| = 1 a float's 1-x*x loses the digits the angle needs. */
static float fx_asin_f(float x)
{
    return x >= -1.0f && x <= 1.0f ? fx_atan2_f(x, sqrtf((1.0f - x) * (1.0f + x))) : 0.0f;
}

static float fx_acos_f(float x)
{
    return x >= -1.0f && x <= 1.0f ? fx_atan2_f(sqrtf((1.0f - x) * (1.0f + x)), x) : 0.0f;
}

static float fx_sqrt_f(float x) { return x > 0.0f ? sqrtf(x) : 0.0f; }

static float fx_hypot_f(float x, float y)
{
    float ax = fabsf(x), ay = fabsf(y), mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (!(mx > 0.0f)) return 0.0f;
    if (isinf(mx)) return mx;
    if (mx > 1e-18f && mx < 1e18f) return sqrtf(ax * ax + ay * ay);   /* no square over- or underflows here */
    float r = mn / mx;
    return mx * sqrtf(1.0f + r * r);
}
#endif

/* ---------------------------------------------------------- evaluating ---
 *
 * One instruction, one stack effect, dispatched by the CONTIGUOUS opcode ranges the enum above declares into small
 * per-arity helpers (lumilang_expr_num.inc), so no one function's complexity scales with the operator count. */

/* What 100% is: 1 (a plain fraction), except while a `width`/`height`
 * expression is read against its parent's content box. @req UI-55 */
static double s_lumiexpr_pct_full = 1.0;

/* Set on the UI task while a result becomes text a state key keeps (a `set`): in double, it prints as double does.
 * @req UI-42 */
static bool s_lumiexpr_wide;

/* @cost O(instr) per call; instr <= 64 (LUMIEXPR_MAX_INSTR) */
static bool lumiexpr_has_pct(const lumiexpr_t *e)
{
    for (uint8_t k = 0; k < e->n_instr; k++)
        if (e->instr[k].op == LUMIEXPR_OP_LIT_PCT) return true;
    return false;
}

static double lumiexpr_named_value(const lumiexpr_t *e, uint8_t name_idx,
                                lumiexpr_lookup_fn lookup, void *user)
{
    bool found = false;
    double v = 0.0;
    unsigned len = 0;
    const char *nm = lumiexpr_name(e, name_idx, &len);
    if (lookup) v = lookup(user, nm, len, &found);
    return found ? v : 0.0;
}

/* Which of the enum's contiguous ranges (above) `op` falls in - split out
 * so the evaluator dispatches on a plain small-int switch instead of
 * a chain of compound range comparisons. Order-dependent on the enum's own
 * declaration order: a new opcode MUST be added inside its group's range,
 * never after MAP - this cascade does not re-check a lower bound, so a
 * misplaced one is silently reclassified rather than a compile error. */
typedef enum {
    LUMIEXPR_KIND_LIT, LUMIEXPR_KIND_VAR, LUMIEXPR_KIND_NAMED,
    LUMIEXPR_KIND_BINOP, LUMIEXPR_KIND_UNOP, LUMIEXPR_KIND_TERNARY, LUMIEXPR_KIND_CLAMP, LUMIEXPR_KIND_MAP,
} lumiexpr_kind_t;

static lumiexpr_kind_t lumiexpr_op_kind(uint8_t op)
{
    if (op <= LUMIEXPR_OP_LIT_PCT) return LUMIEXPR_KIND_LIT;
    if (op <= LUMIEXPR_OP_VAR_TICK) return LUMIEXPR_KIND_VAR;
    if (op == LUMIEXPR_OP_VAR_NAMED) return LUMIEXPR_KIND_NAMED;
    if (op <= LUMIEXPR_OP_WRAP) return LUMIEXPR_KIND_BINOP;
    if (op <= LUMIEXPR_OP_RAND) return LUMIEXPR_KIND_UNOP;
    if (op == LUMIEXPR_OP_TERNARY) return LUMIEXPR_KIND_TERNARY;
    return (op == LUMIEXPR_OP_CLAMP) ? LUMIEXPR_KIND_CLAMP : LUMIEXPR_KIND_MAP;
}

#define FX_MEMO_BITS 4
static uint32_t s_fx_trig_runs;   /* test-only: trig results computed, lumilang_expr_debug_trig_runs() */
uint32_t lumilang_expr_debug_trig_runs(void) { return s_fx_trig_runs; }

#define FXN double
#define FXN_(n) n##_d
#define FXM(fn) fn
#include "lumilang_expr_num.inc"
#undef FXN
#undef FXN_
#undef FXM
#ifndef LUMIEXPR_NUM_DOUBLE
#define FXN lumiexpr_num_t
#define FXN_(n) n##_f
#define FXM(fn) fn##f
#include "lumilang_expr_num.inc"
#undef FXN
#undef FXN_
#undef FXM
#endif

/* `e`'s names read into `named`, each once however often it is named; true when the evaluation must be wide. */
/* @cost O(xnames) per eval; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
LUMIV_INLINE bool lumiexpr_read_names_in(const lumiexpr_t *e, int32_t i, int32_t total, lumiexpr_lookup_fn lookup, void *user,
                                   double *named)
{
    bool wide = e->wide || i <= -16777216 || i >= 16777216 || total <= -16777216 || total >= 16777216;
    for (uint8_t k = 0; k < e->n_names; k++) {
        named[k] = lumiexpr_named_value(e, k, lookup, user);
        wide |= !lumiexpr_narrow(named[k]);
    }
    return wide;
}

/* The outermost evaluation's: it holds the keys read (s_xr), so each state key is read once. Out of line, so a
 * nested one's frame does not carry them. @req UI-58 */
/* @cost O(xnames) per eval; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
static __attribute__((noinline)) bool lumiexpr_read_names_outer(const lumiexpr_t *e, int32_t i, int32_t total,
                                                             lumiexpr_lookup_fn lookup, void *user, double *named)
{
    lumis_xr_t xr;
    xr.n = xr.used = 0;
    s_xr = &xr;
    bool wide = lumiexpr_read_names_in(e, i, total, lookup, user, named);
    s_xr = NULL;
    return wide;
}

/* lumiexpr_read_names_in(), each state key read once however many names read it (s_xr). */
/* @cost O(xnames) per eval; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
LUMIV_INLINE bool lumiexpr_read_names(const lumiexpr_t *e, int32_t i, int32_t total, lumiexpr_lookup_fn lookup, void *user,
                                double *named)
{
    if (e->n_names && !s_xr) return lumiexpr_read_names_outer(e, i, total, lookup, user, named);
    return lumiexpr_read_names_in(e, i, total, lookup, user, named);
}

#ifdef LUMIEXPR_NUM_DOUBLE
#define lumiexpr_run_narrow lumiexpr_run_d
#else
/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
static lumiexpr_num_t lumiexpr_run_narrow(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick, const double *named,
                                    bool memo)
{
    lumiexpr_num_t narrow[LUMIEXPR_MAX_NAMES];
    for (uint8_t k = 0; k < e->n_names; k++) narrow[k] = (lumiexpr_num_t) named[k];
    return lumiexpr_run_f(e, i, total, tick, narrow, memo);
}
#endif

/* `memo`: the UI task's own evaluation, which may use the trig memo; constant folding runs on a transport's. */
/* @cost O(instr) per eval; instr <= 64 (LUMIEXPR_MAX_INSTR) */
static double lumiexpr_eval_at(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick, lumiexpr_lookup_fn lookup,
                            void *user, bool memo)
{
    if (!e || !e->valid) return 0.0;
    double named[LUMIEXPR_MAX_NAMES];
    bool wide = lumiexpr_read_names(e, i, total, lookup, user, named) || (memo && s_lumiexpr_wide);   /* UI task's flag */
    if (wide) return lumiexpr_run_d(e, i, total, tick, named, memo);
    return (double) lumiexpr_run_narrow(e, i, total, tick, named, memo);
}

/* @cost O(instr) per eval; instr <= 64 */
double lumiexpr_eval(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick,
                  lumiexpr_lookup_fn lookup, void *user)
{
    return lumiexpr_eval_at(e, i, total, tick, lookup, user, true);
}

/* @cost O(instr) per eval; instr <= 64 */
lumiexpr_num_t lumiexpr_eval_num(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick,
                           lumiexpr_lookup_fn lookup, void *user)
{
    if (!e || !e->valid) return 0;
    double named[LUMIEXPR_MAX_NAMES];
    if (lumiexpr_read_names(e, i, total, lookup, user, named))
        return (lumiexpr_num_t) lumiexpr_run_d(e, i, total, tick, named, true);
    return lumiexpr_run_narrow(e, i, total, tick, named, true);
}

/* Whether `e` is the same number on every read: bare numbers, operators, `?:`, clamp and the pure
 * functions. A name, `i`/`total`, `tick`, `rand`, and an `mm` or `%` literal (dpi, box) are not. */
/* @cost O(instr) per call; instr <= 64 */
bool lumiexpr_is_const(const lumiexpr_t *e)
{
    if (!e->valid || e->n_names || e->uses_tick) return false;
    for (uint8_t k = 0; k < e->n_instr; k++) {
        uint8_t op = e->instr[k].op;
        switch (lumiexpr_op_kind(op)) {
        case LUMIEXPR_KIND_LIT:   if (op != LUMIEXPR_OP_LIT_PX) return false; break;
        case LUMIEXPR_KIND_VAR:
        case LUMIEXPR_KIND_NAMED: return false;
        case LUMIEXPR_KIND_UNOP:  if (op == LUMIEXPR_OP_RAND) return false; break;
        default: break;
        }
    }
    return true;
}

/* @cost O(len) per call; len <= 200 */
bool lumiexpr_constant(const char *src, size_t len, double *v)
{
    lumiexpr_scratch_t *sc = calloc(1, sizeof *sc);   /* heap, as lumiexpr_compile()'s */
    bool is = sc && lumiexpr_parse_src(src, len, sc) == LUMIEXPR_OK && !sc->n_names;
    lumiexpr_t e = { .valid = true, .uses_tick = is && sc->uses_tick, .wide = is && lumiexpr_lits_wide(sc->lit, sc->n_lit),
                  .lit_inline = true, .n_instr = is ? sc->n_instr : 0, .instr = is ? sc->instr : NULL,
                  .lit = is ? sc->lit : NULL };   /* the scratch's own: no template, no name */
    if ((is = is && lumiexpr_is_const(&e))) *v = lumiexpr_eval_at(&e, 0, 0, 0, NULL, NULL, false);   /* the MQTT task folds: no memo */
    free(sc);
    return is;
}
