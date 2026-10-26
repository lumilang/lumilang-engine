#pragma once
/* The arithmetic-expression evaluator lumilang_expr.h describes. A part of
 * lumilang.c, after lumilang_layout.inc: an `mm` literal resolves through mm_to_px(). @req UI-42 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_expr.h"
#include "lumilang_math.h"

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
    LUMIEXPR_OP_OR, LUMIEXPR_OP_AND,                                     /* the operand that decides, not a 1 or 0 */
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
    lumilang_decimal_t number;   /* exact, then the float a literal holds: no double for a whole number */
    float value = lumilang_decimal_parse(start, ps->p, &number) ? lumilang_decimal_float(number)
                                                            : (float) lumilang_digits_double(start, ps->p);
    uint8_t op;
    if (!lumiexpr_number_suffix(ps, &op)) return false;
    return lumiexpr_emit_num(ps, op, value);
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

/* The binary operators, two-character tokens first so "<=" wins over "<". `prec`: 1 `||`, 2 `&&`, 3 equality,
 * 4 relational, 5 additive, 6 multiplicative, all left-associative. @req UI-133 */
typedef struct {
    const char *tok;
    uint8_t     len, op, prec;
} lumiexpr_infix_t;

static const lumiexpr_infix_t LUMIEXPR_INFIX[] = {
    { "<=", 2, LUMIEXPR_OP_LE, 4 }, { ">=", 2, LUMIEXPR_OP_GE, 4 }, { "==", 2, LUMIEXPR_OP_EQ, 3 }, { "!=", 2, LUMIEXPR_OP_NE, 3 },
    { "||", 2, LUMIEXPR_OP_OR, 1 }, { "&&", 2, LUMIEXPR_OP_AND, 2 },
    { "*", 1, LUMIEXPR_OP_MUL, 6 }, { "/", 1, LUMIEXPR_OP_DIV, 6 }, { "%", 1, LUMIEXPR_OP_MOD, 6 },
    { "+", 1, LUMIEXPR_OP_ADD, 5 }, { "-", 1, LUMIEXPR_OP_SUB, 5 }, { "<", 1, LUMIEXPR_OP_LT, 4 }, { ">", 1, LUMIEXPR_OP_GT, 4 },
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
 * six wait. The postfix a recursive descent per level would write, with no recursion. */
/* @cost O(len) per compile; len <= 200; bounded: operands and the operator stack (<= 6) share one cursor */
static bool lumiexpr_parse_binary(lumiexpr_parser_t *ps)
{
    const lumiexpr_infix_t *wait[6];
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

/* ----------------------------------------------------- integer tier --- */
/* Only where float is soft (esp32c3): beside an FPU the int32 tier is slower than float (#3312). */
#ifndef LUMIEXPR_INT_TIER
#if defined(__riscv_float_abi_soft) && !defined(LUMIEXPR_NUM_DOUBLE)
#define LUMIEXPR_INT_TIER 1
#else
#define LUMIEXPR_INT_TIER 0
#endif
#endif

#if LUMIEXPR_INT_TIER
#define LUMIEXPR_INT_LIMIT 16777216   /* 2^24 */

/* `value`'s integer when it is one under 2^24 in magnitude and not -0, read off its bits. */
static bool lumiexpr_int_of_float(float value, int32_t *out)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    int32_t exponent = (int32_t) (bits >> 23 & 0xFFu) - 127;
    *out = 0;
    if (exponent < 0 || exponent >= 24) return bits == 0;
    uint32_t digits = (bits & 0x7FFFFFu) | 0x800000u;
    if (exponent < 23 && digits << (9 + exponent)) return false;   /* bits below the point; never a shift by 32 */
    *out = bits >> 31 ? -(int32_t) (digits >> (23 - exponent)) : (int32_t) (digits >> (23 - exponent));
    return true;
}

/* lumiexpr_int_of_float() of a name's double. */
static bool lumiexpr_int_of_double(double value, int32_t *out)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    int32_t exponent = (int32_t) (bits >> 52 & 0x7FFu) - 1023;
    *out = 0;
    if (exponent < 0 || exponent >= 24) return bits == 0;
    uint64_t digits = (bits & 0xFFFFFFFFFFFFFull) | 1ull << 52;
    if (digits << (12 + exponent)) return false;
    *out = bits >> 63 ? -(int32_t) (digits >> (52 - exponent)) : (int32_t) (digits >> (52 - exponent));
    return true;
}

/* Per operator: operands popped (low two bits), and which may make a float's result -0; 0: not in the tier. */
enum {
    LUMIEXPR_INT_NEVER = 1 << 2, LUMIEXPR_INT_ALWAYS = 2 << 2, LUMIEXPR_INT_FIRST = 3 << 2, LUMIEXPR_INT_ALL = 4 << 2,
    LUMIEXPR_INT_ANY = 5 << 2, LUMIEXPR_INT_ANY_AFTER = 6 << 2
};
static const uint8_t LUMIEXPR_INT_RULE[LUMIEXPR_OP_MAP + 1] = {
    [LUMIEXPR_OP_LIT_PX] = LUMIEXPR_INT_NEVER, [LUMIEXPR_OP_VAR_I] = LUMIEXPR_INT_NEVER, [LUMIEXPR_OP_VAR_TOTAL] = LUMIEXPR_INT_NEVER,
    [LUMIEXPR_OP_VAR_NAMED] = LUMIEXPR_INT_NEVER,
    [LUMIEXPR_OP_ADD] = LUMIEXPR_INT_ALL | 2, [LUMIEXPR_OP_SUB] = LUMIEXPR_INT_FIRST | 2, [LUMIEXPR_OP_MUL] = LUMIEXPR_INT_ALWAYS | 2,
    [LUMIEXPR_OP_MOD] = LUMIEXPR_INT_ALWAYS | 2, [LUMIEXPR_OP_WRAP] = LUMIEXPR_INT_ALWAYS | 2, [LUMIEXPR_OP_MIN] = LUMIEXPR_INT_ANY | 2,
    [LUMIEXPR_OP_MAX] = LUMIEXPR_INT_ANY | 2, [LUMIEXPR_OP_EQ] = LUMIEXPR_INT_NEVER | 2, [LUMIEXPR_OP_NE] = LUMIEXPR_INT_NEVER | 2,
    [LUMIEXPR_OP_LT] = LUMIEXPR_INT_NEVER | 2, [LUMIEXPR_OP_GT] = LUMIEXPR_INT_NEVER | 2, [LUMIEXPR_OP_LE] = LUMIEXPR_INT_NEVER | 2,
    [LUMIEXPR_OP_GE] = LUMIEXPR_INT_NEVER | 2, [LUMIEXPR_OP_OR] = LUMIEXPR_INT_ANY | 2, [LUMIEXPR_OP_AND] = LUMIEXPR_INT_ANY | 2,
    [LUMIEXPR_OP_NEG] = LUMIEXPR_INT_ALWAYS | 1, [LUMIEXPR_OP_FLOOR] = LUMIEXPR_INT_FIRST | 1,
    [LUMIEXPR_OP_CEIL] = LUMIEXPR_INT_FIRST | 1,
    [LUMIEXPR_OP_ROUND] = LUMIEXPR_INT_NEVER | 1, [LUMIEXPR_OP_ABS] = LUMIEXPR_INT_NEVER | 1, [LUMIEXPR_OP_SIGN] = LUMIEXPR_INT_NEVER | 1,
    [LUMIEXPR_OP_TERNARY] = LUMIEXPR_INT_ANY_AFTER | 3, [LUMIEXPR_OP_CLAMP] = LUMIEXPR_INT_ANY | 3,
};

/* Integer px literals and LUMIEXPR_INT_RULE's operators only; `*negative_zero`: a float's result could be -0. */
/* @cost O(instr) per compile; instr <= 64 (LUMIEXPR_MAX_INSTR); bounded: an operator pops at most 3 operands */
static bool lumiexpr_int_class(const lumiexpr_scratch_t *scratch, bool *negative_zero)
{
    uint64_t maybe_negative = 0;   /* bit per stack slot: a bitmask, as this runs deep in a build (DEV-21) */
    int depth = 0;
    for (uint8_t position = 0; position < scratch->n_instr; position++) {
        const lumiexpr_instr_t *instruction = &scratch->instr[position];
        uint8_t opcode = instruction->op, rule = opcode <= LUMIEXPR_OP_MAP ? LUMIEXPR_INT_RULE[opcode] : 0, popped = rule & 3;
        int32_t value;
        if (!rule) return false;
        if (opcode == LUMIEXPR_OP_LIT_PX && !lumiexpr_int_of_float(scratch->lit[instruction->arg], &value)) return false;
        depth -= popped;
        bool all = popped > 0, any = false;
        for (uint8_t operand = rule >> 2 == LUMIEXPR_INT_ANY_AFTER >> 2; operand < popped; operand++) {
            bool slot = maybe_negative >> (depth + operand) & 1;
            all &= slot;
            any |= slot;
        }
        bool result = maybe_negative >> depth & 1;   /* LUMIEXPR_INT_FIRST keeps its first operand's */
        switch (rule & ~3) {
        case LUMIEXPR_INT_ALWAYS: result = true; break;
        case LUMIEXPR_INT_FIRST:  break;
        case LUMIEXPR_INT_ALL:    result = all; break;
        case LUMIEXPR_INT_NEVER:  result = false; break;
        default:               result = any; break;   /* LUMIEXPR_INT_ANY, LUMIEXPR_INT_ANY_AFTER */
        }
        maybe_negative = (maybe_negative & ~(1ull << depth)) | (uint64_t) result << depth;
        depth++;
    }
    *negative_zero = depth > 0 && (maybe_negative >> (depth - 1) & 1);
    return true;
}
#endif

/* Whether `instr` holds an op the g.uptime fast path never serves regardless of its values - trig, pow, sqrt,
 * log10, atan2, hypot, rand, `mm` - so an expression built only from these skips trying that tier on every eval
 * (lumiexpr_t.tickq_never); a value-dependent bail (an overflow, say) still costs one attempt. */
/* @cost O(instr) per compile; instr <= 64 (LUMIEXPR_MAX_INSTR) */
static bool lumiexpr_tickq_never(const lumiexpr_instr_t *instr, uint8_t n_instr)
{
    for (uint8_t k = 0; k < n_instr; k++) {
        uint8_t op = instr[k].op;
        if (op == LUMIEXPR_OP_LIT_MM || op == LUMIEXPR_OP_POW || op == LUMIEXPR_OP_ATAN2 || op == LUMIEXPR_OP_HYPOT ||
            op == LUMIEXPR_OP_SQRT || op == LUMIEXPR_OP_RAND || op == LUMIEXPR_OP_LOG10 ||
            (op >= LUMIEXPR_OP_COS && op <= LUMIEXPR_OP_ACOS))
            return true;
    }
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
    out->tickq_never = sc->uses_tick && lumiexpr_tickq_never(sc->instr, sc->n_instr);
    out->wide = sc->uses_tick || lumiexpr_lits_wide(sc->lit, sc->n_lit);
#if LUMIEXPR_INT_TIER
    bool negative_zero = false;
    out->exact = lumiexpr_int_class(sc, &negative_zero);
    out->negative_zero = negative_zero;
#endif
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
static unsigned lumiexpr_seeds_held;   /* lumilang_guard().seeds_held */

static double lumiexpr_rand01(double seed)
{
    double m = fmod(seed, 4294967296.0);
    if (m < 0) m += 4294967296.0;
    if (!(m >= 0 && m < 4294967296.0)) {   /* NaN or inf, or -1e-300 rounding up to 2^32 (fuzz finding B-F05) */
        lumiexpr_seeds_held++;
        m = 0;
    }
    uint32_t x = (uint32_t) m;
    return (double) lumiexpr_hash_u32(x) / 4294967296.0;   /* / 2^32 */
}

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

#if LUMILANG_TEST_HOOKS
#define LUMIEXPR_TEST_COUNT(counter) ((counter)++)
#define LUMIEXPR_TEST_OFF(flag) (flag)
#else
#define LUMIEXPR_TEST_COUNT(counter) ((void) 0)
#define LUMIEXPR_TEST_OFF(flag) false
#endif

#if LUMIEXPR_INT_TIER
#if LUMILANG_TEST_HOOKS
static uint32_t s_lumiexpr_int_runs;   /* integer-tier results, lumilang_expr_debug_int_runs() */
static bool s_lumiexpr_int_off;         /* lumilang_expr_debug_int_tier() */
uint32_t lumilang_expr_debug_int_runs(void) { return s_lumiexpr_int_runs; }   // namecheck: ok the lumilang_expr_debug_ family
void lumilang_expr_debug_int_tier(bool on) { s_lumiexpr_int_off = !on; }   // namecheck: ok the lumilang_expr_debug_ family
#endif

static int32_t lumiexpr_int_logic(uint8_t opcode, int32_t left, int32_t right)
{
    switch (opcode) {
    case LUMIEXPR_OP_EQ: return left == right;
    case LUMIEXPR_OP_NE: return left != right;
    case LUMIEXPR_OP_LT: return left < right;
    case LUMIEXPR_OP_GT: return left > right;
    case LUMIEXPR_OP_LE: return left <= right;
    case LUMIEXPR_OP_OR: case LUMIEXPR_OP_AND: return (opcode == LUMIEXPR_OP_OR) == (left != 0) ? left : right;   /* the one that decides */
    default:          return left >= right;   /* LUMIEXPR_OP_GE */
    }
}

/* One binary operator over operands under 2^24 in magnitude; LUMIEXPR_INT_LIMIT for a product a float may round. */
static int32_t lumiexpr_int_binary(uint8_t opcode, int32_t left, int32_t right)
{
    int64_t product;
    switch (opcode) {
    case LUMIEXPR_OP_ADD: return left + right;
    case LUMIEXPR_OP_SUB: return left - right;
    case LUMIEXPR_OP_MUL:
        product = (int64_t) left * right;
        return product > -LUMIEXPR_INT_LIMIT && product < LUMIEXPR_INT_LIMIT ? (int32_t) product : LUMIEXPR_INT_LIMIT;
    case LUMIEXPR_OP_MOD: return right ? left % right : 0;   /* truncating, as fmod */
    case LUMIEXPR_OP_MIN: return left < right ? left : right;
    case LUMIEXPR_OP_MAX: return left > right ? left : right;
    case LUMIEXPR_OP_WRAP: {
        if (right <= 0) return 0;
        int32_t remainder = left % right;
        return remainder < 0 ? remainder + right : remainder;
    }
    default: return lumiexpr_int_logic(opcode, left, right);   /* EQ..AND */
    }
}

/* One unary operator; `round` stops at 2^23, past which a float's x + 0.5 rounds to even. */
static int32_t lumiexpr_int_one_operand(uint8_t opcode, int32_t operand)
{
    switch (opcode) {
    case LUMIEXPR_OP_NEG:   return -operand;
    case LUMIEXPR_OP_ROUND: return operand > -LUMIEXPR_INT_LIMIT / 2 && operand < LUMIEXPR_INT_LIMIT / 2 ? operand : LUMIEXPR_INT_LIMIT;
    case LUMIEXPR_OP_ABS:   return operand < 0 ? -operand : operand;
    case LUMIEXPR_OP_SIGN:  return (operand > 0) - (operand < 0);
    default:             return operand;   /* LUMIEXPR_OP_FLOOR, LUMIEXPR_OP_CEIL */
    }
}

/* What one instruction of an `exact` expression pushes, from the operands it pops at `operands`. */
static int32_t lumiexpr_int_step(const lumiexpr_t *expression, const lumiexpr_instr_t *instruction, int32_t index,
                              int32_t total, const int32_t *names, const int32_t *operands)
{
    int32_t result;
    switch (lumiexpr_op_kind(instruction->op)) {
    case LUMIEXPR_KIND_LIT:     lumiexpr_int_of_float(expression->lit[instruction->arg], &result); return result;   /* exact: lumiexpr_int_class() */
    case LUMIEXPR_KIND_VAR:     return instruction->op == LUMIEXPR_OP_VAR_TOTAL ? total : index;
    case LUMIEXPR_KIND_NAMED:   return names[instruction->arg];
    case LUMIEXPR_KIND_BINOP:   return lumiexpr_int_binary(instruction->op, operands[0], operands[1]);
    case LUMIEXPR_KIND_UNOP:    return lumiexpr_int_one_operand(instruction->op, operands[0]);
    case LUMIEXPR_KIND_TERNARY: return operands[0] ? operands[1] : operands[2];
    default:   /* LUMIEXPR_KIND_CLAMP */
        result = operands[0] < operands[1] ? operands[1] : operands[0];
        return result > operands[2] ? operands[2] : result;
    }
}

/* lumiexpr_run_f()'s number in int32, or false (float runs) at 2^24 or a 0 float might give as -0; noinline: one frame. */
/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
static __attribute__((noinline)) bool lumiexpr_run_int(const lumiexpr_t *expression, int32_t index, int32_t total,
                                                    const double *named, int32_t *out)
{
    if (LUMIEXPR_TEST_OFF(s_lumiexpr_int_off)) return false;
    int32_t names[LUMIEXPR_MAX_NAMES], stack[LUMIEXPR_MAX_INSTR];
    for (uint8_t position = 0; position < expression->n_names; position++)
        if (!lumiexpr_int_of_double(named[position], &names[position])) return false;
    int depth = 0;
    for (uint8_t position = 0; position < expression->n_instr; position++) {
        depth -= LUMIEXPR_INT_RULE[expression->instr[position].op] & 3;
        int32_t result = lumiexpr_int_step(expression, &expression->instr[position], index, total, names, &stack[depth]);
        if (result <= -LUMIEXPR_INT_LIMIT || result >= LUMIEXPR_INT_LIMIT) return false;
        stack[depth++] = result;
    }
    *out = depth > 0 ? stack[depth - 1] : 0;
    if (!*out && expression->negative_zero) return false;
    LUMIEXPR_TEST_COUNT(s_lumiexpr_int_runs);
    return true;
}
#endif
/* ------------------------------------------------- g.uptime fast path -----
 * A `uses_tick` expression runs in one int32 pass, each value INT or Q (FTQ_F fractional bits), wherever every
 * operator is one native instruction in those types (add/sub/compare/min/max, INT*Q/INT*INT multiply, Q/INT or
 * INT/INT divide, `%`/wrap, floor(Q)) - else it leaves the tier for lumiexpr_run_d(), the same double as always. */
#define FTQ_F 16
#define FTQ_ONE ((int32_t) 1 << FTQ_F)
#define FTQ_LIM ((int32_t) (INT32_MAX >> FTQ_F))   /* largest integer part a Q holds */

/* `v`'s biased exponent, read off its bits into `*b` for the caller to decode the rest from - the one step
 * ftq_int_of()/ftq_q_of() share. */
static inline int32_t ftq_exp(double v, uint64_t *b)
{
    memcpy(b, &v, sizeof *b);
    return (int32_t) (*b >> 52 & 0x7FFu) - 1023;
}

/* ftq_exp(), off a literal's own float bits: no widening to double first (a soft-float call on its own on a
 * core like the esp32c3's), for ftq_int_of_f()/ftq_q_of_f(). */
static inline int32_t ftq_exp_f(float v, uint32_t *b)
{
    memcpy(b, &v, sizeof *b);
    return (int32_t) (*b >> 23 & 0xFFu) - 127;
}

/* `v`'s int32 when it is an integer in int32 range (no float arithmetic on a soft-float core). */
static bool ftq_int_of(double v, int32_t *out)
{
    uint64_t b;
    int32_t e = ftq_exp(v, &b);
    *out = 0;
    if (e < 0) return (b << 1) == 0;   /* +-0 */
    if (e >= 31) return false;
    uint64_t m = (b & 0xFFFFFFFFFFFFFull) | 1ull << 52;
    if (m << (12 + e)) return false;   /* bits below the point */
    *out = b >> 63 ? -(int32_t) (m >> (52 - e)) : (int32_t) (m >> (52 - e));
    return true;
}

/* ftq_int_of(), off a literal's own float bits - half the shifting/masking, a float's mantissa being 24 bits
 * rather than 53. */
static bool ftq_int_of_f(float v, int32_t *out)
{
    uint32_t b;
    int32_t e = ftq_exp_f(v, &b);
    *out = 0;
    if (e < 0) return (b << 1) == 0;   /* +-0 */
    if (e >= 31) return false;
    uint32_t m = (b & 0x7FFFFFu) | 1u << 23;
    if (e < 23 && (m & ((1u << (23 - e)) - 1u))) return false;   /* bits below the point */
    int32_t n = e >= 23 ? (int32_t) (m << (e - 23)) : (int32_t) (m >> (23 - e));
    *out = b >> 31 ? -n : n;
    return true;
}

/* ftq_q_of(), off a literal's own float bits - see ftq_int_of_f(). */
static bool ftq_q_of_f(float v, int32_t *out)
{
    uint32_t b;
    int32_t e = ftq_exp_f(v, &b);
    *out = 0;
    if (e >= 31 - FTQ_F) return false;
    int32_t sh = 23 - e - FTQ_F;
    if (sh > 30) return true;   /* rounds to 0 */
    uint32_t m = (b & 0x7FFFFFu) | 1u << 23;
    uint32_t r = sh <= 0 ? m << -sh : (m + (1u << (sh - 1))) >> sh;
    if (r > (uint32_t) INT32_MAX) return false;
    *out = b >> 31 ? -(int32_t) r : (int32_t) r;
    return true;
}

/* `v` rounded to the Q grid (halves away from zero); false past FTQ_LIM. */
static bool ftq_q_of(double v, int32_t *out)
{
    uint64_t b;
    int32_t e = ftq_exp(v, &b);
    *out = 0;
    if (e >= 31 - FTQ_F) return false;
    int32_t sh = 52 - e - FTQ_F;   /* mantissa >> sh is the raw Q */
    if (sh > 62) return true;      /* rounds to 0 */
    uint64_t m = (b & 0xFFFFFFFFFFFFFull) | 1ull << 52;
    uint64_t r = sh <= 0 ? m << -sh : (m + (1ull << (sh - 1))) >> sh;
    if (r > (uint64_t) INT32_MAX) return false;
    *out = b >> 63 ? -(int32_t) r : (int32_t) r;
    return true;
}

/* LUMIEXPR_OP_LIT_PCT's `lit`% of the box (s_lumiexpr_pct_full), as `*out` would be from the double path's
 * `lit / 100 * s_lumiexpr_pct_full` rounded once at the end instead of twice: an integer box and an integer percent
 * divide out exactly when their product is a multiple of 100, otherwise one round to the Q grid. False past
 * what either grid holds. */
static bool ftq_lit_pct(float lit, int32_t *out)
{
    int32_t box, n;
    if (!ftq_int_of(s_lumiexpr_pct_full, &box)) return false;
    if (!ftq_int_of_f(lit, &n)) return ftq_q_of((double) lit * box / 100.0, out);
    int64_t p = (int64_t) n * box;
    if (p % 100 == 0 && p / 100 <= INT32_MAX && p / 100 >= -INT32_MAX) { *out = (int32_t) (p / 100); return true; }
    int64_t m = p * ((int64_t) 1 << FTQ_F), d = m / 100, rm = m % 100;
    if (2 * (rm < 0 ? -rm : rm) >= 100) d += m < 0 ? -1 : 1;
    if (d > INT32_MAX || d < -INT32_MAX) return false;
    *out = (int32_t) d;
    return true;
}

typedef struct { int32_t v[LUMIEXPR_MAX_INSTR]; bool q[LUMIEXPR_MAX_INSTR]; } ftq_stack_t;

/* `v` in Q; false past FTQ_LIM. The cast to unsigned first: left-shifting a negative `int32_t` is undefined in
 * C regardless of whether the result fits (6.5.7p4) - an unsigned shift is the defined way to the same bits. */
static inline bool ftq_toq(int32_t v, bool q, int32_t *out)
{
    if (q) { *out = v; return true; }
    if (v > FTQ_LIM || v < -FTQ_LIM) return false;
    *out = (int32_t) ((uint32_t) v << FTQ_F);
    return true;
}

/* `a`, `b` in their common type. */
static inline bool ftq_common(int32_t *a, bool *qa, int32_t *b, bool *qb)
{
    if (*qa == *qb) return true;
    if (!ftq_toq(*a, *qa, a) || !ftq_toq(*b, *qb, b)) return false;
    *qa = *qb = true;
    return true;
}

/* `a / b`; `*rq` set as ftq_binop() promises. Returns 0 (leaves the tier), 1 (ok) or 2 (ok, and a following
 * FLOOR fused in - one divide and a sign fix, truncating-then-correcting to floor() exactly). */
static int ftq_div(int32_t a, int32_t b, bool qa, bool qb, int32_t *r, bool *rq, uint8_t next)
{
    *rq = false;
    if (qb) return 0;   /* dividing by a fraction: not one instruction */
    if (b == 0) { *r = 0; return 1; }
    if (!qa && next == LUMIEXPR_OP_FLOOR) {   /* floor(INT / INT): one divide and a sign fix */
        if (a == INT32_MIN && b == -1) return 0;
        int32_t d = a / b;
        if ((a % b != 0) && ((a < 0) != (b < 0))) d--;
        *r = d;
        return 2;
    }
    if (!qa && !ftq_toq(a, false, &a)) return 0;
    if (a == INT32_MIN && b == -1) return 0;   /* overflows (a may be Q: e.g. -16384 + -16384) */
    *rq = true;
    *r = a / b;   /* truncates; lumiexpr_run_d() rounds to nearest - the boundary the investigation measured
                   * pixel-identical at FTQ_F=16, since a truncating divide is the one that is one instruction */
    return 1;
}

static int ftq_mod(uint8_t op, int32_t a, int32_t b, bool qa, bool qb, int32_t *r, bool *rq)
{
    if (!ftq_common(&a, &qa, &b, &qb)) return 0;
    *rq = qa;
    if (op == LUMIEXPR_OP_MOD) { *r = b ? (a == INT32_MIN && b == -1 ? 0 : a % b) : 0; return 1; }
    if (b <= 0) { *r = 0; *rq = false; return 1; }
    *r = a % b;
    if (*r < 0) *r += b;
    return 1;
}

static bool ftq_cmp(uint8_t op, int32_t a, int32_t b, bool qa, bool qb, int32_t *r)
{
    if (!ftq_common(&a, &qa, &b, &qb)) return false;
    switch (op) {
    case LUMIEXPR_OP_EQ: *r = a == b; break;
    case LUMIEXPR_OP_NE: *r = a != b; break;
    case LUMIEXPR_OP_LT: *r = a < b; break;
    case LUMIEXPR_OP_GT: *r = a > b; break;
    case LUMIEXPR_OP_LE: *r = a <= b; break;
    default:          *r = a >= b; break;   /* LUMIEXPR_OP_GE */
    }
    return true;
}

/* One binary op; `*r`/`*rq` its result. `next` is the following opcode - floor() fuses with an integer divide
 * into one. Returns 0 (leaves the tier), 1 (ok) or 2 (ok, and `next`, a FLOOR, is already accounted for - the
 * caller skips it): one fewer parameter than a bool return plus a `bool *fused` out-param for the same thing. */
static int ftq_addsub(uint8_t op, int32_t a, int32_t b, bool qa, bool qb, int32_t *r, bool *rq)
{
    if (!ftq_common(&a, &qa, &b, &qb)) return 0;
    *rq = qa;
    return (op == LUMIEXPR_OP_ADD ? __builtin_add_overflow(a, b, r) : __builtin_sub_overflow(a, b, r)) ? 0 : 1;
}

static int ftq_mul(int32_t a, int32_t b, bool qa, bool qb, int32_t *r, bool *rq)
{
    if (qa && qb) return 0;   /* Q x Q: not one instruction */
    *rq = qa || qb;
    if (__builtin_mul_overflow(a, b, r)) return 0;
    return *rq && (*r > INT32_MAX - 1 || *r < -INT32_MAX) ? 0 : 1;
}

static int ftq_minmax(uint8_t op, int32_t a, int32_t b, bool qa, bool qb, int32_t *r, bool *rq)
{
    if (!ftq_common(&a, &qa, &b, &qb)) return 0;
    *rq = qa;
    *r = (op == LUMIEXPR_OP_MIN) == (a < b) ? a : b;
    return 1;
}

/* The enum's own contiguous ranges (lumiexpr_op_kind()'s own trick, for the same reason): a range check routes a
 * whole group of opcodes to its helper in one comparison instead of a case label per opcode. */
static int ftq_binop(uint8_t op, int32_t a, int32_t b, bool qa, bool qb, int32_t *r, bool *rq, uint8_t next)
{
    *rq = false;
    if (op >= LUMIEXPR_OP_EQ && op <= LUMIEXPR_OP_GE) return ftq_cmp(op, a, b, qa, qb, r) ? 1 : 0;
    if (op == LUMIEXPR_OP_OR || op == LUMIEXPR_OP_AND) {   /* the operand that decides, with its own type */
        bool first = (op == LUMIEXPR_OP_OR) == (a != 0);
        *r = first ? a : b;
        *rq = first ? qa : qb;
        return 1;
    }
    if (op == LUMIEXPR_OP_WRAP) return ftq_mod(op, a, b, qa, qb, r, rq);
    if (op >= LUMIEXPR_OP_MIN) return op <= LUMIEXPR_OP_MAX ? ftq_minmax(op, a, b, qa, qb, r, rq) : 0;   /* else
        pow/atan2/hypot (WRAP is above, out of enum order) */
    switch (op) {
    case LUMIEXPR_OP_ADD: case LUMIEXPR_OP_SUB: return ftq_addsub(op, a, b, qa, qb, r, rq);
    case LUMIEXPR_OP_MUL:                    return ftq_mul(a, b, qa, qb, r, rq);
    case LUMIEXPR_OP_DIV:                    return ftq_div(a, b, qa, qb, r, rq, next);
    default:                              return ftq_mod(op, a, b, qa, qb, r, rq);   /* LUMIEXPR_OP_MOD */
    }
}

static bool ftq_unop(uint8_t op, int32_t a, bool qa, int32_t *r, bool *rq)
{
    *rq = qa;
    if (op >= LUMIEXPR_OP_COS && op <= LUMIEXPR_OP_ACOS) return false;
    switch (op) {
    case LUMIEXPR_OP_NEG:  if (a == INT32_MIN) return false; *r = -a; return true;
    case LUMIEXPR_OP_ABS:  if (a == INT32_MIN) return false; *r = a < 0 ? -a : a; return true;
    case LUMIEXPR_OP_SIGN: *r = (a > 0) - (a < 0); *rq = false; return true;
    case LUMIEXPR_OP_FLOOR: case LUMIEXPR_OP_CEIL: case LUMIEXPR_OP_ROUND:
        *rq = false;
        if (!qa) { *r = a; return true; }   /* already an integer */
        if (op == LUMIEXPR_OP_FLOOR) { *r = a >> FTQ_F; return true; }   /* arithmetic shift: one instruction */
        return false;   /* ceil/round of a fraction: not one instruction */
    default:
        return false;   /* rand, sqrt, log10 */
    }
}

/* `named` read into `nv`/`nq`, exactly as the per-name loop in lumiexpr_run_tickq() used to read it inline. */
/* @cost O(xnames) per eval; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
static bool ftq_names(const lumiexpr_t *e, const double *named, int32_t *nv, bool *nq)
{
    for (uint8_t k = 0; k < e->n_names; k++) {
        nq[k] = false;
        if (ftq_int_of(named[k], &nv[k])) continue;
        if (!ftq_q_of(named[k], &nv[k])) return false;
        nq[k] = true;
    }
    return true;
}

/* A LUMIEXPR_KIND_LIT instruction's value. */
static bool ftq_lit(uint8_t op, float lit, int32_t *r, bool *rq)
{
    if (op == LUMIEXPR_OP_LIT_MM) return false;
    if (op == LUMIEXPR_OP_LIT_PCT) {   /* num% of the box - ftq_lit_pct(), an int32 or Q */
        *rq = true;
        return ftq_lit_pct(lit, r);
    }
    if (ftq_int_of_f(lit, r)) { *rq = false; return true; }
    *rq = true;
    return ftq_q_of_f(lit, r);
}

/* clamp(x, lo, hi). */
static bool ftq_clamp(int32_t x, int32_t lo, int32_t hi, bool qx, bool ql, bool qh, int32_t *r, bool *rq)
{
    *rq = qx || ql || qh;
    if (*rq && (!ftq_toq(x, qx, &x) || !ftq_toq(lo, ql, &lo) || !ftq_toq(hi, qh, &hi))) return false;
    *r = x < lo ? lo : x;
    if (*r > hi) *r = hi;
    return true;
}

/* map(x, a, b, c, d) = c + (x - a) * (d - c) / (b - a), a == b giving c. The `a == b` shortcut only fires for an
 * all-INT `a`/`b` (`v[1]`/`v[2]`): rounding either to the Q16 grid first could make two distinct doubles collide
 * and take it where the real divide gives a huge, genuine number instead - an INT round-trip never rounds. */
static bool ftq_map(const int32_t *v, const bool *q, int32_t *r, bool *rq)
{
    if (q[1] || q[2]) return false;
    int32_t xa, dc, ba, m, dv;
    bool qm, qxa, qdc, qba, qdv;
    if (!ftq_binop(LUMIEXPR_OP_EQ, v[1], v[2], q[1], q[2], &m, &qm, 0)) return false;
    if (m) { *r = v[3]; *rq = q[3]; return true; }
    if (!ftq_binop(LUMIEXPR_OP_SUB, v[0], v[1], q[0], q[1], &xa, &qxa, 0)) return false;
    if (!ftq_binop(LUMIEXPR_OP_SUB, v[4], v[3], q[4], q[3], &dc, &qdc, 0)) return false;
    if (!ftq_binop(LUMIEXPR_OP_SUB, v[2], v[1], q[2], q[1], &ba, &qba, 0)) return false;
    if (!ftq_binop(LUMIEXPR_OP_MUL, xa, dc, qxa, qdc, &m, &qm, 0)) return false;
    if (!ftq_binop(LUMIEXPR_OP_DIV, m, ba, qm, qba, &dv, &qdv, 0)) return false;
    return ftq_binop(LUMIEXPR_OP_ADD, v[3], dv, q[3], qdv, r, rq, 0);
}

static int32_t ftq_var(uint8_t op, int32_t i, int32_t total, uint32_t tick)
{
    if (op == LUMIEXPR_OP_VAR_TICK) return (int32_t) tick;
    return op == LUMIEXPR_OP_VAR_TOTAL ? total : i;
}

/* Whether `op` can turn a genuine +0 into an IEEE -0 the way a float path's own arithmetic would. */
static bool ftq_negz_binop(uint8_t op)
{
    return op == LUMIEXPR_OP_MUL || op == LUMIEXPR_OP_MOD || op == LUMIEXPR_OP_WRAP || op == LUMIEXPR_OP_DIV;
}

/* Instruction `k` of `e`, against the stack at `*s`/`*sp` (pushing its result there) and `*negz`; false the
 * moment it leaves the tier. `*consumed`: 2 when a following floor() fused into this one (the caller skips
 * it), else 1. */
static bool ftq_step(const lumiexpr_t *e, uint8_t k, int32_t i, int32_t total, uint32_t tick, const int32_t *nv,
                     const bool *nq, ftq_stack_t *s, int *sp, bool *negz, uint8_t *consumed)
{
    const lumiexpr_instr_t *ins = &e->instr[k];
    uint8_t op = ins->op;
    int32_t r = 0;
    bool rq = false, ok = true;
    *consumed = 1;
    switch (lumiexpr_op_kind(op)) {
    case LUMIEXPR_KIND_LIT:
        ok = ftq_lit(op, e->lit[ins->arg], &r, &rq);
        break;
    case LUMIEXPR_KIND_VAR:
        r = ftq_var(op, i, total, tick);
        break;
    case LUMIEXPR_KIND_NAMED:
        r = nv[ins->arg]; rq = nq[ins->arg];
        break;
    case LUMIEXPR_KIND_BINOP: {
        *sp -= 2;
        uint8_t next = k + 1 < e->n_instr ? e->instr[k + 1].op : 0;
        if (ftq_negz_binop(op)) *negz = true;
        int bo = ftq_binop(op, s->v[*sp], s->v[*sp + 1], s->q[*sp], s->q[*sp + 1], &r, &rq, next);
        ok = bo != 0;
        if (bo == 2) *consumed = 2;   /* the floor ran inside the divide */
        break;
    }
    case LUMIEXPR_KIND_UNOP:
        *sp -= 1;
        if (op == LUMIEXPR_OP_NEG) *negz = true;
        ok = ftq_unop(op, s->v[*sp], s->q[*sp], &r, &rq);
        break;
    case LUMIEXPR_KIND_TERNARY:
        *sp -= 3;
        r = s->v[*sp] ? s->v[*sp + 1] : s->v[*sp + 2];
        rq = s->v[*sp] ? s->q[*sp + 1] : s->q[*sp + 2];
        break;
    case LUMIEXPR_KIND_CLAMP:
        *sp -= 3;
        ok = ftq_clamp(s->v[*sp], s->v[*sp + 1], s->v[*sp + 2], s->q[*sp], s->q[*sp + 1], s->q[*sp + 2], &r, &rq);
        break;
    default:
        *sp -= 5;
        *negz = true;
        ok = ftq_map(&s->v[*sp], &s->q[*sp], &r, &rq);
        break;
    }
    if (!ok) return false;
    s->v[*sp] = r; s->q[*sp] = rq;
    (*sp)++;
    return true;
}

/* g.uptime fast path's evaluation of a `uses_tick` expression: true with its value in `*out` (Q when `*outq`) when
 * every operator and value it touches fits the tier; false, `*out`/`*outq` untouched, the moment one does not, so
 * the caller falls back to lumiexpr_run_d() for exactly the double this expression always computed. Out of line, so
 * its frame and lumiexpr_run_d()'s are never both live. */
/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
static __attribute__((noinline)) bool lumiexpr_run_tickq(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick,
                                                       const double *named, int32_t *out, bool *outq)
{
    int32_t nv[LUMIEXPR_MAX_NAMES];
    bool nq[LUMIEXPR_MAX_NAMES];
    ftq_stack_t s;
    int sp = 0;
    bool negz = false;
    if (!ftq_names(e, named, nv, nq)) return false;
    if (tick > (uint32_t) INT32_MAX) return false;
    for (uint8_t k = 0; k < e->n_instr; k++) {
        uint8_t consumed;
        if (!ftq_step(e, k, i, total, tick, nv, nq, &s, &sp, &negz, &consumed)) return false;
        k += consumed - 1;
    }
    if (sp <= 0) { *out = 0; *outq = false; return true; }
    int32_t v = s.v[sp - 1];
    /* a double may have made it -0; `negz` is the whole expression's, not this value's - deliberately coarse
     * (unchanged from the investigation's own spike, measured pixel-identical across both render corpora). */
    if (v == 0 && negz) return false;
    *out = v;
    *outq = s.q[sp - 1];
    return true;
}

#if LUMILANG_TEST_HOOKS
static uint32_t s_lumiexpr_tickq_runs;   /* g.uptime fast path results, lumilang_expr_debug_tickq_runs() */   // namecheck: ok the tickq tier's family
static bool s_lumiexpr_tickq_off;         /* lumilang_expr_debug_tickq_tier(false) forces lumiexpr_run_d() */   // namecheck: ok the tickq tier's family
uint32_t lumilang_expr_debug_tickq_runs(void) { return s_lumiexpr_tickq_runs; }
void lumilang_expr_debug_tickq_tier(bool on) { s_lumiexpr_tickq_off = !on; }
#endif

/* The tier's number as lumiexpr_num_t: on a soft-float core the int converts and its exponent drops by FTQ_F exactly,
 * no float multiply or divide; with hardware float (an esp32s3/P4) the compiler's own scale, one FPU instruction. */
static inline lumiexpr_num_t ftq_to_num(int32_t v, bool q)
{
#if defined(__riscv_float_abi_soft) && !defined(LUMIEXPR_NUM_DOUBLE)
    float f = (float) v;
    if (q && v) {
        uint32_t b;
        memcpy(&b, &f, sizeof b);
        b -= (uint32_t) FTQ_F << 23;
        memcpy(&f, &b, sizeof b);
    }
    return f;
#else
    return q ? (lumiexpr_num_t) v * (lumiexpr_num_t) (1.0 / FTQ_ONE) : (lumiexpr_num_t) v;
#endif
}

/* The g.uptime fast path's turn for an expression already known wide: true with `*out` set when it serves the
 * evaluation, leaving the caller to fall back to lumiexpr_run_d() on false - including every expression this tier
 * never touches (`!uses_tick`) or never serves regardless of its values (`tickq_never`), so a call site need
 * not re-check either itself. */
/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
static inline bool lumiexpr_tickq_try(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick, const double *named,
                                   lumiexpr_num_t *out)
{
    if (!e->uses_tick || e->tickq_never || LUMIEXPR_TEST_OFF(s_lumiexpr_tickq_off)) return false;
    int32_t v;
    bool q;
    if (!lumiexpr_run_tickq(e, i, total, tick, named, &v, &q)) return false;
    LUMIEXPR_TEST_COUNT(s_lumiexpr_tickq_runs);
    *out = ftq_to_num(v, q);
    return true;
}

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
#define lumiexpr_trig_memo_narrow lumiexpr_trig_memo_d
#else
#define lumiexpr_trig_memo_narrow lumiexpr_trig_memo_f
/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
static lumiexpr_num_t lumiexpr_run_narrow(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick, const double *named,
                                    bool memo)
{
    lumiexpr_num_t narrow[LUMIEXPR_MAX_NAMES];
    for (uint8_t k = 0; k < e->n_names; k++) narrow[k] = (lumiexpr_num_t) named[k];
    return lumiexpr_run_f(e, i, total, tick, narrow, memo);
}
#endif

/* `e` run over `named`, its names read: `wide` when it must run in double. */
/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
static __attribute__((noinline)) double lumiexpr_run_named(const lumiexpr_t *code, int32_t index, int32_t total, uint32_t tick, const double *named, bool wide,
                              bool memo)
{
    if (wide) {
        lumiexpr_num_t tq;
        /* `s_lumiexpr_wide`: a `set`'s own text wants lumiexpr_run_d()'s double, not this tier's Q approximation. */
        if (!(memo && s_lumiexpr_wide) && lumiexpr_tickq_try(code, index, total, tick, named, &tq)) return (double) tq;
        return lumiexpr_run_d(code, index, total, tick, named, memo);
    }
#if LUMIEXPR_INT_TIER   /* here, not in lumiexpr_run_narrow(): there it measured ~70 instructions slower on an esp32c3 */
    int32_t integer;
    if (code->exact && lumiexpr_run_int(code, index, total, named, &integer)) return integer;
#endif
    return (double) lumiexpr_run_narrow(code, index, total, tick, named, memo);
}

/* `memo`: the UI task's own evaluation, which may use the trig memo; constant folding runs on a transport's. */
/* @cost O(instr) per eval; instr <= 64 (LUMIEXPR_MAX_INSTR) */
static double lumiexpr_eval_at(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick, lumiexpr_lookup_fn lookup,
                            void *user, bool memo)
{
    if (!e || !e->valid) return 0.0;
    double named[LUMIEXPR_MAX_NAMES];
    bool wide = lumiexpr_read_names(e, i, total, lookup, user, named) || (memo && s_lumiexpr_wide);   /* UI task's flag */
    return lumiexpr_run_named(e, i, total, tick, named, wide, memo);
}

/* `code` evaluated with the value of each of its names given in `named`, as lumiexpr_eval() would read them. */
/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
double lumiexpr_evaluate_named(const lumiexpr_t *code, int32_t index, int32_t total, uint32_t tick, const double *named)
{
    if (!code || !code->valid) return 0.0;
    bool wide = code->wide || index <= -16777216 || index >= 16777216 || total <= -16777216 || total >= 16777216 || s_lumiexpr_wide;
    for (uint8_t at = 0; at < code->n_names; at++) wide |= !lumiexpr_narrow(named[at]);
    return lumiexpr_run_named(code, index, total, tick, named, wide, true);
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
    if (lumiexpr_read_names(e, i, total, lookup, user, named)) {
        lumiexpr_num_t tq;
        if (lumiexpr_tickq_try(e, i, total, tick, named, &tq)) return tq;
        return (lumiexpr_num_t) lumiexpr_run_d(e, i, total, tick, named, true);
    }
#if LUMIEXPR_INT_TIER
    int32_t integer;
    if (e->exact && lumiexpr_run_int(e, i, total, named, &integer)) return (lumiexpr_num_t) integer;
#endif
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

/* A span of values: multiples of 2^low under 2^high, whether they carry the index; lumiexpr_index_class(). */
typedef struct { int8_t low, high; bool indexed; } lumiexpr_span_t;

/* The span a float literal holds, false past 2^-60..2^60 or for a denormal, an infinity or a NaN. */
static bool lumiexpr_span_lit(float lit, lumiexpr_span_t *out)
{
    uint32_t bits;
    memcpy(&bits, &lit, sizeof bits);
    int exponent = (int) (bits >> 23 & 0xFFu);
    *out = (lumiexpr_span_t) { 0, 0, false };   /* a zero */
    if (!(bits << 1)) return true;
    *out = (lumiexpr_span_t) { (int8_t) (exponent - 150 + __builtin_ctz((bits & 0x7FFFFFu) | 0x800000u)), (int8_t) (exponent - 126), false };
    return exponent > 67 && exponent < 187;
}

/* The span an operator over `under` and `top` pushes, and how many operands it pops; false past + - x and a
 * minus, or where two factors carry the index. */
static bool lumiexpr_span_combine(uint8_t operator, lumiexpr_span_t under, lumiexpr_span_t top, int *pops, lumiexpr_span_t *out)
{
    *pops = 2;
    switch (operator) {
    case LUMIEXPR_OP_NEG:  *pops = 1; *out = top; return true;
    case LUMIEXPR_OP_ADD: case LUMIEXPR_OP_SUB:
        *out = (lumiexpr_span_t) { under.low < top.low ? under.low : top.low, (int8_t) ((under.high > top.high ? under.high : top.high) + 1), under.indexed || top.indexed };
        return true;
    case LUMIEXPR_OP_MUL:
        *out = (lumiexpr_span_t) { (int8_t) (under.low + top.low), (int8_t) (under.high + top.high), under.indexed || top.indexed };
        return !(under.indexed && top.indexed) && under.low + top.low > -100 && under.high + top.high < 100;
    default: return false;
    }
}

/* The span instruction `in` pushes over operands `under` and `top`, with `*pops` of them popped. */
static bool lumiexpr_span_step(const lumiexpr_t *code, const lumiexpr_instr_t *in, lumiexpr_span_t under, lumiexpr_span_t top, uint8_t index,
                            uint8_t total, int *pops, lumiexpr_span_t *out)
{
    *pops = 0;
    *out = (lumiexpr_span_t) { 0, 8, in->op == LUMIEXPR_OP_VAR_I };   /* an index or a count: 0..255 */
    switch (in->op) {
    case LUMIEXPR_OP_LIT_PX:   return lumiexpr_span_lit(code->lit[in->arg], out);
    case LUMIEXPR_OP_VAR_I: case LUMIEXPR_OP_VAR_TOTAL: return true;
    case LUMIEXPR_OP_VAR_NAMED: out->indexed = index >> in->arg & 1u; return ((index | total) >> in->arg & 1u) != 0;
    default: return lumiexpr_span_combine(in->op, under, top, pops, out);
    }
}

/* Whether `code` is linear in the index with every step exact: see lumiexpr_index_class(). */
/* @cost O(instr) per call; instr <= 64 */
static bool lumiexpr_is_linear(const lumiexpr_t *code, uint8_t index, uint8_t total)
{
    lumiexpr_span_t stack[LUMIEXPR_MAX_INSTR];
    int depth = 0;
    for (uint8_t at = 0; at < code->n_instr; at++) {
        lumiexpr_span_t out;
        int pops;
        bool ok = lumiexpr_span_step(code, &code->instr[at], depth > 1 ? stack[depth - 2] : (lumiexpr_span_t) { 0 },
                                  depth > 0 ? stack[depth - 1] : (lumiexpr_span_t) { 0 }, index, total, &pops, &out);
        depth -= pops;
        if (!ok || depth < 0 || out.high - out.low > 24) return false;
        stack[depth++] = out;
    }
    return depth == 1 && stack[0].high + 1 - stack[0].low <= 24;   /* a sum of two of its values is exact too */
}

/* What a run's instances see of `code`: SAME, LINEAR in the index (the value at t is the value at 0 plus t x the step to 1,
 * to the bit), or VARIES. `index`, `total`: the names (bits of code's) that are the instance's index and its count. LINEAR
 * needs only + - x and a minus, no two index-bearing factors, and each value a multiple of 2^low under 2^high with
 * high - low <= 24, so a float holds every step exactly. */
/* @cost O(instr) per call; instr <= 64 */
int lumiexpr_index_class(const lumiexpr_t *code, uint8_t index, uint8_t total)
{
    if (!code->valid || code->uses_tick) return LUMIEXPR_VARIES;
    bool same = true;
    for (uint8_t k = 0; k < code->n_instr; k++)
        same &= code->instr[k].op != LUMIEXPR_OP_VAR_I && !(code->instr[k].op == LUMIEXPR_OP_VAR_NAMED && (index >> code->instr[k].arg & 1u));
    if (same) return LUMIEXPR_SAME;
    return lumiexpr_is_linear(code, index, total) ? LUMIEXPR_LINEAR : LUMIEXPR_VARIES;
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
