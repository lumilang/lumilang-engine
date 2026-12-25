/* Trig in degrees from one table (5.1e-5), for the value language's float kernels (UI-42) and the double a dial or a
 * look computes in; a drag's atan2 and sqrt in Q16 and its angle in degrees x 2^24. Not libm: an
 * esp32c3 has no FPU, an esp32s3 single precision only, and integers give the same bits on every target. A packed line
 * point's percent of a box, a document's decimal, libm's rounding and remainder in integers; where a UTF-8 text is cut.
 * @req UI-42 */
#ifndef LUMILANG_MATH_H
#define LUMILANG_MATH_H
#include <math.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "lumilang_imath.h"

#define LUMIM_FN static __attribute__((unused))   /* one copy a unit, inlined only where the compiler chooses */
#define LUMIM_CALL static __attribute__((unused, noinline))   /* one copy a unit: a call costs little beside the work */
#ifndef LUMILANG_SOFT_FLOAT   /* a host test may set it, to run the no-FPU code */
#if defined(__riscv_float_abi_soft) || defined(__XTENSA_SOFT_FLOAT__)
#define LUMILANG_SOFT_FLOAT 1   /* no FPU: esp32c3, esp32s2 */
#else
#define LUMILANG_SOFT_FLOAT 0
#endif
#endif

/* lroundf(value): halves away from zero, never (int)(value + 0.5f), which rounds 0.49999997 up. */
LUMIM_FN inline int32_t lumilang_round_float(float value)
{
#if LUMILANG_SOFT_FLOAT   /* no FPU: libm's is integer code no inline beats */
    return (int32_t) lroundf(value);
#else   /* the call first: the other order measured 531 vs 467 per s3 outline */
    if (!(fabsf(value) < 2147483648.0f)) return (int32_t) lroundf(value);   /* NaN and past int32 */
    int32_t whole = (int32_t) value;
    return whole + (int32_t) ((value - (float) whole) * 2.0f);   /* the fraction is exact: +-1 from a half */
#endif
}

/* The quotient of `value` by `divisor` > 0, rounded down. */
LUMIM_FN inline int32_t floor_divide(int32_t value, int32_t divisor)
{
    return value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
}

/* roundf(value) from its bits, as libm does it: halves away from zero, a float already whole (2^23 on, an infinity, a NaN) as it is, a zero its sign. */
LUMIM_CALL float lumilang_round_float_whole(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    int exponent = (int) (bits >> 23 & 0xFF) - 127;
    if (exponent >= 23) return value;
    if (exponent < 0) {   /* under 1: a zero, or one from a half up */
        bits &= 0x80000000u;
        if (exponent == -1) bits |= 0x3F800000u;
    } else {
        uint32_t fraction = 0x7FFFFFu >> exponent;
        if (!(bits & fraction)) return value;
        bits = (bits + (0x400000u >> exponent)) & ~fraction;
    }
    memcpy(&value, &bits, sizeof value);
    return value;
}

/* fmodf(x, y) from the bits, libm's bit for bit (a NaN where libm's is one). @cost O(exponent difference) <= 253 per call; bounded: a drag's value is a few binary orders from its span */
LUMIM_CALL float fixed_remainder_float(float x, float y)
{
    uint32_t x_bits, y_bits;
    memcpy(&x_bits, &x, sizeof x_bits);
    memcpy(&y_bits, &y, sizeof y_bits);
    uint32_t sign = x_bits & 0x80000000u, x_size = x_bits ^ sign, y_size = y_bits & 0x7FFFFFFFu;
    if (!y_size || x_size >= 0x7F800000u || y_size > 0x7F800000u) return NAN;   /* y 0, x an infinity or NaN, y NaN */
    if (x_size < y_size) return x;
    int x_exponent = (int) (x_size >> 23), y_exponent = (int) (y_size >> 23);
    uint32_t x_mantissa = (x_size & 0x7FFFFFu) | (x_exponent ? 0x800000u : 0), y_mantissa = (y_size & 0x7FFFFFu) | (y_exponent ? 0x800000u : 0);
    x_exponent += !x_exponent;   /* a subnormal's exponent is the least normal one's */
    y_exponent += !y_exponent;
    uint32_t rest = x_mantissa % y_mantissa;
    for (int doublings = x_exponent - y_exponent; doublings > 0; doublings--) {
        rest <<= 1;
        if (rest >= y_mantissa) rest -= y_mantissa;
    }
    uint32_t bits = sign;   /* the rest is a multiple of y's last bit: rest x 2^(y_exponent - 150) */
    if (rest) {
        int lead = __builtin_clz(rest) - 8, exponent = y_exponent - lead;
        bits |= exponent >= 1 ? (uint32_t) exponent << 23 | ((rest << lead) & 0x7FFFFFu) : rest << (y_exponent - 1);
    }
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

/* fmodf(x, y) with no libm member where there is no FPU (esp32c3), and libm's where MicroPython and WAMR link it anyway. */
LUMIM_FN float lumilang_remainder_float(float x, float y)
{
#if LUMILANG_SOFT_FLOAT
    return fixed_remainder_float(x, y);
#else
    return fmodf(x, y);
#endif
}

/* ------------------------------------------------------------ trig --- */
#define FX_STEPS 4096                               /* interpolation steps a degree */
#define FX_TURN  (360 * FX_STEPS)

/* sin(d degrees) in Q28, d 0..90: the theme's table (theme/lumilang_theme_data.h), the engine's one sine table. */
extern const int32_t LUMILANG_SIN_Q[91];   // namecheck: ok the name theme.py generates

/* round(sin(d degrees) * 32768) for a whole d in 0..360. */
LUMIM_CALL int32_t fx_sin_deg(int32_t d)   // namecheck: ok the name the dial, scale and 3D parts call
{
    int32_t quarter = d <= 90 ? d : d <= 180 ? 180 - d : d <= 270 ? d - 180 : 360 - d;
    int32_t sine = (LUMILANG_SIN_Q[quarter] + 4096) >> 13;
    return d <= 180 ? sine : -sine;
}

/* sin of `steps` 1/4096 degrees, any `steps`, x 2^27, interpolated between whole degrees: exact, no rounding. */
LUMIM_CALL int32_t fixed_sine_q27(int32_t steps)
{
    steps %= FX_TURN;
    if (steps < 0) steps += FX_TURN;
    int32_t whole = steps / FX_STEPS, part = steps % FX_STEPS, s0 = fx_sin_deg(whole), s1 = fx_sin_deg(whole + 1);
    return s0 * FX_STEPS + (s1 - s0) * part;
}

/* sin of `u` 1/4096 degrees, any `u`. */
LUMIM_FN float fx_sin_u(int32_t u)
{
    return (float) fixed_sine_q27(u) * (1.0f / (32768.0f * FX_STEPS));
}

/* (`high` x 2^32 + `low`) mod FX_TURN for `high` under 2^21, 11 bits a step: FX_TURN under 2^21 keeps each in 32 bits. */
LUMIM_FN uint32_t turn_remainder(uint32_t high, uint32_t low)
{
    uint32_t rest = high % FX_TURN;
    rest = (rest << 11 | low >> 21) % FX_TURN;
    rest = (rest << 11 | (low >> 10 & 0x7FFu)) % FX_TURN;
    return (rest << 10 | (low & 0x3FFu)) % FX_TURN;
}

/* round(fmod(degrees, 360) x 4096), halves away from zero, in -FX_TURN..FX_TURN, exactly, from the double's bits in 32-bit words (a float's degrees
 * are a double's); NaN and the infinities read 0. @cost O(shift / 11) per call; shift <= 88, a float's 2^128 degrees: bounded */
LUMIM_CALL int32_t fixed_turn_steps_words(uint32_t high, uint32_t low)
{
    uint32_t magnitude = 0;
    int exponent = (int) (high >> 20 & 0x7FFu);
    if (exponent == 0x7FF) return 0;
    bool negative = high >> 31;
    high = (high & 0xFFFFFu) | (exponent ? 1u << 20 : 0u);   /* the mantissa's top 21 bits over `low` */
    int shift = (exponent ? exponent : 1) - 1075 + 12;   /* |degrees| x 4096 = mantissa x 2^shift */
    if (shift >= 0) {   /* whole steps: the mantissa's remainder, doubled up 11 bits at a time */
        magnitude = turn_remainder(high, low);
        for (; shift > 0; shift -= 11) magnitude = (magnitude << (shift < 11 ? shift : 11)) % FX_TURN;
    } else if (shift >= -53) {   /* the steps over `fraction` bits, a turn's worth of them, and the bit under them rounds up */
        int fraction = -shift;
        uint32_t whole_high = fraction < 32 ? high >> fraction : 0u;
        uint32_t whole_low = fraction < 32 ? low >> fraction | high << (32 - fraction) : high >> (fraction - 32);
        uint32_t half = fraction <= 32 ? low >> (fraction - 1) & 1u : high >> (fraction - 33) & 1u;
        magnitude = turn_remainder(whole_high, whole_low) + half;
    }
    return negative ? -(int32_t) magnitude : (int32_t) magnitude;
}

/* fixed_turn_steps_words() of a double. */
static inline int32_t fixed_turn_steps_double(double degrees)
{
    _Static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "the double's high word is its second");
    uint32_t words[2];
    memcpy(words, &degrees, sizeof words);
    return fixed_turn_steps_words(words[1], words[0]);
}

/* sin of `a` degrees: single precision below 2048 degrees, where it holds a 1/4096 step exactly, and from there the
 * turn's steps from the double's bits. */
LUMIM_CALL double fx_sin_d(double a)
{
    if (!(a > -1e15 && a < 1e15)) return 0.0;   /* NaN and the infinities: a stated 0, never NaN */
    int32_t u;
    if (a > -2048.0 && a < 2048.0) {
        u = lumilang_round_float((float) a * FX_STEPS);
    } else {
        u = fixed_turn_steps_double(a);
    }
    return (double) fx_sin_u(u);
}

/* ------------------------------------------------------ fixed point --- */
/* `first` x `second`, unsigned or two's complement, as 64 bits in two words, with no 64-bit type and no libgcc:
 * FIXED_PRODUCT is the ISA's own where it has one (RV32M mulhu and mulh, Xtensa MUL32_HIGH muluh and mulsh, each beside
 * the 32-bit multiply; x86 mul and imul, ARM and AArch64 umull and smull, both words at once); elsewhere (wasm32) the
 * product comes from four 16-bit products. Every form is inlined: a call costs more than the work. @req FMT-30 */
#if defined(__riscv) && __riscv_xlen == 32 && (defined(__riscv_mul) || defined(__riscv_zmmul))   /* Zmmul: the multiplies without the divides */
#define FIXED_UNSIGNED "mulhu"
#define FIXED_SIGNED "mulh"
#elif defined(__XTENSA__) && defined(__XCHAL_HAVE_MUL32_HIGH) && __XCHAL_HAVE_MUL32_HIGH   /* the toolchain's core configuration */
#define FIXED_UNSIGNED "muluh"
#define FIXED_SIGNED "mulsh"
#endif
#if defined(FIXED_UNSIGNED)
#define FIXED_PRODUCT(op, high, low, first, second) \
    do { __asm__(op " %0, %1, %2" : "=r"(high) : "r"(first), "r"(second)); (low) = (uint32_t) (first) * (uint32_t) (second); } while (0)
#elif defined(__x86_64__) || defined(__i386__)
#if defined(__clang__)
#define FIXED_OPERAND "r"   /* clang spills an "rm" operand to the stack (Android x86_64) */
#else
#define FIXED_OPERAND "rm"
#endif
#define FIXED_PRODUCT(op, high, low, first, second) __asm__(op " %3" : "=a"(low), "=d"(high) : "a"(first), FIXED_OPERAND(second) : "cc")
#define FIXED_UNSIGNED "mull"
#define FIXED_SIGNED "imull"
#elif defined(__aarch64__)   /* hazard: low's register keeps the high word above bit 31; a 32-bit asm output promises nothing there */
#define FIXED_PRODUCT(op, high, low, first, second) __asm__(op " %x0, %w2, %w3\n\tlsr %x1, %x0, #32" : "=r"(low), "=r"(high) : "r"(first), "r"(second))
#define FIXED_UNSIGNED "umull"
#define FIXED_SIGNED "smull"
#elif defined(__arm__) && __ARM_ARCH >= 6 && (!defined(__thumb__) || defined(__thumb2__))   /* Thumb-1 has no umull */
#define FIXED_PRODUCT(op, high, low, first, second) __asm__(op " %0, %1, %2, %3" : "=r"(low), "=r"(high) : "r"(first), "r"(second))
#define FIXED_UNSIGNED "umull"
#define FIXED_SIGNED "smull"
#endif
#define FIXED_INLINE LUMIM_FN inline __attribute__((always_inline))

/* `first` x `second` in two words from four 16-bit products: the core of an ISA without a 32-bit high multiply. */
FIXED_INLINE void fixed_product_halves(uint32_t first, uint32_t second, uint32_t *high, uint32_t *low)
{
    uint32_t first_low = first & 0xFFFFu, first_high = first >> 16, second_low = second & 0xFFFFu, second_high = second >> 16;
    uint32_t carry = (first_low * second_low >> 16) + first_high * second_low;   /* at most 2^32 - 2^16 */
    uint32_t middle = (carry & 0xFFFFu) + first_low * second_high;
    *high = first_high * second_high + (carry >> 16) + (middle >> 16);
    *low = first * second;
}

/* The same, two's complement: the unsigned product, less each negative factor's partner from the high word. */
FIXED_INLINE void fixed_signed_product_halves(int32_t first, int32_t second, uint32_t *high, uint32_t *low)
{
    fixed_product_halves((uint32_t) first, (uint32_t) second, high, low);
    *high -= (first < 0 ? (uint32_t) second : 0u) + (second < 0 ? (uint32_t) first : 0u);
}

/* `first` x `second`, unsigned, as 64 bits in two words. */
FIXED_INLINE void fixed_multiply_wide(uint32_t first, uint32_t second, uint32_t *high, uint32_t *low)
{
#if defined(FIXED_PRODUCT)
    FIXED_PRODUCT(FIXED_UNSIGNED, *high, *low, first, second);
#else
    fixed_product_halves(first, second, high, low);
#endif
}

/* `first` x `second` as a signed 64-bit value in two words, `*high` holding the sign. */
FIXED_INLINE void fixed_multiply_signed(int32_t first, int32_t second, uint32_t *high, uint32_t *low)
{
#if defined(FIXED_PRODUCT)
    FIXED_PRODUCT(FIXED_SIGNED, *high, *low, first, second);
#else
    fixed_signed_product_halves(first, second, high, low);
#endif
}

/* `first` x `second` - `third` x `fourth`, exact, as a signed value in two words. */
FIXED_INLINE void fixed_cross_wide(int32_t first, int32_t second, int32_t third, int32_t fourth, uint32_t *high, uint32_t *low)
{
    uint32_t first_high, first_low, second_high, second_low;
    fixed_multiply_signed(first, second, &first_high, &first_low);
    fixed_multiply_signed(third, fourth, &second_high, &second_low);
    *high = first_high - second_high - (first_low < second_low);
    *low = first_low - second_low;
}

/* The sign of `first` x `second` - `third` x `fourth`: -1, 0 or 1. */
FIXED_INLINE int fixed_cross_sign(int32_t first, int32_t second, int32_t third, int32_t fourth)
{
    uint32_t high, low;
    fixed_cross_wide(first, second, third, fourth, &high, &low);
    return (int32_t) high < 0 ? -1 : (high | low) != 0;
}

/* A signed two-word value >> shift, floored, as its low 32 bits; shift 1..32. */
FIXED_INLINE int32_t fixed_wide_floor(uint32_t high, uint32_t low, unsigned shift)
{
    return (int32_t) (shift == 32 ? high : high << (32 - shift) | low >> shift);
}

/* A signed two-word value / 2^shift rounded half up, as (value + 2^(shift - 1)) >> shift; shift 1..32, the result in 32 bits. */
FIXED_INLINE int32_t fixed_wide_round(uint32_t high, uint32_t low, unsigned shift)
{
    uint32_t half = 1u << (shift - 1);
    low += half;
    return fixed_wide_floor(high + (low < half), low, shift);
}

/* `first` x `second` / 2^shift rounded half up, exact; shift 1..32, the result in 32 bits. */
FIXED_INLINE int32_t fixed_multiply_round(int32_t first, int32_t second, unsigned shift)
{
    uint32_t high, low;
    fixed_multiply_signed(first, second, &high, &low);
    return fixed_wide_round(high, low, shift);
}

/* floor(`factor` x `part` / `whole`) for `part` < `whole` < 2^31, in 32 bits: one division where the product fits a
 * word, else a restoring step a bit of factor. No call, so a caller stays a leaf. */
FIXED_INLINE uint32_t lumim_share_of(uint32_t factor, uint32_t part, uint32_t whole)   // namecheck: ok lumim_ is this header's prefix
{
    uint32_t share = 0, carried = 0, high, low;
    fixed_multiply_wide(factor, part, &high, &low);
    if (!high) return low / whole;
    for (int bit = 31 - __builtin_clz(factor); bit >= 0; bit--) {   /* carried < whole < 2^31, so doubling it and adding part fit */
        share <<= 1;
        carried <<= 1;
        if (carried >= whole) carried -= whole, share++;
        if (factor >> bit & 1) carried += part;
        if (carried >= whole) carried -= whole, share++;
    }
    return share;
}

/* floor(`factor` x `magnitude` / `whole`) modulo 2^32 in 32 bits, for 0 < `whole` < 2^31: the multiplier split at the
 * divisor, then the remainder's share. */
static inline uint32_t lumim_scale_magnitude(uint32_t factor, uint32_t magnitude, uint32_t whole)   // namecheck: ok lumim_ is this header's prefix
{
    return factor * (magnitude / whole) + lumim_share_of(factor, magnitude % whole, whole);
}

/* lumim_scale_truncated() where the product takes two words. */
LUMIM_CALL int32_t lumim_scale_truncated_wide(int32_t value, int32_t multiplier, int32_t divisor)   // namecheck: ok lumim_ is this header's prefix
{
    uint32_t factor = value < 0 ? 0u - (uint32_t) value : (uint32_t) value;
    uint32_t quotient = lumim_scale_magnitude(factor, multiplier < 0 ? 0u - (uint32_t) multiplier : (uint32_t) multiplier, (uint32_t) divisor);
    return (int32_t) ((value < 0) != (multiplier < 0) ? 0u - quotient : quotient);
}

/* trunc(`value` x `multiplier` / `divisor`) modulo 2^32, as a 64-bit product's cast gives it, in 32 bits, for `divisor` > 0:
 * one division where the product fits a word. */
FIXED_INLINE int32_t lumim_scale_truncated(int32_t value, int32_t multiplier, int32_t divisor)   // namecheck: ok lumim_ is this header's prefix
{
    uint32_t high, low;
    fixed_multiply_signed(value, multiplier, &high, &low);
    return high == (uint32_t) ((int32_t) low >> 31) ? (int32_t) low / divisor : lumim_scale_truncated_wide(value, multiplier, divisor);
}

/* `value` in steps of 2^-shift, rounded half to even from its bits in 32-bit words; NaN 0, past int32 INT32_MIN or INT32_MAX. */
__attribute__((noinline)) LUMIM_FN int32_t double_steps(double value, unsigned shift)   /* hazard: inlined at each caller it costs ~300 B a chip */
{
    uint32_t words[2];
    memcpy(words, &value, sizeof words);
    bool big = __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__;
    uint32_t high = words[!big], low = words[big];
    int exponent = (int) (high >> 20 & 0x7FFu) - 1023 + (int) shift;
    bool negative = high >> 31;
    if (exponent >= 31) return exponent - (int) shift == 1024 && ((high & 0xFFFFFu) | low) ? 0 : negative ? INT32_MIN : INT32_MAX;
    if (exponent < -1) return 0;   /* under half a step */
    uint32_t top = 1u << 31 | (high & 0xFFFFFu) << 11 | low >> 21;   /* the mantissa's 32 leading bits; 21 more in low */
    uint32_t raw = exponent < 0 ? 0 : top >> (31 - exponent), under = exponent < 0 ? top : top << (exponent + 1);
    raw += under > 1u << 31 || (under == 1u << 31 && ((low & 0x1FFFFFu) || (raw & 1u)));
    return negative ? (int32_t) (0u - raw) : raw > INT32_MAX ? INT32_MAX : (int32_t) raw;
}

/* raw / 2^`fraction` as a float, rounded to nearest, ties to even, as (float) raw / 2^fraction is: from its bits, for a
 * target without an FPU (c3), where the conversion and the multiply are soft-float calls. A normal float only. */
LUMIM_FN float fixed_to_float(int32_t raw, int fraction)
{
    uint32_t magnitude = raw < 0 ? 0u - (uint32_t) raw : (uint32_t) raw, mantissa, bits;
    if (!magnitude) return 0.0f;
    int top = 31 - __builtin_clz(magnitude), exponent = top - fraction + 127;
    if (top <= 23) {
        mantissa = magnitude << (23 - top);
    } else {
        unsigned shift = (unsigned) top - 23;
        uint32_t half = 1u << (shift - 1), rest = magnitude & ((half << 1) - 1);
        mantissa = magnitude >> shift;
        mantissa += rest > half || (rest == half && (mantissa & 1));
        if (mantissa >> 24) {   /* rounded up to 2^24: one exponent step */
            mantissa >>= 1;
            exponent++;
        }
    }
    bits = (uint32_t) (raw < 0) << 31 | (uint32_t) exponent << 23 | (mantissa & 0x7FFFFFu);
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

/* `numerator` / `divisor` / 2^`fraction` (both under 2^31, divisor not 0) as a float, rounded once: 31 quotient bits, the
 * rest jammed into the last (round to odd), so fixed_to_float() rounds as the exact value rounds. */
/* @cost O(61) per call; bounded: one quotient bit a step past the whole part */
LUMIM_CALL float fixed_quotient_to_float(uint32_t numerator, uint32_t divisor, int fraction)
{
    if (!numerator) return 0.0f;
    uint32_t quotient = numerator / divisor, rest = numerator % divisor;
    for (; quotient < 1u << 30; fraction++) {
        rest <<= 1;
        quotient = quotient << 1 | (rest >= divisor);
        if (rest >= divisor) rest -= divisor;
    }
    return fixed_to_float((int32_t) (quotient | (rest != 0)), fraction);
}

/* floor(sqrt((high x 2^32 + low) / divisor) x 2^*fraction) in [2^30, 2^31), and in `*inexact` whether that dropped
 * anything; divisor in [1, 2^31), the radicand not 0. A long division feeds a restoring square root two quotient bits a
 * step, so neither word passes 32 bits and the floor of the floor is the floor. */
/* @cost O(62) per call; bounded: two quotient bits and one root bit a step, at most 31 + 16 steps */
LUMIM_CALL uint32_t fixed_root_of_quotient(uint32_t high, uint32_t low, uint32_t divisor, int *fraction, bool *inexact)
{
    int lead = (high ? __builtin_clz(high) : 32 + __builtin_clz(low)) & ~1, step = lead / 2 - 32;   /* whole pairs first */
    if (lead >= 32) high = low << (lead - 32), low = 0;
    else if (lead) high = high << lead | low >> (32 - lead), low <<= lead;
    uint32_t rest = 0, root = 0, left = 0;
    for (; root < 1u << 30; step++) {
        uint32_t pair = 0;
        for (int bit = 0; bit < 2; bit++) {
            rest = rest << 1 | high >> 31;
            high = high << 1 | low >> 31;
            low <<= 1;
            pair = pair << 1 | (rest >= divisor);
            if (rest >= divisor) rest -= divisor;
        }
        uint32_t carry = left >> 30, trial = root << 2 | 1;   /* left <= 2 root: past 32 bits it passes the trial */
        left = left << 2 | pair;
        if (carry || left >= trial) left -= trial, root = root << 1 | 1;
        else root <<= 1;
    }
    *fraction = step;
    *inexact = rest || left || high || low;
    return root;
}

/* atan(2^-k) in degrees x 2^24, k = 0..27: one vectoring step each. */
static const int32_t FIXED_ARCTANGENT_STEPS[28] = {
    754974720, 445687602, 235489088, 119537938, 60000934, 30029717, 15018523, 7509720, 3754917, 1877466, 938734,
    469367, 234684, 117342, 58671, 29335, 14668, 7334, 3667, 1833, 917, 458, 229, 115, 57, 29, 14, 7,
};

/* The vector (`across`, `up`), across > 0, the larger under 2^29, turned onto the x axis: its angle in degrees x 2^24,
 * [0, 90] give or take a last step. CORDIC, 28 vectoring steps, no division; the gain keeps `across` below 2^31. */
/* @cost O(28) per call; bounded: one vectoring step a pass */
LUMIM_CALL int32_t fixed_vector_angle_q24(int32_t across, int32_t up)
{
    int32_t angle = 0;
    for (int step = 0; step < 28; step++) {
        int32_t dx = across >> step, dy = up >> step;
        if (up >= 0) across += dy, up -= dx, angle += FIXED_ARCTANGENT_STEPS[step];
        else across -= dy, up += dx, angle -= FIXED_ARCTANGENT_STEPS[step];
    }
    return angle;
}

/* The angle of (`up`, `across`), two magnitudes of one scale, in degrees x 2^24 as fixed_vector_angle_q24() gives it, over the
 * larger's 29 top bits: within 2e-6 degrees; 0 at the origin. */
LUMIM_FN int32_t fixed_arctangent_q24(uint32_t up, uint32_t across)
{
    if (!up) return 0;
    if (!across) return 90 << 24;
    int shift = 31 - __builtin_clz(up > across ? up : across) - 28;   /* the larger in [2^28, 2^29) */
    return fixed_vector_angle_q24((int32_t) (shift > 0 ? across >> shift : across << -shift), (int32_t) (shift > 0 ? up >> shift : up << -shift));
}

/* 2^(2^-k) x 2^30, k = 1..30; the value language's pow reads the first 24. */
static const uint32_t FIXED_EXPONENT_STEPS[30] = {
    1518500250, 1276901417, 1170923762, 1121280436, 1097253708, 1085434106, 1079572136, 1076653033, 1075196443,
    1074468888, 1074105294, 1073923544, 1073832680, 1073787251, 1073764537, 1073753181, 1073747502, 1073744663,
    1073743244, 1073742534, 1073742179, 1073742001, 1073741913, 1073741868, 1073741846, 1073741835, 1073741830,
    1073741827, 1073741825, 1073741825,
};

/* `power` (Q30) times 2^(2^-(k+1)) for each set bit k of the top `count` bits of `bits`: 2^x from its binary fraction,
 * for the value language's pow and a drag's fling decay. */
/* @cost O(count) per call; bounded: count <= 30 (FIXED_EXPONENT_STEPS) */
LUMIM_CALL uint32_t fixed_power_of_two_steps(uint32_t power, uint32_t bits, int count)
{
    for (int bit = 0; bit < count; bit++)
        if (bits >> (31 - bit) & 1u) {
            uint32_t high, low;
            fixed_multiply_wide(power, FIXED_EXPONENT_STEPS[bit], &high, &low);
            power = high << 2 | low >> 30;
        }
    return power;
}

/* log2 of a nonzero float, its sign ignored (a zero has no leading one: the callers refuse it): the whole part returned,
 * the top `count` of 32 bits of fraction in `fraction` by squaring the mantissa (the rest zero), for the value language's
 * log and a drag's fling time. */
/* @cost O(count) per call; bounded: count <= 32 */
LUMIM_CALL int32_t fixed_log_base_two(float value, uint32_t *fraction, int count)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    int32_t exponent = (int32_t) (bits >> 23 & 0xFF);
    uint32_t mantissa = (bits & 0x7FFFFFu) | (exponent ? 0x800000u : 0);   /* a subnormal has no leading 1 */
    int32_t top = 31 - __builtin_clz(mantissa);
    mantissa <<= 31 - top;   /* [1, 2) in Q31 */
    *fraction = 0;
    for (int bit = 31; bit >= 32 - count; bit--) {
        uint32_t high, low;
        fixed_multiply_wide(mantissa, mantissa, &high, &low);   /* [1, 4) in Q62 */
        if (high >> 31) mantissa = high, *fraction |= 1u << bit;
        else mantissa = high << 1 | low >> 31;
    }
    return top + (exponent ? exponent : 1) - 150;
}

/* round(sqrt(value)) for `value` under 2^63, from lumilang_square_root_wide()'s floor: up where the rest passes root + 1/2. */
LUMIM_FN inline uint32_t fixed_square_root_rounded(uint64_t value)
{
    uint32_t root = lumilang_square_root_wide(value);
    return root + (value - (uint64_t) root * root > root);
}

/* ------------------------------------------------ percent of a length --- */
/* Whether a tie rounds one pixel below half-up, as the double chain hundredths / 100.0 * length / 100.0 placed it: the
 * exact product is whole + 1/2, so the chain falls below only if hundredths / 100 rounded down (`rest` of 25 ulp) by
 * more than half an ulp of the product once times length, and its difference from the centre is exact. */
LUMIM_CALL bool fixed_percent_tie_rounds_down(uint32_t hundredths, uint32_t length, uint32_t whole)
{
    static const uint8_t powers[3] = { 14, 7, 16 };   /* 2^(50 - exponent) mod 25 */
    if (length > 2 * whole + (2u << (whole ? 32 - __builtin_clz(whole) : 0))) return false;   /* the difference is inexact */
    unsigned exponent = 4 + (hundredths >= 3200) + (hundredths >= 6400);   /* floor(log2(hundredths / 100)) */
    unsigned rest = (hundredths % 25) * powers[exponent - 4] % 25;   /* hundredths / 100 = (25 m + rest) / 25 ulp */
    if (rest - 1u > 11u) return false;   /* exact, or rounded up */
    return 2 * rest * length > (25u << (31 - __builtin_clz(hundredths * length / 100) - exponent));   /* half the product's ulp */
}

#define FIXED_PERCENT_LENGTH_MAX 4096
/* `hundredths` of a percent of `length` px as the double chain placed it, in integers; always inline, -Os would call it per axis.
 * @accepts hundredths <= 10000 (a packed coordinate) and 0 <= length <= FIXED_PERCENT_LENGTH_MAX; a line sends a wider box to the float path */
static inline __attribute__((always_inline, unused)) int32_t fixed_percent_pixels(uint16_t hundredths, int32_t length)
{
    uint32_t product = (uint32_t) hundredths * (uint32_t) length, pixels = (product + 5000u) / 10000u;
    if (product % 10000u == 5000u && fixed_percent_tie_rounds_down(hundredths, (uint32_t) length, product / 10000u)) pixels--;
    return (int32_t) pixels;
}

/* ---------------------------------------------------- decimal numbers --- */

/* The double nearest the decimal, as a correct strtod() reads its text: both terms are exact doubles (under 2^31 and
 * 10^9), so IEEE's one division rounds the quotient once (Clinger's fast path). */
LUMIM_FN double lumilang_decimal_nearest(lumilang_decimal_t number, bool negative)
{
    double value = (double) (uint32_t) number.unscaled;
    if (number.scale) value /= (double) LUMILANG_POWERS_OF_TEN[number.scale];
    return negative ? -value : value;
}

/* An ease's sweep, from + (to - from) x p / 1024 rounded half away from zero (lround() of the exact value); |from|,
 * |to| <= 2^29 and 0 <= p <= 1300 (an overshoot's peak) keep every step in int32. @req UI-49 */
LUMIM_FN int32_t fixed_sweep(int32_t from, int32_t to, int32_t p)
{
    int32_t span = to - from, part = (span & 1023) * p;
    int32_t whole = from + (span >> 10) * p + (part >> 10), below = part & 1023;   /* hazard: >> of a negative floors (gcc's arithmetic shift) */
    return whole + (below > 512 || (below == 512 && whole >= 0));
}

/* The finest shift, at most 127 (an int8), at which `value` x 2^shift stays within +-2^29 (fixed_sweep()'s range), from
 * the float's exponent with no floating-point operation; 127 for 0. */
LUMIM_FN int fixed_sweep_shift(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    int exponent = (int) (bits >> 23 & 0xFFu), fit = 155 - exponent + !(bits & 0x7FFFFFu);   /* a power of two reaches 2^29 */
    return exponent && fit < 127 ? fit : 127;
}

/* ------------------------------------------------------------ UTF-8 --- */
/* How many of a text's `length` bytes to keep within `room`: all of them where they fit, else `room` backed to the first
 * byte of a character, so no sequence is cut; reads no byte past `length`. One copy for every text the engine cuts. */
/* @cost O(room) per call; bounded: one character's continuation bytes, 3 in valid UTF-8, `room` in invalid text */
LUMIM_CALL size_t utf8_cut_length(const char *text, size_t length, size_t room)
{
    if (room >= length) return length;
    while (room && ((uint8_t) text[room] & 0xC0) == 0x80) room--;
    return room;
}

#endif
