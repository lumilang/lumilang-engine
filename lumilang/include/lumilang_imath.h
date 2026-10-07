/* lumilang_math.h's integer part, for a unit that wants no float: gesture.c, the hit shapes, luminode. @req UI-42 */
#ifndef LUMILANG_IMATH_H
#define LUMILANG_IMATH_H
#include <stddef.h>
#include <stdint.h>

#define LUMIM_FNV0 2166136261u   /* FNV-1a's offset basis: lumim_fnv()'s first `h` */

/* FNV-1a over `n` bytes, from `h`: the one string and key hash (luminode's spans and names, a screen's keep keys, a
 * shapes group's read keys). */
/* One FNV-1a step over a whole word: a key folded from numbers, not bytes. */
static inline uint32_t lumim_fnv_word(uint32_t h, uint32_t v) { return (h ^ v) * 16777619u; }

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

#endif
