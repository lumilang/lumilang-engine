#pragma once
/* The arithmetic-expression evaluator lumilang_expr.h describes. A part of
 * lumilang.c, after lumilang_layout.inc: an `mm` literal resolves through mm_to_px(). @req UI-42 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_expr.h"
#include "lumilang_math.h"

#define Q16_MAX (((q16_t) 1 << 62) - 1)   /* 2^46 - 2^-16, where a number is held: a sum of two never overflows int64 */

static unsigned lumiexpr_numbers_held;   /* lumilang_guard().numbers_held */

/* `value` held to +-Q16_MAX, counted when it was past, and logged at the 1st, 2nd, 4th, 8th, ... hold. */
static q16_t q16_hold(q16_t value)
{
    if ((uint64_t) value + Q16_MAX > 2 * (uint64_t) Q16_MAX) {   /* outside [-Q16_MAX, Q16_MAX], in one compare */
        unsigned held = __atomic_add_fetch(&lumiexpr_numbers_held, 1u, __ATOMIC_RELAXED);   /* a transport task folds constants too */
        if (!(held & (held - 1))) LUMILOG(W, 170, "an expression made a number past +-2^46: held there (%u so far)", held);
        return value > 0 ? Q16_MAX : -Q16_MAX;
    }
    return value;
}

/* --------------------------------------------------------- opcodes ----- */

/* Internal to this file: lumiexpr_instr_t.op is a plain uint8_t in the public
 * header so a lumiexpr_t has no dependency on this enum's definition. Grouped
 * into CONTIGUOUS ranges on purpose - lumiexpr_eval() dispatches by range,
 * not by a per-op case label, to keep its own complexity low. */
enum {
    LUMIEXPR_OP_LIT_PX = 1, LUMIEXPR_OP_LIT_MM, LUMIEXPR_OP_LIT_PCT,        /* literal range: one slot */
    LUMIEXPR_OP_LIT_WIDE_PX, LUMIEXPR_OP_LIT_WIDE_MM, LUMIEXPR_OP_LIT_WIDE_PCT,   /* two slots, past +-2^15 */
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
    uint8_t       n_names, n_lit, lit_room;   /* lit_room: the slots `lit` has */
    lumiexpr_instr_t instr[LUMIEXPR_MAX_INSTR];
    char          names[LUMIEXPR_MAX_NAMES][LUMIEXPR_NAME_LEN];
    uint16_t      code[LUMIEXPR_MAX_INSTR * sizeof(lumiexpr_instr_t) / sizeof(uint16_t) + LUMIEXPR_MAX_NAMES];   /* a template */
    lumiexpr_lit_t   lit[];   /* `lit_room` slots; a wide literal takes two */
} lumiexpr_scratch_t;

#define LUMIEXPR_LIT_FIRST 16                       /* the slots a compile starts with: the examples need 17 at most */
#define LUMIEXPR_LIT_MAX   (2 * LUMIEXPR_MAX_INSTR)    /* every instruction a wide literal */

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

/* The scratch moved to room for every literal 64 instructions can hold; `ps->out` follows it. */
static bool lumiexpr_lit_grow(lumiexpr_parser_t *ps)
{
    if (ps->out->lit_room >= LUMIEXPR_LIT_MAX) {   /* never: 64 instructions hold 128 slots at most */
        ps->err = LUMIEXPR_E_TOO_BIG;
        return false;
    }
    lumiexpr_scratch_t *bigger = lumilang_realloc(ps->out, sizeof *bigger + LUMIEXPR_LIT_MAX * sizeof(lumiexpr_lit_t));
    if (!bigger) {
        ps->err = LUMIEXPR_E_NOMEM;
        return false;
    }
    bigger->lit_room = LUMIEXPR_LIT_MAX;
    ps->out = bigger;
    return true;
}

/* A literal: one slot when it fits an int32, else two (low word first) and the op's wide twin. */
static bool lumiexpr_emit_num(lumiexpr_parser_t *ps, uint8_t op, q16_t number)
{
    unsigned slots = number == (int32_t) number ? 1u : 2u;
    if (ps->out->n_lit + slots > ps->out->lit_room && !lumiexpr_lit_grow(ps)) return false;
    lumiexpr_instr_t *ins = lumiexpr_reserve(ps);
    if (!ins) return false;
    lumiexpr_lit_t *slot = &ps->out->lit[ps->out->n_lit];
    ins->arg = ps->out->n_lit;
    if (slots == 1) {
        ins->op = op;
        slot[0] = (int32_t) number;
        ps->out->n_lit++;
    } else {
        ins->op = (uint8_t) (op + LUMIEXPR_OP_LIT_WIDE_PX - LUMIEXPR_OP_LIT_PX);
        slot[0] = (int32_t) (uint32_t) (uint64_t) number;
        slot[1] = (int32_t) (uint32_t) ((uint64_t) number >> 32);
        ps->out->n_lit += 2;
    }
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
    lumilang_decimal_t number;   /* exact, then rounded once to the grid */
    q16_t value = lumilang_decimal_parse(start, ps->p, &number) ? lumilang_decimal_q16(number) : lumilang_digits_q16(start, ps->p, Q16_MAX);
    if (value >= Q16_MAX) value = q16_hold(INT64_MAX);   /* a literal past 2^46 is held like any number, counted and logged */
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
    uint8_t n_names, n_lit; /* n_lit: the literal slots an expression of it holds */
} lumiexpr_tmpl_t;
static lumiexpr_tmpl_t *s_lumiexpr_tmpl;
static uint16_t s_lumiexpr_tmpls;

static lumiexpr_tmpl_t *lumiexpr_tmpl_of(const lumiexpr_instr_t *instr)
{
    return (lumiexpr_tmpl_t *) ((char *) instr - sizeof(lumiexpr_tmpl_t));
}

/* The template holding `code`/`bytes` (its last `n_names` 16-bit words ids it holds a reference to each), made or
 * shared; NULL when there is no memory. A shared one keeps its own references, so the caller's are dropped. */
/* @cost O(tmpls) per compile; tmpls = distinct compiled expressions live, a linked list (turntable_house 66, the most of 222 documents); bounded: the name loop runs once, on the match */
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

/* @cost O(tmpls) per release; tmpls = distinct compiled expressions live, a linked list walked from the head, only when the last reference goes (66 at most in 222 documents) */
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

/* `src` parsed into `*scratch`, which a literal may move (lumiexpr_lit_grow()): LUMIEXPR_OK, or why not. Touches nothing shared. */
/* @cost O(len) per compile; len <= 200 */
static lumiexpr_err_t lumiexpr_parse_src(const char *src, size_t len, lumiexpr_scratch_t **scratch)
{
    lumiexpr_parser_t ps = { .p = src, .end = src + len, .out = *scratch, .err = LUMIEXPR_OK };
    lumiexpr_err_t err = LUMIEXPR_OK;
    if (lumiexpr_peek(&ps) == '\0') {
        err = LUMIEXPR_E_EMPTY;
    } else if (!lumiexpr_parse_ternary(&ps)) {
        if (ps.err == LUMIEXPR_E_TOO_DEEP)
            LUMILOG(W, 109, "refusing an expression that nests more than %d deep: %.*s", LUMIEXPR_MAX_DEPTH, (int) len, src);
        err = ps.err != LUMIEXPR_OK ? ps.err : LUMIEXPR_E_SYNTAX;
    } else if (lumiexpr_peek(&ps) != '\0') {
        err = LUMIEXPR_E_SYNTAX;   /* trailing garbage */
    }
    *scratch = ps.out;
    return err;
}

/* Parses into a fixed-size scratch, then keeps the code and names in a shared template and the literals in a
 * right-sized block of this expression's own (UI-44). `out` is `memset` to all-zero on every path, so it is always
 * safe to `lumiexpr_free()` regardless of the return value; a failure holds nothing. */
/* @cost O(tmpls + names) per compile; tmpls <= 66, names <= 18 on turntable_house; bounded: xnames <= 8 takes of O(names) each */
static lumiexpr_err_t lumiexpr_compile_in(const char *src, size_t len, lumiexpr_t *out, lumiexpr_scratch_t **scratch)
{
    lumiexpr_err_t perr = lumiexpr_parse_src(src, len, scratch);
    if (perr != LUMIEXPR_OK) return perr;
    lumiexpr_scratch_t *sc = *scratch;

    /* sc->n_instr >= 1 here (LUMIEXPR_E_EMPTY returned otherwise). The template: the instructions, then the name
     * ids, so equal code compares equal byte for byte. */
    size_t instr_bytes = sc->n_instr * sizeof(lumiexpr_instr_t), bytes = instr_bytes + sc->n_names * sizeof(uint16_t);
    memcpy(sc->code, sc->instr, instr_bytes);
    uint16_t *ids = (uint16_t *) ((char *) sc->code + instr_bytes);
    uint8_t taken = 0;
    while (taken < sc->n_names && lumiexpr_name_take(sc->names[taken], &ids[taken])) taken++;
    lumiexpr_lit_t *lit = taken < sc->n_names || !sc->n_lit ? NULL : lumilang_malloc(sc->n_lit * sizeof *lit);
    lumiexpr_tmpl_t *t = taken < sc->n_names || (sc->n_lit && !lit) ? NULL : lumiexpr_tmpl_intern(sc->code, bytes, sc->n_names, sc->n_lit);
    if (!t) {
        while (taken) lumiexpr_name_drop(ids[--taken]);
        free(lit);
        return LUMIEXPR_E_NOMEM;
    }
    if (lit) memcpy(lit, sc->lit, sc->n_lit * sizeof *lit);
    out->uses_tick = sc->uses_tick;
    out->n_instr = sc->n_instr;
    out->n_names = sc->n_names;
    out->instr = (const lumiexpr_instr_t *) (t + 1);
    out->lit = lit;
    out->valid = true;
    return LUMIEXPR_OK;
}

/* The scratch is heap for the call: a compile can run at the bottom of a deep build on the LVGL task (DEV-21).
 * `out` is zeroed on every path, so it is always safe to `lumiexpr_free()`. */
/* @cost O(tmpls + names) per compile; tmpls <= 66, names <= 18 on turntable_house */
lumiexpr_err_t lumiexpr_compile(const char *src, size_t len, lumiexpr_t *out)
{
    memset(out, 0, sizeof(*out));
    lumiexpr_scratch_t *scratch = lumilang_calloc(1, sizeof *scratch + LUMIEXPR_LIT_FIRST * sizeof(lumiexpr_lit_t));
    if (!scratch) return LUMIEXPR_E_NOMEM;
    scratch->lit_room = LUMIEXPR_LIT_FIRST;
    lumiexpr_err_t err = lumiexpr_compile_in(src, len, out, &scratch);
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
    return !n || !memcmp(a->lit, b->lit, n * sizeof *a->lit);
}

/* `e`'s literals moved into `room` (lumiexpr_n_lit() slots in its owner's own block), which lumiexpr_free() then leaves:
 * one block fewer an expression. */
static void lumiexpr_lit_inline(lumiexpr_t *e, lumiexpr_lit_t *room)
{
    unsigned n = lumiexpr_n_lit(e);
    if (!n || e->lit_inline) return;
    memcpy(room, e->lit, n * sizeof *room);
    free((void *) e->lit);
    e->lit = room;
    e->lit_inline = true;
}

/* @cost O(tmpls) per free; tmpls <= 66 on turntable_house */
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

/* ---------------------------------------------------------- evaluating ---
 *
 * One instruction, one stack effect, dispatched by the CONTIGUOUS opcode ranges the enum above declares into small
 * per-arity helpers (lumilang_expr_num.inc), so no one function's complexity scales with the operator count. */

/* What 100% is: 1 (a plain fraction), except while a `width`/`height`
 * expression is read against its parent's content box. @req UI-55 */
static int32_t s_lumiexpr_pct_full = 1;

/* `value` on the Q16 grid, rounded once from its bits (no float arithmetic: a soft-float core pays none); NaN is 0,
 * past +-2^46 held. */
static q16_t q16_of_double(double value)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    int exponent = (int) (bits >> 52 & 0x7FFu) - 1023;
    bool negative = bits >> 63;
    if (exponent >= 46) return exponent == 1024 && (bits << 12) ? 0 : q16_hold(negative ? INT64_MIN : INT64_MAX);
    if (exponent < -18) return 0;   /* under half a step */
    uint64_t mantissa = (bits & 0xFFFFFFFFFFFFFull) | 1ull << 52, raw;
    int shift = 36 - exponent;   /* raw = mantissa x 2^-shift, shift in [-9, 54] */
    if (shift <= 0) {
        raw = mantissa << -shift;
    } else {
        uint64_t half = (uint64_t) 1 << (shift - 1), rest = mantissa & ((half << 1) - 1);
        raw = mantissa >> shift;
        raw += rest > half || (rest == half && (raw & 1));
    }
    return negative ? -(q16_t) raw : (q16_t) raw;
}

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
    if (op <= LUMIEXPR_OP_LIT_WIDE_PCT) return LUMIEXPR_KIND_LIT;
    if (op <= LUMIEXPR_OP_VAR_TICK) return LUMIEXPR_KIND_VAR;
    if (op == LUMIEXPR_OP_VAR_NAMED) return LUMIEXPR_KIND_NAMED;
    if (op <= LUMIEXPR_OP_WRAP) return LUMIEXPR_KIND_BINOP;
    if (op <= LUMIEXPR_OP_RAND) return LUMIEXPR_KIND_UNOP;
    if (op == LUMIEXPR_OP_TERNARY) return LUMIEXPR_KIND_TERNARY;
    return (op == LUMIEXPR_OP_CLAMP) ? LUMIEXPR_KIND_CLAMP : LUMIEXPR_KIND_MAP;
}

static uint32_t s_fx_trig_runs;   /* test-only: trig results computed, lumilang_expr_debug_trig_runs() */
uint32_t lumilang_expr_debug_trig_runs(void) { return s_fx_trig_runs; }

#include "lumilang_expr_num.inc"

/* `e`'s names read into `named`, each once however often it is named. */
/* @cost O(xnames) per eval; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
LUMIV_INLINE void lumiexpr_read_names_in(const lumiexpr_t *e, lumiexpr_lookup_fn lookup, void *user, q16_t *named)
{
    for (uint8_t k = 0; k < e->n_names; k++) named[k] = q16_of_double(lumiexpr_named_value(e, k, lookup, user));
}

/* The outermost evaluation's: it holds the keys read (s_xr), so each state key is read once. Out of line, so a
 * nested one's frame does not carry them. @req UI-58 */
/* @cost O(xnames) per eval; xnames <= 8 (LUMIEXPR_MAX_NAMES) */
static __attribute__((noinline)) void lumiexpr_read_names_outer(const lumiexpr_t *e, lumiexpr_lookup_fn lookup, void *user,
                                                             q16_t *named)
{
    lumis_xr_t xr;
    xr.n = xr.used = 0;
    s_xr = &xr;
    lumiexpr_read_names_in(e, lookup, user, named);
    s_xr = NULL;
}

/* `e` evaluated: a Q16 number, the same on every target. */
/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
static q16_t lumiexpr_evaluate_q16(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick, lumiexpr_lookup_fn lookup,
                           void *user)
{
    if (!e || !e->valid) return 0;
    q16_t named[LUMIEXPR_MAX_NAMES];
    if (e->n_names && !s_xr) lumiexpr_read_names_outer(e, lookup, user, named);
    else lumiexpr_read_names_in(e, lookup, user, named);
    return lumiexpr_run(e, i, total, tick, named);
}

/* @cost O(instr) per eval; instr <= 64 */
double lumiexpr_eval(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick,
                  lumiexpr_lookup_fn lookup, void *user)
{
    return q16_to_double(lumiexpr_evaluate_q16(e, i, total, tick, lookup, user));
}

/* `raw` as the float a line's point keeps: rounded once. */
static lumiexpr_num_t lumiexpr_number_of_raw(q16_t raw)
{
#if defined(__riscv) && !defined(__riscv_flen)   /* no FPU (c3) */
    return q16_to_float(raw);
#else   /* an int32 converts in one FPU instruction; the scale is exact, a power of two */
    return (raw == (int32_t) raw ? (lumiexpr_num_t) (int32_t) raw : (lumiexpr_num_t) raw) * (1.0f / Q16_ONE);
#endif
}

/* @cost O(instr) per eval; instr <= 64 */
lumiexpr_num_t lumiexpr_eval_num(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick,
                           lumiexpr_lookup_fn lookup, void *user)
{
    return lumiexpr_number_of_raw(lumiexpr_evaluate_q16(e, i, total, tick, lookup, user));
}

/* @cost O(xnames + instr) per eval; xnames <= 8, instr <= 64 */
double lumiexpr_evaluate_named(const lumiexpr_t *code, int32_t index, int32_t total, uint32_t tick, const double *named)
{
    if (!code || !code->valid) return 0.0;
    q16_t held[LUMIEXPR_MAX_NAMES];
    for (uint8_t at = 0; at < code->n_names; at++) held[at] = q16_of_double(named[at]);
    return q16_to_double(lumiexpr_run(code, index, total, tick, held));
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
        case LUMIEXPR_KIND_LIT:   if (op != LUMIEXPR_OP_LIT_PX && op != LUMIEXPR_OP_LIT_WIDE_PX) return false; break;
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

/* The span a literal holds: its Q16 bits' lowest and highest set bit. */
static bool lumiexpr_span_lit(lumiexpr_lit_t lit, lumiexpr_span_t *out)
{
    uint32_t magnitude = lit < 0 ? 0u - (uint32_t) lit : (uint32_t) lit;
    *out = (lumiexpr_span_t) { 0, 0, false };   /* a zero */
    if (!magnitude) return true;
    *out = (lumiexpr_span_t) { (int8_t) (__builtin_ctz(magnitude) - 16), (int8_t) (32 - __builtin_clz(magnitude) - 16), false };
    return true;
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
        if (!ok || depth < 0 || out.high - out.low > 24 || out.low < -16 || out.high > 45) return false;   /* Q16 holds no finer, 2^46 clamps */
        stack[depth++] = out;
    }
    return depth == 1 && stack[0].high + 1 - stack[0].low <= 24;   /* a sum of two of its values is exact too */
}

/* What a run's instances see of `code`: SAME, LINEAR in the index (the value at t is the value at 0 plus t x the step to 1,
 * to the bit), or VARIES. `index`, `total`: the names (bits of code's) that are the instance's index and its count. LINEAR
 * needs only + - x and a minus, no two index-bearing factors, and each value a multiple of 2^low under 2^high with
 * high - low <= 24, so a float holds every step exactly, low >= -16 and high <= 45, so Q16 does too. */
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
    lumiexpr_scratch_t *sc = calloc(1, sizeof *sc + LUMIEXPR_LIT_MAX * sizeof(lumiexpr_lit_t));   /* heap, as lumiexpr_compile()'s, whole: it never moves */
    if (sc) sc->lit_room = LUMIEXPR_LIT_MAX;
    bool is = sc && lumiexpr_parse_src(src, len, &sc) == LUMIEXPR_OK && !sc->n_names;
    lumiexpr_t e = { .valid = true, .uses_tick = is && sc->uses_tick, .lit_inline = true, .n_instr = is ? sc->n_instr : 0,
                  .instr = is ? sc->instr : NULL, .lit = is ? sc->lit : NULL };   /* the scratch's own: no template, no name */
    if ((is = is && lumiexpr_is_const(&e))) *v = (double) lumiexpr_run(&e, 0, 0, 0, NULL) * (1.0 / Q16_ONE);   /* any task: no shared state */
    free(sc);
    return is;
}
