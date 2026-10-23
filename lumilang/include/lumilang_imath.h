/* lumilang_math.h's integer part, for a unit that wants no float: gesture.c, the hit shapes, luminode, and the exact
 * decimal a document's number is read into. @req UI-42 */
#ifndef LUMILANG_IMATH_H
#define LUMILANG_IMATH_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LUMIM_FNV0 2166136261u   /* FNV-1a's offset basis: lumim_fnv()'s first `h` */

/* One FNV-1a step over a whole word: a key folded from numbers, not bytes. */
static inline uint32_t lumim_fnv_word(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

/* FNV-1a over `n` bytes, from `h`: the one string and key hash (luminode's spans and names, a screen's keep keys, a
 * shapes group's read keys). */
static inline uint32_t lumim_fnv(uint32_t h, const void *p, size_t n)
{
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *) p)[i]) * 16777619u;
    return h;
}

/* floor(sqrt(v)), bit by bit: no division, no 64 bits. */
static inline uint32_t lumim_isqrt(uint32_t v)
{
    uint32_t r = 0, bit = 1u << 30;
    while (bit > v) bit >>= 2;
    for (; bit; bit >>= 2) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
    }
    return r;
}

/* A number as a document writes it, exactly: `unscaled` x 10^-`scale`, BigDecimal's terms. The parser boundary: a
 * unit derives its working number from this with one rounding of its own, never from a float. @req UI-42 */
typedef struct {
    int32_t unscaled;
    uint8_t scale;
} lumilang_decimal_t;

#define LUMILANG_DECIMAL_SCALE_MAX 9
static const uint32_t LUMILANG_POWERS_OF_TEN[LUMILANG_DECIMAL_SCALE_MAX + 1] = {
    1u, 10u, 100u, 1000u, 10000u, 100000u, 1000000u, 10000000u, 100000000u, 1000000000u,
};

/* The leading `D*[.D*]` of [text, end), what every digit walk here reads, as an exact decimal; false past an int32
 * unscaled value or LUMILANG_DECIMAL_SCALE_MAX decimals, where the caller walks them in double (lumilang_digits_double()). */
/* @cost O(len) per call; len <= 200 (an expression's source) */
static inline bool lumilang_decimal_parse(const char *text, const char *end, lumilang_decimal_t *out)
{
    uint32_t unscaled = 0;
    unsigned scale = 0;
    bool point = false;
    for (; text < end; text++) {
        if (*text == '.' && !point) {
            point = true;
            continue;
        }
        if (*text < '0' || *text > '9') break;
        uint32_t digit = (uint32_t) (*text - '0');
        if (unscaled > (INT32_MAX - digit) / 10u || (point && ++scale > LUMILANG_DECIMAL_SCALE_MAX)) return false;
        unscaled = unscaled * 10u + digit;
    }
    *out = (lumilang_decimal_t) { (int32_t) unscaled, (uint8_t) scale };
    return true;
}

#endif
