/* Trig in degrees from one table (5.1e-5), as the Q16 fixed point the expression evaluator computes in (UI-42) and as
 * the float or double a line or a dial computes in: atan2, asin, acos, sqrt, hypot, log2 and exp2 in Q16, atan2 in degrees
 * x 2^24 for a drag's angle. Not libm: an esp32c3 has no FPU, an esp32s3 single precision only, and fixed point gives the
 * same bits on every target. A packed line point's percent of a box, a document's decimal as Q16, libm's rounding and
 * remainder in integers.
 * @req UI-42 */
#ifndef LUMILANG_MATH_H
#define LUMILANG_MATH_H
#include <math.h>
#include <stdbool.h>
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
LUMIM_FN int32_t fx_sin_deg(int32_t d)
{
    return d <= 90 ? FX_SIN90[d] : d <= 180 ? FX_SIN90[180 - d] : d <= 270 ? -FX_SIN90[d - 180] : -FX_SIN90[360 - d];
}

/* `radius` x sin(`d` degrees), d whole in 0..360, truncated toward zero: a dial tick or needle end's offset. */
LUMIM_FN int32_t fixed_sine_offset(int32_t radius, int32_t d) { return radius * fx_sin_deg(d) / 32768; }

/* sin of `steps` 1/4096 degrees (0 <= steps < FX_TURN) x 2^27, interpolated between whole degrees: exact, no rounding. */
LUMIM_FN int32_t fixed_sine_q27(int32_t steps)
{
    int32_t whole = steps / FX_STEPS, part = steps % FX_STEPS, s0 = fx_sin_deg(whole), s1 = fx_sin_deg(whole + 1);
    return s0 * FX_STEPS + (s1 - s0) * part;
}

/* sin of `u` 1/4096 degrees, any `u`. */
LUMIM_FN float fx_sin_u(int32_t u)
{
    u %= FX_TURN;
    if (u < 0) u += FX_TURN;
    return (float) fixed_sine_q27(u) * (1.0f / (32768.0f * FX_STEPS));
}

/* round(fmod(degrees, 360) x 4096), halves away from zero, in -FX_TURN..FX_TURN, exactly, from the double's bits (a float's degrees
 * are a double's); NaN and the infinities read 0. @cost O(shift / 32) per call; shift <= 88, a float's 2^128 degrees: bounded */
LUMIM_CALL int32_t fixed_turn_steps_double(double degrees)
{
    uint64_t bits;
    memcpy(&bits, &degrees, sizeof bits);
    int exponent = (int) (bits >> 52 & 0x7FF);
    if (exponent == 0x7FF) return 0;
    uint64_t mantissa = (bits & (((uint64_t) 1 << 52) - 1)) | (exponent ? (uint64_t) 1 << 52 : 0), magnitude = 0;
    int shift = (exponent ? exponent : 1) - 1075 + 12;   /* |degrees| x 4096 = mantissa x 2^shift */
    if (shift >= 0) {   /* whole steps: the mantissa's remainder, doubled up 32 bits at a time */
        magnitude = mantissa % FX_TURN;
        for (; shift > 0; shift -= 32) magnitude = (magnitude << (shift < 32 ? shift : 32)) % FX_TURN;
    } else if (shift >= -53) {   /* `fraction` bits of a step: one turn's worth of it, rounded half up once; under half a step is 0 */
        int fraction = -shift;
        uint64_t period = (uint64_t) FX_TURN << (fraction < 32 ? fraction : 32);   /* from 33 bits, more than any mantissa */
        if (fraction <= 32 && mantissa >= period) mantissa %= period;
        magnitude = (mantissa + ((uint64_t) 1 << (fraction - 1))) >> fraction;
    }
    return bits >> 63 ? -(int32_t) magnitude : (int32_t) magnitude;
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

/* fx_sin_d() of a float: the same step for the same input, and its result. */
LUMIM_CALL float fx_sin_f(float a)
{
    if (!(a > -2048.0f && a < 2048.0f)) return (float) fx_sin_d(a);
    return fx_sin_u(lumilang_round_float(a * FX_STEPS));
}

/* ------------------------------------------------------ Q16 fixed point --- */
/* A number as value x 2^16 in an int64 (its `raw`): the expression evaluator's (UI-42). Every rounding to the grid
 * is to nearest, ties to even. A caller keeps |raw| <= 2^62, so a sum or a rounding step never overflows. */
typedef int64_t q16_t;
#define Q16_ONE ((q16_t) 1 << 16)

/* `value` / 2^`shift` rounded to nearest, ties to even; shift 1..62, |value| <= 2^62 (an arithmetic >> floors). */
LUMIM_FN inline int64_t q16_shift_round(int64_t value, unsigned shift)
{
    return (value + (((int64_t) 1 << (shift - 1)) - 1) + ((value >> shift) & 1)) >> shift;
}

/* `value` on a grid of 2^-shift (Q16 at 16), rounded once from its bits (no float arithmetic: a soft-float core pays none); NaN
 * is 0, and past 2^62 steps it is INT64_MIN or INT64_MAX for the caller to hold. */
__attribute__((noinline)) LUMIM_FN int64_t double_steps(double value, unsigned shift)   /* hazard: inlined at each caller it costs ~300 B a chip */
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    int exponent = (int) (bits >> 52 & 0x7FFu) - 1023 + (int) shift;
    bool negative = bits >> 63;
    if (exponent >= 62) return exponent - (int) shift == 1024 && (bits << 12) ? 0 : negative ? INT64_MIN : INT64_MAX;
    if (exponent < -2) return 0;   /* under half a step */
    uint64_t mantissa = (bits & 0xFFFFFFFFFFFFFull) | 1ull << 52, raw;
    int drop = 52 - exponent;   /* raw = mantissa x 2^-drop, drop in [-9, 54] */
    if (drop <= 0) {
        raw = mantissa << -drop;
    } else {
        uint64_t half = (uint64_t) 1 << (drop - 1), rest = mantissa & ((half << 1) - 1);
        raw = mantissa >> drop;
        raw += rest > half || (rest == half && (raw & 1));
    }
    return negative ? -(int64_t) raw : (int64_t) raw;
}

/* raw / 2^16 as a double, built from its bits: exact below 2^53 raw (every value under 2^37); past it the conversion
 * rounds once. No target here has a double FPU, and libgcc's int64 conversion and multiply are soft-double calls. */
LUMIM_FN double q16_to_double(int64_t raw)
{
    uint64_t magnitude = raw < 0 ? 0 - (uint64_t) raw : (uint64_t) raw, bits;
    if (!magnitude || magnitude >> 53) return (double) raw * (1.0 / 65536);
    int top = 63 - __builtin_clzll(magnitude);   /* the leading bit, 0..52 */
    bits = (uint64_t) (raw < 0) << 63 | (uint64_t) (top - 16 + 1023) << 52 | ((magnitude << (52 - top)) & ((1ull << 52) - 1));
    double value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

/* raw / 2^`fraction` as a float, rounded to nearest, ties to even, as (float) raw / 2^fraction is: from its bits, for a
 * target without an FPU (c3), where the conversion and the multiply are soft-float calls. fraction 0..62. */
LUMIM_FN float fixed_to_float(int64_t raw, int fraction)
{
    uint64_t magnitude = raw < 0 ? 0 - (uint64_t) raw : (uint64_t) raw;
    if (!magnitude) return 0.0f;
    int top = 63 - __builtin_clzll(magnitude), exponent = top - fraction + 127;   /* a normal float */
    uint32_t mantissa, bits;
    if (top <= 23) {
        mantissa = (uint32_t) magnitude << (23 - top);
    } else {
        unsigned shift = (unsigned) top - 23;
        uint64_t half = (uint64_t) 1 << (shift - 1), rest = magnitude & ((half << 1) - 1);
        mantissa = (uint32_t) (magnitude >> shift);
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

/* raw / 2^16 as a float: (float) raw / 65536 without the soft-float calls. */
LUMIM_FN float q16_to_float(int64_t raw) { return fixed_to_float(raw, 16); }

/* `numerator` / `divisor` rounded to nearest, ties to even; `divisor` not 0, |numerator| < 2^63. */
LUMIM_FN int64_t q16_divide_round(int64_t numerator, int64_t divisor)
{
    bool negative = (numerator < 0) != (divisor < 0);
    uint64_t top = numerator < 0 ? 0 - (uint64_t) numerator : (uint64_t) numerator;
    uint64_t bottom = divisor < 0 ? 0 - (uint64_t) divisor : (uint64_t) divisor;
    uint64_t quotient = top / bottom, rest = top - quotient * bottom;
    quotient += rest > bottom - rest || (rest == bottom - rest && (quotient & 1));
    return negative ? -(int64_t) quotient : (int64_t) quotient;
}

/* `degrees` (Q16) in 1/4096 degrees, rounded half away from zero as fx_sin_d() rounds, reduced to [0, FX_TURN). */
LUMIM_FN int32_t fixed_turn_steps(q16_t degrees)
{
    int64_t steps = degrees >= 0 ? (degrees + 8) >> 4 : -((8 - degrees) >> 4);
    int32_t step = steps == (int32_t) steps ? (int32_t) steps % FX_TURN : (int32_t) (steps % FX_TURN);
    return step < 0 ? step + FX_TURN : step;
}

/* sin of `degrees` (Q16) as Q16: the table's exact interpolation, rounded once. */
LUMIM_CALL q16_t fixed_sine_q16(q16_t degrees) { return q16_shift_round(fixed_sine_q27(fixed_turn_steps(degrees)), 11); }

/* tan of `degrees` (Q16) as Q16: the two interpolations' quotient, rounded once; 0 where cos is 0. */
LUMIM_CALL q16_t fixed_tangent_q16(q16_t degrees)
{
    int32_t step = fixed_turn_steps(degrees), cosine = fixed_sine_q27((step + FX_TURN / 4) % FX_TURN);
    return cosine ? q16_divide_round((int64_t) fixed_sine_q27(step) * Q16_ONE, cosine) : 0;
}

/* atan(2^-k) in degrees x 2^24, k = 0..27: one vectoring step each. */
static const int32_t FIXED_ARCTANGENT_STEPS[28] = {
    754974720, 445687602, 235489088, 119537938, 60000934, 30029717, 15018523, 7509720, 3754917, 1877466, 938734,
    469367, 234684, 117342, 58671, 29335, 14668, 7334, 3667, 1833, 917, 458, 229, 115, 57, 29, 14, 7,
};

/* The angle of (y, x) in degrees x 2^24, in (-180, 180]; 0 at the origin. `y` and `x` share any scale. CORDIC over
 * 29 significant bits: within 2e-6 degrees, no division. */
LUMIM_CALL int64_t fixed_arctangent_two_q24(int64_t y, int64_t x)
{
    uint64_t up = y < 0 ? 0 - (uint64_t) y : (uint64_t) y, across = x < 0 ? 0 - (uint64_t) x : (uint64_t) x;
    if (!up && !across) return 0;
    int64_t degrees;
    if (!up) {
        degrees = 0;
    } else if (!across) {
        degrees = (int64_t) 90 << 24;
    } else {
        int shift = 63 - __builtin_clzll(up > across ? up : across) - 28;   /* the larger in [2^28, 2^29) */
        int32_t vector_x = (int32_t) (shift > 0 ? across >> shift : across << -shift);
        int32_t vector_y = (int32_t) (shift > 0 ? up >> shift : up << -shift), angle = 0;
        for (int step = 0; step < 28; step++) {   /* turn the vector onto the x axis; the gain keeps vector_x below 2^31 */
            int32_t dx = vector_x >> step, dy = vector_y >> step;
            if (vector_y >= 0) {
                vector_x += dy;
                vector_y -= dx;
                angle += FIXED_ARCTANGENT_STEPS[step];
            } else {
                vector_x -= dy;
                vector_y += dx;
                angle -= FIXED_ARCTANGENT_STEPS[step];
            }
        }
        degrees = angle;
    }
    if (x < 0) degrees = ((int64_t) 180 << 24) - degrees;
    return y < 0 ? -degrees : degrees;
}

/* fixed_arctangent_two_q24() in Q16, rounded to nearest, ties to even. */
LUMIM_CALL q16_t fixed_arctangent_two_q16(int64_t y, int64_t x) { return q16_shift_round(fixed_arctangent_two_q24(y, x), 8); }

/* round(sqrt(value)), bit by bit: no division. */
LUMIM_FN uint64_t integer_square_root_64(uint64_t value)
{
    uint64_t root = 0, bit = (uint64_t) 1 << 62;
    while (bit > value) bit >>= 2;
    for (; bit; bit >>= 2) {
        if (value >= root + bit) {
            value -= root + bit;
            root = (root >> 1) + bit;
        } else {
            root >>= 1;
        }
    }
    return root + (value > root);   /* value is now the remainder: above root, sqrt is past root + 1/2 */
}

/* asin and acos of `value` (Q16) in degrees, [-90, 90] and [0, 180]; 0 outside [-1, 1]. cos as (1-x)(1+x), exact. */
LUMIM_CALL q16_t fixed_arcsine_q16(q16_t value, bool cosine)
{
    if (value > Q16_ONE || value < -Q16_ONE) return 0;
    int64_t side = (int64_t) integer_square_root_64((uint64_t) ((Q16_ONE - value) * (Q16_ONE + value)) << 30), along = value * (1 << 15);
    return cosine ? fixed_arctangent_two_q16(side, along) : fixed_arctangent_two_q16(along, side);
}

/* sqrt of `value` (Q16) as Q16, rounded once below 2^31 (past it within 2^-31 relative); 0 for 0 or less. */
LUMIM_CALL q16_t fixed_square_root_q16(q16_t value)
{
    if (value <= 0) return 0;
    uint64_t magnitude = (uint64_t) value;
    unsigned shift = 0;
    for (; magnitude >> 47; shift++) magnitude >>= 2;   /* magnitude << 16 stays below 2^63 */
    return (q16_t) (integer_square_root_64(magnitude << 16) << shift);
}

/* hypot of two Q16 numbers as Q16: the root of a 64-bit sum of squares, rounded once below 2^15. */
LUMIM_CALL q16_t fixed_hypotenuse_q16(q16_t x, q16_t y)
{
    uint64_t across = x < 0 ? 0 - (uint64_t) x : (uint64_t) x, up = y < 0 ? 0 - (uint64_t) y : (uint64_t) y;
    unsigned shift = 0;
    for (; (across | up) >> 31; shift++) {
        across >>= 1;
        up >>= 1;
    }
    uint64_t sum = (uint64_t) (uint32_t) across * (uint32_t) across + (uint64_t) (uint32_t) up * (uint32_t) up;
    return (q16_t) (integer_square_root_64(sum) << shift);
}

/* log2 of a positive Q16 `raw`, x 2^32: the exponent, then 32 bits by squaring a 32-bit mantissa; within 2^-26. */
LUMIM_CALL int64_t fixed_log_base_two_q32(uint64_t raw)
{
    int top = 63 - __builtin_clzll(raw);
    uint32_t mantissa = (uint32_t) (top >= 31 ? raw >> (top - 31) : raw << (31 - top));   /* [1, 2) in Q31 */
    int64_t result = (int64_t) (top - 16) * ((int64_t) 1 << 32);
    for (int bit = 31; bit >= 0; bit--) {
        uint64_t square = (uint64_t) mantissa * mantissa;   /* [1, 4) in Q62 */
        if (square >> 63) {
            mantissa = (uint32_t) (square >> 32);
            result += (int64_t) 1 << bit;
        } else {
            mantissa = (uint32_t) (square >> 31);
        }
    }
    return result;
}

/* 2^(2^-k) x 2^30, k = 1..30. */
static const uint32_t FIXED_EXPONENT_STEPS[30] = {
    1518500250, 1276901417, 1170923762, 1121280436, 1097253708, 1085434106, 1079572136, 1076653033, 1075196443,
    1074468888, 1074105294, 1073923544, 1073832680, 1073787251, 1073764537, 1073753181, 1073747502, 1073744663,
    1073743244, 1073742534, 1073742179, 1073742001, 1073741913, 1073741868, 1073741846, 1073741835, 1073741830,
    1073741827, 1073741825, 1073741825,
};

/* 2^(`exponent` / 2^32) as Q16, within 2^-24 relative; `exponent` below 46 x 2^32, 0 under the grid. */
LUMIM_CALL q16_t fixed_power_of_two_q16(int64_t exponent)
{
    int32_t whole = (int32_t) (exponent >> 32);
    uint32_t fraction = (uint32_t) exponent;
    uint64_t power = (uint64_t) 1 << 30;   /* 2^fraction in Q30, a factor per bit */
    for (int bit = 0; bit < 30; bit++)
        if (fraction >> (31 - bit) & 1) power = power * FIXED_EXPONENT_STEPS[bit] >> 30;
    int shift = whole + 16 - 30;
    if (shift >= 0) return (q16_t) (power << shift);
    return shift < -40 ? 0 : q16_shift_round((int64_t) power, (unsigned) -shift);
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

/* The leading `D*[.D*]` of [text, end) as whole + frac / 10^digits in double: what lumilang_decimal_parse() refuses. */
/* @cost O(len) per call; len <= 200 (an expression's source) */
LUMIM_FN double lumilang_digits_double(const char *text, const char *end)
{
    double whole = 0, frac = 0, scale = 1;
    for (; text < end && *text >= '0' && *text <= '9'; text++) whole = whole * 10 + (*text - '0');
    if (text < end && *text == '.') {
        for (text++; text < end && *text >= '0' && *text <= '9'; text++) {
            frac = frac * 10 + (*text - '0');
            scale *= 10;
        }
    }
    return whole + frac / scale;
}

/* lumilang_digits_double() of the same digits, bit for bit: whole and frac are exact below 2^31 either way. */
LUMIM_FN double lumilang_decimal_double(lumilang_decimal_t number)
{
    uint32_t unscaled = (uint32_t) number.unscaled, power = LUMILANG_POWERS_OF_TEN[number.scale];
    return (double) (unscaled / power) + (double) (unscaled % power) / (double) power;
}

/* `number` on the Q16 grid with one rounding (to nearest, ties to even): the evaluator's literal. */
LUMIM_FN q16_t lumilang_decimal_q16(lumilang_decimal_t number)
{
    return q16_divide_round((int64_t) number.unscaled * Q16_ONE, (int64_t) LUMILANG_POWERS_OF_TEN[number.scale]);
}

/* The digits after a point at `text`, up to `end`, as 17 decimals; `*beyond`: a non-zero digit past them. */
/* @cost O(len) per call; len <= 200 (an expression's source) */
LUMIM_FN uint64_t lumilang_fraction_17(const char *text, const char *end, bool *beyond)
{
    uint64_t fraction = 0;
    unsigned decimals = 0;
    *beyond = false;
    for (; text < end && *text >= '0' && *text <= '9'; text++) {
        if (decimals == 17) {
            *beyond |= *text != '0';
            continue;
        }
        fraction = fraction * 10 + (uint64_t) (*text - '0');
        decimals++;
    }
    for (; decimals < 17; decimals++) fraction *= 10;
    return fraction;
}

/* The leading `D*[.D*]` of [text, end) on the Q16 grid, exactly rounded once, held at `limit`: what
 * lumilang_decimal_parse() refuses (past 9 decimals or an int32). A rounding boundary (k + 1/2) / 2^16 has at most 17
 * decimals, so 17 decide the step and a later non-zero digit only breaks a tie. */
/* @cost O(len) per call; len <= 200 (an expression's source) */
LUMIM_FN q16_t lumilang_digits_q16(const char *text, const char *end, q16_t limit)
{
    uint64_t whole = 0, fraction = 0;   /* fraction: 17 decimals, x 2^16 / 10^17 = / (2 x 5^17) */
    bool beyond = false;
    for (; text < end && *text >= '0' && *text <= '9'; text++)
        whole = whole > (uint64_t) (limit >> 16) ? whole : whole * 10 + (uint64_t) (*text - '0');
    if (text < end && *text == '.') fraction = lumilang_fraction_17(text + 1, end, &beyond);
    if (whole > (uint64_t) (limit >> 16)) return limit;
    const uint64_t step = 1525878906250ull;   /* 10^17 / 2^16 */
    uint64_t quotient = fraction / step, rest = fraction - quotient * step;
    quotient += rest > step - rest || (rest == step - rest && (beyond || (quotient & 1)));
    q16_t raw = (q16_t) (whole << 16) + (q16_t) quotient;
    return raw > limit ? limit : raw;
}

/* The double nearest the decimal, as a correct strtod() reads its text: both terms are exact doubles (under 2^31 and
 * 10^9), so IEEE's one division rounds the quotient once (Clinger's fast path). */
LUMIM_FN double lumilang_decimal_nearest(lumilang_decimal_t number, bool negative)
{
    double value = (double) (uint32_t) number.unscaled;
    if (number.scale) value /= (double) LUMILANG_POWERS_OF_TEN[number.scale];
    return negative ? -value : value;
}

/* `fraction` / 2^`shift` (below 1) at `decimals` places onto `*whole`, a tie to even as printf rounds; the digits. */
/* @cost O(decimals) per call; decimals <= 9 */
LUMIM_FN LUMIM_LEAN uint32_t lumilang_fraction_digits(uint64_t fraction, unsigned shift, int decimals, uint32_t *whole)
{
    uint64_t mask = (1ull << shift) - 1u, half = 1ull << (shift - 1);   /* shift 1..60 */
    uint32_t digits = 0;
    for (int place = 0; place < decimals; place++) {
        fraction *= 10u;   /* below 2^64: fraction < 2^60 */
        digits = digits * 10u + (uint32_t) (fraction >> shift);
        fraction &= mask;
    }
    if (fraction > half || (fraction == half && ((decimals ? digits : *whole) & 1u))) digits++;
    if (digits == LUMILANG_POWERS_OF_TEN[decimals]) {
        digits = 0;
        ++*whole;
    }
    return digits;
}

/* snprintf("%.*f", decimals, value) bit for bit, a negative zero's sign dropped, from the double's exact binary value
 * (a tie to even, as printf); false, `buffer` untouched, outside zero and 2^-8 <= |value| < 2^31, 0..9 decimals or a
 * 22-byte buffer. */
/* @cost O(decimals) per call; decimals <= 9 */
LUMIM_FN LUMIM_LEAN bool lumilang_decimal_text(double value, int decimals, char *buffer, size_t capacity)
{
    char text[22];   /* '-', 10 digits, '.', 9 decimals */
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    unsigned exponent = (unsigned) (bits >> 52) & 0x7FFu, shift = 1075u - exponent;   /* value = binary / 2^shift */
    uint64_t binary = (bits & ((1ull << 52) - 1u)) | (1ull << 52);
    if (!(bits << 1)) {
        binary = 0;
        shift = 1;
    } else if (exponent < 1023u - 8u || exponent >= 1023u + 31u) {
        return false;
    }
    if (decimals < 0 || decimals > LUMILANG_DECIMAL_SCALE_MAX || capacity < sizeof text) return false;
    uint32_t whole = (uint32_t) (binary >> shift);
    uint32_t digits = lumilang_fraction_digits(binary & ((1ull << shift) - 1u), shift, decimals, &whole);
    bool shown = whole || digits;
    size_t at = sizeof text;
    for (int place = 0; place < decimals; place++, digits /= 10u) text[--at] = (char) ('0' + digits % 10u);
    if (decimals) text[--at] = '.';
    do text[--at] = (char) ('0' + whole % 10u);
    while (whole /= 10u);
    if (shown && bits >> 63) text[--at] = '-';
    memcpy(buffer, text + at, sizeof text - at);
    buffer[sizeof text - at] = '\0';
    return true;
}
#endif
