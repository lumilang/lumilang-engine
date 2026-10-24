/* Trig in degrees from one table (5.1e-5), atan2/asin/acos (1e-5 rad), sqrt/hypot single precision; float and double,
 * every result finite (UI-42). Not libm's double: an esp32c3 has no FPU, an esp32s3 single precision only. A
 * document's decimal (lumilang_imath.h) as the float or double a unit computes in; lroundf without libm's call. @req UI-42 */
#ifndef LUMILANG_MATH_H
#define LUMILANG_MATH_H
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "lumilang_imath.h"

#define LUMIM_FN static __attribute__((unused))   /* one copy a unit, inlined only where the compiler chooses */
#define LUMIM_CALL static __attribute__((unused, noinline))   /* one copy a unit: a call costs little beside the work */
#if defined(__riscv_float_abi_soft) || defined(__XTENSA_SOFT_FLOAT__)
#define LUMILANG_SOFT_FLOAT 1   /* no FPU: esp32c3, esp32s2 */
#else
#define LUMILANG_SOFT_FLOAT 0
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

/* sin of `u` 1/4096 degrees, interpolated between whole degrees. */
LUMIM_FN float fx_sin_u(int32_t u)
{
    u %= FX_TURN;
    if (u < 0) u += FX_TURN;
    int32_t d = u / FX_STEPS;
    int32_t f = u % FX_STEPS, s0 = fx_sin_deg(d), s1 = fx_sin_deg(d + 1);
    return (float) (s0 * FX_STEPS + (s1 - s0) * f) * (1.0f / (32768.0f * FX_STEPS));
}

/* sin of `a` degrees: single precision below 2048 degrees, where it holds a 1/4096 step exactly, double up to 2^18,
 * and past that (a `tick` not reduced first) the turn reduced in double first. */
LUMIM_CALL double fx_sin_d(double a)
{
    if (!(a > -1e15 && a < 1e15)) return 0.0;   /* NaN and the infinities: a stated 0, never NaN */
    int32_t u;
    if (a > -2048.0 && a < 2048.0) {
        u = lumilang_round_float((float) a * FX_STEPS);
    } else {
        if (!(a > -262144.0 && a < 262144.0)) a = fmod(a, 360.0);
        double t = a * FX_STEPS;
        u = (int32_t) (t + (t >= 0.0 ? 0.5 : -0.5));
    }
    return (double) fx_sin_u(u);
}

/* fx_sin_d() of a float: the same step for the same input, and its result. */
LUMIM_CALL float fx_sin_f(float a)
{
    if (!(a > -2048.0f && a < 2048.0f)) return (float) fx_sin_d(a);
    return fx_sin_u(lumilang_round_float(a * FX_STEPS));
}

/* sin over cos; 0 where cos is 0, as `/` by zero is. */
LUMIM_CALL double fx_tan_d(double a)
{
    double c = fx_sin_d(a + 90.0);
    return c != 0.0 ? fx_sin_d(a) / c : 0.0;
}

/* atan(t) for t in [0, 1], radians: Cephes' atanf, one reduction about tan(pi/8). */
LUMIM_FN float fx_atan01(float t)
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
LUMIM_FN float fx_ratio(double ay, double ax)
{
    double mx = ay > ax ? ay : ax, mn = ay > ax ? ax : ay;
    if (isinf(mx)) return isinf(mn) ? 1.0f : 0.0f;
    float fmx = (float) mx;
    return fmx > 0.0f ? (float) mn / fmx : mn == mx ? 1.0f : 0.0f;
}

/* Degrees in (-180, 180]; 0 at the origin and for NaN; -0 reads as +0, so the half-turn is +180. Single precision
 * but for the octant, placed in double so the axes and the half-turn are exact. */
LUMIM_CALL double fx_atan2_d(double y, double x)
{
    if (y != y || x != x || (y == 0.0 && x == 0.0)) return 0.0;
    double ay = fabs(y), ax = fabs(x);
    double deg = (double) (fx_atan01(fx_ratio(ay, ax)) * 57.2957795f);
    if (ay > ax) deg = 90.0 - deg;
    if (x < 0.0) deg = 180.0 - deg;
    return y < 0.0 ? -deg : deg;
}

/* Degrees, [-90, 90] and [0, 180]; 0 outside [-1, 1], as sqrt and log10 give 0 outside theirs. */
LUMIM_CALL double fx_asin_d(double x)
{
    return x >= -1.0 && x <= 1.0 ? fx_atan2_d(x, (double) sqrtf((float) (1.0 - x * x))) : 0.0;
}

LUMIM_CALL double fx_acos_d(double x)
{
    return x >= -1.0 && x <= 1.0 ? fx_atan2_d((double) sqrtf((float) (1.0 - x * x)), x) : 0.0;
}

/* 0 for x <= 0 and NaN, as UI-42 states. */
LUMIM_FN double fx_sqrt_d(double x) { return x > 0.0 ? (double) sqrtf((float) x) : 0.0; }

LUMIM_CALL double fx_hypot_d(double x, double y)
{
    double ax = fabs(x), ay = fabs(y), mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (!(mx > 0.0)) return 0.0;
    if (isinf(mx)) return mx;
    float r = (float) (mn / mx);
    return mx * (double) sqrtf(1.0f + r * r);
}

LUMIM_CALL float fx_tan_f(float a)
{
    float c = fx_sin_f(a + 90.0f);
    return c != 0.0f ? fx_sin_f(a) / c : 0.0f;
}

LUMIM_CALL float fx_atan2_f(float y, float x)
{
    if (y != y || x != x || (y == 0.0f && x == 0.0f)) return 0.0f;
    float ay = fabsf(y), ax = fabsf(x), mx = ay > ax ? ay : ax, mn = ay > ax ? ax : ay;
    float deg = fx_atan01(isinf(mx) ? (isinf(mn) ? 1.0f : 0.0f) : mn / mx) * 57.2957795f;
    if (ay > ax) deg = 90.0f - deg;
    if (x < 0.0f) deg = 180.0f - deg;
    return y < 0.0f ? -deg : deg;
}

/* (1-x)(1+x), not 1-x*x: near |x| = 1 a float's 1-x*x loses the digits the angle needs. */
LUMIM_CALL float fx_asin_f(float x)
{
    return x >= -1.0f && x <= 1.0f ? fx_atan2_f(x, sqrtf((1.0f - x) * (1.0f + x))) : 0.0f;
}

LUMIM_CALL float fx_acos_f(float x)
{
    return x >= -1.0f && x <= 1.0f ? fx_atan2_f(sqrtf((1.0f - x) * (1.0f + x)), x) : 0.0f;
}

LUMIM_FN float fx_sqrt_f(float x) { return x > 0.0f ? sqrtf(x) : 0.0f; }

LUMIM_CALL float fx_hypot_f(float x, float y)
{
    float ax = fabsf(x), ay = fabsf(y), mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    if (!(mx > 0.0f)) return 0.0f;
    if (isinf(mx)) return mx;
    if (mx > 1e-18f && mx < 1e18f) return sqrtf(ax * ax + ay * ay);   /* no square over- or underflows here */
    float r = mn / mx;
    return mx * sqrtf(1.0f + r * r);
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

/* (float) lumilang_decimal_double(number), bit for bit, in no double where it need not be: a whole number rounds once
 * either way. Under 2^24 over at most 10^8, one float division: below 1 it is the double's one division rounded
 * again (53 >= 2 * 24 + 2), above 1 the double errs by 2^-28 of a float step and the decimal lies at least 1/(2 * 10^8)
 * of a step from any midpoint. */
LUMIM_FN float lumilang_decimal_float(lumilang_decimal_t number)
{
    uint32_t unscaled = (uint32_t) number.unscaled, power = LUMILANG_POWERS_OF_TEN[number.scale];
    if (power == 1u) return (float) unscaled;
    if (unscaled < (1u << 24) && number.scale <= 8) return (float) unscaled / (float) power;
    return (float) lumilang_decimal_double(number);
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
