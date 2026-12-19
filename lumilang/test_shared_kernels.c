/* The engine's shared kernels against the forms they replaced, bit for bit: log2 by squaring (the value language's 24
 * bits, a drag's 32), 2^x by FIXED_EXPONENT_STEPS (24 and 30 steps), the value language's rounded square root, and a
 * text cut on a whole UTF-8 character by each of its six callers. `exhaustive` (20 s) takes every 24-bit input; a log2's
 * fraction depends on the mantissa alone and its whole part on the exponent alone, so every mantissa at four exponents and
 * random mantissas at every exponent cover it. Without it (CI) every 61st of those inputs, the cuts all. Exit 1 at a
 * difference. @req UI-42 */
#include <stdio.h>
#include <stdlib.h>

#include "engine/lumilang_math.h"

static unsigned s_failures;
static uint32_t s_stride = 61;   /* 1: exhaustive */

static void differs(const char *what, uint64_t input, uint64_t old_answer, uint64_t new_answer)
{
    if (s_failures++ < 8)
        fprintf(stderr, "%s(0x%llx): old 0x%llx, new 0x%llx\n", what, (unsigned long long) input, (unsigned long long) old_answer,
                (unsigned long long) new_answer);
}

static uint32_t s_seed = 0x2545F491u;
static uint32_t random_word(void)
{
    s_seed ^= s_seed << 13, s_seed ^= s_seed >> 17, s_seed ^= s_seed << 5;
    return s_seed;
}

static float float_of(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static uint32_t bits_of(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

/* ------------------------------------------------------- the old forms --- */

/* lumilang_value_number.inc's number_log2() before the merge; false where float_parts() refused. */
static bool old_value_log2(float value, float *answer)
{
    uint32_t bits = bits_of(value) & 0x7FFFFFFFu;
    if (bits < 0x800000u) return false;
    uint32_t mantissa = ((bits & 0x7FFFFFu) | 0x800000u) << 8, fraction = 0;
    int exponent = (int) (bits >> 23) - 127 - 23;
    for (int bit = 23; bit >= 0; bit--) {
        uint32_t high, low;
        fixed_multiply_wide(mantissa, mantissa, &high, &low);
        if (high >> 31) mantissa = high, fraction |= 1u << bit;
        else mantissa = high << 1 | low >> 31;
    }
    *answer = (float) (exponent + 23) + (float) fraction * (1.0f / 16777216.0f);
    return true;
}

/* The same after it: number_log2()'s guard and its call. */
static bool new_value_log2(float value, float *answer)
{
    if ((bits_of(value) & 0x7FFFFFFFu) < 0x800000u) return false;
    uint32_t fraction;
    int32_t whole = fixed_log_base_two(value, &fraction, 24);
    *answer = (float) whole + (float) (fraction >> 8) * (1.0f / 16777216.0f);
    return true;
}

/* lumilang_drag_math.h's drag_log_base_two() before the merge. */
static int32_t old_drag_log2(float value, uint32_t *fraction)
{
    uint32_t bits = bits_of(value);
    int32_t exponent = (int32_t) (bits >> 23 & 0xFF);
    uint32_t mantissa = (bits & 0x7FFFFFu) | (exponent ? 0x800000u : 0);
    int32_t top = 31 - __builtin_clz(mantissa);
    mantissa <<= 31 - top;
    *fraction = 0;
    for (int bit = 31; bit >= 0; bit--) {
        uint32_t high, low;
        fixed_multiply_wide(mantissa, mantissa, &high, &low);
        if (high >> 31) mantissa = high, *fraction |= 1u << bit;
        else mantissa = high << 1 | low >> 31;
    }
    return top + (exponent ? exponent : 1) - 150;
}

/* number_power_of_two()'s loop before the merge, over a 24-bit fraction. */
static uint32_t old_value_power(uint32_t fraction)
{
    uint32_t result = 1u << 30;
    for (int bit = 0; bit < 24; bit++) {
        if (!(fraction >> (23 - bit) & 1u)) continue;
        uint32_t high, low;
        fixed_multiply_wide(result, FIXED_EXPONENT_STEPS[bit], &high, &low);
        result = high << 2 | low >> 30;
    }
    return result;
}

/* drag_fling_decay_q30()'s loop before the merge, over its 32-bit steps. */
static uint32_t old_drag_power(uint32_t steps)
{
    uint32_t power = 1u << 30, high, low;
    for (int bit = 0; bit < 30; bit++)
        if (steps >> (31 - bit) & 1u) {
            fixed_multiply_wide(power, FIXED_EXPONENT_STEPS[bit], &high, &low);
            power = high << 2 | low >> 30;
        }
    return power;
}

/* number_square_root()'s square_root_wide() before the merge: round(sqrt(high x 2^32 + low)). */
static uint32_t old_square_root_wide(uint32_t high, uint32_t low)
{
    uint32_t root = 0, rest_high = 0, rest_low = 0;
    for (int pair = 31; pair >= 0; pair--) {
        uint32_t bits = pair >= 16 ? high >> (2 * pair - 32) & 3u : low >> (2 * pair) & 3u;
        rest_high = rest_high << 2 | rest_low >> 30, rest_low = rest_low << 2 | bits;
        uint32_t trial_high = root >> 30, trial_low = root << 2 | 1u;
        bool fits = rest_high != trial_high ? rest_high > trial_high : rest_low >= trial_low;
        if (fits) rest_high = rest_high - trial_high - (rest_low < trial_low), rest_low -= trial_low;
        root = root << 1 | fits;
    }
    return root + (rest_high || rest_low > root);
}

static bool continuation(char byte)
{
    return ((uint8_t) byte & 0xC0) == 0x80;
}

/* ------------------------------------------------------------- checks --- */

static void check_logs(void)
{
    static const uint32_t every_mantissa_at[] = { 0, 1, 127, 254 };   /* subnormal, least normal, 1, greatest finite */
    for (unsigned at = 0; at < sizeof every_mantissa_at / sizeof *every_mantissa_at; at++)
        for (uint32_t mantissa = 0; mantissa < 0x800000u; mantissa += s_stride) {
            uint32_t bits = every_mantissa_at[at] << 23 | mantissa;
            if (!bits) continue;   /* log2 of 0: refused by both value forms, never asked of a drag */
            float value = float_of(bits), old_answer = 0, new_answer = 0;
            bool old_taken = old_value_log2(value, &old_answer), new_taken = new_value_log2(value, &new_answer);
            if (old_taken != new_taken || bits_of(old_answer) != bits_of(new_answer))
                differs("number_log2", bits, bits_of(old_answer) | (uint64_t) old_taken << 32, bits_of(new_answer) | (uint64_t) new_taken << 32);
            uint32_t old_fraction, new_fraction;
            int32_t old_whole = old_drag_log2(value, &old_fraction), new_whole = fixed_log_base_two(value, &new_fraction, 32);
            if (old_whole != new_whole || old_fraction != new_fraction)
                differs("drag_log_base_two", bits, (uint64_t) (uint32_t) old_whole << 32 | old_fraction, (uint64_t) (uint32_t) new_whole << 32 | new_fraction);
        }
    for (uint32_t exponent = 0; exponent < 256; exponent++)   /* every exponent, infinities and NaNs too, either sign */
        for (int sample = 0; sample < 4096; sample++) {
            uint32_t bits = (random_word() & 0x807FFFFFu) | exponent << 23;
            if (!(bits & 0x7FFFFFFFu)) continue;
            float value = float_of(bits), old_answer = 0, new_answer = 0;
            bool old_taken = old_value_log2(value, &old_answer), new_taken = new_value_log2(value, &new_answer);
            if (old_taken != new_taken || bits_of(old_answer) != bits_of(new_answer))
                differs("number_log2", bits, bits_of(old_answer), bits_of(new_answer));
            uint32_t old_fraction, new_fraction;
            int32_t old_whole = old_drag_log2(value, &old_fraction), new_whole = fixed_log_base_two(value, &new_fraction, 32);
            if (old_whole != new_whole || old_fraction != new_fraction)
                differs("drag_log_base_two", bits, old_fraction, new_fraction);
        }
}

static void check_powers(void)
{
    for (uint32_t fraction = 0; fraction < 1u << 24; fraction += s_stride) {
        uint32_t old_answer = old_value_power(fraction), new_answer = fixed_power_of_two_steps(1u << 30, fraction << 8, 24);
        if (old_answer != new_answer) differs("number_power_of_two", fraction, old_answer, new_answer);
    }
    for (uint32_t sample = 0; sample < 1u << 24; sample += sample < 64 ? 1u : s_stride) {
        uint32_t steps = sample < 64 ? (sample < 32 ? 1u << sample : ~0u >> (sample - 32)) : random_word();
        uint32_t old_answer = old_drag_power(steps), new_answer = fixed_power_of_two_steps(1u << 30, steps, 30);
        if (old_answer != new_answer) differs("drag_fling_decay_q30", steps, old_answer, new_answer);
    }
}

static void check_square_roots(void)
{
    /* every mantissa number_square_root() passes: float_parts()'s [2^23, 2^24), doubled for an odd exponent */
    for (uint32_t mantissa = 0x800000u; mantissa < 0x2000000u; mantissa += (mantissa < 0x1000000u ? 1u : 2u) * s_stride) {
        uint32_t old_answer = old_square_root_wide(mantissa << 6, 0), new_answer = fixed_square_root_rounded((uint64_t) (mantissa << 6) << 32);
        if (old_answer != new_answer) differs("number_square_root", mantissa, old_answer, new_answer);
    }
}

/* Every text of up to 5 bytes from ASCII, continuation, lead and invalid bytes, cut at every room, by each caller's old
 * loop and by utf8_cut_length(); a continuation byte past the text shows a read past its end. */
static void check_cuts(void)
{
    static const char BYTES[] = { 'a', (char) 0x80, (char) 0xBF, (char) 0xC3, (char) 0xE2, (char) 0xF0, (char) 0xFF };
    enum { KINDS = sizeof BYTES, LONGEST = 5 };
    char text[LONGEST + 1];
    for (size_t length = 0; length <= LONGEST; length++) {
        unsigned texts = 1;
        for (size_t place = 0; place < length; place++) texts *= KINDS;
        for (unsigned which = 0; which < texts; which++) {
            unsigned rest = which;
            for (size_t place = 0; place < length; place++) text[place] = BYTES[rest % KINDS], rest /= KINDS;
            text[length] = (char) 0x80;
            for (size_t room = 0; room <= LONGEST + 1; room++) {
                size_t cut = utf8_cut_length(text, length, room), old_cut;
                uint64_t input = (uint64_t) which << 16 | length << 8 | room;
                old_cut = length < room ? length : room;   /* value_room_put() */
                while (old_cut && old_cut < length && continuation(text[old_cut])) old_cut--;
                if (old_cut != cut) differs("value_room_put", input, old_cut, cut);
                old_cut = length < room + 1 ? length : room;   /* value_use's line, capacity room + 1 */
                while (old_cut && old_cut < length && continuation(text[old_cut])) old_cut--;
                if (old_cut != cut) differs("value_use", input, old_cut, cut);
                old_cut = length < room ? length : room;   /* value_put(): `cut` set where it did not fit */
                if (old_cut < length)
                    while (old_cut && continuation(text[old_cut])) old_cut--;
                if (old_cut != cut || (length > room) != (cut < length)) differs("value_put", input, old_cut, cut);
                old_cut = length;   /* a 3D label of SCENE_TEXT_MAX room + 1 */
                if (length >= room + 1)
                    for (old_cut = room; old_cut && continuation(text[old_cut]); old_cut--) {}
                if (old_cut != cut) differs("scene_text", input, old_cut, cut);
                if (length >= room + 1) {   /* lumiv_text(), capacity room + 1: only a text that does not fit is cut */
                    for (old_cut = room; old_cut > 0 && continuation(text[old_cut]); old_cut--) {}
                    if (old_cut != cut) differs("lumiv_text", input, old_cut, cut);
                }
            }
            if (length) {   /* keyboard_delete_last() */
                size_t at = length - 1;
                while (at && continuation(text[at])) at--;
                size_t cut = utf8_cut_length(text, length, length - 1);
                if (at != cut) differs("keyboard_delete_last", (uint64_t) which << 8 | length, at, cut);
            }
        }
    }
}

int main(int count, char **arguments)
{
    if (count > 1 && !strcmp(arguments[1], "exhaustive")) s_stride = 1;
    check_cuts();
    check_square_roots();
    check_powers();
    check_logs();
    if (s_failures) {
        fprintf(stderr, "%u differences\n", s_failures);
        return 1;
    }
    puts("every shared kernel equals the form it replaced");
    return 0;
}
