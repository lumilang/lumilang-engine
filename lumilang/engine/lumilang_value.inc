#pragma once
/* The value language (FMT-29), its one evaluator: a value string (text outside braces, an expression in each) or a
 * bare expression, compiled once to a byte program [reads g.uptime | key count][code][key ids, 2 B each] and run
 * with a typed result, a float or a text; keys interned once for every program. Before lumilang_scope.inc, whose
 * lookup fills the key memo `s_xr`. @req UI-42 @req FMT-29 @lumilang-cap inline_values */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_math.h"

#define VALUE_PROGRAM_MAX 255   /* program bytes; a longer one is refused (shown as written) */
#define VALUE_STACK       48    /* a 20-way pick chain */
#define VALUE_TEXTS       12    /* texts one evaluation names */
#define VALUE_NEST_MAX    4     /* quoted templates inside expressions, nested */
#define VALUE_KEY_LENGTH  64    /* a key a value reads, NUL included: a state key as Home Assistant names one */
#define VALUE_DEPTH_MAX   8     /* parentheses, call arguments and pick middles; each a compiler frame (DEV-21) */
#define VALUE_TAG         0x7FC00000u            /* a quiet NaN, which no operator makes: VALUE_TAG+k is text k */
#define VALUE_ABSENT      (VALUE_TAG + 15u)      /* a key the state lacks */
#define VALUE_TEXT_INDEX(v) ((v) & 15u)
#define VALUE_PAD_MAX     16    /* pad()'s digits: the whole part is 5 at most */
/* g.uptime wraps here, 4 h 12 min: a multiple of 30000, 1440 and 7000 below 2^24, so every millisecond is exact in a float */
#define UPTIME_WRAP_MS    15120000u
_Static_assert(15 > VALUE_TEXTS, "the texts' tags sit under VALUE_ABSENT");   /* not `<`: lizard reads it as a template */
_Static_assert((VALUE_TAG & 0x7F800000u) == 0x7F800000u && (VALUE_TAG & 0x007FFFF0u), "a tag is a NaN: value_run() finds one in the result of + - x / alone");
#define UNIT_MM      1u
#define UNIT_PERCENT 2u
static uint8_t s_units_read;   /* what a read met: a size reads its % part apart (UI-55), an `at` refuses either (UI-139) */

/* The opcodes, in ranges the evaluator dispatches on: OP_NUMBER + n is a literal, the top n bytes of its float. */
enum {
    OP_NUMBER = 0, OP_KEY = 5, OP_INDEX, OP_TOTAL, OP_UPTIME, OP_MM, OP_PERCENT, OP_PICK,
    OP_OR, OP_AND, OP_EQUAL, OP_UNEQUAL,
    OP_LESS, OP_GREATER, OP_LESS_EQUAL, OP_GREATER_EQUAL, OP_ADD, OP_SUBTRACT, OP_MULTIPLY, OP_DIVIDE, OP_REMAINDER,
    OP_MIN, OP_MAX, OP_POWER, OP_ATAN2, OP_HYPOT, OP_WRAP,   /* value_binary() */
    OP_FIXED, OP_PAD,
    OP_NEGATE, OP_COS, OP_SIN, OP_TAN, OP_ASIN, OP_ACOS, OP_FLOOR, OP_CEIL, OP_ROUND, OP_ABS, OP_SQRT, OP_SIGN,
    OP_LOG10, OP_RAND,                                       /* number_function(), past OP_NEGATE */
    OP_CLAMP, OP_MIX, OP_RAMP, OP_MAP, OP_RUN, OP_PUT, OP_BEGIN, OP_END, OP_NOT, OP_HAS,
};
_Static_assert(OP_KEY == OP_NUMBER + 5, "a literal is OP_NUMBER + n with at most 4 bytes after it");

/* The bits of literal OP_NUMBER + `bytes`: its float's top bytes at `at`, highest first. */
LUMIV_INLINE uint32_t value_literal_bits(const uint8_t *at, uint8_t bytes)
{
    uint32_t bits = 0;
    switch (bytes) {
    case 4: bits |= (uint32_t) at[3];        /* fall through */
    case 3: bits |= (uint32_t) at[2] << 8;   /* fall through */
    case 2: bits |= (uint32_t) at[1] << 16;  /* fall through */
    case 1: bits |= (uint32_t) at[0] << 24;  /* fall through */
    default: break;
    }
    return bits;
}

/* How many of `bits`' top bytes a literal keeps: its zero low ones are dropped. */
static unsigned value_literal_size(uint32_t bits) { return bits ? 4u - (unsigned) __builtin_ctz(bits) / 8u : 0u; }

LUMILANG_HOT_BEGIN
#include "lumilang_value_number.inc"
LUMILANG_HOT_END

/* ------------------------------------------------------------------ keys */

/* Every key a compiled program reads, once, refcounted by the programs naming it: an id is 16 bits where a key was
 * its text in every program. A key is its own block, so its pointer holds while a lookup runs. Programs and the pool
 * outlive documents (a sheet over a screen), so a key is the table's, never a document's text. */
typedef struct { uint16_t refs; uint8_t length; char text[]; } value_key_t;   /* text: length + 1 bytes */
/* By id; NULL a free id. In LVGL's pool: the table outlives screens, and grown on the heap it would lie among their blocks
 * and split the room they give back. */
static value_key_t **s_value_keys;
static uint16_t s_value_key_room, s_value_keys_live;
static uint16_t s_value_key_frees;   /* keys freed so far: a memo naming a key by its pointer is stale once it moves */

static value_key_t *value_key_at(uint16_t id) { return s_value_keys[id]; }

/* The id of `key` (`length` bytes), one reference taken; false with no memory. */
/* @cost O(keys) per compile; keys = distinct keys live (turntable 18) */
static bool value_key_take(const char *key, unsigned length, uint16_t *id)
{
    uint16_t free_id = s_value_key_room;
    for (uint16_t at = 0; at < s_value_key_room; at++) {
        value_key_t *held = s_value_keys[at];
        if (!held) { if (free_id == s_value_key_room) free_id = at; continue; }
        if (held->length != length || memcmp(held->text, key, length)) continue;
        if (held->refs == UINT16_MAX) return false;
        held->refs++;
        *id = at;
        return true;
    }
    if (free_id == s_value_key_room) {   /* no free id: the table doubles, from one */
        unsigned room = s_value_key_room ? s_value_key_room * 2u : 1u;
        if (room > UINT16_MAX) return false;
        value_key_t **table = lv_realloc(s_value_keys, room * sizeof *table);
        if (!table) {
            memory_refused(room * sizeof *table);
            return false;
        }
        memset(table + s_value_key_room, 0, (room - s_value_key_room) * sizeof *table);
        s_value_keys = table;
        s_value_key_room = (uint16_t) room;
    }
    value_key_t *made = lumilang_malloc(offsetof(value_key_t, text) + length + 1u);
    if (!made) {
        if (!s_value_keys_live) { lv_free(s_value_keys); s_value_keys = NULL; s_value_key_room = 0; }   /* holds nothing */
        return false;
    }
    made->refs = 1;
    made->length = (uint8_t) length;
    memcpy(made->text, key, length);
    made->text[length] = '\0';
    s_value_keys[free_id] = made;
    s_value_keys_live++;
    *id = free_id;
    return true;
}

static bool value_key_hold(uint16_t id)
{
    if (s_value_keys[id]->refs == UINT16_MAX) return false;
    s_value_keys[id]->refs++;
    return true;
}

/* One reference dropped; a key goes with its last, the table with the last key. */
static void value_key_drop(uint16_t id)
{
    if (--s_value_keys[id]->refs) return;
    free(s_value_keys[id]);
    s_value_keys[id] = NULL;
    s_value_key_frees++;
    if (--s_value_keys_live) return;
    lv_free(s_value_keys);
    s_value_keys = NULL;
    s_value_key_room = 0;
}

typedef enum { VALUE_OK, VALUE_EMPTY, VALUE_REFUSED, VALUE_NO_MEMORY } value_status_t;

/* The code's end: where its key ids start. */
static unsigned value_code_end(const value_code_t *code) { return code->size - 2u * value_code_names(code); }

/* Key `k`'s id in the shared table: equal keys, equal ids. */
static uint16_t value_key_id(const value_code_t *code, unsigned k)
{
    const uint8_t *at = code->program + value_code_end(code) + 2u * k;
    return (uint16_t) (at[0] | at[1] << 8);
}

/* Key `k` of `code` (< value_code_names()), NUL-terminated, and its length; the pointer stays put while any program names it. */
static const char *value_key(const value_code_t *code, unsigned k, unsigned *length)
{
    const value_key_t *key = value_key_at(value_key_id(code, k));
    if (length) *length = key->length;
    return key->text;
}

/* ------------------------------------------------------------------ compile */

typedef struct value_compiler {
    const char *at, *end;
    uint8_t *out;
    uint8_t size, stack, stack_most, texts, depth, nest, keys, flags;
    bool dry;    /* a check only: keys are counted, not interned */
    bool line;   /* a line's point: `N%`, `Nmm`, `Nvw`, `Nvh` read N x the name the line resolves (lumilang_line_expr.inc) */
    uint16_t ids[VALUE_KEYS];
    uint32_t literal;   /* the bits of the last literal written */
    bool (*expression)(struct value_compiler *c);   /* compile_pick(), passed in: the descent recurses with no forward declaration */
} value_compiler_t;

static bool compile_emit(value_compiler_t *c, uint8_t op, int effect)
{
    if (c->size >= VALUE_PROGRAM_MAX) return false;
    c->out[c->size++] = op;
    c->stack = (uint8_t) (c->stack + effect);
    if (c->stack > c->stack_most) c->stack_most = c->stack;
    return c->stack_most <= VALUE_STACK;
}

/* A run of text, copied into the program: it never points into the source. */
/* @cost O(len) per run; len <= 255 */
static bool compile_run(value_compiler_t *c, const char *text, unsigned length)
{
    bool ok = compile_emit(c, OP_RUN, 0) && compile_emit(c, (uint8_t) length, 0);
    while (ok && length--) ok = compile_emit(c, (uint8_t) *text++, 0);
    return ok;
}

/* @cost O(len) per peek; len <= 255 */
static char compile_peek(value_compiler_t *c)
{
    while (c->at < c->end && *c->at == ' ') c->at++;
    return c->at < c->end ? *c->at : 0;
}
static bool is_digit(char ch) { return ch >= '0' && ch <= '9'; }
static bool is_letter(char ch) { return ((ch | 32) >= 'a' && (ch | 32) <= 'z') || ch == '_'; }
/* A key's end in a value's text: letters, digits, `_`, and a `.` before a letter (a component's scoped key, UI-58). */
/* @cost O(len) per call; len <= 255 (a value's text) */
static const char *value_name_end(const char *at, const char *end)
{
    while (at < end && (is_letter(*at) || is_digit(*at) || (*at == '.' && at + 1 < end && is_letter(at[1])))) at++;
    return at;
}
static bool compile_suffix(value_compiler_t *c, const char *word, unsigned length)
{
    if ((unsigned) (c->end - c->at) < length || memcmp(c->at, word, length)) return false;
    c->at += length;
    return true;
}

/* Runs and braces up to `stop` (0: the end of the value, ': a quoted template). */
/* @cost O(len) per template; len <= 255; bounded: the compile reads each of at most 255 bytes once */
static bool compile_template(value_compiler_t *c, char stop)
{
    if (++c->nest > VALUE_NEST_MAX + 1) return false;
    unsigned start = c->size, parts = 0;
    if (!compile_emit(c, OP_BEGIN, 0)) return false;
    while (c->at < c->end && *c->at != stop) {
        const char *from = c->at;
        if (*from == '{') {
            c->at++;
            if (!c->expression(c) || compile_peek(c) != '}' || !compile_emit(c, OP_PUT, -1)) return false;
            c->at++;
            parts++;
            continue;
        }
        if (*from == '\\' && from + 1 < c->end) from = ++c->at;
        do c->at++; while (c->at < c->end && *c->at != '{' && *c->at != '\\' && *c->at != stop);
        if (!compile_run(c, from, (unsigned) (c->at - from))) return false;
        parts += 2;
    }
    c->nest--;
    if (parts == 1) {   /* exactly one brace: its own value, typed */
        memmove(c->out + start, c->out + start + 1, c->size - start - 2);
        c->size = (uint8_t) (c->size - 2);
        c->stack++;
        return true;
    }
    return ++c->texts <= VALUE_TEXTS && compile_emit(c, OP_END, 1);
}

/* The key's interned id (one reference per program), read once per program. */
/* @cost O(len) per key; len <= VALUE_KEY_LENGTH (64); bounded: keys <= VALUE_KEYS (8) */
static bool compile_key(value_compiler_t *c, const char *name, unsigned length)
{
    uint16_t id = 0;
    unsigned k = 0;
    if (length >= VALUE_KEY_LENGTH) return false;
    if (!c->dry) {
        if (!value_key_take(name, length, &id)) return false;
        while (k < c->keys && c->ids[k] != id) k++;
        if (k < c->keys) value_key_drop(id);   /* held once a program */
    } else {
        k = c->keys;
    }
    if (k == c->keys) {
        if (k >= VALUE_KEYS || ++c->texts > VALUE_TEXTS) { if (!c->dry) value_key_drop(id); return false; }
        c->ids[c->keys++] = id;
    }
    return compile_emit(c, OP_KEY, 1) && compile_emit(c, (uint8_t) k, 0);
}

/* A literal's units: the op a value compiles (0 none, OP_RUN a line's only), and the name a line's point reads N times. */
typedef struct { char suffix[4], name[4]; uint8_t operation, length; } value_unit_t;   /* `length` of the suffix: strlen()'s count moved with its address */
#define VALUE_UNIT(suffix, name, operation) { suffix, name, operation, sizeof suffix - 1 }
static const value_unit_t VALUE_UNITS[] = {
    VALUE_UNIT("mm", "mm", OP_MM), VALUE_UNIT("%", "pct", OP_PERCENT), VALUE_UNIT("px", "px", 0), VALUE_UNIT("deg", "", 0),
    VALUE_UNIT("vw", "vw", OP_RUN), VALUE_UNIT("vh", "vh", OP_RUN),
};

/* A literal's unit: its op, or in a line's point N x the name the line reads; false for a letter after the number. */
/* @cost O(units) per literal; units = 6; bounded: a unit reads one key (compile_key) */
static bool compile_unit(value_compiler_t *c)
{
    for (const value_unit_t *unit = VALUE_UNITS; unit < VALUE_UNITS + sizeof VALUE_UNITS / sizeof *VALUE_UNITS; unit++) {
        if ((unit->operation == OP_RUN && !c->line) || !compile_suffix(c, unit->suffix, unit->length)) continue;
        if (c->line && *unit->name) return compile_key(c, unit->name, (unsigned) strlen(unit->name)) && compile_emit(c, OP_MULTIPLY, -1);
        return !unit->operation || c->line || compile_emit(c, unit->operation, 0);
    }
    return !(c->at < c->end && is_letter(*c->at));
}

/* The literal `bits`: its opcode and the bytes it keeps. */
/* @cost O(1) per literal; bounded: at most four bytes */
static bool compile_literal(value_compiler_t *c, uint32_t bits)
{
    unsigned bytes = value_literal_size(bits);
    c->literal = bits;
    bool ok = compile_emit(c, (uint8_t) (OP_NUMBER + bytes), 1);
    for (unsigned k = 0; ok && k < bytes; k++) ok = compile_emit(c, (uint8_t) (bits >> (24 - 8 * k)), 0);
    return ok;
}

/* A literal, rounded once to its float (number_of_text(): Clinger's one division when it fits), and its unit; the
 * float's zero low bytes are not kept. */
/* @cost O(len) per number; len <= 255 */
static bool compile_number(value_compiler_t *c)
{
    const char *from = c->at;
    while (c->at < c->end && is_digit(*c->at)) c->at++;
    if (c->at < c->end && *c->at == '.') {
        if (++c->at >= c->end || !is_digit(*c->at)) return false;   /* "5." */
        while (c->at < c->end && is_digit(*c->at)) c->at++;
    }
    return compile_literal(c, float_bits(number_of_text(from, (unsigned) (c->at - from)))) && compile_unit(c);
}

/* `name`'s index among the space-ended `words`, or -1. Byte by byte: strchr()'s instruction count moves with the table's address. */
/* @cost O(bytes) per call; bytes = the table's, words <= 24; bounded: both inner loops move the cursor the outer loop reads */
static int word_index(const char *words, const char *name, unsigned length)
{
    for (int index = 0; *words; index++) {
        unsigned at = 0;
        while (at < length && *words != ' ' && *words == name[at]) words++, at++;
        if (at == length && *words == ' ') return index;
        while (*words && *words != ' ') words++;
        if (*words) words++;
    }
    return -1;
}

/* `#rrggbb` as the number 0xRRGGBB, which a float holds exactly; the cursor is on the `#`. */
/* @cost O(len) per literal; len <= 255 */
static bool compile_color(value_compiler_t *c)
{
#if LUMILANG_COLOR_VALUES
    unsigned color, digits = lumilang_hex_digits(c->at + 1, (unsigned) (c->end - c->at) - 1, &color);
    c->at += 1 + digits;   /* a letter after them is refused as any text after a value is */
    return digits == 6 && compile_literal(c, float_bits((float) color));
#else
    (void) c;
    return s_part_left_out = "color-values", false;   /* the part is left out @req UI-208 */
#endif
}

/* One argument of `ramp()`: a stop written as a number is at or past `*last_stop`, the stop before when that one was
 * written as a number too. */
/* @cost O(len) per argument; as compile_pick */
static bool compile_ramp_argument(value_compiler_t *c, unsigned argument, uint32_t *last_stop)
{
    unsigned start = c->size;
    bool written = (argument & 1u) && is_digit((char) compile_peek(c));
    if (!c->expression(c)) return false;
    if (!(argument & 1u)) return true;
    bool literal = written && c->size == start + 1u + value_literal_size(c->literal);
    if (literal && c->literal < *last_stop) return false;   /* stops written as numbers fall: no sign is written, so their bits order as they do */
    *last_stop = literal ? c->literal : 0;
    return true;
}

/* @cost O(len) per call; len <= 255; bounded: the compile reads each of at most 255 bytes once */
static bool compile_call(value_compiler_t *c, const char *name, unsigned length)
{
    static const char FUNCTION_NAMES[] =
        "cos sin tan asin acos floor ceil round abs sqrt sign log10 rand min max pow atan2 hypot wrap clamp map fixed pad mix ramp ";
    static const uint8_t FUNCTION_OPS[] = {
        OP_COS, OP_SIN, OP_TAN, OP_ASIN, OP_ACOS, OP_FLOOR, OP_CEIL, OP_ROUND, OP_ABS, OP_SQRT, OP_SIGN, OP_LOG10, OP_RAND,
        OP_MIN, OP_MAX, OP_POWER, OP_ATAN2, OP_HYPOT, OP_WRAP, OP_CLAMP, OP_MAP, OP_FIXED, OP_PAD, OP_MIX, OP_RAMP,
    };
    int index = word_index(FUNCTION_NAMES, name, length);
    if (index < 0) return false;
    uint8_t op = FUNCTION_OPS[index];
#if !LUMILANG_MATH   /* the part is left out @req UI-208 */
    if ((op >= OP_COS && op <= OP_ACOS) || op == OP_SQRT || op == OP_LOG10 || (op >= OP_POWER && op <= OP_HYPOT)) return s_part_left_out = "math", false;
#endif
#if !LUMILANG_COLOR_VALUES
    if (op == OP_MIX || op == OP_RAMP) return s_part_left_out = "color-values", false;
#endif
    unsigned arguments = op == OP_MAP ? 5 : op >= OP_CLAMP ? 3 : op >= OP_NEGATE ? 1 : 2;
    uint32_t last_stop = 0;   /* the bits of the stop before, when written as a number */
    c->at++;
    for (unsigned argument = 0; argument < arguments; argument++) {
        if (argument && compile_peek(c) != ',') return false;
        if (argument) c->at++;
        if (op == OP_RAMP ? !compile_ramp_argument(c, argument, &last_stop) : !c->expression(c)) return false;
        if (op == OP_RAMP && argument + 1 == arguments && compile_peek(c) == ',') arguments += 2;   /* one more stop: where it is, its colour */
    }
    if (compile_peek(c) != ')') return false;
    c->at++;
    return compile_emit(c, op, 1 - (int) arguments) && (op != OP_RAMP || compile_emit(c, (uint8_t) (arguments / 2), 0));
}

/* @cost O(len) per primary; len <= 255; bounded: the compile reads each of at most 255 bytes once */
static bool compile_primary(value_compiler_t *c)
{
    char ch = compile_peek(c);
    const char *from = c->at;
    if (ch == '(' || ch == '\'') {   /* a quoted string is a template */
        c->at++;
        if (ch == '(' ? !c->expression(c) || compile_peek(c) != ')' : !compile_template(c, '\'') || c->at >= c->end) return false;
        c->at++;
        return true;
    }
    if (is_digit(ch)) return compile_number(c);
    if (ch == '#') return compile_color(c);
    if (!is_letter(ch) && ch != '/' && ch != '.') return false;
    for (c->at++; c->at < c->end && (is_letter(*c->at) || is_digit(*c->at) || *c->at == '.'); c->at++) {}
    unsigned length = (unsigned) (c->at - from);
    int word = word_index("i total g.uptime has ", from, length);   /* OP_INDEX, OP_TOTAL, OP_UPTIME, then has() */
    if (word == 3 && compile_peek(c) == '(') {   /* has(key): the key is in the state */
        c->at++;
        unsigned start = c->size;   /* the primary must be one key read: OP_KEY and its index, nothing else */
        if (!compile_primary(c) || c->size != start + 2 || c->out[start] != OP_KEY || compile_peek(c) != ')') return false;
        c->at++;
        return compile_emit(c, OP_HAS, 0);
    }
    if (compile_peek(c) == '(') return compile_call(c, from, length);
    if (word == 2) c->flags |= 0x80;   /* reads the clock */
    return word >= 0 && word < 3 ? compile_emit(c, (uint8_t) (OP_INDEX + word), 1) : compile_key(c, from, length);
}

/* `-`, `+` and `!` before a primary, applied nearest first. */
/* @cost O(len) per operand; len <= 255; bounded: the compile reads each of at most 255 bytes once */
static bool compile_unary(value_compiler_t *c)
{
    uint8_t prefix[16], count = 0;
    for (char ch; (ch = compile_peek(c)) == '-' || ch == '+' || (ch == '!' && (c->at + 1 >= c->end || c->at[1] != '=')); c->at++) {
        if (ch == '+') continue;
        if (ch == '-' && count && prefix[count - 1] == OP_NEGATE) { count--; continue; }   /* two minuses cancel */
        if (count >= sizeof prefix) return false;
        prefix[count++] = ch == '-' ? OP_NEGATE : OP_NOT;
    }
    if (!compile_primary(c)) return false;
    while (count) if (!compile_emit(c, prefix[--count], 0)) return false;
    return true;
}

/* @cost O(len) per operand; len <= 255; bounded: the compile reads each of at most 255 bytes once */
static bool compile_binary(value_compiler_t *c)
{
    static const uint8_t INFIX[] = {
        '<', '=', OP_LESS_EQUAL, '>', '=', OP_GREATER_EQUAL, '=', '=', OP_EQUAL, '!', '=', OP_UNEQUAL, '|', '|', OP_OR,
        '&', '&', OP_AND, '*', 0, OP_MULTIPLY, '/', 0, OP_DIVIDE, '%', 0, OP_REMAINDER, '+', 0, OP_ADD, '-', 0, OP_SUBTRACT,
        '<', 0, OP_LESS, '>', 0, OP_GREATER,
    };
    static const uint8_t PRECEDENCE[] = { 1, 2, 3, 3, 4, 4, 4, 4, 5, 5, 6, 6, 6 };   /* OP_OR .. OP_REMAINDER */
    uint8_t waiting[6], count = 0;
    if (!compile_unary(c)) return false;
    for (;;) {
        compile_peek(c);
        uint8_t op = 0;
        for (const uint8_t *row = INFIX; row < INFIX + sizeof INFIX; row += 3)
            if (c->at < c->end && *c->at == row[0] && (!row[1] || (c->at + 1 < c->end && c->at[1] == row[1]))) {
                op = row[2];
                c->at += 1 + !!row[1];
                break;
            }
        while (count && (!op || PRECEDENCE[waiting[count - 1] - OP_OR] >= PRECEDENCE[op - OP_OR]))
            if (!compile_emit(c, waiting[--count], -1)) return false;
        if (!op) return true;
        if (count >= sizeof waiting) return false;
        waiting[count++] = op;
        if (!compile_unary(c)) return false;
    }
}

/* @cost O(len) per expression; len <= 255; bounded: the compile reads each of at most 255 bytes once */
static bool compile_pick(value_compiler_t *c)
{
    if (++c->depth > VALUE_DEPTH_MAX || !compile_binary(c)) return false;
    unsigned pending = 0;
    while (compile_peek(c) == '?') {
        c->at++;
        if (!compile_pick(c) || compile_peek(c) != ':') return false;
        c->at++;
        if (!compile_binary(c)) return false;
        pending++;
    }
    while (pending--) if (!compile_emit(c, OP_PICK, -2)) return false;
    c->depth--;
    return true;
}

/* `text` compiled into `out` (VALUE_PROGRAM_MAX + 1 bytes): its length, or -1 refused. `dry`: a check that interns
 * nothing, any task may run it. `bare`: `text` is one expression, the inside of a brace. `line`: a line's units. */
/* @cost O(len) per compile; len <= 255; bounded: the compile reads each of at most 255 bytes once */
static int compile_program(const char *text, unsigned length, uint8_t *out, bool dry, bool bare, bool line)
{
    if (length > VALUE_PROGRAM_MAX) return -1;
    value_compiler_t c = { .at = text, .end = text + length, .out = out, .size = 1, .dry = dry, .line = line, .expression = compile_pick };
    bool ok = bare ? compile_pick(&c) && !compile_peek(&c) : compile_template(&c, 0);
    for (unsigned k = 0; ok && k < c.keys; k++) ok = compile_emit(&c, (uint8_t) c.ids[k], 0) && compile_emit(&c, (uint8_t) (c.ids[k] >> 8), 0);
    out[0] = (uint8_t) (c.flags | c.keys);
    if (ok) return c.size;
    if (!dry) for (unsigned k = 0; k < c.keys; k++) value_key_drop(c.ids[k]);
    return -1;
}

/* Whether `text` holds nothing but blanks: no program. */
/* @cost O(len) per compile; len <= 255; stops at the first letter that is not a blank */
static bool value_blank(const char *text, size_t length)
{
    size_t blank = 0;
    while (text && blank < length && text[blank] == ' ') blank++;
    return !text || blank == length;
}

/* `text` compiled into `out`, whose program has room for VALUE_PROGRAM_MAX + 1 bytes: a bare expression (`bare`: a kept
 * `expr`), else a value string; `line`: a line's point, its units read. A failure leaves an empty program. */
/* @cost O(len + keys) per compile; len <= 255; bounded: a program is at most VALUE_PROGRAM_MAX (255) bytes */
static value_status_t value_compile_in(const char *text, size_t length, value_code_t *out, bool line, bool bare)
{
    out->size = out->program[0] = 0;
    if (value_blank(text, length)) return VALUE_EMPTY;
    int size = compile_program(text, (unsigned) length, out->program, false, bare, line);
    if (size <= 0) {   /* a check that interns nothing tells a refused text from a key the table had no room for */
        bool sound = compile_program(text, (unsigned) length, out->program, true, bare, line) > 0;
        out->program[0] = 0;
        return sound ? VALUE_NO_MEMORY : VALUE_REFUSED;
    }
    out->size = (uint8_t) size;
    return VALUE_OK;
}

/* value_compile_in() into a block of its own, cut to the program; a text with no brace is a bare expression. NULL, with why
 * in `*status`, for a text that gives none. */
/* @cost O(len + keys) per compile; as value_compile_in, made once */
static value_code_t *value_compile(const char *text, size_t length, bool line, value_status_t *status)
{
    value_code_t *code = value_blank(text, length) ? NULL : lumilang_malloc(sizeof *code + VALUE_PROGRAM_MAX + 1u);   /* on the heap, not the asking task's stack (DEV-21) */
    *status = !code ? (value_blank(text, length) ? VALUE_EMPTY : VALUE_NO_MEMORY) : value_compile_in(text, length, code, line, !memchr(text, '{', length));
    if (*status != VALUE_OK) {
        free(code);
        return NULL;
    }
    value_code_t *own = lumilang_trim(code, sizeof *code + code->size);   /* cut to the program */
    return own ? own : code;
}

/* `code`'s key references dropped, as it goes. */
/* @cost O(keys) per program; keys <= VALUE_KEYS (8) */
static void value_keys_drop(const value_code_t *code)
{
    for (unsigned k = 0; k < value_code_names(code); k++) value_key_drop(value_key_id(code, k));
}

/* A value_compile() block freed; NULL is none. */
/* @cost O(keys) per program; as value_keys_drop */
static void value_free(value_code_t *code)
{
    if (!code) return;
    value_keys_drop(code);
    free(code);
}

int lumilang_value_debug_keys_live(void)
{
    return s_value_keys_live;
}

/* ------------------------------------------------------------------ what a program holds */

/* The op after the one at `pc`: a number's bytes, a key's index, a run's text skipped. */
static unsigned value_next(const uint8_t *program, unsigned pc)
{
    uint8_t op = program[pc++];
    return op <= OP_NUMBER + 4 ? pc + op : op == OP_KEY || op == OP_RAMP ? pc + 1 : op == OP_RUN ? pc + 1 + program[pc] : pc;
}

/* Whether `code` holds an op in [low, high]. */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255) */
static bool value_holds(const value_code_t *code, uint8_t low, uint8_t high)
{
    for (unsigned pc = 1, end = value_code_end(code); pc < end; pc = value_next(code->program, pc))
        if (code->program[pc] >= low && code->program[pc] <= high) return true;
    return false;
}

/* Whether `code` is the same number on every read: no key, `i`/`total`, the clock, `rand`, `mm` or `%`. */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255) */
static bool value_is_constant(const value_code_t *code)
{
    return code->size && !value_code_names(code) && !value_holds(code, OP_INDEX, OP_PERCENT) && !value_holds(code, OP_RAND, OP_RAND);
}

/* Two compiles that run alike: the same program. */
static bool value_same(const value_code_t *a, const value_code_t *b)
{
    return a->size == b->size && !memcmp(a->program, b->program, a->size);
}

/* How `code` varies over a repeat's instances. */
enum { VALUE_VARIES, VALUE_SAME, VALUE_LINEAR };

/* A span of values: multiples of 2^low under 2^high, whether they carry the index; value_index_class(). */
typedef struct { int8_t low, high; bool indexed; } value_span_t;

/* The span the op at `pc` pushes over `under` and `top`, `*pops` of them popped; false past + - x and a minus, two
 * index-bearing factors, or a key that is neither the index nor the count. */
/* @cost O(1) per step */
static bool value_span_step(const uint8_t *program, unsigned pc, value_span_t under, value_span_t top, uint8_t index,
                            uint8_t total, int *pops, value_span_t *out)
{
    uint8_t op = program[pc];
    *pops = op == OP_NEGATE ? 1 : op >= OP_ADD && op <= OP_MULTIPLY ? 2 : 0;
    *out = (value_span_t) { 0, 8, op == OP_INDEX };   /* an index or a count: 0..255 */
    if (op <= OP_NUMBER + 4) {   /* m x 2^e: multiples of 2^(e + its zero bits) under 2^(e + its bits) */
        uint32_t bits = value_literal_bits(program + pc + 1, op), mantissa = 1;
        int exponent = 0;   /* a zero: no bits, any step */
        *out = float_parts(float_of_bits(bits), &mantissa, &exponent)
             ? (value_span_t) { (int8_t) (exponent + __builtin_ctz(mantissa)), (int8_t) (exponent + 24), false } : (value_span_t) { 0 };
        return exponent > -100 && exponent < 80;
    }
    switch (op) {
    case OP_INDEX: case OP_TOTAL: return true;
    case OP_KEY: out->indexed = index >> program[pc + 1] & 1u; return ((index | total) >> program[pc + 1] & 1u) != 0;
    case OP_NEGATE: *out = top; return true;
    case OP_ADD: case OP_SUBTRACT:
        *out = (value_span_t) { under.low < top.low ? under.low : top.low, (int8_t) ((under.high > top.high ? under.high : top.high) + 1), under.indexed || top.indexed };
        return true;
    case OP_MULTIPLY:
        *out = (value_span_t) { (int8_t) (under.low + top.low), (int8_t) (under.high + top.high), under.indexed || top.indexed };
        return !(under.indexed && top.indexed);
    }
    return false;
}

/* What a run's instances see of `code`: SAME, LINEAR in the index (the value at t is the value at 0 plus t x the step
 * to 1, to the bit), or VARIES. `index`, `total`: the keys (bits of code's) that are the instance's index and its
 * count. LINEAR needs only + - x and a minus, no two index-bearing factors, and each value a multiple of 2^low under
 * 2^high with high - low <= 24, so a float holds every step exactly. */
/* @cost O(program) per call; program <= 255 bytes; bounded: a span step a byte */
static int value_index_class(const value_code_t *code, uint8_t index, uint8_t total)
{
    if (!code->size || value_code_ticks(code)) return VALUE_VARIES;
    const uint8_t *program = code->program;
    unsigned end = value_code_end(code);
    bool same = true;
    for (unsigned pc = 1; pc < end; pc = value_next(program, pc)) same &= program[pc] != OP_INDEX && !(program[pc] == OP_KEY && (index >> program[pc + 1] & 1u));
    if (same) return VALUE_SAME;
    value_span_t stack[VALUE_STACK];
    int depth = 0;
    for (unsigned pc = 1; pc < end; pc = value_next(program, pc)) {
        value_span_t out;
        int pops;
        bool ok = value_span_step(program, pc, depth > 1 ? stack[depth - 2] : (value_span_t) { 0 },
                                  depth > 0 ? stack[depth - 1] : (value_span_t) { 0 }, index, total, &pops, &out);
        depth -= pops;
        if (!ok || depth < 0 || depth >= VALUE_STACK || out.high - out.low > 24) return VALUE_VARIES;
        stack[depth++] = out;
    }
    return depth == 1 && stack[0].high + 1 - stack[0].low <= 24 ? VALUE_LINEAR : VALUE_VARIES;
}

/* Whether `code` picks between texts written out, its last op a pick whose branches are literal templates (`{on ? 'ON'
 * : 'OFF'}`): a label fades between them (UI-66). Each stack slot is followed for whether it is such a text. */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255) */
static bool value_picks_texts(const value_code_t *code)
{
    uint8_t literal[VALUE_STACK + 1], frame[VALUE_NEST_MAX + 2], last = 0;
    unsigned depth = 0, frames = 0, end = value_code_end(code);
    for (unsigned pc = 1; pc < end; last = code->program[pc], pc = value_next(code->program, pc)) {
        uint8_t op = code->program[pc];
        if (op <= OP_UPTIME) literal[depth++] = 0;
        else if (op == OP_BEGIN) frame[frames++] = 1;
        else if (op == OP_PUT) depth--, frame[frames - 1] = 0;
        else if (op == OP_END) literal[depth++] = frame[--frames];
        else if (op == OP_PICK) depth -= 2, literal[depth - 1] = literal[depth] & literal[depth + 1];
        else if (op >= OP_CLAMP && op <= OP_MAP) depth -= op == OP_MAP ? 4 : op == OP_RAMP ? 2u * code->program[pc + 1] : 2, literal[depth - 1] = 0;
        else if (op != OP_RUN) depth -= (op >= OP_OR && op <= OP_PAD), literal[depth - 1] = 0;
    }
    return last == OP_PICK && depth == 1 && literal[0];
}

/* Each template `code` writes out whole (`BEGIN RUN.. END`), its text into `each`: a pick's names. False when `each`
 * says stop. */
/* @cost O(program) per call; program <= VALUE_PROGRAM_MAX (255) */
static bool value_each_text(const value_code_t *code, bool (*each)(void *user, const char *text, unsigned length), void *user)
{
    const uint8_t *program = code->program;
    unsigned end = value_code_end(code);
    for (unsigned pc = 1; pc < end; pc = value_next(program, pc)) {
        if (program[pc] != OP_BEGIN) continue;
        unsigned at = pc + 1, length = at < end && program[at] == OP_RUN ? program[at + 1] : 0;
        if (length) at += 2u + length;
        if (at < end && program[at] == OP_END && !each(user, length ? (const char *) program + pc + 3 : "", length)) return false;
    }
    return true;
}

/* ------------------------------------------------------------------ evaluate */

/* A result: a number, or a text of `length` bytes at `chars`; `absent`: one key the state lacks. */
typedef struct { float number; const char *chars; uint16_t length; uint8_t is_text, absent; } value_result_t;
typedef bool (*value_lookup_fn)(void *user, const char *key, unsigned length, value_result_t *out);

/* One evaluation: its inputs (index, count, clock and either the keys' numbers or a lookup) and the texts it writes. */
typedef struct {
    int32_t index, total;
    uint32_t uptime;          /* ms, as lv_tick_get(): g.uptime reads it modulo UPTIME_WRAP_MS */
    value_lookup_fn lookup;
    void *user;
    const float *named;       /* the keys' numbers in their order, in place of `lookup` */
    uint8_t missing, cut, texts;
    int8_t decimals, pad;
    uint16_t length;
    uint16_t frame_start[VALUE_NEST_MAX + 1], frame_end[VALUE_NEST_MAX + 1];   /* the templates being written, in `line` */
    struct { const char *chars; uint16_t length; } text[VALUE_TEXTS];
    char line[160];           /* the line a template writes: a label shows at most 128 bytes */
} value_context_t;

/* A stack slot is a float's bits, or a tag: a text or an absent key, which reads 0 as a number. */
LUMIV_INLINE bool value_is_tag(uint32_t slot) { return (slot & ~15u) == VALUE_TAG; }
LUMIV_INLINE uint32_t value_number_bits(uint32_t slot) { return value_is_tag(slot) ? 0u : slot; }
static float value_number_of(uint32_t slot) { return float_of_bits(value_number_bits(slot)); }
LUMIV_INLINE bool value_is_text(uint32_t slot) { return value_is_tag(slot) && slot != VALUE_ABSENT; }
static bool value_truthy(const value_context_t *c, uint32_t v)
{
    return value_is_text(v) ? c->text[VALUE_TEXT_INDEX(v)].length != 0 : !value_is_tag(v) && v << 1;   /* not 0 or -0 */
}

static uint32_t value_text_tag(value_context_t *c, const char *chars, unsigned length)
{
    if (c->texts >= VALUE_TEXTS) return VALUE_ABSENT;
    c->text[c->texts].chars = chars;
    c->text[c->texts].length = (uint16_t) length;
    return VALUE_TAG + c->texts++;
}

/* `count` bytes of `chars` onto the text being written, cut on a whole character where the line ends. */
/* @cost O(n) per write; n <= 160 (the line) */
static void value_put(value_context_t *c, const char *chars, unsigned count)
{
    unsigned take = (unsigned) utf8_cut_length(chars, count, sizeof c->line - c->length);
    if (take < count) c->cut = 1;
    memmove(c->line + c->length, chars, take);   /* a part's text may lie in the line it is written to */
    c->length = (uint16_t) (c->length + take);
}

/* `value` as text into `out` (72 bytes), its length: `decimals` < 0 up to 4 decimals, trailing zeros dropped; `pad`
 * zero-fills the whole part to that many digits and never cuts a wider one; number_text() rounds. */
/* @cost O(digits x limbs) per number; digits <= 46, limbs <= 20 */
static unsigned value_number_text(float value, int decimals, int pad, char *out)
{
    unsigned length = number_text(value, decimals < 0 ? 4 : decimals, pad, out);
    if (decimals < 0 && memchr(out, '.', length)) {
        while (out[length - 1] == '0') length--;
        if (out[length - 1] == '.') length--;
        if (length == 2 && out[0] == '-' && out[1] == '0') out[0] = '0', length = 1;   /* -0.00001: 0 */
    }
    return length;
}

/* @cost O(digits x limbs) per number; digits <= 46, limbs <= 20 */
static void value_format(value_context_t *c, float value, int decimals, int pad)
{
    char digits[72];
    value_put(c, digits, value_number_text(value, decimals, pad, digits));
}

/* Part `v` of a template written out: a text as it is, a number formatted, an absent key as nothing. */
/* @cost O(n) per part; n <= 160 (the line); bounded: value_format's digits x limbs, 46 x 20 */
static void value_put_part(value_context_t *c, uint32_t v)
{
    if (value_is_text(v)) value_put(c, c->text[VALUE_TEXT_INDEX(v)].chars, c->text[VALUE_TEXT_INDEX(v)].length);
    else if (v != VALUE_ABSENT) value_format(c, float_of_bits(v), c->decimals, c->pad);
    c->decimals = -1, c->pad = 0;
}

static bool value_equal(const value_context_t *c, uint32_t a, uint32_t b)
{
    if (value_is_text(a) && value_is_text(b))
        return c->text[VALUE_TEXT_INDEX(a)].length == c->text[VALUE_TEXT_INDEX(b)].length
            && !memcmp(c->text[VALUE_TEXT_INDEX(a)].chars, c->text[VALUE_TEXT_INDEX(b)].chars, c->text[VALUE_TEXT_INDEX(a)].length);
    return !value_is_text(a) && !value_is_text(b) && number_order(value_number_of(a)) == number_order(value_number_of(b));
}

/* fixed()'s decimals (-1 to 6) or pad()'s digits (0 to VALUE_PAD_MAX), from the count's whole part. */
static void value_count(value_context_t *c, uint8_t op, float count)
{
    int whole = count >= VALUE_PAD_MAX ? VALUE_PAD_MAX : count > -1.0f ? (int) count : -1;
    if (op == OP_FIXED) c->decimals = (int8_t) (whole < 6 ? whole : 6);
    else c->pad = (int8_t) (whole > 0 ? whole : 0);
}

/* The key memo: the state keys one evaluation has read and what each read, on its outermost evaluation's stack while
 * it reads its keys, a parameter's own value's among them; lumilang_scope.inc's lookup reads and fills it. NULL outside
 * one. A template can name one key twice where its written-out text names it once (`p0 + n`, p0 `$n`): each is read
 * once, as the written-out one reads it. @req UI-58 */
#define LUMIS_XR_KEYS VALUE_KEYS
#define LUMIS_XR_BYTES 160   /* the keys' text, copied: a parameter's program frees its keys before the evaluation ends */
typedef struct { uint8_t n, used, off[LUMIS_XR_KEYS], len[LUMIS_XR_KEYS]; lumiv_t v[LUMIS_XR_KEYS]; char buf[LUMIS_XR_BYTES]; } lumis_xr_t;
LUMILANG_HOT_BEGIN
static lumis_xr_t *s_xr;

/* `code`'s keys read into `snapshot`, each once: a number, a text tag, or VALUE_ABSENT. */
/* @cost O(keys) per evaluation; keys <= VALUE_KEYS (8) */
static void value_keys_read(const value_code_t *code, value_context_t *c, uint32_t *snapshot)
{
    for (unsigned k = 0; k < value_code_names(code); k++) {
        value_result_t got;
        const value_key_t *key = value_key_at(value_key_id(code, k));
        if (!c->lookup || !c->lookup(c->user, key->text, key->length, &got)) snapshot[k] = VALUE_ABSENT;
        else snapshot[k] = got.is_text ? value_text_tag(c, got.chars, got.length) : float_bits(number_hold(got.number));
    }
}

/* The outermost evaluation's read: it holds the key memo (s_xr). Out of line, so a nested one's frame does not carry
 * it. @req UI-58 */
/* @cost O(keys) per evaluation; keys <= VALUE_KEYS (8) */
static __attribute__((noinline)) void value_keys_read_outermost(const value_code_t *code, value_context_t *c, uint32_t *snapshot)
{
    lumis_xr_t memo;
    memo.n = memo.used = 0;
    s_xr = &memo;
    value_keys_read(code, c, snapshot);
    s_xr = NULL;
}

/* Operator `operation` from OP_LESS to OP_WRAP over two slots: a text reads 0, counted (UI-142), an absent key 0. */
static __attribute__((noinline)) uint32_t value_binary(uint8_t operation, uint32_t left, uint32_t right)
{
    if (value_is_text(left) || value_is_text(right)) kind_refused();
    return float_bits(number_binary(operation, value_number_of(left), value_number_of(right)));
}

#if LUMILANG_COLOR_VALUES
/* A result as a colour: the token or `#rrggbb` a text at `chars` names, else `number` as 0xRRGGBB, held to the 24 bits. */
/* @cost O(len) per text; as token_named */
static __attribute__((noinline)) lv_color_t color_of_result(const char *chars, unsigned length, float number)
{
    return chars ? token_named(chars, length) : lv_color_hex((uint32_t) number_clamp(number, 0.0f, 16777215.0f));
}

/* A slot as a colour; black for an absent key. */
/* @cost O(len) per text; as color_of_result */
static lv_color_t value_slot_color(const value_context_t *context, uint32_t slot)
{
    if (!value_is_text(slot)) return color_of_result(NULL, 0, value_number_of(slot));
    return color_of_result(context->text[VALUE_TEXT_INDEX(slot)].chars, context->text[VALUE_TEXT_INDEX(slot)].length, 0.0f);
}

/* The colour `share` (0 to 1) of the way from `from` to `to`, as a look's ease and a scene's ramp mix two, in the slot
 * that holds it: its number 0xRRGGBB. */
/* @cost O(len) per mix; as value_slot_color */
static __attribute__((noinline)) uint32_t value_mix(const value_context_t *context, uint32_t from, uint32_t to, float share)
{
    lv_color_t color = lv_color_mix(value_slot_color(context, to), value_slot_color(context, from), (uint8_t) (number_clamp(share, 0.0f, 1.0f) * 255.0f + 0.5f));
    return float_bits((float) (lv_color_to_u32(color) & 0xFFFFFFu));
}

/* The colour at slots[0] on `stops` pairs after it, where a stop is and its colour: the first's up to it, the last's past
 * it and for NaN. */
/* @cost O(stops) per call; stops <= (VALUE_STACK - 1) / 2 (23) */
static __attribute__((noinline)) uint32_t value_ramp(const value_context_t *context, const uint32_t *slots, unsigned stops)
{
    float at = value_number_of(slots[0]), before = 0.0f, share = 0.0f;
    uint32_t from = slots[2], to = from;   /* the first stop's colour mixed with itself is itself */
    for (; stops; stops--, slots += 2, from = to) {
        float here = value_number_of(slots[1]);
        to = slots[2];
        if (at <= here) {
            if (from != to) share = (at - before) / (here - before);   /* past the first stop: before < here */
            break;
        }
        before = here;
    }
    return value_mix(context, from, to, share);
}
#endif

typedef uint32_t __attribute__((may_alias)) value_slot_t;   /* a key's slot: its number's bits or its tag */

/* The ops from `at` to `end` run in `context` over the slots `keys`: the slot they leave, 0 for none. `top` is the last value
 * pushed, the others lie under it. A tag is a NaN, so + - x / test their result alone: one that is not finite is
 * value_binary()'s, which reads the tags and holds an overflow. */
/* @cost O(program) per run; program <= VALUE_PROGRAM_MAX (255); bounded: each op once, the texts it writes at most 160 bytes */
static uint32_t value_run(const uint8_t *at, const uint8_t *end, const value_slot_t *keys, value_context_t *context)
{
    uint32_t stack[VALUE_STACK + 1], *under = stack, top = 0;   /* + 1: OP_MAP puts `top` beside the others */
    uint16_t *frame_start = context->frame_start, *frame_end = context->frame_end;   /* the open template's, past it */
    while (at < end) {
        float result;
        uint8_t operation = *at++;
        switch (operation) {
        case OP_NUMBER:     *under++ = top, top = 0; continue;
        case OP_NUMBER + 1: *under++ = top, top = value_literal_bits(at, 1), at += 1; continue;
        case OP_NUMBER + 2: *under++ = top, top = value_literal_bits(at, 2), at += 2; continue;
        case OP_NUMBER + 3: *under++ = top, top = value_literal_bits(at, 3), at += 3; continue;
        case OP_NUMBER + 4: *under++ = top, top = value_literal_bits(at, 4), at += 4; continue;
        case OP_KEY:
            *under++ = top, top = keys[*at++];
            if (top == VALUE_ABSENT && (at >= end || *at != OP_HAS)) context->missing = 1;   /* absent, and not asked whether it is */
            continue;
        case OP_INDEX: *under++ = top, top = float_bits((float) context->index); continue;
        case OP_TOTAL: *under++ = top, top = float_bits((float) context->total); continue;
        case OP_UPTIME:
            s_tr_bits |= SHAPES_KEY_BIND;   /* the clock is noted as read */
            *under++ = top, top = float_bits((float) (int32_t) (context->uptime % UPTIME_WRAP_MS));
            continue;
        case OP_ADD:      result = float_of_bits(*--under) + float_of_bits(top); break;
        case OP_SUBTRACT: result = float_of_bits(*--under) - float_of_bits(top); break;
        case OP_MULTIPLY: result = float_of_bits(*--under) * float_of_bits(top); break;
        case OP_DIVIDE:
            under--;
            if (!(top << 1)) goto binary;   /* / 0 is 0 */
            result = float_of_bits(*under) / float_of_bits(top);
            break;
        case OP_LESS: case OP_GREATER: case OP_LESS_EQUAL: case OP_GREATER_EQUAL: case OP_REMAINDER:
        case OP_MIN: case OP_MAX: case OP_POWER: case OP_ATAN2: case OP_HYPOT: case OP_WRAP:
            under--;
        binary:
            top = value_binary(operation, *under, top);
            continue;
        case OP_NEGATE: top = value_number_bits(top) ^ 0x80000000u; continue;
        case OP_PICK: under -= 2, top = value_truthy(context, under[0]) ? under[1] : top; continue;
        case OP_OR: case OP_AND: under--, top = value_truthy(context, *under) == (operation == OP_OR) ? *under : top; continue;   /* both sides ran: pure */
        case OP_EQUAL: case OP_UNEQUAL: under--, top = float_bits(value_equal(context, *under, top) == (operation == OP_EQUAL) ? 1.0f : 0.0f); continue;
        case OP_HAS: top = float_bits(top != VALUE_ABSENT ? 1.0f : 0.0f); continue;
        case OP_NOT: top = float_bits(value_truthy(context, top) ? 0.0f : 1.0f); continue;
        case OP_MM:
            s_units_read |= UNIT_MM;
            top = float_bits(number_of_mm(value_number_of(top)));
            continue;
        case OP_PERCENT:
            s_units_read |= UNIT_PERCENT;
            top = float_bits(number_hold(value_number_of(top) * s_percent_full) / 100.0f);
            continue;
        case OP_CLAMP:   /* lo > hi lands on hi */
            under -= 2, top = float_bits(number_clamp(value_number_of(under[0]), value_number_of(under[1]), value_number_of(top)));
            continue;
        case OP_MAP: {
            float values[5];
            *under = top, under -= 4;
            for (int argument = 0; argument < 5; argument++) values[argument] = value_number_of(under[argument]);
            top = float_bits(number_map(values));
            continue;
        }
#if LUMILANG_COLOR_VALUES
        case OP_MIX: under -= 2, top = value_mix(context, under[0], under[1], value_number_of(top)); continue;
        case OP_RAMP: *under = top, under -= 2u * *at, top = value_ramp(context, under, *at++); continue;
#endif
        case OP_FIXED: case OP_PAD: value_count(context, operation, value_number_of(top)), top = *--under; continue;
        case OP_RUN:
            context->length = frame_end[-1], value_put(context, (const char *) at + 1, *at), frame_end[-1] = context->length;
            at += 1u + *at;
            continue;
        case OP_PUT: context->length = frame_end[-1], value_put_part(context, top), frame_end[-1] = context->length, top = *--under; continue;
        case OP_BEGIN: *frame_start++ = *frame_end++ = context->length; continue;
        case OP_END:
            frame_start--, frame_end--;
            *under++ = top, top = value_text_tag(context, context->line + *frame_start, (unsigned) (*frame_end - *frame_start));
            continue;
        default: top = float_bits(number_function(operation, value_number_of(top))); continue;   /* OP_COS to OP_RAND */
        }
        if ((float_bits(result) & 0x7F800000u) == 0x7F800000u) goto binary;
        top = float_bits(result);
    }
    return top;
}

/* An evaluation in `c` opened: nothing written, no text held. */
static void value_open(value_context_t *c)
{
    c->length = c->texts = c->missing = c->cut = c->pad = 0;
    c->decimals = -1;
}

/* `code`'s keys read once each into `snapshot`, through `c`'s lookup. */
/* @cost O(keys) per evaluation; keys <= VALUE_KEYS (8) */
static void value_keys_take(const value_code_t *code, value_context_t *c, uint32_t *snapshot)
{
    if (!value_code_names(code)) return;
    if (s_xr) value_keys_read(code, c, snapshot);
    else value_keys_read_outermost(code, c, snapshot);
}

/* `code`'s ops run over the keys in `snapshot`, in the evaluation `c` opened. */
/* @cost O(program) per run; as value_run */
static void value_result_of(const value_code_t *code, value_context_t *c, const value_slot_t *snapshot, value_result_t *out)
{
    uint32_t slot = value_run(code->program + 1, code->program + value_code_end(code), snapshot, c);
    out->is_text = value_is_text(slot);
    out->absent = slot == VALUE_ABSENT;
    out->number = value_number_of(slot);
    out->chars = out->is_text ? c->text[VALUE_TEXT_INDEX(slot)].chars : NULL;
    out->length = out->is_text ? c->text[VALUE_TEXT_INDEX(slot)].length : 0;
}

/* `code` run in `c`: its keys read once each, then its ops. Never fails: a /0 or an absent key is 0. */
/* @cost O(program) per run; as value_run */
static void value_evaluate(const value_code_t *code, value_context_t *c, value_result_t *out)
{
    uint32_t snapshot[VALUE_KEYS];
    value_open(c);
    if (!c->named) value_keys_take(code, c, snapshot);
    value_result_of(code, c, c->named ? (const value_slot_t *) c->named : snapshot, out);
}

/* `code` over its keys' numbers `named`, given in their order: a number, no lookup. */
/* @cost O(program) per run; as value_evaluate */
static float value_run_named(const value_code_t *code, int32_t index, int32_t total, uint32_t uptime, const float *named)
{
    value_context_t c;
    value_result_t out;
    if (!code->size) return 0.0f;
    c.index = index, c.total = total, c.uptime = uptime, c.lookup = NULL, c.named = named;
    value_evaluate(code, &c, &out);
    return out.number;
}

/* A result as a consumer that shows text takes it: a number formatted, a text as is. */
/* @cost O(digits) per value; digits <= 46; bounded: value_format's 20 limbs a digit */
static void value_as_text(value_context_t *c, value_result_t *v)
{
    if (v->is_text) return;
    unsigned start = c->length;
    value_format(c, v->number, c->decimals, c->pad);
    v->chars = c->line + start;
    v->length = (uint16_t) (c->length - start);
    v->is_text = 1;
}
LUMILANG_HOT_END
