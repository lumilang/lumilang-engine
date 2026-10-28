/* The evaluator's arithmetic in Q16 fixed point (q16_t, lumilang_math.h): the same bits on every target. A result past
 * +-2^46 is held there (q16_hold(), below); nothing is ever NaN or infinite. @req UI-42 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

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

/* Which of lumilang_expr.inc's opcode enum's contiguous ranges `op` falls in - split out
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

/* A magnitude below 2^63 with a sign as a held q16_t. */
static q16_t q16_signed(uint64_t magnitude, bool negative)
{
    if (magnitude > (uint64_t) Q16_MAX) return q16_hold(negative ? INT64_MIN : INT64_MAX);
    return negative ? -(q16_t) magnitude : (q16_t) magnitude;
}

static uint64_t q16_magnitude(q16_t value) { return value < 0 ? 0 - (uint64_t) value : (uint64_t) value; }

/* `left` x `right` as 128 bits, from 32-bit halves: no __int128 on a 32-bit core. */
static void q16_multiply_wide(uint64_t left, uint64_t right, uint64_t *high, uint64_t *low)
{
    uint64_t left_low = (uint32_t) left, left_high = left >> 32, right_low = (uint32_t) right, right_high = right >> 32;
    uint64_t low_low = left_low * right_low, low_high = left_low * right_high, high_low = left_high * right_low;
    uint64_t middle = (low_low >> 32) + (uint32_t) low_high + (uint32_t) high_low;
    *low = middle << 32 | (uint32_t) low_low;
    *high = left_high * right_high + (low_high >> 32) + (high_low >> 32) + (middle >> 32);
}

/* (high:low) / divisor rounded to nearest, ties to even, as a held magnitude; a quotient past 2^63 is held. */
/* @cost O(1) per call; 64 steps only for a numerator past 2^64 */
static q16_t q16_divide_wide(uint64_t high, uint64_t low, uint64_t divisor, bool negative)
{
    uint64_t quotient, rest;
    if (!high) {
        quotient = low / divisor;
        rest = low - quotient * divisor;
    } else {
        if (high >= divisor >> 1) return q16_signed(UINT64_MAX >> 1, negative);   /* quotient at least 2^63 */
        quotient = 0;
        rest = high;
        for (int bit = 63; bit >= 0; bit--) {   /* rest < divisor < 2^63, so rest << 1 never carries out */
            rest = rest << 1 | (low >> bit & 1);
            quotient <<= 1;
            if (rest >= divisor) {
                rest -= divisor;
                quotient |= 1;
            }
        }
    }
    quotient += rest > divisor - rest || (rest == divisor - rest && (quotient & 1));
    return q16_signed(quotient, negative);
}

/* (high:low) >> shift (1..63), rounded to nearest, ties to even, as a held signed number. */
static q16_t q16_shift_wide(uint64_t high, uint64_t low, unsigned shift, bool negative)
{
    if (high >> (shift - 1)) return q16_signed(UINT64_MAX >> 1, negative);   /* at least 2^63 */
    uint64_t quotient = high << (64 - shift) | low >> shift, rest = low & ((((uint64_t) 1) << shift) - 1);
    uint64_t half = (uint64_t) 1 << (shift - 1);
    quotient += rest > half || (rest == half && (quotient & 1));
    return q16_signed(quotient, negative);
}

static __attribute__((noinline)) q16_t q16_multiply_large(q16_t left, q16_t right)
{
    uint64_t high, low;
    q16_multiply_wide(q16_magnitude(left), q16_magnitude(right), &high, &low);
    return q16_shift_wide(high, low, 16, (left < 0) != (right < 0));
}

/* left x right, rounded once. */
static q16_t q16_multiply(q16_t left, q16_t right)
{
    if (left == (int32_t) left && right == (int32_t) right) return q16_shift_round((int64_t) (int32_t) left * (int32_t) right, 16);
    return q16_multiply_large(left, right);
}

/* left x right / divisor, rounded once; 0 when `divisor` is 0, as `/` by zero is. */
static q16_t q16_multiply_divide(q16_t left, q16_t right, q16_t divisor)
{
    if (!divisor) return 0;
    uint64_t high, low;
    q16_multiply_wide(q16_magnitude(left), q16_magnitude(right), &high, &low);
    return q16_divide_wide(high, low, q16_magnitude(divisor), ((left < 0) != (right < 0)) != (divisor < 0));
}

/* left / right, rounded once; 0 for a 0 `right`. */
static q16_t q16_divide(q16_t left, q16_t right)
{
    if (!right) return 0;
    uint64_t top = q16_magnitude(left);
    return q16_divide_wide(top >> 48, top << 16, q16_magnitude(right), (left < 0) != (right < 0));
}

/* `left` mod `right`, truncating as fmod: exact on the grid; 0 for a 0 `right`. */
static q16_t q16_remainder(q16_t left, q16_t right)
{
    if (!right) return 0;
    if (left == (int32_t) left && right == (int32_t) right) return (int32_t) left % (int32_t) right;
    return left % right;
}

/* `chosen` when `condition` is non-zero, else `otherwise`. */
LUMIV_INLINE q16_t lumiexpr_select(q16_t condition, q16_t chosen, q16_t otherwise) { return condition ? chosen : otherwise; }

/* A literal slot pair's wide number: low word first. */
static q16_t lumiexpr_lit_wide(const lumiexpr_lit_t *slot) { return (q16_t) ((uint64_t) (uint32_t) slot[1] << 32 | (uint32_t) slot[0]); }

static q16_t lumiexpr_lit_value(uint8_t opcode, const lumiexpr_lit_t *slot)
{
    q16_t number = opcode >= LUMIEXPR_OP_LIT_WIDE_PX ? lumiexpr_lit_wide(slot) : slot[0];
    switch ((opcode - LUMIEXPR_OP_LIT_PX) % 3) {
    case 1:  return q16_of_double(LUMILANG_UNPX(mm_to_px((double) number / Q16_ONE)));   /* LUMIEXPR_OP_LIT_MM: its destination scales */
    case 2:  return q16_multiply_divide(number, (q16_t) s_lumiexpr_pct_full * Q16_ONE, 100 * Q16_ONE);   /* LUMIEXPR_OP_LIT_PCT */
    default: return number;                                                         /* LUMIEXPR_OP_LIT_PX */
    }
}

static q16_t lumiexpr_var_value(uint8_t op, int32_t i, int32_t total, uint32_t tick)
{
    switch (op) {
    case LUMIEXPR_OP_VAR_TOTAL: return (q16_t) total * Q16_ONE;
    case LUMIEXPR_OP_VAR_TICK:  return (q16_t) tick * Q16_ONE;
    default:                 return (q16_t) i * Q16_ONE;   /* LUMIEXPR_OP_VAR_I */
    }
}

static q16_t lumiexpr_binop_cmp(uint8_t op, q16_t a, q16_t b)
{
    bool r;
    switch (op) {
    case LUMIEXPR_OP_EQ: r = a == b; break;
    case LUMIEXPR_OP_NE: r = a != b; break;
    case LUMIEXPR_OP_LT: r = a <  b; break;
    case LUMIEXPR_OP_GT: r = a >  b; break;
    case LUMIEXPR_OP_LE: r = a <= b; break;
    default:          r = a >= b; break;   /* LUMIEXPR_OP_GE */
    }
    return r ? Q16_ONE : 0;
}

/* `x` mod `n` in [0, n); 0 for `n <= 0`, as `%` by zero is. Exact. */
static q16_t lumiexpr_wrap(q16_t x, q16_t n)
{
    if (n <= 0) return 0;
    q16_t r = q16_remainder(x, n);
    return r < 0 ? r + n : r;
}

/* An integer exponent of an integer base: exact while it fits, by squaring. */
/* @cost O(log exponent) per call; exponent < 2^46; bounded: the exponent halves each pass, 46 at most */
static q16_t lumiexpr_power_whole(q16_t base, uint64_t exponent)
{
    q16_t result = Q16_ONE;
    while (exponent) {
        if (exponent & 1) result = q16_hold(q16_multiply(result, base));
        exponent >>= 1;
        if (exponent) base = q16_hold(q16_multiply(base, base));
    }
    return result;
}

/* |a|^b for a non-zero |a| as 2^(b log2 |a|), within (|b| + 1) x 2^-24 relative; 0 under the grid. */
static q16_t lumiexpr_power_real(q16_t magnitude, q16_t b)
{
    uint64_t high, low;
    int64_t log2 = fixed_log_base_two_q32((uint64_t) magnitude);
    q16_multiply_wide(q16_magnitude(log2), q16_magnitude(b), &high, &low);   /* Q48 */
    bool negative = (log2 < 0) != (b < 0);
    if (high >> 15 || (high << 16 | low >> 48) >= 46) return negative ? 0 : q16_hold(INT64_MAX);   /* past 2^46, or under the grid */
    int64_t exponent = (int64_t) (high << 48 | low >> 16);   /* Q32 */
    return fixed_power_of_two_q16(negative ? -exponent : exponent);
}

/* pow(): sqrt for 1/2, exact for an integer base and exponent, else lumiexpr_power_real(). 0 where the real result is
 * not a number (pow(-8, 1/3), pow(0, -1)). */
static q16_t lumiexpr_power(q16_t a, q16_t b)
{
    if (!b) return Q16_ONE;
    if (b == Q16_ONE / 2) return fixed_square_root_q16(a);
    bool whole_exponent = !(b & (Q16_ONE - 1));
    if (a <= 0 && (!a || !whole_exponent)) return 0;
    q16_t magnitude = a < 0 ? -a : a, result;
    if (!whole_exponent || (magnitude & (Q16_ONE - 1))) {
        result = lumiexpr_power_real(magnitude, b);
    } else {
        result = lumiexpr_power_whole(magnitude, q16_magnitude(b) >> 16);
        if (b < 0) result = q16_divide(Q16_ONE, result);
    }
    return a < 0 && (b >> 16 & 1) ? -result : result;   /* a negative base: b is whole here */
}

static q16_t lumiexpr_binop_fn(uint8_t op, q16_t a, q16_t b)
{
    switch (op) {
    case LUMIEXPR_OP_MIN:   return (a < b) ? a : b;
    case LUMIEXPR_OP_MAX:   return (a > b) ? a : b;
    case LUMIEXPR_OP_POW:   return lumiexpr_power(a, b);
    case LUMIEXPR_OP_ATAN2: return fixed_arctangent_two_q16(a, b);
    case LUMIEXPR_OP_HYPOT: return q16_hold(fixed_hypotenuse_q16(a, b));
    default:             return lumiexpr_wrap(a, b);   /* LUMIEXPR_OP_WRAP */
    }
}

static q16_t lumiexpr_binop(uint8_t op, q16_t a, q16_t b)
{
    if (op >= LUMIEXPR_OP_MIN) return lumiexpr_binop_fn(op, a, b);
    switch (op) {
    case LUMIEXPR_OP_ADD: return q16_hold(a + b);
    case LUMIEXPR_OP_SUB: return q16_hold(a - b);
    case LUMIEXPR_OP_MUL: return q16_multiply(a, b);
    case LUMIEXPR_OP_DIV: return q16_divide(a, b);
    case LUMIEXPR_OP_OR: case LUMIEXPR_OP_AND: return (op == LUMIEXPR_OP_OR) == (a != 0) ? a : b;   /* both sides ran: pure */
    case LUMIEXPR_OP_MOD: return q16_remainder(a, b);
    default:           return lumiexpr_binop_cmp(op, a, b);   /* EQ..GE */
    }
}

static q16_t lumiexpr_trig(uint8_t op, q16_t a)
{
    s_fx_trig_runs++;
    switch (op) {
    case LUMIEXPR_OP_COS:   return fixed_sine_q16(a + 90 * Q16_ONE);
    case LUMIEXPR_OP_SIN:   return fixed_sine_q16(a);
    case LUMIEXPR_OP_TAN:   return q16_hold(fixed_tangent_q16(a));
    case LUMIEXPR_OP_ASIN:  return fixed_arcsine_q16(a, false);
    default:             return fixed_arcsine_q16(a, true);   /* LUMIEXPR_OP_ACOS */
    }
}

/* log10 of a positive number: log2 x log10(2), both x 2^32, to Q16. 0 for 0 or less. */
static q16_t lumiexpr_log10(q16_t a)
{
    if (a <= 0) return 0;
    int64_t log2 = fixed_log_base_two_q32((uint64_t) a);
    uint64_t high, low;
    q16_multiply_wide(q16_magnitude(log2), 1292913986u, &high, &low);   /* log10(2) x 2^32 */
    return q16_shift_wide(high, low, 48, log2 < 0);
}

/* rand(seed): the seed's floor, mod 2^32, hashed; [0, 1) truncated to the grid. */
static q16_t lumiexpr_rand(q16_t seed) { return lumiexpr_hash_u32((uint32_t) (uint64_t) (seed >> 16)) >> 16; }

static q16_t lumiexpr_unop(uint8_t op, q16_t a)
{
    if (op >= LUMIEXPR_OP_COS && op <= LUMIEXPR_OP_ACOS) return lumiexpr_trig(op, a);
    switch (op) {
    case LUMIEXPR_OP_NEG:   return -a;
    case LUMIEXPR_OP_FLOOR: return a & ~(Q16_ONE - 1);
    case LUMIEXPR_OP_CEIL:  return -(-a & ~(Q16_ONE - 1));
    case LUMIEXPR_OP_ROUND: return q16_hold((a + Q16_ONE / 2) & ~(Q16_ONE - 1));
    case LUMIEXPR_OP_ABS:   return a < 0 ? -a : a;
    /* Out of the domain a stated 0 (UI-42). */
    case LUMIEXPR_OP_SQRT:  return fixed_square_root_q16(a);
    case LUMIEXPR_OP_SIGN:  return a > 0 ? Q16_ONE : a < 0 ? -Q16_ONE : 0;
    case LUMIEXPR_OP_LOG10: return lumiexpr_log10(a);
    default:             return lumiexpr_rand(a);   /* LUMIEXPR_OP_RAND */
    }
}

/* `x` clamped to `[lo, hi]`; `lo > hi` lands on `hi`, a stated, tested behaviour. */
static q16_t lumiexpr_clamp(q16_t x, q16_t lo, q16_t hi)
{
    if (x < lo) x = lo;
    if (x > hi) x = hi;
    return x;
}

/* c + (x-a)*(d-c)/(b-a) over the five values x, a, b, c, d: unclamped, rounded once; a == b gives c. */
LUMIV_INLINE q16_t lumiexpr_map(const q16_t *values)
{
    return values[1] == values[2] ? values[3]
         : q16_hold(values[3] + q16_multiply_divide(values[0] - values[1], values[4] - values[3], values[2] - values[1]));
}

/* `e`'s instructions over its names' values `named` (lumiexpr_eval() read each once). */
/* @cost O(instr) per eval; instr <= 64 (LUMIEXPR_MAX_INSTR) */
static q16_t lumiexpr_run(const lumiexpr_t *e, int32_t i, int32_t total, uint32_t tick, const q16_t *named)
{
    const lumiexpr_lit_t *lit = e->lit;
    q16_t stack[LUMIEXPR_MAX_INSTR];
    int sp = 0;
    for (uint8_t k = 0; k < e->n_instr; k++) {
        const lumiexpr_instr_t *ins = &e->instr[k];
        uint8_t op = ins->op;
        switch (lumiexpr_op_kind(op)) {
        case LUMIEXPR_KIND_LIT:   /* a plain one-slot number first: most literals */
            stack[sp++] = op == LUMIEXPR_OP_LIT_PX ? lit[ins->arg] : lumiexpr_lit_value(op, &lit[ins->arg]);
            break;
        case LUMIEXPR_KIND_VAR:
            stack[sp++] = lumiexpr_var_value(op, i, total, tick);
            break;
        case LUMIEXPR_KIND_NAMED:
            stack[sp++] = named[ins->arg];
            break;
        case LUMIEXPR_KIND_BINOP: {
            q16_t b = stack[--sp], a = stack[--sp];
            stack[sp++] = lumiexpr_binop(op, a, b);
            break;
        }
        case LUMIEXPR_KIND_UNOP: {
            q16_t a = stack[--sp];
            stack[sp++] = lumiexpr_unop(op, a);
            break;
        }
        case LUMIEXPR_KIND_TERNARY: {
            q16_t f = stack[--sp], t = stack[--sp], c = stack[--sp];
            stack[sp++] = lumiexpr_select(c, t, f);
            break;
        }
        case LUMIEXPR_KIND_CLAMP: {
            q16_t hi = stack[--sp], lo = stack[--sp], x = stack[--sp];
            stack[sp++] = lumiexpr_clamp(x, lo, hi);
            break;
        }
        case LUMIEXPR_KIND_MAP: {
            sp -= 5;
            const q16_t *v = &stack[sp];
            stack[sp++] = lumiexpr_map(v);
            break;
        }
        }
    }
    return sp > 0 ? stack[sp - 1] : 0;
}
