/* lumilang_math.h's integer part, for a unit that wants no float: gesture.c, the hit shapes, luminode, and the exact
 * decimal a document's number is read into. @req UI-42 */
#ifndef LUMILANG_IMATH_H
#define LUMILANG_IMATH_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef LUMILANG_LEAN   /* lumilang.c on an -O2 board (lumilang_internal.h): code no frame runs is -Os, as past its header */
#define LUMIM_LEAN __attribute__((optimize("Os")))
#else
#define LUMIM_LEAN
#endif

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

/* The one name-to-index lookup: the row of `count` rows, `stride` bytes apart, whose leading name is `name`, or -1
 * (also for no `name`). A row is a `const char *` or a struct whose first member is one: the theme's tokens, modes, curves,
 * sides, palettes, the screen's nav modes. */
int lumilang_name_index(const void *rows, size_t stride, size_t count, const char *name);   /* one copy, in theme/lumilang_theme.c */
#define LUMILANG_NAME_INDEX(table, name) lumilang_name_index((table), sizeof *(table), sizeof(table) / sizeof *(table), (name))

#define LUMILANG_FNV64_BASIS 14695981039346656037ULL   /* FNV-1a 64's standard offset basis (0xCBF29CE484222325) */

/* FNV-1a, 64 bits, over `n` bytes from `h`: a document's identity (lumilang.c's fingerprint, the plug_doc.c reader that
 * must arrive at the same value, the boot document's id and the bench's id). */
uint64_t lumilang_fnv64(uint64_t hash, const void *bytes, size_t length);   /* one copy, in luminode.c: four callers, no inlined loops */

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

/* `numerator` / `divisor` rounded half away from zero, exactly (lround()'s rule), for `divisor` > 0 and
 * |numerator| + `divisor` / 2 within int32. */
static inline int32_t lumim_divide_rounded(int32_t numerator, int32_t divisor)
{
    return numerator >= 0 ? (numerator + divisor / 2) / divisor : -((divisor / 2 - numerator) / divisor);
}

/* `value` x `multiplier` / `divisor` rounded half away from zero, exactly, for `divisor` > 0. The multiplier is split
 * at the divisor, so only |value| x `divisor` and |value| x (|multiplier| / `divisor`) must stay within int32: both
 * parts carry the multiplier's sign, so rounding the fraction alone rounds the sum. */
static inline int32_t lumim_scale_rounded(int32_t value, int32_t multiplier, int32_t divisor)
{
    return value * (multiplier / divisor) + lumim_divide_rounded(value * (multiplier % divisor), divisor);
}

/* floor(`value` x `multiplier` / `divisor`), exactly in 32 bits: split at the divisor, for (`divisor` - 1) x
 * `multiplier` and the result within uint32. */
static inline uint32_t lumim_scale_floor(uint32_t value, uint32_t multiplier, uint32_t divisor)   // namecheck: ok lumim_ is this header's prefix
{
    return value / divisor * multiplier + value % divisor * multiplier / divisor;
}

/* floor(`factor` x `magnitude` / `whole`) modulo 2^32 in 32 bits, for 0 < `whole` < 2^31: the multiplier split at the
 * divisor, then the remainder's share in a restoring step for each of `factor`'s bits. */
static inline uint32_t lumim_scale_magnitude(uint32_t factor, uint32_t magnitude, uint32_t whole)   // namecheck: ok lumim_ is this header's prefix
{
    uint32_t rest = magnitude % whole, quotient = factor * (magnitude / whole), share = 0, carried = 0;
    if ((factor | rest) < 1u << 16) {
        share = factor * rest / whole;   /* both under 2^16: the product fits */
    } else {
        for (int bit = 31 - __builtin_clz(factor | 1u); bit >= 0; bit--) {   /* carried < divisor < 2^31, so doubling it and adding rest fit */
            share <<= 1;
            carried <<= 1;
            if (carried >= whole) carried -= whole, share++;
            if (factor >> bit & 1) carried += rest;
            if (carried >= whole) carried -= whole, share++;
        }
    }
    return quotient + share;
}

/* trunc(`value` x `multiplier` / `divisor`) modulo 2^32, as a 64-bit product's cast gives it, in 32 bits, for `divisor` > 0. */
static inline int32_t lumim_scale_truncated(int32_t value, int32_t multiplier, int32_t divisor)   // namecheck: ok lumim_ is this header's prefix
{
    uint32_t factor = value < 0 ? 0u - (uint32_t) value : (uint32_t) value;
    uint32_t quotient = lumim_scale_magnitude(factor, multiplier < 0 ? 0u - (uint32_t) multiplier : (uint32_t) multiplier, (uint32_t) divisor);
    return (int32_t) ((value < 0) != (multiplier < 0) ? 0u - quotient : quotient);
}

/* floor(255 x `part` / `whole`) for `part` < `whole` < 2^31, exactly in 32 bits: 256 x part / whole in eight
 * restoring steps, one less where the remainder fell under `part` (255 x part = 256 x part - part). */
static inline uint32_t lumim_share_of_255(uint32_t part, uint32_t whole)   // namecheck: ok lumim_ is this header's prefix
{
    uint32_t quotient = 0, rest = part;
    for (int bit = 0; bit < 8; bit++) {
        rest <<= 1;
        quotient <<= 1;
        if (rest >= whole) rest -= whole, quotient |= 1;
    }
    return quotient - (rest < part);
}

/* The pixels of a `width` x `height` part of a screen, each side at most 65535: unsigned 32 bits, no int64 (FMT-30). */
static inline uint32_t lumim_area_px(uint32_t width, uint32_t height)   // namecheck: ok lumim_ is this header's prefix
{
    return width * height;
}

/* `milli` thousandths of a millimetre in px at `dpi`, rounded up past a slack of 1/20 px so a stated floor is never
 * under it (UI-7), exactly: px is milli x dpi / 25400 and the slack 1270 of those 25400ths. For milli x dpi within
 * uint32. */
static inline uint32_t lumim_millimetres_px(uint32_t milli, uint32_t dpi)
{
    uint32_t scaled = milli * dpi;
    return scaled / 25400u + (scaled % 25400u > 1270u);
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

/* The leading `D*[.D*]` of [text, end), what every digit walk here reads, as an exact decimal, and where it stopped;
 * NULL past an int32 unscaled value or LUMILANG_DECIMAL_SCALE_MAX decimals. */
/* @cost O(len) per call; len <= 200 (an expression's source) */
static inline const char *lumilang_decimal_read(const char *text, const char *end, lumilang_decimal_t *out)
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
        if (unscaled > (INT32_MAX - digit) / 10u || (point && ++scale > LUMILANG_DECIMAL_SCALE_MAX)) return NULL;
        unscaled = unscaled * 10u + digit;
    }
    *out = (lumilang_decimal_t) { (int32_t) unscaled, (uint8_t) scale };
    return text;
}

/* lumilang_decimal_read() as a yes or no. */
static inline bool lumilang_decimal_parse(const char *text, const char *end, lumilang_decimal_t *out)
{
    return lumilang_decimal_read(text, end, out) != NULL;
}

/* A span that is all `[-]D*[.D*]`, a digit in it, as an exact decimal and its sign; false for anything else strtod()
 * would read (an exponent, a space, hex, past lumilang_decimal_read()'s range). */
/* @cost O(length) per call */
static inline LUMIM_LEAN bool lumilang_decimal_span(const char *text, unsigned length, lumilang_decimal_t *out, bool *negative)
{
    const char *end = text + length;
    *negative = length && *text == '-';
    const char *start = text + *negative, *stop = lumilang_decimal_read(start, end, out);
    return stop == end && (stop - start > 1 || (stop > start && *start != '.'));
}

#endif
