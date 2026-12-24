/* The token model on the panel. Header first: lumilang_theme.h says why this
 * exists twice. @req UI-11
 * @req UI-45 */
#include "lumilang_theme.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_imath.h"
#include "lumilang_parts.h"
#include "theme/lumilang_theme_data.h"

#if LUMILANG_THEME_DERIVE   /* 0: the compiled default is LUMILANG_BAKED_TOKENS, and no derivation is linked. @req UI-208 */

/* ------------------------------------------------------------- arithmetic --
 *
 * The derivation is integer arithmetic, and lumilang/theme.py takes the same integer steps (its q(), mul(), dot(),
 * cos_sin(), cbrt(), hue_of()), so the two agree by construction rather than by rounding alike (#3301, #3302).
 * Lightness, chroma, OKLab and linear light are Q28, products in 64 bits; a hue is degrees in Q20. An LMS root
 * cubed stays inside int32 (+-8) because theme.py's header() holds theme.json's chroma under CHROMA_MAX. A
 * right shift of a negative value is arithmetic, as GCC and Clang define it and Python's >> is. APCA is Q30
 * integers as well (apca() below), so uicheck, which grades with theme.py's, reads the same Lc; only WCAG's ratio
 * stays double, its channels looked up in the generated LUMILANG_LIN_Q. */

typedef int32_t fx_t;
#define FX_Q 28
#define FX_ONE ((fx_t) 1 << FX_Q)
#define FX_HALF ((int64_t) 1 << (FX_Q - 1))
#define FX(x) ((fx_t) ((x) * 268435456.0 + ((x) < 0 ? -0.5 : 0.5)))   /* a literal as Q28; q() rounds a tie to even, and no literal is one */
#define HQ 20
#define DEG(d) ((fx_t) (d) << HQ)                                     /* whole degrees as a Q20 hue */
#define TURN DEG(360)

/* Out of line: GCC copied each 64-bit product 9 to 20 times, and a derivation runs only at boot and on a theme or mode change. */
static __attribute__((noinline)) fx_t mul(fx_t a, fx_t b) { return (fx_t) (((int64_t) a * b + FX_HALF) >> FX_Q); }

static __attribute__((noinline)) fx_t dot2(fx_t k0, fx_t x0, fx_t k1, fx_t x1)
{
    return (fx_t) (((int64_t) k0 * x0 + (int64_t) k1 * x1 + FX_HALF) >> FX_Q);
}

/* Wider than fx_t: a colour far out of gamut has linear channels past 8. */
static __attribute__((noinline)) int64_t dot3(fx_t k0, fx_t x0, fx_t k1, fx_t x1, fx_t k2, fx_t x2)
{
    return ((int64_t) k0 * x0 + (int64_t) k1 * x1 + (int64_t) k2 * x2 + FX_HALF) >> FX_Q;
}

static double py_round(double x)   /* Python's round(): half to even, for snap_grey4 */
{
    double f = floor(x), d = x - f;
    if (d > 0.5) return f + 1;
    if (d < 0.5) return f;
    return ((int32_t) f & 1) == 0 ? f : f + 1;   /* f is whole, from 0 to the 255 of a luma: even or odd */
}

/* theme.py's channel_byte(c): the count of LUMILANG_ENC_Q thresholds at or below c, so the two cannot round apart. */
static uint32_t lin_to_byte(int64_t c)
{
    uint32_t lo = 0, hi = 255;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (c >= LUMILANG_ENC_Q[mid]) lo = mid + 1;
        else hi = mid;
    }
    return lo;
}

typedef struct { fx_t c, s; } fx_cs_t;

/* The cosine and sine of a hue: sin at its whole degree from LUMILANG_SIN_Q, turned through the fraction by the
 * fraction's own series, truncated at d^4/24 (under 4e-9). */
static fx_cs_t cos_sin(fx_t h)
{
    h %= TURN;
    if (h < 0) h += TURN;
    int32_t deg = h >> HQ, frac = h & ((1 << HQ) - 1), quad = deg / 90, r = deg % 90;
    fx_t d = (fx_t) (((int64_t) frac * LUMILANG_DEG2RAD_Q + (1 << (HQ - 1))) >> HQ);
    fx_t d2 = mul(d, d), cd = FX_ONE - (d2 >> 1), sd = d - mul(d2, d) / 6;
    fx_t s0 = LUMILANG_SIN_Q[r], c0 = LUMILANG_SIN_Q[90 - r];
    fx_t s = dot2(s0, cd, c0, sd), c = dot2(c0, cd, -s0, sd);
    fx_cs_t out[4] = {{c, s}, {-s, c}, {-c, -s}, {s, -c}};
    return out[quad];
}

/* The cube root of x >= 0: x scaled by 8^k to at least 2^-3, Newton's method from 2 down until it stops falling,
 * the root scaled back by 2^k. */
static fx_t fx_cbrt(fx_t x)
{
    if (x <= 0) return 0;
    int bits = 32 - __builtin_clz((uint32_t) x);
    int k = bits < FX_Q ? (FX_Q - bits) / 3 : 0;
    int64_t v = (int64_t) x << (3 * k), y = (int64_t) 2 << FX_Q;
    for (;;) {
        int64_t n = (2 * y + (((v << FX_Q) / y << FX_Q) / y)) / 3;
        if (n >= y) return (fx_t) ((y + ((1 << k) >> 1)) >> k);
        y = n;
    }
}

#endif

/* Also the routes' and the engine's (lumilang_imath.h), so outside the derivation's part. */
__attribute__((noinline)) uint32_t lumilang_square_root_wide(uint64_t v)
{
    uint64_t r = 0, bit = (uint64_t) 1 << 62;
    while (bit > v) bit >>= 2;
    for (; bit; bit >>= 2) {
        if (v >= r + bit) {
            v -= r + bit;
            r = (r >> 1) + bit;
        } else {
            r >>= 1;
        }
    }
    return (uint32_t) r;
}

#if LUMILANG_THEME_DERIVE
/* atan2(b, a) as a hue in [0, 360): CORDIC, vectoring, in the right half-plane. */
static fx_t hue_of(fx_t a, fx_t b)
{
    if (a == 0 && b == 0) return 0;
    int64_t x = (int64_t) a * (1 << 30), y = (int64_t) b * (1 << 30);
    fx_t z = 0;
    if (x < 0) {
        x = -x;
        y = -y;
        z = DEG(180);
    }
    for (unsigned i = 0; i < sizeof(LUMILANG_ATAN_Q) / sizeof(LUMILANG_ATAN_Q[0]); i++) {
        int64_t xs = x >> i, ys = y >> i;
        if (y < 0) {
            x -= ys;
            y += xs;
            z -= LUMILANG_ATAN_Q[i];
        } else {
            x += ys;
            y -= xs;
            z += LUMILANG_ATAN_Q[i];
        }
    }
    z %= TURN;
    return z < 0 ? z + TURN : z;
}

typedef struct { fx_t L, a, b; } lab_t;
typedef struct { fx_t L, C, h; } lch_t;

static void oklab_to_lin(fx_t L, fx_t C, fx_cs_t cs, int64_t lin[3])
{
    fx_t a = mul(C, cs.c), b = mul(C, cs.s);
    fx_t l = L + dot2(FX(0.3963377774), a, FX(0.2158037573), b);
    fx_t m = L + dot2(FX(-0.1055613458), a, FX(-0.0638541728), b);
    fx_t s = L + dot2(FX(-0.0894841775), a, FX(-1.2914855480), b);
    l = mul(mul(l, l), l);
    m = mul(mul(m, m), m);
    s = mul(mul(s, s), s);
    lin[0] = dot3(FX(4.0767416621), l, FX(-3.3077115913), m, FX(0.2309699292), s);
    lin[1] = dot3(FX(-1.2684380046), l, FX(2.6097574011), m, FX(-0.3413193965), s);
    lin[2] = dot3(FX(-0.0041960863), l, FX(-0.7034186147), m, FX(1.7076147010), s);
}

static lab_t oklab(uint32_t rgb)
{
    fx_t r = LUMILANG_LIN_Q[(rgb >> 16) & 0xff], g = LUMILANG_LIN_Q[(rgb >> 8) & 0xff], b = LUMILANG_LIN_Q[rgb & 0xff];
    fx_t l = fx_cbrt((fx_t) dot3(FX(0.4122214708), r, FX(0.5363325363), g, FX(0.0514459929), b));
    fx_t m = fx_cbrt((fx_t) dot3(FX(0.2119034982), r, FX(0.6806995451), g, FX(0.1073969566), b));
    fx_t s = fx_cbrt((fx_t) dot3(FX(0.0883024619), r, FX(0.2817188376), g, FX(0.6299787005), b));
    lab_t k = {
        (fx_t) dot3(FX(0.2104542553), l, FX(0.7936177850), m, FX(-0.0040720468), s),
        (fx_t) dot3(FX(1.9779984951), l, FX(-2.4285922050), m, FX(0.4505937099), s),
        (fx_t) dot3(FX(0.0259040371), l, FX(0.7827717662), m, FX(-0.8086757660), s),
    };
    return k;
}

/* Gamut map by shrinking chroma until the colour fits sRGB. Lightness is never
 * touched: it is what the contrast floors are stated in, so a mapper that
 * dimmed a colour to fit would trade a failing check for a passing one by
 * moving the thing being checked. */
static uint32_t oklch_rgb(fx_t L, fx_t C, fx_cs_t cs)
{
    int64_t lin[3];
    for (int i = 0; i < 40; i++) {
        oklab_to_lin(L, C, cs, lin);
        if (lin[0] >= FX(-0.0005) && lin[0] <= FX(1.0005) && lin[1] >= FX(-0.0005) &&
            lin[1] <= FX(1.0005) && lin[2] >= FX(-0.0005) && lin[2] <= FX(1.0005)) break;
        C = mul(C, FX(0.92));
    }
    return (lin_to_byte(lin[0]) << 16) | (lin_to_byte(lin[1]) << 8) | lin_to_byte(lin[2]);
}

static lch_t oklch(uint32_t rgb)
{
    lab_t k = oklab(rgb);
    lch_t c = {k.L, (fx_t) lumilang_square_root_wide((uint64_t) ((int64_t) k.a * k.a + (int64_t) k.b * k.b)), hue_of(k.a, k.b)};
    return c;
}

/* ---------------------------------------------------------------- contrast --
 *
 * APCA 0.0.98G-4g in Q30, theme.py's apca_fixed() step for step. A power is 2^(p log2 x): log2 from the
 * LUMILANG_LOG_* table of 32 reciprocals and the series of ln(1 + t), t < 1/32; 2^x from LUMILANG_POWER_STEP_Q and the
 * series of e^u. Used here to walk tokens onto their floors and to choose between near-black and near-white for
 * `on-accent`; the grading lives in lumilang/uicheck.py, where a failure can be printed rather than silently
 * worked around. */

#define CONTRAST_BITS 30
#define CONTRAST_ONE ((int64_t) 1 << CONTRAST_BITS)
#define CONTRAST_HALF ((int64_t) 1 << (CONTRAST_BITS - 1))
#define CONTRAST_FIXED(x) ((int32_t) ((x) * 1073741824.0 + 0.5))   /* a positive literal as Q30: contrast_fixed() */
#define CONTRAST_STEP_BITS 5                                         /* 32 table steps */

static __attribute__((noinline)) int32_t contrast_multiply(int32_t left, int32_t right)
{
    return (int32_t) (((int64_t) left * right + CONTRAST_HALF) >> CONTRAST_BITS);
}

static int64_t log2_fixed(int32_t value)   /* 0 < value < 2^31 */
{
    int bits = 32 - __builtin_clz((uint32_t) value);
    uint32_t mantissa = (uint32_t) value << (31 - bits);   /* [1, 2) as Q30 */
    unsigned step = (mantissa >> (CONTRAST_BITS - CONTRAST_STEP_BITS)) & ((1 << CONTRAST_STEP_BITS) - 1);
    int32_t rest = (int32_t) (((int64_t) mantissa * LUMILANG_LOG_RECIPROCAL_Q[step] + CONTRAST_HALF) >> CONTRAST_BITS) -
                   (int32_t) CONTRAST_ONE;   /* mantissa / (1 + step/32) - 1, under 1/32 */
    int32_t series = CONTRAST_FIXED(1.0 / 6);
    series = CONTRAST_FIXED(1.0 / 5) - contrast_multiply(rest, series);
    series = CONTRAST_FIXED(1.0 / 4) - contrast_multiply(rest, series);
    series = CONTRAST_FIXED(1.0 / 3) - contrast_multiply(rest, series);
    series = CONTRAST_FIXED(1.0 / 2) - contrast_multiply(rest, series);
    series = (int32_t) CONTRAST_ONE - contrast_multiply(rest, series);
    return (int64_t) (bits - 31) * CONTRAST_ONE + LUMILANG_LOG_STEP_Q[step] +
           contrast_multiply(contrast_multiply(rest, series), CONTRAST_FIXED(1.4426950408889634));
}

static int32_t power_of_two_fixed(int64_t power)   /* power < 1 */
{
    int whole = (int) (power >> CONTRAST_BITS);
    int32_t fraction = (int32_t) (power - (int64_t) whole * CONTRAST_ONE);
    int32_t rest = contrast_multiply(fraction & ((1 << (CONTRAST_BITS - CONTRAST_STEP_BITS)) - 1),
                                     CONTRAST_FIXED(0.6931471805599453));
    int32_t series = CONTRAST_FIXED(1.0 / 24);
    series = CONTRAST_FIXED(1.0 / 6) + contrast_multiply(rest, series);
    series = CONTRAST_FIXED(1.0 / 2) + contrast_multiply(rest, series);
    series = (int32_t) CONTRAST_ONE + contrast_multiply(rest, series);
    series = (int32_t) CONTRAST_ONE + contrast_multiply(rest, series);
    int32_t value = contrast_multiply(LUMILANG_POWER_STEP_Q[fraction >> (CONTRAST_BITS - CONTRAST_STEP_BITS)], series);
    if (whole >= 0) return value;
    return whole < -62 ? 0 : (int32_t) (((int64_t) value + ((int64_t) 1 << (-whole - 1))) >> -whole);
}

static int32_t power_fixed(int32_t value, int32_t exponent)   /* both Q30, value > 0 */
{
    int64_t log = log2_fixed(value);
    return power_of_two_fixed(exponent * (log >> CONTRAST_BITS) +
                              contrast_multiply(exponent, (int32_t) (log & (CONTRAST_ONE - 1))));
}

static int32_t apca_luminance(uint32_t rgb)   /* APCA's screen Y, with its soft clamp near black */
{
    int32_t y = (int32_t) (((int64_t) CONTRAST_FIXED(0.2126729) * LUMILANG_APCA_CHANNEL_Q[(rgb >> 16) & 0xff] +
                            (int64_t) CONTRAST_FIXED(0.7151522) * LUMILANG_APCA_CHANNEL_Q[(rgb >> 8) & 0xff] +
                            (int64_t) CONTRAST_FIXED(0.0721750) * LUMILANG_APCA_CHANNEL_Q[rgb & 0xff] + CONTRAST_HALF) >>
                           CONTRAST_BITS);
    return y < CONTRAST_FIXED(0.022) ? y + power_fixed(CONTRAST_FIXED(0.022) - y, CONTRAST_FIXED(1.414)) : y;
}

static int64_t apca(uint32_t txt, uint32_t bg)   /* Lc in Q30 */
{
    int32_t text = apca_luminance(txt), ground = apca_luminance(bg), contrast;
    if (ground > text) {
        contrast = contrast_multiply(power_fixed(ground, CONTRAST_FIXED(0.56)) - power_fixed(text, CONTRAST_FIXED(0.57)),
                                     CONTRAST_FIXED(1.14));
        return contrast < CONTRAST_FIXED(0.1) ? 0 : (int64_t) (contrast - CONTRAST_FIXED(0.027)) * 100;
    }
    contrast = contrast_multiply(power_fixed(ground, CONTRAST_FIXED(0.65)) - power_fixed(text, CONTRAST_FIXED(0.62)),
                                 CONTRAST_FIXED(1.14));
    return contrast > -CONTRAST_FIXED(0.1) ? 0 : (int64_t) (contrast + CONTRAST_FIXED(0.027)) * 100;
}

static bool apca_reaches(uint32_t txt, uint32_t bg, int floor)   /* |Lc| >= floor */
{
    int64_t lc = apca(txt, bg);
    return (lc < 0 ? -lc : lc) >= ((int64_t) floor << CONTRAST_BITS);
}

#ifdef LUMILANG_THEME_PROBE   /* lumilang_theme_probe.c --apca: test_theme.py holds each Lc to theme.py's */
int64_t lumilang_theme_probe_apca(uint32_t txt, uint32_t bg);
int64_t lumilang_theme_probe_apca(uint32_t txt, uint32_t bg) { return apca(txt, bg); }
#endif

/* ----------------------------------------------------------- quantisation --
 * What the glass can actually show. Every token goes through one of these. */

static uint32_t snap565(uint32_t c)
{
    uint32_t r = (c >> 16) & 0xff, g = (c >> 8) & 0xff, b = c & 0xff;
    uint32_t r5 = r >> 3, g6 = g >> 2, b5 = b >> 3;
    r = (r5 << 3) | (r5 >> 2);
    g = (g6 << 2) | (g6 >> 4);
    b = (b5 << 3) | (b5 >> 2);
    return (r << 16) | (g << 8) | b;
}

/* A grey a server gave, onto the lattice's neutral axis: G6 is R5 scaled to
 * 63 rather than snap565's truncation, which tints greys green or pink. @req UI-61 */
static uint32_t snap565_axis(uint32_t c)
{
    uint32_t v = (((c >> 16) & 0xff) + ((c >> 8) & 0xff) + (c & 0xff) + 1) / 3;
    uint32_t r5 = v >> 3, g6 = (r5 * 126 + 31) / 62;
    uint32_t r = (r5 << 3) | (r5 >> 2), g = (g6 << 2) | (g6 >> 4);
    return (r << 16) | (g << 8) | r;
}

static double luma(uint32_t c)
{
    return 0.2126 * ((c >> 16) & 0xff) + 0.7152 * ((c >> 8) & 0xff) + 0.0722 * (c & 0xff);
}

static uint32_t snap_grey4(uint32_t c)
{
    long y = (long) py_round(luma(c));
    long level = (long) py_round(y / 17.0);   /* 0..15: a luma is 0..255 */
    uint32_t v = (uint32_t) (level * 17);
    return (v << 16) | (v << 8) | v;
}

static uint32_t snap_mono(uint32_t c)
{
    return luma(c) >= 128.0 ? 0xffffffu : 0x000000u;
}

/* The palette path's base is 24-bit: its lattice is the ink set, and
 * snap_palette below is the walk onto it. */
static uint32_t snap_none(uint32_t c) { return c; }

static fx_t hue_dist(fx_t a, fx_t b)   /* two hues in [0, 360) */
{
    fx_t d = (a - b + DEG(540)) % TURN - DEG(180);
    return d < 0 ? -d : d;
}

/* Nearest palette entry, by hue first. Nearest in OKLab distance is the
 * obvious answer and it is wrong: lightness dominates it and a fixed palette
 * has almost no lightness to offer, so Hearth's ochre accent came out green on
 * Spectra 6 because mid green sat at the same L. */
static uint32_t snap_palette(uint32_t c, const uint32_t *pal, int n)
{
    lch_t k = oklch(c);
    if (k.C >= FX(0.03)) {
        int best = -1;
        fx_t bd = 0;
        for (int i = 0; i < n; i++) {
            lch_t p = oklch(pal[i]);
            if (p.C < FX(0.03)) continue;
            fx_t d = hue_dist(k.h, p.h);
            if (best < 0 || d < bd) { best = i; bd = d; }
        }
        if (best >= 0 && bd <= DEG(60)) return pal[best];
    }
    int best = -1;
    fx_t bd = 0;
    for (int i = 0; i < n; i++) {
        lch_t p = oklch(pal[i]);
        if (p.C >= FX(0.03)) continue;
        fx_t d = p.L > k.L ? p.L - k.L : k.L - p.L;
        if (best < 0 || d < bd) { best = i; bd = d; }
    }
    if (best < 0) {                      /* a palette with no greys at all */
        for (int i = 0; i < n; i++) {
            fx_t L = oklab(pal[i]).L, d = L > k.L ? L - k.L : k.L - L;
            if (best < 0 || d < bd) { best = i; bd = d; }
        }
    }
    return pal[best];
}

/* ------------------------------------------------------------ the lattice --
 *
 * The panel cannot show anything but a lattice point. There is no "intended
 * colour" that differs from the one on the glass, so the ideal OKLCH value is
 * an intermediate and not the answer: a constraint is evaluated on the
 * REPRESENTABLE value, and a token walks until the representable value
 * satisfies it. Deriving into continuous space and snapping afterwards is the
 * same work in the wrong order, and what that cost is on the record - two
 * source constants hand-tuned until a snap happened to land clear of a floor.
 *
 * The walk is a fixed count of fixed steps in lightness - the coordinate every
 * floor is stated in - nearest first, positive before negative on a tie. No
 * tolerance, no convergence test, no optimiser: lumilang/theme.py takes exactly
 * this path and lumilang/test_theme.py holds the two to the same byte, which a
 * floating-point solver that converged differently on two compilers would
 * destroy. Per token: at most 2 * max_steps + 1 oklch_rgb, the floors once per point not yet refused.
 */

typedef uint32_t (*lumilang_snap_fn)(uint32_t);

enum { BIND_APCA, BIND_LADDER, BIND_DISTINCT, BIND_LEGIBLE };

typedef struct {
    int kind;
    int a, b;            /* token indices, so a refusal can name the constraint */
    uint32_t other;      /* the partner, itself already a lattice point */
    int sense;           /* apca: >0 = the candidate is the text. ladder: sign */
    int lc;              /* apca, legible: the Lc floor, from LUMILANG_FLOORS */
    double fw, fl;       /* the WCAG floor; a ladder's floor as theme.json writes it, for refuse() */
    fx_t dl, other_L;    /* ladder: the floor, and the partner's L */
} lumilang_bind_t;

#define LUMILANG_MAX_BINDS 8

/* WCAG 2's ratio, kept alongside APCA because theme.json states both and the
 * derivation has to clear the same two floors the check grades against. */
static double rel_lum(uint32_t c)
{
    return 0.2126 * ((double) LUMILANG_LIN_Q[(c >> 16) & 0xff] * (1.0 / 268435456.0)) +
           0.7152 * ((double) LUMILANG_LIN_Q[(c >> 8) & 0xff] * (1.0 / 268435456.0)) +
           0.0722 * ((double) LUMILANG_LIN_Q[c & 0xff] * (1.0 / 268435456.0));
}

static double wcag(uint32_t a, uint32_t b)
{
    double la = rel_lum(a), lb = rel_lum(b);
    double hi = la > lb ? la : lb, lo = la > lb ? lb : la;
    return (hi + 0.05) / (lo + 0.05);
}

/* The two colours `on-accent` is chosen between: near-black and near-white at
 * the theme's own tint, so the label on a button belongs to the same room as
 * the button. Index 0 is the dark pole and 1 the light one. */
static void pole(int i, fx_t tint, fx_t *L, fx_t *C)
{
    *L = i == 0 ? FX(0.16) : FX(0.985);
    *C = i == 0 ? tint : mul(tint, FX(0.5));
}

/* Whether pole `i` can reach the floor on this accent AT ALL.
 *
 * A pole's |Lc| only grows as it walks outward, so its extreme - the darkest
 * black or the lightest white this panel has - is the whole answer, in one
 * evaluation rather than a walk. Everything else rests on that: the pole that
 * gets walked is chosen by reachability, so the walk that runs is the one that
 * succeeds, and `accent` can be asked the forward-looking question below
 * without nesting one search inside another. */
static bool pole_reaches(uint32_t accent, int i, fx_t tint, fx_t nh,
                         lumilang_snap_fn snap, int flc, double fw)
{
    fx_t pl, pc;
    pole(i, tint, &pl, &pc);
    uint32_t c = snap(oklch_rgb(i == 0 ? 0 : FX_ONE, pc, cos_sin(nh)));
    return apca_reaches(c, accent, flc) && wcag(c, accent) >= fw;
}

/* It is not enough for an accent to read against the background: it has to be
 * a colour something can be written ON. */
static bool legible_on(uint32_t accent, fx_t tint, fx_t nh,
                       lumilang_snap_fn snap, int flc, double fw)
{
    return pole_reaches(accent, 0, tint, nh, snap, flc, fw) ||
           pole_reaches(accent, 1, tint, nh, snap, flc, fw);
}

/* The first floor this candidate misses, or none. Everything is measured on
 * `c` itself - the snapped colour - and on the snapped partner.
 * Must stay pure in `c` for one binding set: lattice_walk never re-asks about a point it refused. */
static bool unmet(uint32_t c, const lumilang_bind_t *b, int nb, lumilang_snap_fn snap,
                  fx_t tint, fx_t nh, const lumilang_bind_t **why)
{
    for (int i = 0; i < nb; i++) {
        bool bad = false;
        if (b[i].kind == BIND_APCA) {
            uint32_t txt = b[i].sense > 0 ? c : b[i].other;
            uint32_t bg = b[i].sense > 0 ? b[i].other : c;
            bad = !apca_reaches(txt, bg, b[i].lc) || wcag(txt, bg) < b[i].fw;
        } else if (b[i].kind == BIND_DISTINCT) {
            bad = c == b[i].other;
        } else if (b[i].kind == BIND_LEGIBLE) {
            bad = !legible_on(c, tint, nh, snap, b[i].lc, b[i].fw);
        } else {
            /* Signed on purpose: the ladder is an ORDER, and a surface that
             * satisfied the step by landing on the wrong side of the one below
             * it would invert the elevation it exists to express. */
            bad = c == b[i].other || b[i].sense * (oklab(c).L - b[i].other_L) < b[i].dl;
        }
        if (bad) {
            if (why) *why = &b[i];
            return true;
        }
    }
    return false;
}

/* The nearest representable point at (C, h) meeting every binding. Returns
 * false when the walk runs out, which it does only after covering the whole
 * 0..1 range - so a failure here is a statement about the panel. */
static bool lattice_walk(fx_t L0, fx_t C, fx_t h, lumilang_snap_fn snap,
                         const lumilang_bind_t *b, int nb, fx_t tint, fx_t nh,
                         uint32_t *out, int *steps)
{
    fx_cs_t cs = cos_sin(h);
    uint32_t refused[2] = {UINT32_MAX, UINT32_MAX};   /* no 24-bit colour */
    bool pinned[2] = {false, false};                  /* at L 0 or 1: repeats to the end */
    for (int k = 0; k <= LUMILANG_LATTICE_MAX_STEPS && !(pinned[0] && pinned[1]); k++) {
        for (int j = 0; j < (k == 0 ? 1 : 2); j++) {
            if (pinned[j]) continue;
            int sgn = j == 0 ? 1 : -1;
            fx_t L = L0 + sgn * (fx_t) (((int64_t) k * LUMILANG_LATTICE_STEP_Q36 + (1 << 7)) >> 8);
            if (L < 0) L = 0;
            else if (L > FX_ONE) L = FX_ONE;
            uint32_t c = snap(oklch_rgb(L, C, cs));
            pinned[j] = sgn > 0 ? L == FX_ONE : L == 0;
            if (c == refused[0] || c == refused[1]) continue;
            if (!unmet(c, b, nb, snap, tint, nh, NULL)) {
                *out = c;
                *steps = k;
                return true;
            }
            refused[j] = c;
        }
    }
    return false;
}
#endif

/* ------------------------------------------------------------------ state -- */

_Static_assert(LUMILANG_N_TOKENS <= LUMILANG_THEME_MAX, "LUMILANG_THEME_MAX sizes callers' token arrays");

static lumilang_theme_cfg_t s_cfg;
static uint32_t s_tok[LUMILANG_N_TOKENS];
static char s_id[48];
static bool s_ready;

/* -------------------------------------------------------------- derivation -- */

/* Run for every colour a document names on every node it builds: the first byte settles most rows without a
 * call into strcmp. */
int lumilang_name_index(const void *rows, size_t stride, size_t count, const char *name)
{
    for (size_t row = 0; name && row < count; row++) {
        const char *row_name = *(const char *const *) (const void *) ((const char *) rows + row * stride);
        if (row_name[0] == name[0] && !strcmp(row_name, name)) return (int) row;
    }
    return -1;
}

static int tok_index(const char *name)
{
    return LUMILANG_NAME_INDEX(LUMILANG_TOKENS, name);
}

#if LUMILANG_THEME_DERIVE
static const lumilang_dir_t *find_dir(const char *id)
{
    int index = LUMILANG_NAME_INDEX(LUMILANG_DIRS, id);
    return index < 0 ? NULL : &LUMILANG_DIRS[index];
}

static int find_palette(const char *name)
{
    return LUMILANG_NAME_INDEX(LUMILANG_PALETTES, name);
}

/* Which mode a display class can actually be in.
 *
 * Reflective panels have no night: there is nothing emitting to dim, and the
 * contrast a person gets is the room's. A 1-bit or 4-bit panel has a polarity
 * instead, which is what `dark` means for it. Saying this once, here, is why
 * nothing downstream special-cases it. */
static lumilang_mode_t effective_mode(lumilang_mode_t m, lumilang_display_t d)
{
    if ((d == LUMILANG_DISPLAY_MONO || d == LUMILANG_DISPLAY_GREY) && m == LUMILANG_MODE_NIGHT)
        return LUMILANG_MODE_DARK;
    if (d == LUMILANG_DISPLAY_PALETTE) return LUMILANG_MODE_LIGHT;
    return m;
}

/* Which of theme.json's floor tables grades this combination. Saying it once,
 * here, is why the derivation and the check cannot drift apart. */
static int floor_class(lumilang_mode_t mode, lumilang_display_t display)
{
    switch (display) {
    case LUMILANG_DISPLAY_GREY:    return LUMILANG_FLOOR_GREY;
    case LUMILANG_DISPLAY_MONO:    return LUMILANG_FLOOR_MONO;
    case LUMILANG_DISPLAY_PALETTE: return LUMILANG_FLOOR_PALETTE;
    default: return mode == LUMILANG_MODE_NIGHT ? LUMILANG_FLOOR_NIGHT : LUMILANG_FLOOR_COLOUR;
    }
}
#endif

/* Why a theme was refused: the token, the floor and the display class.
 *
 * Returning the closest miss instead is how the grey tables came to be made by
 * hand - the model said nothing, somebody noticed by eye, and a constant got
 * nudged. A refusal that names what could not be satisfied is the difference
 * between "this panel cannot do this" and "this panel is doing something
 * slightly wrong and nobody said". */
static char s_err[176];   /* the longest refusal (palette, on-accent-container/accent-container) is under 165 */

const char *lumilang_theme_error(void) { return s_err; }

#if LUMILANG_THEME_DERIVE

/* Every floor this token is subject to whose other side is already fixed.
 *
 * A pair binds when the LATER of its two tokens is placed, so one pass over
 * the tokens in order enforces each pair exactly once, always against a
 * partner that is already a colour the panel can show. */
static const uint8_t LUMILANG_SURFACES[] = {LUMILANG_TOKEN_BG, LUMILANG_TOKEN_SURFACE_1, LUMILANG_TOKEN_SURFACE_2, LUMILANG_TOKEN_SURFACE_3};
#define LUMILANG_N_SURFACES (sizeof(LUMILANG_SURFACES) / sizeof(LUMILANG_SURFACES[0]))

static int bindings(lumilang_bind_t *b, int idx, const uint32_t *tok,
                    const bool *placed, const lumilang_floors_t *fl,
                    const int *lad_prev, const int *lad_sign, fx_t lad_dl, double lad_floor)
{
    int n = 0;
    for (unsigned i = 0; i < LUMILANG_N_PAIRS; i++) {
        int pa = LUMILANG_PAIRS[i].a, pb = LUMILANG_PAIRS[i].b;
        if (pa == idx && placed[pb]) {
            lumilang_bind_t x = {BIND_APCA, pa, pb, tok[pb], 1, fl->lc[i], LUMILANG_WCAG_FLOORS[fl->wc[i]], 0.0, 0, 0};
            b[n++] = x;
        } else if (pb == idx && placed[pa]) {
            lumilang_bind_t x = {BIND_APCA, pa, pb, tok[pa], -1, fl->lc[i], LUMILANG_WCAG_FLOORS[fl->wc[i]], 0.0, 0, 0};
            b[n++] = x;
        }
    }
    if (lad_prev[idx] >= 0) {
        lumilang_bind_t x = {BIND_LADDER, lad_prev[idx], idx, tok[lad_prev[idx]],
                          lad_sign[idx], 0, 0.0, lad_floor, lad_dl, oklab(tok[lad_prev[idx]]).L};
        b[n++] = x;
        /* A step against the surface below is not enough on a coarse lattice.
         * The ramp is deliberately not monotone - light mode raises surface-1
         * ABOVE the page and sends surface-2 and surface-3 below it - so three
         * consecutive steps can be satisfied by a ladder that folds back onto
         * itself. On 565 the tint keeps the two apart; on a 16-level grey
         * panel there is no tint, and the first derived light ladder put
         * surface-2 on exactly the level bg was already using. A card the same
         * colour as the page is not an elevation. */
        for (unsigned j = 0; j < LUMILANG_N_SURFACES; j++) {
            int sj = LUMILANG_SURFACES[j];
            if (sj == idx) break;
            lumilang_bind_t y = {BIND_DISTINCT, sj, idx, tok[sj], 0, 0, 0.0, lad_floor, lad_dl, 0};
            b[n++] = y;
        }
    }
    return n;
}

static void refuse(const lumilang_bind_t *w, int idx, lumilang_display_t display,
                   uint32_t miss)
{
    const char *sep = w->kind == BIND_LADDER ? "->"
                    : w->kind == BIND_DISTINCT ? "!=" : "/";
    snprintf(s_err, sizeof(s_err),
             "%s: token `%s` cannot be placed - no representable colour "
             "satisfies %s%s%s at floor %g (closest miss #%06x)",
             lumilang_theme_display_name(display), LUMILANG_TOKENS[idx],
             LUMILANG_TOKENS[w->a], sep, LUMILANG_TOKENS[w->b],
             w->kind == BIND_APCA || w->kind == BIND_LEGIBLE ? (double) w->lc : w->fl,
             (unsigned) miss);
}

typedef struct { int token; fx_t L, C, h; } lumilang_spec_t;   /* token: a LUMILANG_TOKEN_*; -1 is on-accent, decided below */

/* Every token, derived ONTO what the panel can show.
 *
 * Each token gets an ideal (L, C, h) from the direction's ramp exactly as
 * before; what changed is that it is then placed on the lattice, against
 * partners that are themselves already lattice points. `surface-3` is the
 * nearest representable colour a full ladder step from the SNAPPED
 * `surface-2`, and `on-accent` is the nearest representable near-black or
 * near-white that reaches its floor on the SNAPPED `accent`, because that
 * pair is what a person actually looks at.
 *
 * Order is the whole mechanism: the neutrals go down first and everything
 * that has to read against them follows. `constrain == false` gives the old
 * unbounded derivation, which is what the palette path wants - there the
 * lattice is the ink set and snap_palette is the walk. */
/* derive_colour()'s per-token scratch: ~500 bytes, on the heap for the one
 * derivation in flight rather than on whichever stack first asks for a token
 * - the LVGL task's, possibly at the bottom of a draw. @req DEV-21 */
typedef struct {
    lumilang_spec_t spec[LUMILANG_N_TOKENS];
    int lad_prev[LUMILANG_N_TOKENS];
    int lad_sign[LUMILANG_N_TOKENS];
    bool placed[LUMILANG_N_TOKENS];
} derive_scratch_t;

static bool derive_colour_in(derive_scratch_t *w, uint32_t *tok, const lumilang_dir_t *d, uint32_t seed,
                             lumilang_mode_t mode, lumilang_snap_fn snap, int fclass,
                             bool constrain, lumilang_display_t display,
                             const int32_t *giv, int *steps);

static bool derive_colour(uint32_t *tok, const lumilang_dir_t *d, uint32_t seed,
                          lumilang_mode_t mode, lumilang_snap_fn snap, int fclass,
                          bool constrain, lumilang_display_t display,
                          const int32_t *giv, int *steps)
{
    derive_scratch_t *w = malloc(sizeof(*w));
    if (!w) return false;   /* refused like an unreachable floor: the theme in force stays */
    bool ok = derive_colour_in(w, tok, d, seed, mode, snap, fclass, constrain, display, giv, steps);
    free(w);
    return ok;
}

static bool derive_colour_in(derive_scratch_t *w, uint32_t *tok, const lumilang_dir_t *d, uint32_t seed,
                             lumilang_mode_t mode, lumilang_snap_fn snap, int fclass,
                             bool constrain, lumilang_display_t display,
                             const int32_t *giv, int *steps)
{
    lch_t s = oklch(seed);
    bool grey_seed = s.C < LUMILANG_GREY_SEED_C;
    fx_t hue = grey_seed ? d->default_hue : s.h;
    fx_t accC = grey_seed ? LUMILANG_GREY_SEED_ACCENT_C
                          : (s.C < d->accent_c_lo ? d->accent_c_lo
                             : s.C > d->accent_c_hi ? d->accent_c_hi : s.C);
    const lumilang_ramp_t *r;
    fx_t nh, tint, muted_k, sem_c, ah = hue;

    if (mode == LUMILANG_MODE_NIGHT) {
        r = &LUMILANG_NIGHT;
        nh = LUMILANG_NIGHT_HUE;
        tint = LUMILANG_NIGHT_TINT;
        muted_k = FX(2.2);
        sem_c = LUMILANG_NIGHT_SEM_C;
        /* Night is not a dark theme with the lights down. A seed that made the
         * room blue at noon must not make it blue at 03:00, so the seed gets
         * to pull the accent hue a little off amber and to do nothing else. */
        fx_t pull = (hue - LUMILANG_NIGHT_HUE + DEG(540)) % TURN - DEG(180);
        if (pull > LUMILANG_NIGHT_PULL_MAX) pull = LUMILANG_NIGHT_PULL_MAX;
        if (pull < -LUMILANG_NIGHT_PULL_MAX) pull = -LUMILANG_NIGHT_PULL_MAX;
        ah = (LUMILANG_NIGHT_HUE + mul(pull, LUMILANG_NIGHT_PULL_FACTOR)) % TURN;
        if (ah < 0) ah += TURN;
    } else {
        r = mode == LUMILANG_MODE_DARK ? &d->dark : &d->light;
        nh = hue;
        tint = d->tint;
        muted_k = FX(2.0);
        sem_c = FX_ONE;
    }

    lumilang_spec_t *spec = w->spec;
    int ns = 0;
    spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_BG, r->bg, tint, nh };
    spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_SURFACE_1, r->s1, tint, nh };
    spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_SURFACE_2, r->s2, tint, nh };
    spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_SURFACE_3, r->s3, tint, nh };
    if (mode == LUMILANG_MODE_NIGHT) spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_FG, r->fg, FX(0.045), DEG(75) };
    else spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_FG, r->fg, mul(tint, FX(0.6)), hue };
    spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_MUTED, r->muted, mul(tint, muted_k), nh };
    spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_OUTLINE, r->outline, mul(tint, FX(1.6)), nh };
    if (mode == LUMILANG_MODE_NIGHT) {
        spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_ACCENT, r->accent, FX(0.09), ah };
        spec[ns++] = (lumilang_spec_t) { -1, 0, 0, 0 };
        spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_ACCENT_CONTAINER, r->acc_c, FX(0.05), ah };
        spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_ON_ACCENT_CONTAINER, r->on_acc_c, FX(0.06), ah };
    } else {
        spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_ACCENT, r->accent, accC, hue };
        spec[ns++] = (lumilang_spec_t) { -1, 0, 0, 0 };
        spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_ACCENT_CONTAINER, r->acc_c, mul(accC, FX(0.5)), hue };
        spec[ns++] = (lumilang_spec_t) { LUMILANG_TOKEN_ON_ACCENT_CONTAINER, r->on_acc_c, mul(accC, FX(0.6)), hue };
    }
    for (unsigned i = 0; i < LUMILANG_N_SEM; i++) {
        const lumilang_sem_t *e = &LUMILANG_SEM[i];
        spec[ns].token = e->token;
        spec[ns].L = mode == LUMILANG_MODE_DARK ? e->L_dark
                   : mode == LUMILANG_MODE_LIGHT ? e->L_light : e->L_night;
        spec[ns].C = mul(e->c, sem_c);
        spec[ns++].h = e->h;
    }

    /* The ladder, as a signed step against the surface below. The floor is the
     * panel's, and the sign comes from the ramp, so a solved surface can never
     * end up on the wrong side of its neighbour: light mode's s1 sits ABOVE bg
     * and its s3 BELOW s2, and both of those are elevation. */
    fx_t lad_dl = display == LUMILANG_DISPLAY_GREY ? LUMILANG_LADDER_GREY_DL_Q : LUMILANG_LADDER_DL_Q;
    double lad_floor = display == LUMILANG_DISPLAY_GREY ? LUMILANG_LADDER_GREY_DL : LUMILANG_LADDER_DL;
    int *lad_prev = w->lad_prev;
    int *lad_sign = w->lad_sign;
    bool *placed = w->placed;
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) {
        lad_prev[i] = -1;
        lad_sign[i] = 0;
        placed[i] = false;
    }
    const fx_t rung[LUMILANG_N_SURFACES] = {r->bg, r->s1, r->s2, r->s3};
    for (unsigned i = 1; i < LUMILANG_N_SURFACES; i++) {
        int idx = LUMILANG_SURFACES[i];
        lad_prev[idx] = LUMILANG_SURFACES[i - 1];
        lad_sign[idx] = rung[i] >= rung[i - 1] ? 1 : -1;
    }

    /* A given surface is the server's elevation: HA's card is 0.02 L off its page. */
    for (unsigned i = 0; giv && i < LUMILANG_N_TOKENS; i++)
        if (giv[i] >= 0) lad_prev[i] = -1;

    const lumilang_floors_t *fl = &LUMILANG_FLOORS[fclass];
    const int i_accent = LUMILANG_TOKEN_ACCENT, i_on_accent = LUMILANG_TOKEN_ON_ACCENT;
    int i_oa_pair = -1;
    for (unsigned i = 0; i < LUMILANG_N_PAIRS; i++)
        if (LUMILANG_PAIRS[i].a == i_on_accent && LUMILANG_PAIRS[i].b == i_accent)
            i_oa_pair = (int) i;

    for (int si = 0; si < ns; si++) {
        lumilang_bind_t b[LUMILANG_MAX_BINDS];
        bool decided = spec[si].token < 0;
        int gi = decided ? i_on_accent : spec[si].token;
        lumilang_snap_fn ts = snap;
        if (giv && giv[gi] >= 0) {
            /* A server's colour is the ideal, walked like a derived one. @req UI-61 */
            uint32_t g = (uint32_t) giv[gi];
            lch_t k = oklch(g);
            bool grey = ((g >> 16) & 0xff) == (g & 0xff) && ((g >> 8) & 0xff) == (g & 0xff);
            decided = false;
            spec[si].L = k.L;
            spec[si].C = grey ? 0 : k.C;
            spec[si].h = grey ? 0 : k.h;
            if (grey && snap == snap565) ts = snap565_axis;
        }
        if (decided) {
            /* on-accent is DECIDED, not fixed: whichever of near-black and
             * near-white has the larger |Lc| on the accent the panel will
             * SHOW, not on the one that was meant. Then it walks that pole
             * outward toward the panel's own black or white. The pole is
             * chosen by reachability first, so the walk that runs is the one
             * that succeeds. */
            fx_t l0, c0_, l1, c1_;
            pole(0, tint, &l0, &c0_);
            pole(1, tint, &l1, &c1_);
            uint32_t cd = snap(oklch_rgb(l0, c0_, cos_sin(nh)));
            uint32_t cw = snap(oklch_rgb(l1, c1_, cos_sin(nh)));
            int64_t ad = llabs(apca(cd, tok[i_accent])), aw = llabs(apca(cw, tok[i_accent]));
            int first = aw > ad ? 1 : 0;
            if (!constrain) {
                tok[i_on_accent] = first ? cw : cd;
                placed[i_on_accent] = true;
                continue;
            }
            int flc = LUMILANG_FLOORS[fclass].lc[i_oa_pair];
            double fw = LUMILANG_WCAG_FLOORS[LUMILANG_FLOORS[fclass].wc[i_oa_pair]];
            int nb = bindings(b, i_on_accent, tok, placed, fl, lad_prev, lad_sign, lad_dl, lad_floor);
            if (!pole_reaches(tok[i_accent], first, tint, nh, snap, flc, fw))
                first = 1 - first;
            if (!pole_reaches(tok[i_accent], first, tint, nh, snap, flc, fw)) {
                fx_t pl, pc;
                pole(first, tint, &pl, &pc);
                uint32_t miss = snap(oklch_rgb(pl, pc, cos_sin(nh)));
                const lumilang_bind_t *why = NULL;
                unmet(miss, b, nb, snap, tint, nh, &why);
                if (why) refuse(why, i_on_accent, display, miss);
                return false;
            }
            fx_t pl, pc;
            pole(first, tint, &pl, &pc);
            if (!lattice_walk(pl, pc, nh, snap, b, nb, tint, nh, &tok[i_on_accent],
                              &steps[i_on_accent]))
                return false;
            placed[i_on_accent] = true;
            continue;
        }
        int idx = gi;
        if (!constrain) {
            tok[idx] = snap(oklch_rgb(spec[si].L, spec[si].C, cos_sin(spec[si].h)));
            placed[idx] = true;
            continue;
        }
        int nb = bindings(b, idx, tok, placed, fl, lad_prev, lad_sign, lad_dl, lad_floor);
        if (idx == i_accent) {
            /* The one binding that looks forward rather than back. `on-accent`
             * is placed after `accent`, so without this the accent could
             * settle on a colour no representable label reads on - which is
             * exactly what Instrument light did at L 0.55 on a yellow-green
             * seed, and was answered by hand-tuning the source constant to
             * 0.52 for every seed. */
            lumilang_bind_t x = {BIND_LEGIBLE, i_on_accent, i_accent, 0, 0,
                              LUMILANG_FLOORS[fclass].lc[i_oa_pair],
                              LUMILANG_WCAG_FLOORS[LUMILANG_FLOORS[fclass].wc[i_oa_pair]], 0.0, 0, 0};
            b[nb++] = x;
        }
        if (!lattice_walk(spec[si].L, spec[si].C, spec[si].h, ts, b, nb,
                          tint, nh, &tok[idx], &steps[idx])) {
            uint32_t miss = ts(oklch_rgb(spec[si].L, spec[si].C, cos_sin(spec[si].h)));
            const lumilang_bind_t *why = NULL;
            unmet(miss, b, nb, ts, tint, nh, &why);
            if (why) refuse(why, idx, display, miss);
            return false;
        }
        placed[idx] = true;
    }
    return true;
}

static void derive_mono(uint32_t *tok, lumilang_mode_t mode)
{
    uint32_t ink = mode == LUMILANG_MODE_DARK ? LUMILANG_MONO_DARK_INK : LUMILANG_MONO_LIGHT_INK;
    uint32_t paper = mode == LUMILANG_MODE_DARK ? LUMILANG_MONO_DARK_PAPER : LUMILANG_MONO_LIGHT_PAPER;
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) tok[i] = (LUMILANG_MONO_INK_TOKENS >> i) & 1u ? ink : paper;
}

static void derive_grey(uint32_t *tok, lumilang_mode_t mode)
{
    const unsigned char *lv = mode == LUMILANG_MODE_DARK ? LUMILANG_GREY_DARK : LUMILANG_GREY_LIGHT;
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) {
        uint32_t v = (uint32_t) lv[i] * 17u;
        tok[i] = (v << 16) | (v << 8) | v;
    }
}

/* Colour e-paper: a fixed set of inks on a fixed paper. No tonal ladder
 * exists, so the neutrals are what they are on a 1-bit panel and the palette's
 * remaining inks are spent where colour still says something. `danger` claims
 * its ink exclusively - on a panel with two inks red has to mean one thing,
 * and a warning sharing a colour with an alarm is worse than a warning with no
 * colour at all. */
static void derive_palette(uint32_t *tok, const lumilang_dir_t *d, uint32_t seed, int pi)
{
    /* The base is an intermediate here and nothing else: what the palette path
     * needs from it is which hue each mark wants, and snap_palette is already
     * a walk onto a lattice - the ink set - chosen by hue rather than by a
     * distance that lightness would dominate. So the base is derived
     * unconstrained and the inks do the constraining. */
    int steps[LUMILANG_N_TOKENS];
    derive_colour(tok, d, seed, LUMILANG_MODE_LIGHT, snap_none, LUMILANG_FLOOR_PALETTE,
                  false, LUMILANG_DISPLAY_PALETTE, NULL, steps);
    uint32_t base[LUMILANG_N_TOKENS];
    memcpy(base, tok, sizeof(base));

    const uint32_t *pal = LUMILANG_PALETTES[pi].c;
    int n = LUMILANG_PALETTES[pi].n;
    uint32_t paper = pal[0], ink = pal[0];
    for (int i = 1; i < n; i++) {
        if (oklab(pal[i]).L > oklab(paper).L) paper = pal[i];
        if (oklab(pal[i]).L < oklab(ink).L) ink = pal[i];
    }
    uint32_t marks[8] = {0};
    int nm = 0;
    for (int i = 0; i < n; i++) if (pal[i] != paper) marks[nm++] = pal[i];

    uint32_t danger = snap_palette(base[LUMILANG_TOKEN_DANGER], marks, nm);
    uint32_t free_[8] = {0};
    int nf = 0;
    /* One colour ink and the ink: nothing to leave, so `danger` claims none of it. @req UI-102 */
    for (int i = 0; i < nm; i++) if ((nm == 2 && danger != ink) || marks[i] != danger) free_[nf++] = marks[i];
    if (nf == 0) free_[nf++] = ink;

    static const uint8_t INK_TOKENS[] = {LUMILANG_TOKEN_OUTLINE, LUMILANG_TOKEN_MUTED, LUMILANG_TOKEN_FG};
    for (unsigned i = 0; i < LUMILANG_N_SURFACES; i++) tok[LUMILANG_SURFACES[i]] = paper;
    for (unsigned i = 0; i < sizeof(INK_TOKENS) / sizeof(*INK_TOKENS); i++) tok[INK_TOKENS[i]] = ink;
    tok[LUMILANG_TOKEN_DANGER] = danger;
    tok[LUMILANG_TOKEN_ACCENT] = snap_palette(base[LUMILANG_TOKEN_ACCENT], free_, nf);
    /* @req UI-62 */
    for (unsigned i = 0; i < LUMILANG_N_SEM; i++) {
        int k = LUMILANG_SEM[i].token;
        if (k != LUMILANG_TOKEN_DANGER) tok[k] = snap_palette(base[k], free_, nf);
    }
    int64_t ap = llabs(apca(paper, tok[LUMILANG_TOKEN_ACCENT])), ai = llabs(apca(ink, tok[LUMILANG_TOKEN_ACCENT]));
    tok[LUMILANG_TOKEN_ON_ACCENT] = ai > ap ? ink : paper;
    /* A container is the accent itself: a tinted fill needs a tone between
     * paper and ink and there is not one, so an "on" tile is drawn in the ink. */
    tok[LUMILANG_TOKEN_ACCENT_CONTAINER] = tok[LUMILANG_TOKEN_ACCENT];
    tok[LUMILANG_TOKEN_ON_ACCENT_CONTAINER] = tok[LUMILANG_TOKEN_ON_ACCENT];
}

static bool theme_derive(const char *direction, uint32_t seed, lumilang_mode_t mode,
                         lumilang_display_t display, const char *palette,
                         const int32_t *giv, int *steps)
{
    const lumilang_dir_t *d = find_dir(direction ? direction : "");
    if (!d) return false;
    if (!palette || !*palette) palette = LUMILANG_PALETTES[0].name;
    int pi = find_palette(palette);
    if (pi < 0) return false;
    if (seed > 0xFFFFFFu) seed = (uint32_t) strtoul(d->seed + 1, NULL, 16);
    if (!LUMILANG_EPAPER) display = LUMILANG_DISPLAY_COLOUR;   /* UI-96: no grey, mono or palette, the last resort included */

    lumilang_mode_t eff = effective_mode(mode, display);
    /* Derived into a local and committed only if every token could be placed.
     * A theme that half-applied because one floor was unreachable would be a
     * screen nobody can read, arrived at silently - which is the failure this
     * whole change exists to stop. */
    uint32_t tok[LUMILANG_N_TOKENS];
    s_err[0] = 0;
    bool ok = true;
    switch (display) {
    case LUMILANG_DISPLAY_MONO:    derive_mono(tok, eff); break;
    case LUMILANG_DISPLAY_GREY:    derive_grey(tok, eff); break;
    case LUMILANG_DISPLAY_PALETTE: derive_palette(tok, d, seed, pi); break;
    default:
        ok = derive_colour(tok, d, seed, eff, snap565,
                           floor_class(eff, display), true, display, giv, steps);
        break;
    }
    if (!ok) return false;
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) {
        switch (display) {
        case LUMILANG_DISPLAY_MONO:    tok[i] = snap_mono(tok[i]); break;
        case LUMILANG_DISPLAY_GREY:    tok[i] = snap_grey4(tok[i]); break;
        case LUMILANG_DISPLAY_PALETTE:
            tok[i] = snap_palette(tok[i], LUMILANG_PALETTES[pi].c, LUMILANG_PALETTES[pi].n);
            break;
        default:                    tok[i] = snap565(tok[i]); break;
        }
    }
    memcpy(s_tok, tok, sizeof(tok));
    memset(&s_cfg, 0, sizeof(s_cfg));
    snprintf(s_cfg.direction, sizeof(s_cfg.direction), "%s", d->id);
    snprintf(s_cfg.palette, sizeof(s_cfg.palette), "%s", palette);
    s_cfg.seed = seed;
    s_cfg.mode = mode;
    s_cfg.effective = eff;
    s_cfg.display = display;
    if (display == LUMILANG_DISPLAY_COLOUR)
        snprintf(s_id, sizeof(s_id), "%s-%s", d->id, lumilang_theme_mode_name(eff));
    else
        snprintf(s_id, sizeof(s_id), "%s-%s-%s", d->id, lumilang_theme_mode_name(eff),
                 display == LUMILANG_DISPLAY_PALETTE ? palette : lumilang_theme_display_name(display));   /* hearth-light-bwy */
    s_ready = true;
    return true;
}

bool lumilang_theme_set(const char *direction, uint32_t seed, lumilang_mode_t mode,
                     lumilang_display_t display, const char *palette)
{
    int steps[LUMILANG_N_TOKENS];
    return theme_derive(direction, seed, mode, display, palette, NULL, steps);
}

int lumilang_theme_give_look(const char *direction, uint32_t seed, lumilang_mode_t mode,
                             const lumilang_theme_given_t *given, int n, lumilang_theme_walk_t *walked)
{
    lumilang_theme_cfg_t cfg = *lumilang_theme_cfg();   /* theme_derive() rewrites s_cfg */
    int32_t giv[LUMILANG_N_TOKENS];
    int steps[LUMILANG_N_TOKENS] = {0};
    bool take = cfg.display == LUMILANG_DISPLAY_COLOUR && mode != LUMILANG_MODE_NIGHT;
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) giv[i] = -1;
    for (int i = 0; take && i < n; i++)
        if ((unsigned) given[i].tok < LUMILANG_N_TOKENS) giv[given[i].tok] = (int32_t) (given[i].rgb & 0xFFFFFFu);
    if (!theme_derive(direction ? direction : cfg.direction, seed, mode, cfg.display, cfg.palette, giv, steps)) return -1;
    int nw = 0;
    for (unsigned i = 0; i < LUMILANG_N_TOKENS; i++) {
        if (giv[i] < 0 || steps[i] == 0) continue;
        lumilang_theme_walk_t w = {(uint8_t) i, (uint32_t) giv[i], s_tok[i]};
        walked[nw++] = w;
    }
    return nw;
}
#else
/* The one theme this build draws, as lumilang_theme_set() would derive it; anything else is refused `part:theme`. */
static const char BAKED_REFUSAL[] = "part:theme";
_Static_assert(sizeof(LUMILANG_BAKED_DIRECTION) <= sizeof(((lumilang_theme_cfg_t *) 0)->direction) &&
               sizeof(LUMILANG_BAKED_PALETTE) <= sizeof(((lumilang_theme_cfg_t *) 0)->palette) &&
               sizeof(LUMILANG_BAKED_DIRECTION "-dark") <= sizeof(s_id), "the baked theme's names fit their fields");
bool lumilang_theme_set(const char *direction, uint32_t seed, lumilang_mode_t mode,
                     lumilang_display_t display, const char *palette)
{
    if (!LUMILANG_EPAPER) display = LUMILANG_DISPLAY_COLOUR;
    if (!direction || strcmp(direction, LUMILANG_BAKED_DIRECTION) || (seed <= 0xFFFFFFu && seed != LUMILANG_BAKED_SEED) ||
        mode != LUMILANG_MODE_DARK || display != LUMILANG_DISPLAY_COLOUR || (palette && *palette && strcmp(palette, LUMILANG_BAKED_PALETTE))) {
        memcpy(s_err, BAKED_REFUSAL, sizeof(BAKED_REFUSAL));
        return false;
    }
    s_err[0] = 0;
    memcpy(s_tok, LUMILANG_BAKED_TOKENS, sizeof(s_tok));
    memset(&s_cfg, 0, sizeof(s_cfg));
    memcpy(s_cfg.direction, LUMILANG_BAKED_DIRECTION, sizeof(LUMILANG_BAKED_DIRECTION));
    memcpy(s_cfg.palette, LUMILANG_BAKED_PALETTE, sizeof(LUMILANG_BAKED_PALETTE));
    s_cfg.seed = LUMILANG_BAKED_SEED;
    s_cfg.mode = s_cfg.effective = LUMILANG_MODE_DARK;
    s_cfg.display = LUMILANG_DISPLAY_COLOUR;
    memcpy(s_id, LUMILANG_BAKED_DIRECTION "-dark", sizeof(LUMILANG_BAKED_DIRECTION "-dark"));
    s_ready = true;
    return true;
}

int lumilang_theme_give_look(const char *direction, uint32_t seed, lumilang_mode_t mode,
                             const lumilang_theme_given_t *given, int n, lumilang_theme_walk_t *walked)
{
    (void) direction, (void) seed, (void) mode, (void) given, (void) n, (void) walked;
    memcpy(s_err, BAKED_REFUSAL, sizeof(BAKED_REFUSAL));
    return -1;
}
#endif

/* ------------------------------------------------------------------- names -- */

static const char *const MODE_NAMES[] = {"dark", "light", "night"};
static const char *const DISPLAY_NAMES[] = {"colour", "grey", "mono", "palette"};

const char *lumilang_theme_mode_name(lumilang_mode_t m)
{
    return (unsigned) m < 3 ? MODE_NAMES[m] : MODE_NAMES[0];
}

const char *lumilang_theme_display_name(lumilang_display_t d)
{
    return (unsigned) d < 4 ? DISPLAY_NAMES[d] : DISPLAY_NAMES[0];
}

bool lumilang_theme_mode_from(const char *s, lumilang_mode_t *out)
{
    int index = LUMILANG_NAME_INDEX(MODE_NAMES, s);
    if (index >= 0) *out = (lumilang_mode_t) index;
    return index >= 0;
}

bool lumilang_theme_display_from(const char *s, lumilang_display_t *out)
{
    int index = LUMILANG_NAME_INDEX(DISPLAY_NAMES, s);
    if (index >= 0) *out = (lumilang_display_t) index;
    return index >= 0;
}

/* ------------------------------------------------------------------- init -- */

void lumilang_theme_init(void)
{
    if (s_ready) return;
#if !LUMILANG_THEME_DERIVE   /* no environment: a host harness refuses its --theme itself */
    lumilang_theme_set(LUMILANG_BAKED_DIRECTION, LUMILANG_SEED_DEFAULT, LUMILANG_MODE_DARK, LUMILANG_DISPLAY_COLOUR, NULL);
#else
    const char *dir = LUMILANG_DIRS[0].id;
    uint32_t seed = LUMILANG_SEED_DEFAULT;
    lumilang_mode_t mode = LUMILANG_MODE_DARK;
    lumilang_display_t disp = LUMILANG_DISPLAY_COLOUR;
    const char *pal = NULL;

    /* LUMILANG_THEME is "<direction>" or "<direction>-<mode>". On the panel
     * getenv() returns NULL and the compiled default stands; in the host
     * harness this is how a render says which theme it wants, with no
     * conditional compilation anywhere in panel/main (PLG-30). */
    static char dbuf[32];
    const char *want = getenv("LUMILANG_THEME");
    if (want && *want) {
        snprintf(dbuf, sizeof(dbuf), "%s", want);
        char *dash = strrchr(dbuf, '-');
        lumilang_mode_t m;
        if (dash && lumilang_theme_mode_from(dash + 1, &m)) { *dash = 0; mode = m; }
        dir = dbuf;
    }
    const char *sd = getenv("LUMILANG_THEME_SEED");
    if (sd && *sd) seed = (uint32_t) strtoul(*sd == '#' ? sd + 1 : sd, NULL, 16);
    lumilang_display_t d;
    if (lumilang_theme_display_from(getenv("LUMILANG_THEME_DISPLAY"), &d)) disp = d;
    const char *p = getenv("LUMILANG_THEME_PALETTE");
    if (p && *p) pal = p;

    if (!lumilang_theme_set(dir, seed, mode, disp, pal) &&
        !lumilang_theme_set(LUMILANG_DIRS[0].id, LUMILANG_SEED_DEFAULT, LUMILANG_MODE_DARK,
                         LUMILANG_DISPLAY_COLOUR, NULL)) {
        /* The compiled default can now be refused too - a floor is a number in
         * theme.json and somebody can raise one past what a lattice holds. The
         * last resort is the one derivation that cannot fail because it is a
         * table of two colours: ink on paper. A panel that has fallen this far
         * is misconfigured, but it is still readable, and it is still ready -
         * without this it would re-derive on every single token lookup. */
        lumilang_theme_set(LUMILANG_DIRS[0].id, LUMILANG_SEED_DEFAULT, LUMILANG_MODE_LIGHT,
                        LUMILANG_DISPLAY_MONO, NULL);
    }
#endif
}

/* ----------------------------------------------------------------- lookup -- */

const lumilang_theme_cfg_t *lumilang_theme_cfg(void)
{
    lumilang_theme_init();
    return &s_cfg;
}

const char *lumilang_theme_id(void)
{
    lumilang_theme_init();
    return s_id;
}

int lumilang_theme_count(void) { return (int) LUMILANG_N_TOKENS; }

const char *lumilang_theme_name_at(int i)
{
    return (unsigned) i < LUMILANG_N_TOKENS ? LUMILANG_TOKENS[i] : NULL;
}

uint32_t lumilang_theme_rgb_at(int i)   /* i: 0 to lumilang_theme_count() - 1 */
{
    lumilang_theme_init();
    return s_tok[i];
}

bool lumilang_theme_has_ladder(void)
{
    lumilang_theme_init();
    return s_cfg.display == LUMILANG_DISPLAY_COLOUR || s_cfg.display == LUMILANG_DISPLAY_GREY;
}

uint32_t lumilang_theme_rgb(const char *name)
{
    lumilang_theme_init();
    int i = name ? tok_index(name) : -1;
    return s_tok[i >= 0 ? i : LUMILANG_TOKEN_FG];
}
