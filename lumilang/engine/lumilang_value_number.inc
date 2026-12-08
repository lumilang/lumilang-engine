/* The value language's arithmetic in IEEE single precision (24-bit mantissa, at most +-3.4e38), FMT-30's documented
 * exception: no double, no int64. Each operator rounds once; past +-3.4e38 a result is held and counted, never NaN or
 * infinite. Decimals read and write exactly through a 320-bit integer; trig, roots and logs run in integers from the
 * float's bits. Included by lumilang_value.inc after its opcodes. @req UI-42 @req FMT-30 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define NUMBER_MAX 3.40282347e38f
static unsigned s_numbers_held;   /* lumilang_guard().numbers_held */

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

/* Whether `value` is not 0 or -0 (a NaN is), from its bits: no float compare, a call under LUMILANG_SOFT_FLOAT. */
static bool number_nonzero(float value) { return float_bits(value) << 1 != 0; }

static float float_of_bits(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

#if LUMILANG_SOFT_FLOAT
typedef int32_t number_order_t;   /* no FPU: the floats' order in an int32, -0 as 0, so a compare calls no helper */
#else
typedef float number_order_t;     /* an FPU compares in one instruction */
#endif
/* `value` as its order: compares as the float does, as no NaN reaches one. */
static number_order_t number_order(float value)
{
#if LUMILANG_SOFT_FLOAT
    int32_t bits = (int32_t) float_bits(value);
    return bits < 0 ? -(bits & INT32_MAX) : bits;
#else
    return value;
#endif
}

/* +-NUMBER_MAX for a result past it: counted, and logged at the 1st, 2nd, 4th, 8th, ... hold. */
static __attribute__((noinline)) float number_held(bool negative)
{
    unsigned held = __atomic_add_fetch(&s_numbers_held, 1u, __ATOMIC_RELAXED);
    if (!(held & (held - 1))) LUMILOG(W, 170, "a value made a number past +-3.4e38: held there (%u so far)", held);
    return negative ? -NUMBER_MAX : NUMBER_MAX;
}

/* An operator's result kept finite: an infinity held, a NaN (never made here) read as 0. */
static float number_hold(float value)
{
    uint32_t bits = float_bits(value);
    if ((bits & 0x7F800000u) != 0x7F800000u) return value;
    return bits & 0x7FFFFFu ? 0.0f : number_held(bits >> 31);
}

/* `mantissa` (24 bits, the leading one at bit 23 or 0) x 2^`exponent` as a float; held past the range, 0 under it. */
static float float_build(uint32_t mantissa, int exponent, bool negative)
{
    if (!mantissa) return 0.0f;
    int biased = exponent + 23 + 127;
    if (biased >= 255) return number_held(negative);
    if (biased <= 0) return 0.0f;   /* under 2^-126: flushed, as a document never writes one */
    return float_of_bits((uint32_t) negative << 31 | (uint32_t) biased << 23 | (mantissa & 0x7FFFFFu));
}

/* An int32 as a float from its bits: exact under 2^24, past it rounded to nearest even as a cast rounds; no int-to-float
 * helper on a soft-float chip. */
/* @cost O(bits) per call; bits <= 32 (the search for the leading one) */
static float number_of_int(int32_t whole)
{
    bool negative = whole < 0;
    uint32_t magnitude = negative ? 0u - (uint32_t) whole : (uint32_t) whole;
    if (!magnitude) return 0.0f;
    int top = 31 - __builtin_clz(magnitude);   /* the leading bit, as big_bits() finds it */
    if (top <= 23) return float_build(magnitude << (23 - top), top - 23, negative);
    int drop = top - 23;
    uint32_t mantissa = magnitude >> drop, rest = magnitude & ((1u << drop) - 1u), half = 1u << (drop - 1);
    if (rest > half || (rest == half && (mantissa & 1u))) mantissa++;
    if (mantissa == 0x1000000u) mantissa >>= 1, drop++;
    return float_build(mantissa, drop, negative);
}

/* `steps` x 2^-`shift` as a float, as `steps / (float) (1 << shift)` rounds: a reading on its grid or a slot's sweep
 * (shift -99..127), with no helper; held past +-3.4e38 and 0 under 2^-126, as float_build(). */
/* @cost O(bits) per call; as number_of_int */
static float number_of_steps(int32_t steps, int shift)
{
    uint32_t bits = float_bits(number_of_int(steps));
    int biased = (int) (bits >> 23 & 0xFFu) - shift;
    if (!(bits << 1) || biased <= 0) return 0.0f;
    return biased < 255 ? float_of_bits(bits - ((uint32_t) shift << 23)) : number_held(bits >> 31);
}

/* What 100% is: 1 (a plain fraction), except while a size is read against its parent's content box. @req UI-55 */
static float s_percent_full = 1.0f;

/* ------------------------------------------------------------- 320 bits */

/* A whole number in 20 limbs of 16 bits, least first: every step a native 32-bit multiply or divide. */
#define BIG_LIMBS 20
typedef struct { uint32_t limb[BIG_LIMBS]; } big_t;

/* x * `factor` + `add`, `factor` and `add` under 2^16; false when it overflows. */
/* @cost O(limbs) per call; limbs <= 20 */
static bool big_multiply_add(big_t *x, uint32_t factor, uint32_t add)
{
    for (unsigned at = 0; at < BIG_LIMBS; at++) {
        add += x->limb[at] * factor;
        x->limb[at] = add & 0xFFFFu;
        add >>= 16;
    }
    return !add;
}

/* x / `divisor` (under 2^16), the rest returned. */
/* @cost O(limbs) per call; limbs <= 20 */
static uint32_t big_divide(big_t *x, uint32_t divisor)
{
    uint32_t rest = 0;
    for (unsigned at = BIG_LIMBS; at--;) {
        uint32_t part = rest << 16 | x->limb[at];
        x->limb[at] = part / divisor;
        rest = part % divisor;
    }
    return rest;
}

/* The bit length of x: 0 for 0. */
/* @cost O(limbs) per call; limbs <= 20 */
static int big_bits(const big_t *x)
{
    for (unsigned at = BIG_LIMBS; at--;)
        if (x->limb[at]) return (int) at * 16 + 32 - __builtin_clz(x->limb[at]);
    return 0;
}

/* Bit `at` of x. */
static unsigned big_bit(const big_t *x, int at) { return at < 0 ? 0 : x->limb[at / 16] >> (at % 16) & 1u; }

/* x shifted by `shift` bits, left when positive; what falls off either end is gone. */
/* @cost O(limbs) per call; limbs <= 20 */
static void big_shift(big_t *x, int shift)
{
    big_t out = { { 0 } };
    for (int at = 0; at < BIG_LIMBS; at++) {
        int to = at * 16 + shift, limb = to >= 0 ? to / 16 : -((15 - to) / 16), bit = to - limb * 16;
        uint32_t wide = x->limb[at] << bit;   /* 16 bits at `bit` (0..15) of limb `limb` and the next */
        if (limb >= 0 && limb < BIG_LIMBS) out.limb[limb] |= wide & 0xFFFFu;
        if (limb + 1 >= 0 && limb + 1 < BIG_LIMBS) out.limb[limb + 1] |= wide >> 16;
    }
    *x = out;
}

/* x x 2^`exponent` as a float, rounded once to nearest, ties to even; `inexact` a part already dropped below x. */
/* @cost O(limbs x 16) per call; limbs <= 20 */
static float big_float(const big_t *x, int exponent, bool inexact, bool negative)
{
    int top = big_bits(x);
    if (!top) return 0.0f;
    uint32_t mantissa = 0;
    for (int at = top - 1; at >= top - 24; at--) mantissa = mantissa << 1 | big_bit(x, at);
    bool guard = big_bit(x, top - 25);
    for (int at = top - 26; at >= 0 && !inexact; at--) inexact = big_bit(x, at);
    if (guard && (inexact || (mantissa & 1u)) && ++mantissa >> 24) mantissa >>= 1, top++;
    return float_build(mantissa, top - 24 + exponent, negative);
}

/* --------------------------------------------------------------- decimals */

/* [-]D*[.D*][(e|E)[+-]D*] as the float nearest it, rounded once (to nearest, ties to even), in integers: the digits into
 * a 320-bit integer, then times or over the power of ten, every bit kept. 27 digits decide; a later one only a tie.
 * Held past +-3.4e38, 0 under 1.2e-38. */
/* @cost O(len + limbs x 80) per call; len <= 255 (a value's bytes), limbs <= 20; bounded: big_multiply_add's 20 limbs */
static float number_of_digits(const char *text, const char *end)
{
    big_t x = { { 0 } };
    bool negative = text < end && *text == '-', point = false, inexact = false;
    int scale = 0, digits = 0, exponent = 0, sign = 1;
    for (text += negative; text < end && ((*text >= '0' && *text <= '9') || (*text == '.' && !point)); text++) {
        if (*text == '.') { point = true; continue; }
        if (digits < 27) {
            if (digits || *text != '0') digits++, big_multiply_add(&x, 10, (uint32_t) (*text - '0'));
            scale -= point;
        } else {
            inexact |= *text != '0';
            scale += !point;
        }
    }
    if (text < end && (*text | 32) == 'e') {
        sign = ++text < end && *text == '-' ? -1 : 1;
        for (text += text < end && (*text == '-' || *text == '+'); text < end && *text >= '0' && *text <= '9' && exponent < 999; text++)
            exponent = exponent * 10 + (*text - '0');
    }
    scale += sign * exponent;
    if (!big_bits(&x)) return 0.0f;
    if (scale > 39) return number_held(negative);
    if (scale < -80) return 0.0f;
    int shift = 0;
    if (scale >= 0) {
        while (scale--) big_multiply_add(&x, 10, 0);
    } else {
        shift = BIG_LIMBS * 16 - big_bits(&x);   /* the top bit at the top: 3.3 bits a division keep 25 */
        big_shift(&x, shift);
        while (scale++) inexact |= big_divide(&x, 10) != 0;
    }
    return big_float(&x, -shift, inexact, negative);
}

/* A number's text as the float nearest it: Clinger's one division for a decimal of at most 24 bits over at most 10^10
 * (both exact, so IEEE rounds the quotient once), the integer reader for the rest. */
/* @cost O(len) per call; len <= 40 (LUMINODE_MAX_NUMBER) */
static float number_of_text(const char *text, unsigned length)
{
    lumilang_decimal_t number;
    bool negative;
    if (lumilang_decimal_span(text, length, &number, &negative) && number.unscaled < (1 << 24)) {
        float value = (float) number.unscaled;
        if (number.scale) value /= (float) LUMILANG_POWERS_OF_TEN[number.scale];
        return negative ? -value : value;
    }
    return number_of_digits(text, text + length);
}

/* A state number as a float, read once: an int converted (rounded once), a decimal from its text. */
/* @cost O(len) per call; len <= 40 (LUMINODE_MAX_NUMBER) */
static float lumiv_number(lumiv_t v)
{
    if (!lumiv_ok(v)) return 0.0f;
    if (luminode_type(v.d, v.h) == LUMIN_INT) return number_of_int(luminode_int(v.d, v.h));
    unsigned length = 0;
    const char *text = luminode_type(v.d, v.h) == LUMIN_NUMBER ? luminode_span(v.d, v.h, &length) : NULL;
    return text ? number_of_text(text, length) : 0.0f;
}

/* Whether float `bits` is a whole number under 2^31 (a zero too), then that number in `whole`. */
static inline bool number_is_whole(uint32_t bits, uint32_t *whole)
{
    uint32_t mantissa = (bits & 0x7FFFFFu) | 0x800000u;
    int power = (int) (bits >> 23 & 0xFFu) - 127;
    if ((bits << 1) && (power < 0 || power > 30 || (power < 23 && (mantissa << (9 + power)))))
        return false;   /* a fraction, past 2^31, or not finite */
    *whole = !(bits << 1) ? 0u : power >= 23 ? mantissa << (power - 23) : mantissa >> (23 - power);
    return true;
}

/* Whole `number`'s digits zero-filled to `pad`, written leftward before digits[at]; their start. */
/* @cost O(digits) per call; digits <= 61 */
static inline int number_digits_whole(uint32_t number, int pad, char *digits, int at)
{
    int written = 0;
    do {
        digits[--at] = (char) ('0' + number % 10u);
        number /= 10u;
        written++;
    } while ((number || written < pad) && at > 3);
    return at;
}

/* `x` times 2^`exponent`, half away from zero where that drops a fraction; 0 past the limbs. */
/* @cost O(limbs) per call; limbs <= 20 */
static inline void number_scale_round(big_t *x, int exponent)
{
    if (exponent >= 0) {
        big_shift(x, exponent);
    } else if (-exponent <= BIG_LIMBS * 16 - 2) {   /* a half up, then the fraction dropped */
        for (unsigned limb = (unsigned) (-exponent - 1) / 16, carry = 1u << ((-exponent - 1) % 16); limb < BIG_LIMBS; limb++) {
            carry += x->limb[limb];
            x->limb[limb] = carry & 0xFFFFu;
            carry >>= 16;
        }
        big_shift(x, exponent);
    } else {
        *x = (big_t) { { 0 } };
    }
}

/* `value` (its `bits`) at 7 significant digits, the whole part zero-filled to `pad`, written leftward before digits[at]
 * (*at moved to their start), from its exact value; the decimals written. */
/* @cost O(digits x limbs) per call; digits <= 46, limbs <= 20 */
static inline int number_digits_exact(float value, uint32_t bits, int pad, char *digits, int *at)
{
    float magnitude = value < 0.0f ? -value : value;
    int first = 7;   /* the decimals of 7 significant digits: each whole digit takes one */
    for (float power = 1.0f; first > 0 && magnitude >= power; power *= 10.0f) first--;
    int exponent = (int) (bits >> 23 & 0xFFu);
    big_t x = { { (bits & 0x7FFFFFu) | (exponent ? 0x800000u : 0) } };
    x.limb[1] = x.limb[0] >> 16, x.limb[0] &= 0xFFFFu;
    exponent = (exponent ? exponent : 1) - 127 - 23;
    for (int place = 0; place < first; place++) big_multiply_add(&x, 10, 0);
    number_scale_round(&x, exponent);
    int written = 0, whole = 0;
    do {
        digits[--*at] = (char) ('0' + big_divide(&x, 10));
        if (++written == first) digits[--*at] = '.';
        else if (written > first) whole++;
    } while ((written <= first || big_bits(&x) || whole < pad) && *at > 3);
    return first;
}

/* `value` as text at `decimals` places (0..6), the whole part zero-filled to `pad` digits, into `out` (at least 72
 * bytes); its length. First the float's exact value at 7 significant digits, what a float holds (12345.6, not its
 * 12345.599609), then half away from zero at `decimals` (2.675 shows 2.68); a whole number under 2^31, with nothing to
 * round, in 32-bit steps. No double, no printf. */
/* @cost O(digits x limbs) per call; as number_digits_exact */
static unsigned number_text(float value, int decimals, int pad, char *out)
{
    uint32_t bits = float_bits(value), number;
    char digits[72];
    int end = 64, at = end, first = 0;   /* room after for the decimals `first` lacks */
    if (number_is_whole(bits, &number)) at = number_digits_whole(number, pad, digits, at);
    else first = number_digits_exact(value, bits, pad, digits, &at);
    if (decimals < first) {   /* the dropped digits' first decides, a carry walking left */
        int point = end - first - 1;
        bool up = digits[point + 1 + decimals] >= '5';
        end = decimals ? point + 1 + decimals : point;
        for (int back = end - 1; up && back >= at; back--) {
            if (digits[back] == '.') continue;
            up = digits[back] == '9';
            digits[back] = up ? '0' : (char) (digits[back] + 1);
        }
        if (up) digits[--at] = '1';
    }
    for (int place = first; place < decimals; place++) {
        if (place == 0) digits[end++] = '.';
        digits[end++] = '0';
    }
    bool zero = true;
    for (int scan = at; scan < end; scan++) zero &= digits[scan] == '0' || digits[scan] == '.';
    if ((bits >> 31) && !zero) digits[--at] = '-';
    memcpy(out, digits + at, (size_t) (end - at));
    return (unsigned) (end - at);
}

/* `value` as a double, built in its two words: no floating-point operation, exact. Where a value's number leaves for a
 * part that still computes in double (FMT-30's staged list). */
static double number_to_double(float value)
{
    uint32_t bits = float_bits(value), word[2];
    int exponent = (int) (bits >> 23 & 0xFFu);
    if (!exponent) return 0.0;   /* a zero, or one under 2^-126: never made here */
    word[1] = (bits & 0x80000000u) | (uint32_t) (exponent - 127 + 1023) << 20 | (bits & 0x7FFFFFu) >> 3;
    word[0] = bits << 29;
    double out;
    memcpy(&out, word, sizeof out);
    return out;
}

/* `value` as the float nearest it, from the double's two words: no floating-point operation. Where another part's
 * double (an ease, a group's value) enters a value. Held past the range, 0 under 2^-126. */
static float number_of_double(double value)
{
    uint32_t word[2];
    memcpy(word, &value, sizeof word);   /* little-endian: word[1] holds the sign, the exponent and the mantissa's top */
    int exponent = (int) (word[1] >> 20 & 0x7FFu);
    bool negative = word[1] >> 31;
    if (exponent == 0x7FF) return (word[1] & 0xFFFFFu) || word[0] ? 0.0f : number_held(negative);
    uint32_t mantissa = (word[1] & 0xFFFFFu) << 3 | word[0] >> 29 | 0x800000u, rest = word[0] << 3;
    if (exponent == 0) return 0.0f;
    if (rest > 0x80000000u || (rest == 0x80000000u && (mantissa & 1u))) mantissa++;
    if (mantissa >> 24) mantissa >>= 1, exponent++;
    return float_build(mantissa, exponent - 1023 - 23, negative);
}

/* Whether `low` is below `high` as the value language holds them (floats): two that one float holds are not. For a range
 * another part keeps in double (a number field's); no double helper. */
static bool number_below(double low, double high)
{
    return number_order(number_of_double(low)) < number_order(number_of_double(high));
}

/* -------------------------------------------------------------- functions */

/* `x` mod `n` in [0, n); 0 for `n <= 0`, as `%` by zero is. Exact. */
static float number_wrap(float x, float n)
{
    if (!(n > 0.0f)) return 0.0f;
    float rest = lumilang_remainder_float(x, n);
    if (rest < 0.0f) rest += n;
    return rest < n ? rest : 0.0f;   /* a rest under half a step of n rounds onto n: that is 0 */
}

/* rand(seed)'s hash: Chris Wellons' "triple32" finalizer (public domain), the same bits on every target. */
static uint32_t number_hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

#if LUMILANG_TEST_COUNTERS
static uint32_t s_fx_trig_runs;   /* test-only: trig results computed, lumilang_value_debug_trig_runs() */
uint32_t lumilang_value_debug_trig_runs(void) { return s_fx_trig_runs; }
#endif

/* A float's mantissa (24 bits, the leading one at 23) and the power of two it is scaled by; false for 0. */
static bool float_parts(float value, uint32_t *mantissa, int *exponent)
{
    uint32_t bits = float_bits(value) & 0x7FFFFFFFu;
    if (bits < 0x800000u) return false;   /* 0, or under 2^-126: never made here */
    *mantissa = (bits & 0x7FFFFFu) | 0x800000u;
    *exponent = (int) (bits >> 23) - 127 - 23;
    return true;
}

/* The whole number nearest `value` x `scale` x 2^`shift` (`scale` <= 255), halves away from zero, held at +-2^30: from
 * the float's bits, no floating-point operation. Where a value's number leaves for a part that computes in integers. */
static int32_t number_scaled(float value, uint32_t scale, int shift)
{
    uint32_t mantissa, whole;
    int exponent;
    if (!float_parts(value, &mantissa, &exponent)) return 0;
    mantissa *= scale;   /* under 2^32 */
    exponent += shift;
    if (exponent >= 0) whole = exponent > 30 || mantissa >> (30 - exponent) ? 0x40000000u : mantissa << exponent;
    else if (exponent < -32) whole = 0;
    else whole = exponent == -32 ? mantissa >> 31 : (mantissa >> -exponent) + (mantissa >> (-exponent - 1) & 1u);
    if (whole > 0x40000000u) whole = 0x40000000u;
    return float_bits(value) >> 31 ? -(int32_t) whole : (int32_t) whole;
}

/* round(sqrt(w)), digit by digit over two words: no division, no multiply. */
/* @cost O(32) per call; bounded: two bits of `w` a pass */
static uint32_t square_root_wide(uint32_t high, uint32_t low)
{
    uint32_t root = 0, rest_high = 0, rest_low = 0;
    for (int pair = 31; pair >= 0; pair--) {
        uint32_t bits = pair >= 16 ? high >> (2 * pair - 32) & 3u : low >> (2 * pair) & 3u;
        rest_high = rest_high << 2 | rest_low >> 30, rest_low = rest_low << 2 | bits;   /* rest < 2^34 */
        uint32_t trial_high = root >> 30, trial_low = root << 2 | 1u;   /* 4 x root + 1 */
        bool fits = rest_high != trial_high ? rest_high > trial_high : rest_low >= trial_low;
        if (fits) rest_high = rest_high - trial_high - (rest_low < trial_low), rest_low -= trial_low;
        root = root << 1 | fits;
    }
    return root + (rest_high || rest_low > root);   /* past root + 1/2: the rest is w - root^2 */
}

/* sqrt(value), rounded once from the mantissa's own root; 0 for 0 or less. */
static float number_square_root(float value)
{
    uint32_t mantissa;
    int exponent;
    if (!(value > 0.0f) || !float_parts(value, &mantissa, &exponent)) return 0.0f;
    if (exponent & 1) mantissa <<= 1, exponent--;   /* an even power: the root halves it */
    uint32_t root = square_root_wide(mantissa << 6, 0);   /* sqrt(m x 2^38): 31 or 32 bits, rounded once more below */
    int shift = 32 - __builtin_clz(root) - 24;
    root = (root + (1u << (shift - 1))) >> shift;
    if (root >> 24) root >>= 1, shift++;
    return float_build(root, (exponent - 38) / 2 + shift, false);
}

/* log2 of a positive float, from its exponent and 24 bits of its mantissa's log by squaring; within 2^-24. */
/* @cost O(24) per call; bounded: one bit of the result a pass */
static float number_log2(float value)
{
    uint32_t mantissa, fraction = 0;
    int exponent;
    if (!float_parts(value, &mantissa, &exponent)) return 0.0f;
    mantissa <<= 8;   /* [1, 2) in Q31 */
    for (int bit = 23; bit >= 0; bit--) {
        uint32_t high, low;
        fixed_multiply_wide(mantissa, mantissa, &high, &low);   /* [1, 4) in Q62 */
        if (high >> 31) mantissa = high, fraction |= 1u << bit;
        else mantissa = high << 1 | low >> 31;
    }
    return (float) (exponent + 23) + (float) fraction * (1.0f / 16777216.0f);
}

/* 2^`power`: its floor as the exponent, 24 bits of its fraction by the first 24 steps of lumilang_math.h's FIXED_EXPONENT_STEPS;
 * held past 2^128, 0 under 2^-126. */
/* @cost O(24) per call; bounded: one bit of the fraction a pass */
static float number_power_of_two(float power)
{
    if (!(power < 128.0f)) return number_held(false);
    if (!(power > -126.0f)) return 0.0f;
    int whole = (int) power - (power < (float) (int) power);   /* floor */
    uint32_t fraction = (uint32_t) ((power - (float) whole) * 16777216.0f), result = 1u << 30;
    for (int bit = 0; bit < 24; bit++) {
        if (!(fraction >> (23 - bit) & 1u)) continue;
        uint32_t high, low;
        fixed_multiply_wide(result, FIXED_EXPONENT_STEPS[bit], &high, &low);
        result = high << 2 | low >> 30;
    }
    result = (result + 64u) >> 7;   /* Q30 to 24 bits */
    if (result >> 24) result >>= 1, whole++;
    return float_build(result, whole - 23, false);
}

/* A float rounded to a whole number from its bits: `op` OP_FLOOR, OP_CEIL or OP_ROUND (half away from zero). */
static float number_whole(uint8_t op, float value)
{
    if (op == OP_ROUND) return lumilang_round_float_whole(value);
    float cut = lumilang_round_float_whole(value);   /* whole either way; a step back where it rounded past */
    if (op == OP_FLOOR && cut > value) cut -= 1.0f;
    if (op == OP_CEIL && cut < value) cut += 1.0f;
    return cut;
}

/* |a|^n for a whole n under 64, exact by squaring, its inverse for a negative b. */
/* @cost O(6) per call; bounded: n < 64 squares at most 6 times */
static float number_power_whole(float magnitude, uint32_t n, bool inverse)
{
    float result = 1.0f;
    for (; n; n >>= 1, magnitude = number_hold(magnitude * magnitude))
        if (n & 1) result = number_hold(result * magnitude);
    return !inverse ? result : number_nonzero(result) ? number_hold(1.0f / result) : number_held(false);
}

/* pow(): exact by squaring for a whole exponent under 64, else 2^(b log2 |a|). 0 where the real result is not a
 * number (pow(-8, 1/3), pow(0, -1)). Whether b is whole, odd or under 64 is read from its bits: b = m x 2^exponent. */
/* @cost O(24) per call; as number_power_whole and number_power_of_two */
static float number_power(float a, float b)
{
    uint32_t mantissa, a_bits = float_bits(a), zero = !(a_bits << 1), negative = a_bits >> 31 && !zero;
    int exponent;
    if (!float_parts(b, &mantissa, &exponent)) return 1.0f;   /* b is 0 */
    bool whole = exponent >= 0 || (exponent > -24 && !(mantissa << (32 + exponent))), odd = whole && exponent <= 0 && (mantissa >> -exponent & 1u);
    if (zero || (negative && !whole)) return 0.0f;   /* past 2^24 (exponent > 0) a float is even */
    float magnitude = float_of_bits(a_bits & 0x7FFFFFFFu);
    float result = whole && exponent <= -18 ? number_power_whole(magnitude, mantissa >> -exponent, float_bits(b) >> 31)   /* |b| < 64 */
                                            : number_power_of_two(b * number_log2(magnitude));
    return negative && odd ? -result : result;
}

/* The angle of (`up`, `across`) in degrees, (-180, 180]; 0 at the origin. CORDIC over 29 significant bits of the two
 * floats aligned to one scale: no division. */
/* @cost O(28) per call; bounded: one vectoring step a pass */
static float number_arctangent(float up, float across)
{
    uint32_t up_mantissa = 0, across_mantissa = 0;
    int up_exponent = -999, across_exponent = -999;
    bool has_up = float_parts(up, &up_mantissa, &up_exponent), has_across = float_parts(across, &across_mantissa, &across_exponent);
    int32_t angle = 0;   /* degrees x 2^24, in [0, 90] give or take a last step */
    if (!has_up && !has_across) return 0.0f;
    if (!has_across) {
        angle = 90 << 24;
    } else if (has_up) {
        int top = up_exponent > across_exponent ? up_exponent : across_exponent, gap_up = top - up_exponent, gap_across = top - across_exponent;
        int32_t vx = gap_across < 29 ? (int32_t) ((across_mantissa << 4) >> gap_across) : 0;   /* the larger in [2^27, 2^28) */
        angle = fixed_vector_angle_q24(vx, gap_up < 29 ? (int32_t) ((up_mantissa << 4) >> gap_up) : 0);
    }
    float degrees = (float) angle * (1.0f / 16777216.0f);
    if (across < 0.0f) degrees = 180.0f - degrees;
    return up < 0.0f ? -degrees : degrees;
}

/* sin of `degrees`, from the one table (5.1e-5): reduced mod 360 exactly, then 1/4096 degree steps interpolated. */
static float number_sine(float degrees)
{
    float turn = lumilang_remainder_float(degrees, 360.0f);
    return fx_sin_u(lumilang_round_float(turn * (float) FX_STEPS));
}

static float number_trig(uint8_t op, float a)
{
    LUMILANG_COUNT(s_fx_trig_runs++);
    if (op == OP_ASIN || op == OP_ACOS) {   /* 0 outside [-1, 1]; the side as sqrt((1-x)(1+x)) */
        if ((float_bits(a) & 0x7FFFFFFFu) > 0x3F800000u) return 0.0f;   /* |a| > 1 */
        float side = number_square_root((1.0f - a) * (1.0f + a));
        return op == OP_ACOS ? number_arctangent(side, a) : number_arctangent(a, side);
    }
    float sine = number_sine(op == OP_COS ? a + 90.0f : a);
    if (op != OP_TAN) return sine;
    float cosine = number_sine(a + 90.0f);
    return number_nonzero(cosine) ? number_hold(sine / cosine) : 0.0f;
}

/* `x` clamped to `[lo, hi]`; `lo > hi` lands on `hi`, a stated, tested behaviour. */
static float number_clamp(float x, float lo, float hi)
{
    if (number_order(x) < number_order(lo)) x = lo;
    if (number_order(x) > number_order(hi)) x = hi;
    return x;
}

/* `%`, pow(), atan2(), hypot() and wrap() over two numbers: one copy both runners call, the call a small share of each. */
static __attribute__((noinline)) float number_binary_costly(uint8_t operation, float left, float right)
{
    switch (operation) {
    case OP_REMAINDER: return number_nonzero(right) ? lumilang_remainder_float(left, right) : 0.0f;
    case OP_POWER:     return number_power(left, right);
    case OP_ATAN2:     return number_arctangent(left, right);
    case OP_HYPOT:     return number_square_root(number_hold(left * left + right * right));
    default:           return number_wrap(left, right);   /* OP_WRAP */
    }
}

/* A binary operator from OP_LESS to OP_WRAP over two numbers: inlined into value_evaluate() and value_run_numbers() (DEC-352). */
LUMIV_INLINE float number_binary(uint8_t operation, float left, float right)
{
    number_order_t first = number_order(left), second = number_order(right);
    switch (operation) {
    case OP_LESS:          return first < second ? 1.0f : 0.0f;
    case OP_GREATER:       return first > second ? 1.0f : 0.0f;
    case OP_LESS_EQUAL:    return first <= second ? 1.0f : 0.0f;
    case OP_GREATER_EQUAL: return first >= second ? 1.0f : 0.0f;
    case OP_ADD:           return number_hold(left + right);
    case OP_SUBTRACT:      return number_hold(left - right);
    case OP_MULTIPLY:      return number_hold(left * right);
    case OP_DIVIDE:        return number_nonzero(right) ? number_hold(left / right) : 0.0f;
    case OP_MIN:           return first < second ? left : right;
    case OP_MAX:           return first > second ? left : right;
    default:               return number_binary_costly(operation, left, right);
    }
}

/* A function of one number from OP_COS to OP_RAND: one copy both runners call; out of its domain a stated 0 (UI-42). */
static __attribute__((noinline)) float number_function(uint8_t operation, float value)
{
    if (operation >= OP_COS && operation <= OP_ACOS) return number_trig(operation, value);
    switch (operation) {
    case OP_FLOOR: case OP_CEIL: case OP_ROUND: return number_whole(operation, value);
    case OP_ABS:    return number_order(value) < 0 ? -value : value;
    case OP_SQRT:   return number_square_root(value);
    case OP_SIGN:   return number_order(value) > 0 ? 1.0f : number_order(value) < 0 ? -1.0f : 0.0f;
    case OP_LOG10:  return number_order(value) > 0 ? number_log2(value) * 0.30102999566f : 0.0f;
    default:   /* OP_RAND: the seed's floor, mod 2^32, hashed; [0, 1) in 24 bits */
        return (float) (number_hash((uint32_t) (int32_t) number_whole(OP_FLOOR, number_clamp(value, -2e9f, 2e9f))) >> 8) * (1.0f / 16777216.0f);
    }
}

/* An operator of one number from OP_NEGATE to OP_RAND: inlined into value_evaluate() and value_run_numbers() (DEC-352). */
LUMIV_INLINE float number_unary(uint8_t operation, float value)   // namecheck: ok unary is the whole word, an operator of one operand
{
    return operation == OP_NEGATE ? -value : number_function(operation, value);
}

#if PANEL_PYTHON
/* The python capability's math (python_math.c) calls the evaluator's functions here: the table maps its enum to opcodes, LOG2 to 0; every one is a
 * costly operator, so it calls their one out-of-line copy and inlines none (DEC-352). */
float lumilang_python_number(cap_python_number_t function, float first, float second)
{
    static const uint8_t OPCODES[CAP_PYTHON_NUMBER_COUNT] = {
        [CAP_PYTHON_NUMBER_LOG2] = 0, [CAP_PYTHON_NUMBER_LOG10] = OP_LOG10, [CAP_PYTHON_NUMBER_SQRT] = OP_SQRT,
        [CAP_PYTHON_NUMBER_COS] = OP_COS, [CAP_PYTHON_NUMBER_SIN] = OP_SIN, [CAP_PYTHON_NUMBER_TAN] = OP_TAN,
        [CAP_PYTHON_NUMBER_ASIN] = OP_ASIN, [CAP_PYTHON_NUMBER_ACOS] = OP_ACOS, [CAP_PYTHON_NUMBER_FLOOR] = OP_FLOOR,
        [CAP_PYTHON_NUMBER_CEIL] = OP_CEIL, [CAP_PYTHON_NUMBER_ABS] = OP_ABS, [CAP_PYTHON_NUMBER_POWER] = OP_POWER,
        [CAP_PYTHON_NUMBER_ATAN2] = OP_ATAN2, [CAP_PYTHON_NUMBER_HYPOT] = OP_HYPOT, [CAP_PYTHON_NUMBER_REMAINDER] = OP_REMAINDER,
    };
    _Static_assert(CAP_PYTHON_NUMBER_COUNT == 15, "a function added to cap_python_number_t needs its opcode in OPCODES, one number_function() or number_binary_costly() computes");
    uint8_t opcode = OPCODES[function];
    return !opcode ? number_log2(first) : opcode >= OP_NEGATE ? number_function(opcode, first) : number_binary_costly(opcode, first, second);
}
#endif

/* c + (x-a)*(d-c)/(b-a) over the five values x, a, b, c, d: unclamped; a == b gives c. */
static float number_map(const float *values)
{
    return values[1] == values[2] ? values[3]
         : number_hold(values[3] + number_hold((values[0] - values[1]) * (values[4] - values[3])) / (values[2] - values[1]));
}

/* `mm` millimetres as pixels, as mm_milli_px() places them, from whole thousandths: no double. */
static float number_of_mm(float mm)
{
    uint32_t dpi = (uint32_t) s_dpi;
    float milli = mm * 1000.0f;
    int32_t px = !(mm >= 0.0f) ? size_in_range_int(-1, 0)
               : milli > (float) (LUMILANG_SIZE_MAX * 25400u / dpi) ? LUMILANG_PX(size_in_range_int(LUMILANG_SIZE_MAX + 1, 0))
                                                                   : LUMILANG_PX((int32_t) lumim_millimetres_px((uint32_t) lumilang_round_float(milli), dpi));
#if LUMILANG_DENSITY
    return (float) px / (float) lumilang_density_d;
#else
    return (float) px;
#endif
}
