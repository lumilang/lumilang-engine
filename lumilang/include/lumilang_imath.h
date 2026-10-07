/* lumilang_math.h's integer part, for a unit that wants no float: gesture.c, the hit shapes. @req UI-42 */
#ifndef LUMILANG_IMATH_H
#define LUMILANG_IMATH_H
#include <stdint.h>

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
