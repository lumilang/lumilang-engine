#!/usr/bin/env python3
# @req UI-11
# @req UI-45
"""
The token model: one seed becomes twenty colours, three times over.

A document never names a colour. It names `fg`, `surface-2`, `danger` - and the
device decides what those are, from a seed the user picked, for the mode it is
in and for the panel it has. That is what makes one document readable on a
warm OLED at midnight and on a 1-bit e-paper panel in a sunlit kitchen without
the document knowing either of them exists.

This file is the derivation on a host. `lumilang/engine/theme/lumilang_theme.c` is the
same derivation on the panel, in C, and it has to give the same answer down to
the byte or the whole model is a lie told twice: `lumilang/test_theme.py` compiles
that file and compares it against this one for every direction, mode, display
class and a spread of awkward seeds (lumilang-theme's theme.js is a third, held to
this one by its fixture). They do not share code, on purpose -
they share `lumilang/theme.json`, which is the numbers, and a test, which is the
agreement. A shared implementation would have hidden the one bug this
arrangement is here to catch, which is a device that quietly themes itself
differently from the server that told it what to look like.

The maths is OKLCH, not HSL and not Material's HCT: perceptual lightness is
the only thing a contrast floor can be stated in, chroma is the only thing a
gamut map can shrink without changing the colour a person names. Every colour is snapped to what the panel can
actually show - RGB565, 4-bit grey, 1 bit, or a fixed e-paper palette - BEFORE
it is contrast-checked, because the check has to grade the pixels rather than
the intention.

Usage:
    theme.py tokens [direction] [--seed HEX] [--mode dark|light|night]
                    [--display colour|grey|mono|palette] [--palette bwr]
    theme.py check  [--seed HEX ...]      every direction x mode x display
    theme.py header [out.h]               regenerate lumilang_theme_data.h
    theme.py json   [out.json]            the whole table, for a server
"""

import argparse
import bisect
import decimal
import fractions
import functools
import json
import math
import struct
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
DATA = json.loads((HERE / "theme.json").read_text())

MODES = ("dark", "light", "night")
DISPLAYS = ("colour", "grey", "mono", "palette")


# ------------------------------------------------------------- fixed point --
# The derivation is integer arithmetic, step for step the same in lumilang_theme.c and lumilang-theme's theme.js, so
# the three agree by construction rather than by rounding alike (#3301, #3302). Lightness, chroma, OKLab and
# linear light are Q28; a hue is degrees in Q20. C holds a value in int32 (+-8), which CHROMA_MAX keeps it
# inside. A product rounds once: mul(), dot(). APCA is Q30 integers too (apca_fixed()); only WCAG's ratio stays
# floating point.

Q = 28
ONE, HALF = 1 << Q, 1 << (Q - 1)
HQ = 20
DEG = 1 << HQ
TURN = 360 << HQ


def q(x):
    """A number as Q28, nearest. No theme.json number or literal here sits on a tie."""
    return round(x * ONE)


def qh(degrees):
    return round(degrees * DEG)


def mul(a, b):
    return (a * b + HALF) >> Q


def dot(*terms):
    """k0*x0 + k1*x1 + ... of Q28 pairs, rounded once."""
    return (sum(k * x for k, x in zip(terms[::2], terms[1::2])) + HALF) >> Q


def _exact(prec=60):
    """sin(i degrees) and atan(2^-i) in degrees by their series in Decimal, so the tables are the same on any host."""
    D = decimal.Decimal
    with decimal.localcontext() as c:
        c.prec = prec
        pi, eps = D("3.14159265358979323846264338327950288419716939937510582097494459"), D(10) ** -(prec + 2)

        def sin(x):
            total, term, n = D(0), x, 1
            while abs(term) > eps:
                total, term, n = total + term, -term * x * x / ((n + 1) * (n + 2)), n + 2
            return total

        def atan(x):
            total, power, n = D(0), x, 1
            while abs(power / n) > eps:
                total, power, n = total + power / n, -power * x * x, n + 2
            return total
        atans = [pi / 4] + [atan(D(2) ** -i) for i in range(1, 40)]
        return [sin(pi * i / 180) for i in range(91)], [a * 180 / pi for a in atans], pi / 180


_SINES, _ATANS, _RAD = _exact()
SIN = tuple(round(s * ONE) for s in _SINES)                        # sin(i deg), i = 0..90
ATAN = tuple(t for t in (round(a * DEG) for a in _ATANS) if t)     # atan(2^-i) in degrees: the CORDIC's steps
DEG2RAD = round(_RAD * ONE)

# Bjorn Ottosson's matrices, unchanged; as Q28 here and in lumilang_theme.c, and a typo in either is what
# test_theme.py finds.
OKLAB_LMS = tuple(tuple(map(q, r)) for r in ((0.3963377774, 0.2158037573), (-0.1055613458, -0.0638541728),
                                             (-0.0894841775, -1.2914855480)))
LMS_LIN = tuple(tuple(map(q, r)) for r in ((4.0767416621, -3.3077115913, 0.2309699292),
                                           (-1.2684380046, 2.6097574011, -0.3413193965),
                                           (-0.0041960863, -0.7034186147, 1.7076147010)))
LIN_LMS = tuple(tuple(map(q, r)) for r in ((0.4122214708, 0.5363325363, 0.0514459929),
                                           (0.2119034982, 0.6806995451, 0.1073969566),
                                           (0.0883024619, 0.2817188376, 0.6299787005)))
LMS_OKLAB = tuple(tuple(map(q, r)) for r in ((0.2104542553, 0.7936177850, -0.0040720468),
                                             (1.9779984951, -2.4285922050, 0.4505937099),
                                             (0.0259040371, 0.7827717662, -0.8086757660)))
GAMUT_LO, GAMUT_HI, SHRINK = q(-0.0005), q(1.0005), q(0.92)
# The most chroma the derivation starts a gamut map from (an 8-bit colour has at most ~0.33). It keeps every LMS
# root under 2 at L = 1, so the root cubed stays inside lumilang_theme.c's int32 Q28; header() refuses a theme.json
# past it.
CHROMA_MAX = 0.5


def cos_sin(h):
    """cos and sin of a Q20 hue, Q28: sin at whole degrees from SIN, turned through the fraction by its series."""
    deg, frac = divmod(h % TURN, DEG)
    quad, r = divmod(deg, 90)
    d = (frac * DEG2RAD + (DEG >> 1)) >> HQ        # the fraction of a degree in radians, under 0.0175
    d2 = mul(d, d)
    cd, sd = ONE - (d2 >> 1), d - mul(d2, d) // 6   # truncated at d^4/24: under 4e-9
    s0, c0 = SIN[r], SIN[90 - r]
    s, c = dot(s0, cd, c0, sd), dot(c0, cd, -s0, sd)
    return ((c, s), (-s, c), (-c, -s), (s, -c))[quad]


def cbrt(x):
    """The cube root of a Q28 x >= 0: x scaled by 8^k to at least 2^-3, Newton's method from 2 down until it
    stops falling, and the root scaled back by 2^k, rounded."""
    if x <= 0:
        return 0
    k = max(0, (Q - x.bit_length()) // 3)
    x <<= 3 * k
    y = 2 << Q
    while True:
        n = (2 * y + (((x << Q) // y << Q) // y)) // 3
        if n >= y:
            return (y + (1 << k >> 1)) >> k
        y = n


def hue_of(a, b):
    """atan2(b, a) as a Q20 hue in [0, 360): CORDIC, vectoring, in the right half-plane."""
    if a == 0 and b == 0:
        return 0
    x, y, z = a << 30, b << 30, 0
    if x < 0:
        x, y, z = -x, -y, 180 << HQ
    for i, t in enumerate(ATAN):
        if y < 0:
            x, y, z = x - (y >> i), y + (x >> i), z - t
        else:
            x, y, z = x + (y >> i), y - (x >> i), z + t
    return z % TURN


def oklab_to_lin(L, C, cs):
    """Linear sRGB of (L, C cos h, C sin h), Q28 in and out: mul() and dot() written out, the gamut loop's cost."""
    a, b = (C * cs[0] + HALF) >> Q, (C * cs[1] + HALF) >> Q
    (la, lb), (ma, mb), (sa, sb) = OKLAB_LMS
    l, m, s = (L + ((la * a + lb * b + HALF) >> Q), L + ((ma * a + mb * b + HALF) >> Q),
               L + ((sa * a + sb * b + HALF) >> Q))
    l, m, s = (((l * l + HALF) >> Q) * l + HALF) >> Q, (((m * m + HALF) >> Q) * m + HALF) >> Q, \
        (((s * s + HALF) >> Q) * s + HALF) >> Q
    (r0, r1, r2), (g0, g1, g2), (b0, b1, b2) = LMS_LIN
    return ((r0 * l + r1 * m + r2 * s + HALF) >> Q, (g0 * l + g1 * m + g2 * s + HALF) >> Q,
            (b0 * l + b1 * m + b2 * s + HALF) >> Q)


@functools.cache
def oklab(rgb):
    """OKLab of an 8-bit colour, Q28."""
    r, g, b = (LIN_Q[v] for v in rgb)
    l, m, s = (cbrt(dot(k0, r, k1, g, k2, b)) for k0, k1, k2 in LIN_LMS)
    return tuple(dot(k0, l, k1, m, k2, s) for k0, k1, k2 in LMS_OKLAB)


def oklch(rgb):
    """(L, C, h) of an 8-bit colour: L and C Q28, h a Q20 hue."""
    L, a, b = oklab(rgb)
    return L, math.isqrt(a * a + b * b), hue_of(a, b)


def oklch_rgb(L, C, cs):
    """Gamut map by shrinking chroma until the colour fits sRGB; Q28 L and C, `cs` the hue's cos_sin().

    Lightness is never touched: it is what the contrast floors are stated in,
    so a mapper that dimmed a colour to fit would trade a failing check for a
    passing one by moving the thing being checked. Chroma is the property a
    person is least able to name, so it is the one that gives.
    """
    for _ in range(40):
        lin = oklab_to_lin(L, C, cs)
        if GAMUT_LO <= lin[0] <= GAMUT_HI and GAMUT_LO <= lin[1] <= GAMUT_HI and GAMUT_LO <= lin[2] <= GAMUT_HI:
            break
        C = mul(C, SHRINK)
    return tuple(bisect.bisect_right(ENC_Q, v) for v in lin)


# ------------------------------------------------------------------ colour --
# The same in floating point, for a caller outside the derivation (displaysim): in and out as floats, through it.

def srgb_to_lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def lin_to_srgb(linear, power=pow):  # namecheck: ok the name displaysim already calls
    return 12.92 * linear if linear <= 0.0031308 else 1.055 * power(linear, 1 / 2.4) - 0.055


def oklch_to_rgb(L, C, h):
    return oklch_rgb(q(L), q(C), cos_sin(qh(h)))


def rgb_to_oklch(rgb):
    L, C, h = oklch(tuple(rgb))
    return L / ONE, C / ONE, h / DEG


def hexs(rgb):
    return "#%02x%02x%02x" % tuple(rgb)


def unhex(s):
    s = s.lstrip("#")
    return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))


# ------------------------------------------------------------ quantisation --
# What the glass can show. Every token goes through one of these before it is
# checked, because a palette that only passes at 24 bits is a palette nobody
# will ever see pass.

def snap565(rgb):
    r, g, b = rgb
    r5, g6, b5 = r >> 3, g >> 2, b >> 3
    return ((r5 << 3) | (r5 >> 2), (g6 << 2) | (g6 >> 4), (b5 << 3) | (b5 >> 2))


def snap565_axis(rgb):
    """A grey a server gave, onto the lattice's neutral axis: G6 is R5 scaled to
    63 rather than snap565's truncation, which tints greys green or pink. @req UI-61"""
    r5 = ((sum(rgb) + 1) // 3) >> 3
    g6 = (r5 * 126 + 31) // 62
    v = (r5 << 3) | (r5 >> 2)
    return (v, (g6 << 2) | (g6 >> 4), v)


def snap_grey4(rgb):
    """16 levels, no hue. Rec.709 luma, which is what a grey panel's driver
    does to a colour it was handed."""
    y = round(0.2126 * rgb[0] + 0.7152 * rgb[1] + 0.0722 * rgb[2])
    level = round(y / 17)   # 0..15: a luma is 0..255
    return (level * 17,) * 3


def snap_mono(rgb):
    y = 0.2126 * rgb[0] + 0.7152 * rgb[1] + 0.0722 * rgb[2]
    return (255, 255, 255) if y >= 128 else (0, 0, 0)


def snap_palette(rgb, palette):
    """Nearest entry, by hue first.

    Nearest in OKLab distance is the obvious answer and it is wrong here,
    because lightness dominates the distance and a fixed palette has almost no
    lightness to offer: Hearth's ochre accent came out *green* on Spectra 6,
    because mid green happened to sit at the same L. A palette's whole job is
    to keep which colour a thing is, so a chromatic colour goes to the nearest
    chromatic entry by hue angle and an achromatic one to the nearest of the
    panel's greys by lightness. Chroma below 0.03 is "achromatic" - the same
    threshold the seed uses to decide a user picked a grey.
    """
    L, C, h = oklch(rgb)
    grey_c = q(0.03)
    chromatic = [p for p in palette if oklch(p)[1] >= grey_c]
    if C >= grey_c and chromatic:
        def dh(p):
            return abs((h - oklch(p)[2] + (540 << HQ)) % TURN - (180 << HQ))
        near = min(chromatic, key=dh)
        # More than 60 degrees away and the panel is not carrying that colour,
        # it is carrying a different one with the same name. Better to draw the
        # mark in ink and let the icon say what it is than to call blue yellow.
        if dh(near) <= 60 << HQ:
            return near
    grey = [p for p in palette if oklch(p)[1] < grey_c] or palette
    return min(grey, key=lambda p: abs(oklch(p)[0] - L))


def snapper(display, palette_name):
    if display == "colour":
        return snap565
    if display == "grey":
        return snap_grey4
    if display == "mono":
        return snap_mono
    pal = [unhex(h) for h in DATA["palettes"][palette_name]]
    return lambda c: snap_palette(c, pal)


# -------------------------------------------------------------- contrast ----

def lum(rgb):
    """WCAG's relative luminance of a colour's bytes, from the same Q28 channel table the panel reads (rel_lum())."""
    red, green, blue = [LIN_Q[value] / ONE for value in rgb]
    return 0.2126 * red + 0.7152 * green + 0.0722 * blue


def wcag(a, b):
    la, lb = lum(a), lum(b)
    hi, lo = max(la, lb), min(la, lb)
    return (hi + 0.05) / (lo + 0.05)


# APCA is integer arithmetic too, Q30, step for step in lumilang_theme.c and theme.js, so the walk, uicheck and
# lumilang-theme read one Lc and a pair at a floor cannot pass on one and fail on another. A power is
# 2^(p * log2 x): log2 from a CONTRAST_STEPS-entry table of reciprocals and the series of ln(1 + t), t < 1/32; 2^x
# from a table of 2^(j/32) and the series of e^u, u < ln2/32. Lc is within 1e-6 of the double formula.

CONTRAST_BITS = 30
CONTRAST_ONE, CONTRAST_HALF = 1 << CONTRAST_BITS, 1 << (CONTRAST_BITS - 1)
CONTRAST_STEP_BITS = 5                    # the bits of a mantissa or a fraction that pick the table entry
CONTRAST_STEPS = 1 << CONTRAST_STEP_BITS


def contrast_fixed(x):
    """A literal as Q30, as lumilang_theme.c's CONTRAST_FIXED() rounds it. No literal here sits on a tie."""
    return round(x * CONTRAST_ONE)


def contrast_multiply(left, right):
    return (left * right + CONTRAST_HALF) >> CONTRAST_BITS


def _contrast_tables():
    """Each channel's (v / 255) ** 2.4, the reciprocal of each step 1 + i/32 and its log2, and 2 ** (j/32), all
    Q30 and correctly rounded, so every host writes the same header. @req UI-11"""
    with decimal.localcontext() as context:
        context.prec = 60
        number = decimal.Decimal
        exact = lambda x: int((x * CONTRAST_ONE).to_integral_value(decimal.ROUND_HALF_EVEN))  # noqa: E731
        channel = tuple(exact((number(value) / 255) ** number("2.4")) if value else 0 for value in range(256))
        reciprocal = tuple(round(fractions.Fraction(CONTRAST_ONE * CONTRAST_STEPS, CONTRAST_STEPS + step))
                           for step in range(CONTRAST_STEPS))
        log_step = tuple(exact((number(CONTRAST_ONE) / inverse).ln() / number(2).ln()) for inverse in reciprocal)
        power_step = tuple(exact((number(2).ln() * step / CONTRAST_STEPS).exp()) for step in range(CONTRAST_STEPS))
    return channel, reciprocal, log_step, power_step


APCA_CHANNEL, LOG_RECIPROCAL, LOG_STEP, POWER_STEP = _contrast_tables()
LOGARITHM_SERIES = tuple(contrast_fixed(1 / power) for power in range(1, 7))            # ln(1 + t) / t: 1, -t/2 ..
EXPONENTIAL_SERIES = tuple(contrast_fixed(1 / math.factorial(power)) for power in range(5))  # e^u: 1, u .. u^4/24
NATURAL_TO_BINARY_LOG, BINARY_TO_NATURAL_LOG = contrast_fixed(1.4426950408889634), contrast_fixed(0.6931471805599453)
APCA_RGB = tuple(map(contrast_fixed, (0.2126729, 0.7151522, 0.0721750)))
APCA_BLACK, APCA_CLAMP = contrast_fixed(0.022), contrast_fixed(1.414)
APCA_NORMAL = contrast_fixed(0.56), contrast_fixed(0.57)       # dark text on light: the ground's, the text's exponent
APCA_REVERSE = contrast_fixed(0.65), contrast_fixed(0.62)      # light text on dark
APCA_SCALE, APCA_CLIP, APCA_OFFSET = contrast_fixed(1.14), contrast_fixed(0.1), contrast_fixed(0.027)


def log2_fixed(value):
    """log2 of a Q30 value, 0 < value < 2^31, as Q30."""
    bits = value.bit_length()
    mantissa = value << (31 - bits)                                   # [1, 2) as Q30
    step = (mantissa >> (CONTRAST_BITS - CONTRAST_STEP_BITS)) & (CONTRAST_STEPS - 1)
    rest = ((mantissa * LOG_RECIPROCAL[step] + CONTRAST_HALF) >> CONTRAST_BITS) - CONTRAST_ONE   # under 1/32
    series = LOGARITHM_SERIES[5]
    for coefficient in reversed(LOGARITHM_SERIES[:5]):
        series = coefficient - contrast_multiply(rest, series)
    return ((bits - 31) << CONTRAST_BITS) + LOG_STEP[step] + contrast_multiply(contrast_multiply(rest, series), NATURAL_TO_BINARY_LOG)


def power_of_two_fixed(power):
    """2 ** power for a Q30 power < 1, as Q30."""
    whole = power >> CONTRAST_BITS
    fraction = power - (whole << CONTRAST_BITS)
    rest = contrast_multiply(fraction & ((1 << (CONTRAST_BITS - CONTRAST_STEP_BITS)) - 1), BINARY_TO_NATURAL_LOG)
    series = EXPONENTIAL_SERIES[4]
    for coefficient in reversed(EXPONENTIAL_SERIES[:4]):
        series = coefficient + contrast_multiply(rest, series)
    value = contrast_multiply(POWER_STEP[fraction >> (CONTRAST_BITS - CONTRAST_STEP_BITS)], series)
    return value if whole >= 0 else 0 if whole < -62 else (value + (1 << (-whole - 1))) >> -whole


def power_fixed(value, exponent):
    """value ** exponent, both Q30, value > 0."""
    log = log2_fixed(value)
    return power_of_two_fixed(exponent * (log >> CONTRAST_BITS) + contrast_multiply(exponent, log & (CONTRAST_ONE - 1)))


@functools.cache
def apca_luminance(rgb):
    """APCA's screen luminance Y, Q30, with its soft clamp near black."""
    red, green, blue = (APCA_CHANNEL[channel] for channel in rgb)
    y = (APCA_RGB[0] * red + APCA_RGB[1] * green + APCA_RGB[2] * blue + CONTRAST_HALF) >> CONTRAST_BITS
    return y + power_fixed(APCA_BLACK - y, APCA_CLAMP) if y < APCA_BLACK else y


def apca_fixed(text_rgb, ground_rgb):
    """apca() as the derivation compares it: Lc in Q30."""
    text, ground = apca_luminance(text_rgb), apca_luminance(ground_rgb)
    if ground > text:
        contrast = contrast_multiply(power_fixed(ground, APCA_NORMAL[0]) - power_fixed(text, APCA_NORMAL[1]), APCA_SCALE)
        return 0 if contrast < APCA_CLIP else (contrast - APCA_OFFSET) * 100
    contrast = contrast_multiply(power_fixed(ground, APCA_REVERSE[0]) - power_fixed(text, APCA_REVERSE[1]), APCA_SCALE)
    return 0 if contrast > -APCA_CLIP else (contrast + APCA_OFFSET) * 100


def apca(txt, bg):
    """APCA 0.0.98G-4g, Lc. Signed: negative is light text on a dark ground. Exactly apca_fixed() as a float.

    WCAG 2's ratio is kept alongside it rather than replaced, because it is
    what an auditor will ask for and because the two disagree in a way that is
    itself informative: WCAG is generous to light-on-dark, which is most of
    this design language, so a pair that passes WCAG and fails APCA is a pair
    that will read badly in a lit room.
    """
    return apca_fixed(txt, bg) / CONTRAST_ONE


# ---------------------------------------------------------- the lattice ----
#
# The panel cannot show anything but a lattice point, so the ideal OKLCH value is
# an intermediate: a constraint is evaluated on the REPRESENTABLE value and the
# token walks until that satisfies it. Snapping afterwards and checking that
# nothing broke is the same work in the wrong order (two constants were once
# hand-tuned until a snap landed clear of a floor).

LAT = DATA["lattice"]
STEP_Q36 = round(LAT["step_L"] * (1 << 36))   # finer than Q28, so k steps land within one unit of k * step_L


def lattice_offset(k):
    """k steps of the walk, Q28."""
    return (k * STEP_Q36 + (1 << 7)) >> 8
SURFACES = ("bg", "surface-1", "surface-2", "surface-3")


class Unsatisfiable(Exception):
    """No representable colour reaches a floor.

    This is a real case and not a defensive branch. The previous model met it
    by silently returning the closest miss, and that is how the grey tables
    came to be made by hand: nobody was told, so somebody noticed by eye and
    nudged a constant. Naming the token, the constraint, the floor and the
    display class is the whole difference between "this panel cannot do this"
    and "this panel is doing something slightly wrong and nobody said".
    """

    def __init__(self, token, constraint, floor, display, got):
        self.token, self.constraint = token, constraint
        self.floor, self.display, self.got = floor, display, got
        super().__init__(
            f"{display}: token `{token}` cannot be placed - no representable "
            f"colour satisfies {constraint} at floor {floor} "
            f"(closest miss {got})")


def _pair_floor(fl, a, b):
    return fl.get(f"{a}/{b}", fl.get("*", (30, 3.0)))


def _bindings(name, placed, fl, ladder, tint=None):
    """Every floor this token is subject to whose other side is already fixed.

    A pair binds when the LATER of its two tokens is placed, so one pass over
    the tokens in order enforces each pair exactly once, always against a
    partner that is already a colour the panel can show. Nothing is checked
    twice and nothing is checked against an intention.
    """
    out = []
    for a, b in DATA["pairs"]:
        floor_contrast, fw = _pair_floor(fl, a, b)
        if a == name and b in placed:
            out.append(("apca", f"{a}/{b}", placed[b], True, floor_contrast, fw))
        elif b == name and a in placed:
            out.append(("apca", f"{a}/{b}", placed[a], False, floor_contrast, fw))
    if name in ladder:
        prev, floor, sign = ladder[name]
        out.append(("ladder", f"{prev}->{name}", placed[prev], sign, floor, None))
        # A step against the surface below is not enough on a coarse lattice:
        # the ramp is not monotone (light mode raises surface-1 ABOVE the page and
        # sends surface-2 and surface-3 below it), so three consecutive steps can
        # be met by a ladder that folds back onto itself. A 16-level grey panel
        # has no tint to keep them apart, and a card the colour of the page is
        # not an elevation.
        for other in SURFACES:
            if other == name:
                break
            out.append(("distinct", f"{other}!={name}", placed[other],
                        None, floor, None))
    if name == "accent" and tint is not None:
        # The one binding that looks forward rather than back. `on-accent` is
        # placed after `accent`, so without this the accent could settle on a
        # colour no representable label reads on - which is exactly what
        # Instrument light did at L 0.55 on a yellow-green seed, and was
        # answered by hand-tuning the source constant to 0.52 for every seed.
        floor_contrast, fw = _pair_floor(fl, "on-accent", "accent")
        out.append(("legible", "on-accent/accent", tint, None, floor_contrast, fw))
    return out


def _poles(tint):
    """The two colours `on-accent` is chosen between: near-black and
    near-white at the theme's own tint, so the label on a button belongs to
    the same room as the button. The hue is the caller's."""
    return ((q(0.16), tint), (q(0.985), mul(tint, q(0.5))))


def _pole_reaches(accent, i, tint, nh, snap, flc, fw):
    """Whether pole `i` can reach the floor on this accent AT ALL.

    A pole's |Lc| only grows as it walks outward, so its extreme - the darkest
    black or the lightest white this panel has - is the whole answer, in one
    evaluation rather than a walk. Everything else here rests on that: the
    pole to walk is chosen by reachability, so the walk that runs is the one
    that succeeds, and `accent` can be asked the forward-looking question
    below without nesting one search inside another.
    """
    c = snap(oklch_rgb(0 if i == 0 else ONE, _poles(tint)[i][1], cos_sin(nh)))
    return abs(apca(c, accent)) >= flc and wcag(c, accent) >= fw


def _legible_on(accent, tint, nh, snap, flc, fw):
    """Whether ANY representable on-accent reaches the floor on this accent.
    It is not enough for an accent to read against the background: it has to
    be a colour something can be written ON."""
    return (_pole_reaches(accent, 0, tint, nh, snap, flc, fw) or
            _pole_reaches(accent, 1, tint, nh, snap, flc, fw))


def _unmet(c, bindings, snap):
    """The first floor this candidate misses, or None. Everything is measured
    on `c` itself - the snapped colour - and on the snapped partner."""
    for kind, label, other, sense, flc, fw in bindings:
        if kind == "apca":
            txt, bg = (c, other) if sense else (other, c)
            if abs(apca(txt, bg)) < flc or wcag(txt, bg) < fw:
                return label, flc
        elif kind == "distinct":
            if c == other:
                return label, flc
        elif kind == "legible":
            if not _legible_on(c, other[0], other[1], snap, flc, fw):
                return label, flc
        elif kind == "ladder":
            # Signed on purpose: the ladder is an ORDER, and a surface that
            # satisfied the step by landing on the wrong side of the one below
            # it would invert the elevation it exists to express.
            if c == other or sense * (oklab(c)[0] - oklab(other)[0]) < q(flc):
                return label, flc
    return None


def _walk(name, L0, C, h, snap, bindings, display):
    """The nearest representable point at (C, h) that meets every binding.

    Lightness is the search axis because it is the coordinate every floor is
    stated in; chroma is left to the gamut mapper, which is the one thing that
    must not move L. The walk is a fixed count of fixed steps, nearest first,
    positive before negative on a tie - no tolerance, no convergence test, no
    optimiser - so this file and lumilang_theme.c take the same path and land on
    the same byte on any compiler.

    Returns (colour, steps), or (None, -1) when the walk runs out - which it
    does only after covering the whole 0..1 range, so a failure here is a
    statement about the panel and not about the search. The caller turns that
    into `Unsatisfiable` once it has run out of alternatives to try.
    """
    cs = cos_sin(h)
    for k in range(LAT["max_steps"] + 1):
        for sgn in ((0,) if k == 0 else (1, -1)):
            L = min(ONE, max(0, L0 + sgn * lattice_offset(k)))
            c = snap(oklch_rgb(L, C, cs))
            if _unmet(c, bindings, snap) is None:
                return c, k
    return None, -1


def _refuse(name, L0, C, h, snap, bindings, display):
    """Say which token, which floor and which display class - the closest miss
    is the one thing that must not be returned."""
    c = snap(oklch_rgb(L0, C, cos_sin(h)))
    label, floor = _unmet(c, bindings, snap)
    raise Unsatisfiable(name, label, floor, display, hexs(c))


# --------------------------------------------------------------- derivation --

def _given_spec(spec, given, snap, ladder):
    """A server's colour as the ideal its token walks from, the lattice it walks
    on - a grey keeps to the neutral axis - and the ladder it answers to: a
    given surface is the server's elevation, HA's card 0.02 L off its page. @req UI-61"""
    name = spec[0] if spec else "on-accent"
    if name not in given:
        return spec, snap, ladder
    g, lad = given[name], {k: v for k, v in ladder.items() if k != name}
    if g[0] == g[1] == g[2]:
        return (name, oklab(g)[0], 0, 0), snap565_axis if snap is snap565 else snap, lad
    return (name, *oklch(g)), snap, lad


def _qramp(ramp):
    """A ramp of theme.json's lightnesses, in Q28."""
    return {k: q(v) for k, v in ramp.items()}


def _ideal_colours(direction_data, mode, hue, accent_chroma):
    """(ramp, tint, neutral hue, ideals) of one mode: each ideal is the (name, L, C, h)
    a token walks from, in placement order, `None` standing for on-accent."""
    if mode == "night":
        night = DATA["night"]
        ramp, neutral_hue, tint = _qramp(night["L"]), qh(night["hue"]), q(night["tint"])
        pull = (hue - neutral_hue + (540 << HQ)) % TURN - (180 << HQ)
        pull_max = qh(night["hue_pull_max"])
        accent_hue = (neutral_hue + mul(max(-pull_max, min(pull_max, pull)), q(night["hue_pull_factor"]))) % TURN
        muted_factor, semantic_chroma = q(2.2), q(night["semantic_chroma"])
        accents = [("accent", ramp["accent"], q(0.09), accent_hue),
                   ("accent-container", ramp["acc_c"], q(0.05), accent_hue),
                   ("on-accent-container", ramp["on_acc_c"], q(0.06), accent_hue)]
        foreground = ("fg", ramp["fg"], q(0.045), qh(75.0))
    else:
        ramp, tint, neutral_hue = _qramp(direction_data[mode]), q(direction_data["tint"]), hue
        muted_factor, semantic_chroma = q(2.0), ONE
        accents = [("accent", ramp["accent"], accent_chroma, hue),
                   ("accent-container", ramp["acc_c"], mul(accent_chroma, q(0.5)), hue),
                   ("on-accent-container", ramp["on_acc_c"], mul(accent_chroma, q(0.6)), hue)]
        foreground = ("fg", ramp["fg"], mul(tint, q(0.6)), hue)
    ideals = [("bg", ramp["bg"], tint, neutral_hue),
              ("surface-1", ramp["s1"], tint, neutral_hue),
              ("surface-2", ramp["s2"], tint, neutral_hue),
              ("surface-3", ramp["s3"], tint, neutral_hue),
              foreground,
              ("muted", ramp["muted"], mul(tint, muted_factor), neutral_hue),
              ("outline", ramp["outline"], mul(tint, q(1.6)), neutral_hue),
              accents[0], None, accents[1], accents[2]]
    for key, semantic in DATA["semantic"].items():
        if not key.startswith("_"):
            ideals.append((key, q(semantic["L"][mode]), mul(q(semantic["c"]), semantic_chroma), qh(semantic["h"])))
    return ramp, tint, neutral_hue, ideals


def _ladder_steps(ramp, display):
    """The ladder, as a signed step against the surface below. The floor is the
    panel's, and the sign comes from the ramp so a solved surface can never
    end up on the wrong side of its neighbour: light mode's s1 sits ABOVE
    bg and its s3 BELOW s2, and both of those are elevation."""
    floor = DATA["ladder"]["grey_dL" if display == "grey" else "colour_dL"]
    ladder = {}
    for below, surface, below_key, surface_key in (("bg", "surface-1", "bg", "s1"),
                                                   ("surface-1", "surface-2", "s1", "s2"),
                                                   ("surface-2", "surface-3", "s2", "s3")):
        ladder[surface] = (below, floor, 1 if ramp[surface_key] >= ramp[below_key] else -1)
    return ladder


def _place_on_accent(placed, tint, neutral_hue, snap, floors, ladder, constrain, display):
    """(colour, steps) of on-accent, which is DECIDED, not fixed: whichever of
    near-black and near-white has the larger |Lc| on the accent the panel will
    SHOW, not on the one that was meant. Then it walks that pole outward toward
    the panel's own black or white, and if that pole cannot reach the floor the
    other one is tried - the choice is between two families of representable
    colours, so both get asked before anything is called impossible."""
    poles = _poles(tint)
    hue_cos_sin = cos_sin(neutral_hue)
    black = snap(oklch_rgb(poles[0][0], poles[0][1], hue_cos_sin))
    white = snap(oklch_rgb(poles[1][0], poles[1][1], hue_cos_sin))
    first = 1 if abs(apca(white, placed["accent"])) > abs(apca(black, placed["accent"])) else 0
    if not constrain:
        return (white if first else black), 0
    bindings = _bindings("on-accent", placed, floors, ladder)
    lightness_floor, ratio_floor = _pair_floor(floors, "on-accent", "accent")
    if not _pole_reaches(placed["accent"], first, tint, neutral_hue, snap, lightness_floor, ratio_floor):
        first = 1 - first
    if not _pole_reaches(placed["accent"], first, tint, neutral_hue, snap, lightness_floor, ratio_floor):
        _refuse("on-accent", poles[first][0], poles[first][1], neutral_hue, snap, bindings, display)
    return _walk("on-accent", poles[first][0], poles[first][1], neutral_hue, snap, bindings, display)


def _colour_tokens(direction, seed_hex, mode, snap=lambda c: c,
                   display="colour", constrain=True, given=()):
    """Every token, derived ONTO what the panel can show.

    Each token gets an ideal (L, C, h) from the direction's ramp exactly as
    before; what changed is that it is then placed on the lattice by `_walk`,
    against partners that are themselves already lattice points. `surface-3` is
    the nearest representable colour a full ladder step from the SNAPPED
    `surface-2`, and `on-accent` is the nearest representable near-black or
    near-white that reaches its floor on the SNAPPED `accent`, because that
    pair is what a person actually looks at.

    Order is the whole mechanism: a pair binds when the later of its two
    tokens is placed, so the neutrals go down first and everything that has to
    read against them follows. `constrain=False` is the palette path's
    unbounded derivation: its lattice is the ink set, `snap_palette` its walk.
    """
    direction_data = DATA["directions"][direction]
    _, seed_chroma, seed_hue = oklch(unhex(seed_hex))
    grey_seed = seed_chroma < q(DATA["grey_seed_chroma"])
    hue = qh(direction_data["default_hue"]) if grey_seed else seed_hue
    low, high = map(q, direction_data["accent_c"])
    accent_chroma = q(DATA["grey_seed_accent_c"]) if grey_seed else min(max(seed_chroma, low), high)
    ramp, tint, neutral_hue, ideals = _ideal_colours(direction_data, mode, hue, accent_chroma)
    ladder = _ladder_steps(ramp, display)
    floors = floors_for(mode, display)
    tokens, steps = {}, {}
    for ideal in ideals:
        ideal, token_snap, token_ladder = _given_spec(ideal, given, snap, ladder)
        if ideal is None:
            tokens["on-accent"], steps["on-accent"] = _place_on_accent(
                tokens, tint, neutral_hue, snap, floors, ladder, constrain, display)
            continue
        name, lightness, chroma, token_hue = ideal
        if not constrain:
            tokens[name], steps[name] = snap(oklch_rgb(lightness, chroma, cos_sin(token_hue))), 0
            continue
        bindings = _bindings(name, tokens, floors, token_ladder, (tint, neutral_hue))
        colour, step = _walk(name, lightness, chroma, token_hue, token_snap, bindings, display)
        if colour is None:
            _refuse(name, lightness, chroma, token_hue, token_snap, bindings, display)
        tokens[name], steps[name] = colour, step
    return tokens, dict(hue=round(hue / DEG), accent_chroma=round(accent_chroma / ONE, 3),
                        grey_seed=grey_seed, walk=steps)


def _palette_tokens(direction, seed_hex, palette):
    """Colour e-paper: a fixed set of inks on a fixed paper.

    There is no tonal ladder here, so the neutrals are what they are on a
    1-bit panel - paper and ink, elevation by hairline - and the palette's
    remaining inks are spent where colour still says something: the accent and
    the semantics. The seed survives only in which ink the accent lands on,
    which on a black/white/red panel is no choice at all and on Spectra 6 is a
    real one.

    `danger` claims its ink exclusively. On a panel with two inks, red has to
    mean one thing, and a warning that shares a colour with an alarm is worse
    than a warning with no colour: everything else picks from the inks that
    are left, which always include the ink, so there is always an answer.
    A panel with a single colour ink (black/white/red) has none to leave, so
    its accent and `light` may take that ink too.
    """
    pal = [unhex(h) for h in DATA["palettes"][palette]]
    paper = max(pal, key=lambda c: oklab(c)[0])
    ink = min(pal, key=lambda c: oklab(c)[0])
    # The base is an intermediate here and nothing else: what the palette
    # path actually needs from it is which hue each mark wants, and
    # `snap_palette` is already a walk onto a lattice - the ink set - chosen
    # by hue rather than by a distance that lightness would dominate. So the
    # base is derived unconstrained and the inks do the constraining.
    base, meta = _colour_tokens(direction, seed_hex, "light", constrain=False)
    marks = [c for c in pal if c != paper]
    danger_ink = snap_palette(base["danger"], marks)
    # One colour ink and the ink: red or yellow has no second to give, so it is shared and `danger` claims nothing. @req UI-102
    free = marks if len(marks) == 2 and danger_ink != ink else [c for c in marks if c != danger_ink] or [ink]
    tokens = {key: paper for key in ("bg", "surface-1", "surface-2", "surface-3")}
    tokens.update({key: ink for key in ("outline", "muted", "fg")})
    tokens["danger"] = danger_ink
    # @req UI-62
    for k in ["accent", *DATA["semantic"]]:
        if not k.startswith("_") and k != "danger":
            tokens[k] = snap_palette(base[k], free)
    tokens["on-accent"] = max((paper, ink), key=lambda candidate: abs(apca(candidate, tokens["accent"])))
    # A container is the accent itself: a tinted fill needs a tone between
    # paper and ink and there isn't one, so an "on" tile is drawn in the ink.
    tokens["accent-container"] = tokens["accent"]
    tokens["on-accent-container"] = tokens["on-accent"]
    meta = dict(meta)
    meta.update(hue=meta["hue"], accent_chroma=0.0)
    return tokens, meta


def derive(direction, seed_hex="", mode="dark", display="colour", palette="bwr", given=None):
    """Every token, snapped to what the panel can show.

    `mode` is dark/light/night and `display` is what the glass is. They are not
    the same axis and collapsing them is the mistake this signature exists to
    prevent: night on an e-paper panel is meaningless (there is no light to
    turn down, only a front light), and a 1-bit panel has no dark theme, it has
    a polarity. So a display class that cannot express a mode says so here
    rather than rendering something that looks deliberate and is not.

    `given` maps a token to the colour a server gave it (UI-61): its ideal
    instead of the seed's, walked onto the floors; `meta["walked"]` names each
    one the walk moved, `{token: (given, shown)}`. Ignored at night and on any
    display class but colour, as lumilang_theme_give() ignores it.
    """
    if direction not in DATA["directions"]:
        raise KeyError(f"no such direction: {direction}")
    seed_hex = seed_hex or DATA["directions"][direction]["seed"]
    mode = effective_mode(mode, display)
    if display == "mono":
        m = DATA["mono"]
        ink, paper = unhex(m[mode]["ink"]), unhex(m[mode]["paper"])
        t = {k: ink for k in m["ink_tokens"]}
        t.update({k: paper for k in m["paper_tokens"]})
        meta = dict(hue=None, accent_chroma=0.0, grey_seed=True, polarity=mode)
    elif display == "grey":
        t = {k: (v * 17,) * 3 for k, v in DATA["grey"][mode].items()}
        meta = dict(hue=None, accent_chroma=0.0, grey_seed=True)
    elif display == "palette":
        t, meta = _palette_tokens(direction, seed_hex, palette)
    else:
        given = {} if mode == "night" else given or {}
        t, meta = _colour_tokens(direction, seed_hex, mode, snap565, "colour", given=given)
        meta["walked"] = {k: (hexs(v), hexs(t[k])) for k, v in given.items() if meta["walk"][k] > 0}
    snap = snapper(display, palette)
    tok = {k: snap(v) for k, v in t.items()}
    meta.update(direction=direction, seed=seed_hex, mode=mode, display=display,
                palette=palette if display == "palette" else None)
    return tok, meta


def effective_mode(mode, display):
    """Which mode a display class can actually be in.

    Reflective panels have no night: there is nothing emitting to dim, and the
    contrast a person gets is the room's. A grey e-paper panel has a polarity
    and so does a 1-bit one, which is what `dark` means for them. Saying this
    once, here, is why nothing downstream has to special-case it.
    """
    if display in ("mono", "grey") and mode == "night":
        return "dark"
    if display == "palette":
        return "light"
    return mode


def theme_id(direction, mode, display="colour", palette=None):
    if display == "palette":
        display = palette or "bwr"   # the palette names the class: hearth-light-bwy
    return f"{direction}-{mode}" if display == "colour" else f"{direction}-{mode}-{display}"


# ------------------------------------------------------------------ checks --

def floors_for(mode, display):
    f = DATA["floors"]
    if display == "colour":
        return f["night"] if mode == "night" else f["colour"]
    return f[display]


def check(tok, mode="dark", display="colour"):
    """Every text pair against its floor, the surface ladder, and the banding a
    gradient down that ladder would show. Returns rows; the caller decides."""
    fl = floors_for(mode, display)
    rows = []
    for a, b in DATA["pairs"]:
        lc, w = apca(tok[a], tok[b]), wcag(tok[a], tok[b])
        flc, fw = fl.get(f"{a}/{b}", fl.get("*", (30, 3.0)))
        rows.append(dict(pair=f"{a}/{b}", lc=round(lc, 1), wcag=round(w, 2),
                         floor_lc=flc, floor_wcag=fw,
                         ok=abs(lc) >= flc and w >= fw))
    keys = ["bg", "surface-1", "surface-2", "surface-3"]
    ladder, lad = [], DATA["ladder"]
    if display in ("mono", "palette"):
        # There is no ladder to measure. What replaces it is the hairline: if
        # `outline` does not separate a card from the page, nothing does.
        lc = abs(apca(tok["outline"], tok["bg"]))
        ladder.append(dict(step="outline/bg", dL=None, lc=round(lc, 1),
                           distinct=lc >= lad["mono_outline_lc"]))
    else:
        floor = lad["grey_dL"] if display == "grey" else lad["colour_dL"]
        for a, b in zip(keys, keys[1:]):
            dL = abs(oklab(tok[b])[0] - oklab(tok[a])[0])   # in Q28, as the walk measures it
            ladder.append(dict(step=f"{a}->{b}", dL=round(dL / ONE, 3),
                               floor=floor,
                               distinct=tok[a] != tok[b] and dL >= q(floor),
                               rgb_delta=[tok[b][i] - tok[a][i] for i in range(3)]))
    snap = snapper(display, "bwr")
    bands = set()
    for i in range(240):
        f = i / 239
        bands.add(snap(tuple(round(tok["bg"][k] + (tok["surface-3"][k] - tok["bg"][k]) * f)
                             for k in range(3))))
    return rows, ladder, len(bands)


def pressed_surface(tok):
    """surface-3 as a pressed button shows it: under look_default()'s 35/255 of black (lumilang_look.inc)."""
    return snap565(tuple(channel * (255 - 35) // 255 for channel in tok["surface-3"]))


def step_contrast(tok, mode):
    """How far a card, a button and a pressed button stand out, against ladder.contrast's floors. @req UI-214"""
    pairs = {"surface-1": (tok["surface-1"], tok["bg"]), "surface-2": (tok["surface-2"], tok["bg"]),
             "pressed": (pressed_surface(tok), tok["surface-2"])}
    rows = []
    for step, floor in DATA["ladder"]["contrast"][mode].items():
        ratio = wcag(*pairs[step])
        rows.append(dict(step=f"{step} contrast", wcag=round(ratio, 3), floor=floor, ok=ratio >= floor))
    return rows


def graded(direction, seed="", mode="dark", display="colour", palette="bwr"):
    tok, meta = derive(direction, seed, mode, display, palette)
    rows, ladder, bands = check(tok, meta["mode"], display)
    steps = step_contrast(tok, meta["mode"]) if display == "colour" else []
    return dict(id=theme_id(direction, meta["mode"], display, palette), tokens=tok, meta=meta,
                contrast=rows, ladder=ladder, steps=steps, gradient_565_steps_240px=bands,
                fails=[r for r in rows + steps if not r["ok"]] + [l for l in ladder if not l["distinct"]])


# --------------------------------------------------------------- generation --

HEADER_PREAMBLE = [
    "/* GENERATED by lumilang/theme.py header - do not edit.",
    " * The numbers behind the token model, from lumilang/theme.json. The",
    " * derivation that uses them is in lumilang_theme.c, and lumilang/theme.py is",
    " * the same derivation on a host; lumilang/test_theme.py holds them to the",
    " * same answer. Regenerate with:  python3 lumilang/theme.py header  */",
    "#pragma once",
    "",
    "/* Self-contained: this file names uint8_t and uint32_t, so it includes",
    " * what defines them rather than relying on its includer having done",
    " * so first. */",
    "#include <stdint.h>",
    "",
]


def exact_power(base, exponent):
    """base ** exponent correctly rounded, whatever the host's libm: equal to glibc's pow on every channel value."""
    with decimal.localcontext() as context:
        context.prec = 60
        return float((decimal.Decimal(base).ln() * decimal.Decimal(exponent)).exp()) if base else 0.0


def srgb_linear(value):
    """srgb_to_lin(value / 255), correctly rounded."""
    channel = value / 255
    return channel / 12.92 if channel <= 0.04045 else exact_power((channel + 0.055) / 1.055, 2.4)


def channel_tables():
    """The derivation's integer tables; the panel looks a channel up rather than run a soft-double pow per channel,
    WCAG's ratio included (rel_lum() reads LUMILANG_LIN_Q). @req UI-11"""
    ints = ",".join
    return ["/* Q30, apca()'s: each channel's (v / 255)^2.4, the reciprocal of each log2 step 1 + i/32 and log2 of",
            " * its inverse, and 2^(j/32). */",
            "static const int32_t LUMILANG_APCA_CHANNEL_Q[256] = {%s};" % ints(map(str, APCA_CHANNEL)),
            "static const int32_t LUMILANG_LOG_RECIPROCAL_Q[%d] = {%s};" % (CONTRAST_STEPS, ints(map(str, LOG_RECIPROCAL))),
            "static const int32_t LUMILANG_LOG_STEP_Q[%d] = {%s};" % (CONTRAST_STEPS, ints(map(str, LOG_STEP))),
            "static const int32_t LUMILANG_POWER_STEP_Q[%d] = {%s};" % (CONTRAST_STEPS, ints(map(str, POWER_STEP))),
            "/* Q28: each channel's linear light, the least linear value encoding to byte n + 1, sin of each whole",
            " * degree 0..90, and atan(2^-i) in Q20 degrees (the CORDIC's steps). */",
            "static const int32_t LUMILANG_LIN_Q[256] = {%s};" % ints(map(str, LIN_Q)),
            "static const int32_t LUMILANG_ENC_Q[255] = {%s};" % ints(map(str, ENC_Q)),
            "/* Not static: lumilang_math.h's fx_sin_deg() reads it too, round(sin * 32768) as (v + 4096) >> 13. */",
            "const int32_t LUMILANG_SIN_Q[91] = {%s};" % ints(map(str, SIN)),
            "static const int32_t LUMILANG_ATAN_Q[%d] = {%s};" % (len(ATAN), ints(map(str, ATAN))),
            "#define LUMILANG_DEG2RAD_Q %d" % DEG2RAD,
            ""]


def channel_byte(linear, power):
    return round(min(1, max(0, lin_to_srgb(linear, power))) * 255)


@functools.cache
def encode_thresholds():
    """Entry n: the least double channel_byte() maps to n + 1 or more under a correctly rounded pow. @req UI-45"""
    def bits(value):
        return struct.unpack("<q", struct.pack("<d", value))[0]

    def double(pattern):
        return struct.unpack("<d", struct.pack("<q", pattern))[0]

    def least(byte, power):
        low, high = 0, bits(1.0)
        while low < high:
            middle = (low + high) // 2
            low, high = (low, middle) if channel_byte(double(middle), power) >= byte else (middle + 1, high)
        return low
    found = []
    for byte in range(1, 256):
        pattern = least(byte, math.pow)
        if not channel_byte(double(pattern), exact_power) >= byte > channel_byte(double(pattern - 1), exact_power):
            pattern = least(byte, exact_power)   # this host's pow misrounds next to the step
        found.append(double(pattern))
    return tuple(found)


LIN_Q = tuple(q(srgb_linear(v)) for v in range(256))
ENC_Q = tuple(math.ceil(t * ONE) for t in encode_thresholds())   # Q28 x encodes as the double x / 2^28 does


def _chroma_fits():
    """Refuse a theme.json whose chroma the panel's fixed point would overflow on, where theme.py would not."""
    d, s = DATA["directions"], DATA["semantic"]
    chroma = [DATA["grey_seed_accent_c"], 0.09, DATA["night"]["tint"] * 2.2] + [c for x in d.values() for c in
              (x["accent_c"][1], x["tint"] * 2.2)] + [v["c"] for k, v in s.items() if not k.startswith("_")]
    if max(chroma) > CHROMA_MAX:
        raise SystemExit(f"theme.json asks for chroma {max(chroma)}, past CHROMA_MAX {CHROMA_MAX}")


HEADER_TYPES = [
    "/* The derivation's numbers are integers (theme.py's q() and qh()): lightness and chroma Q28, a hue",
    " * degrees Q20 - the same integers theme.py and lumilang-theme compute with. */",
    "typedef struct { int32_t bg, s1, s2, s3, outline, muted, fg, accent, acc_c, on_acc_c; } lumilang_ramp_t;",
    "typedef struct { const char *id; int32_t default_hue, tint, accent_c_lo, accent_c_hi;",
    "                 const char *seed; lumilang_ramp_t dark, light; } lumilang_dir_t;",
    "typedef struct { uint8_t token; int32_t h, c, L_dark, L_light, L_night; } lumilang_sem_t;   /* token: a LUMILANG_TOKEN_* */",
    "",
]


def _double_literal(value):
    """A C literal that reads as a double: `%.17g` of 68.0 is `68`, an int macro whose type depends on where it lands."""
    text = "%.17g" % value
    return text if ("." in text or "e" in text or "E" in text) else text + ".0"


def _uint32_literal(colour):
    return "((uint32_t)0x%su)" % colour.lstrip("#")


def _fixed_text(value):
    return str(q(value))


def _hue_text(degrees):
    return str(qh(degrees))


def _ramp_literal(ramp):
    return "{%s}" % ",".join(_fixed_text(ramp[field]) for field in (
        "bg", "s1", "s2", "s3", "outline", "muted", "fg", "accent", "acc_c", "on_acc_c"))


def _header_directions():
    lines = ["static const lumilang_dir_t LUMILANG_DIRS[] = {"]
    for name, direction in DATA["directions"].items():
        lines.append('  {"%s", %s, %s, %s, %s, "%s",' % (
            name, _hue_text(direction["default_hue"]), _fixed_text(direction["tint"]),
            _fixed_text(direction["accent_c"][0]), _fixed_text(direction["accent_c"][1]), direction["seed"]))
        lines.append("   %s," % _ramp_literal(direction["dark"]))
        lines.append("   %s}," % _ramp_literal(direction["light"]))
    return lines + ["};", "#define LUMILANG_N_DIRS (sizeof(LUMILANG_DIRS) / sizeof(LUMILANG_DIRS[0]))", ""]


def _header_night():
    night = DATA["night"]
    return ["static const lumilang_ramp_t LUMILANG_NIGHT = %s;" % _ramp_literal(night["L"]),
            "#define LUMILANG_NIGHT_HUE %s" % _hue_text(night["hue"]),
            "#define LUMILANG_NIGHT_TINT %s" % _fixed_text(night["tint"]),
            "#define LUMILANG_NIGHT_PULL_MAX %s" % _hue_text(night["hue_pull_max"]),
            "#define LUMILANG_NIGHT_PULL_FACTOR %s" % _fixed_text(night["hue_pull_factor"]),
            "#define LUMILANG_NIGHT_SEM_C %s" % _fixed_text(night["semantic_chroma"]),
            "#define LUMILANG_GREY_SEED_C %s" % _fixed_text(DATA["grey_seed_chroma"]),
            "#define LUMILANG_GREY_SEED_ACCENT_C %s" % _fixed_text(DATA["grey_seed_accent_c"]),
            ""]


def _header_semantics():
    lines = ["static const lumilang_sem_t LUMILANG_SEM[] = {"]
    for name, semantic in DATA["semantic"].items():
        if name.startswith("_"):
            continue
        levels = [semantic["c"]] + [semantic["L"][mode] for mode in ("dark", "light", "night")]
        lines.append('  {%s, %s},' % (_token_constant(name), ",".join([_hue_text(semantic["h"])] + [_fixed_text(x) for x in levels])))
    return lines + ["};", "#define LUMILANG_N_SEM (sizeof(LUMILANG_SEM) / sizeof(LUMILANG_SEM[0]))", ""]


def _token_constant(token):
    """A token's index as C names it: `on-accent` is LUMILANG_TOKEN_ON_ACCENT."""
    return "LUMILANG_TOKEN_" + token.upper().replace("-", "_")


def _header_tokens():
    return (["/* The closed set. A name not here is not a token, and lumilang_token()",
             " * says so rather than guessing. Order is the lookup order and index 6",
             " * is `fg`, which is what an unknown name falls back to. */",
             "static const char *const LUMILANG_TOKENS[] = {"]
            + ['  "%s",' % token for token in DATA["tokens"]]
            + ["};", "#define LUMILANG_N_TOKENS (sizeof(LUMILANG_TOKENS) / sizeof(LUMILANG_TOKENS[0]))",
               "/* Each token's index in LUMILANG_TOKENS: the derivation names a token by these, never by its text. */",
               "enum {"]
            + ["  %s," % _token_constant(token) for token in DATA["tokens"]]
            + ["};", ""])


def _header_grey_and_mono():
    tokens, mono = DATA["tokens"], DATA["mono"]
    lines = ["/* 4-bit grey and 1-bit: not derived, chosen. See theme.json. */"]
    for polarity in ("light", "dark"):
        lines.append("static const uint8_t LUMILANG_GREY_%s[LUMILANG_N_TOKENS] = {%s};" % (
            polarity.upper(), ",".join(str(DATA["grey"][polarity][token]) for token in tokens)))
    if len(tokens) > 32:
        sys.exit("theme.py: %d tokens; LUMILANG_MONO_INK_TOKENS holds a bit for each of 32" % len(tokens))
    mask = sum(1 << index for index, token in enumerate(tokens) if token in mono["ink_tokens"])
    lines.append("#define LUMILANG_MONO_INK_TOKENS 0x%08xu   /* bit i: token i is ink, in either polarity */" % mask)
    for polarity in ("light", "dark"):
        for part in ("ink", "paper"):
            lines.append("#define LUMILANG_MONO_%s_%s %s" % (
                polarity.upper(), part.upper(), _uint32_literal(mono[polarity][part])))
    return lines + [""]


def _header_palettes():
    lines = ["static const struct { const char *name; int n; uint32_t c[8]; } LUMILANG_PALETTES[] = {"]
    for name, colours in DATA["palettes"].items():
        if name.startswith("_"):
            continue
        lines.append('  {"%s", %d, {%s}},' % (name, len(colours), ",".join(_uint32_literal(colour) for colour in colours)))
    return lines + ["};", "#define LUMILANG_N_PALETTES (sizeof(LUMILANG_PALETTES) / sizeof(LUMILANG_PALETTES[0]))", ""]


def _header_floors():
    lines = ["/* The floors, as the DERIVATION reads them and not only the check.",
             " * A token is placed on the lattice by walking until the representable",
             " * value clears its floor, so the two implementations and the checker",
             " * all have to be reading one table - which is this one, generated from",
             " * lumilang/theme.json, with the `*` fallback already resolved per pair so",
             " * the panel carries no lookup logic of its own. */",
             "typedef struct { uint8_t a, b; } lumilang_pair_t;"]
    token_index = {token: index for index, token in enumerate(DATA["tokens"])}
    lines.append("static const lumilang_pair_t LUMILANG_PAIRS[] = {%s};" % ",".join(
        "{%d,%d}" % (token_index[first], token_index[second]) for first, second in DATA["pairs"]))
    classes = ("colour", "night", "grey", "mono", "palette")
    table = {name: [DATA["floors"][name].get("%s/%s" % (first, second), DATA["floors"][name].get("*", (30, 3.0)))
                    for first, second in DATA["pairs"]] for name in classes}
    ratios = sorted({float(row[1]) for rows in table.values() for row in rows})
    lines += ["#define LUMILANG_N_PAIRS (sizeof(LUMILANG_PAIRS) / sizeof(LUMILANG_PAIRS[0]))", "",
              "/* The WCAG ratios the floors state, each once; a class names each pair's ratio by index. */",
              "static const double LUMILANG_WCAG_FLOORS[] = {%s};" % ",".join(_double_literal(ratio) for ratio in ratios),
              "typedef struct { uint8_t lc[LUMILANG_N_PAIRS];   /* by LUMILANG_FLOOR_*, below */",
              "                 uint8_t wc[LUMILANG_N_PAIRS]; } lumilang_floors_t;   /* wc: LUMILANG_WCAG_FLOORS index */",
              "static const lumilang_floors_t LUMILANG_FLOORS[] = {"]
    for name in classes:
        rows = table[name]
        lines.append('  /* %s */ {{%s},' % (name, ",".join(str(int(row[0])) for row in rows)))
        lines.append("   {%s}}," % ",".join(str(ratios.index(float(row[1]))) for row in rows))
    lines.append("};")
    lines += ["#define LUMILANG_FLOOR_%s %d" % (name.upper(), index) for index, name in enumerate(classes)]
    return lines + [""]


def _header_walk():
    colour_step, grey_step = DATA["ladder"]["colour_dL"], DATA["ladder"]["grey_dL"]
    return ["/* The walk. Fixed step, fixed count, no tolerance and no convergence",
            " * test, so this file and lumilang/theme.py take the same path. */",
            "#define LUMILANG_LATTICE_STEP_Q36 %dLL" % STEP_Q36,
            "#define LUMILANG_LATTICE_MAX_STEPS %d" % int(DATA["lattice"]["max_steps"]),
            "/* A ladder floor: Q28 for the walk, and as theme.json writes it for a refusal's text. */",
            "#define LUMILANG_LADDER_DL_Q " + _fixed_text(colour_step), "#define LUMILANG_LADDER_DL " + _double_literal(colour_step),
            "#define LUMILANG_LADDER_GREY_DL_Q " + _fixed_text(grey_step), "#define LUMILANG_LADDER_GREY_DL " + _double_literal(grey_step)]


def _header_baked():
    """The compiled default as derived: what a build without LUMILANG_THEME_DERIVE draws (lumilang_parts.h, UI-208)."""
    default, first = DATA["default"], next(iter(DATA["directions"]))
    if (default["direction"], default["mode"], default["display"], default["seed"]) != (
            first, "dark", "colour", DATA["directions"][first]["seed"]):
        sys.exit("theme.py: lumilang_theme_init() derives the first direction's own seed, dark, on colour glass; "
                 "theme.json's default is %s" % default)
    try:
        tokens, _ = derive(first)
    except Unsatisfiable as refusal:   # lumilang_theme_init() falls back further; a baked build does not compile
        return ["/* No LUMILANG_BAKED_TOKENS: the compiled default does not derive (%s). */" % refusal]
    return ["/* The compiled default (the first direction, its own seed, dark, colour glass), as derived: a build without",
            " * LUMILANG_THEME_DERIVE draws it and refuses every other theme (lumilang_parts.h, UI-208). */",
            '#define LUMILANG_BAKED_DIRECTION "%s"' % first,
            '#define LUMILANG_BAKED_PALETTE "%s"' % next(name for name in DATA["palettes"] if not name.startswith("_")),
            "#define LUMILANG_BAKED_SEED 0x%su" % DATA["directions"][first]["seed"].lstrip("#"),
            "static const uint32_t LUMILANG_BAKED_TOKENS[LUMILANG_N_TOKENS] = {%s};" % ",".join(
                "0x%06x" % (red << 16 | green << 8 | blue) for red, green, blue in (tokens[name] for name in DATA["tokens"]))]


def header(out=None):
    """Emit lumilang/engine/theme/lumilang_theme_data.h - the same numbers, in C.

    The panel derives rather than carries a table, so what crosses into C is
    the direction constants and not the answers. A table would have been
    smaller; it would also have meant a seed the server never sent could not
    be honoured, which is the entire user-facing promise of the model. The
    one table it carries is the compiled default, for a build that leaves the
    derivation out (_header_baked()).
    """
    _chroma_fits()
    lines = [*HEADER_PREAMBLE, *HEADER_TYPES, *_header_directions(), *channel_tables(),
             *_header_night(), *_header_tokens(), *_header_semantics(), *_header_grey_and_mono(),
             *_header_palettes(), *_header_floors(), *_header_walk(), "", *_header_baked()]
    text = "\n".join(lines) + "\n"
    if out:
        Path(out).write_text(text)
        print(f"wrote {out} ({len(text)} bytes)")
    else:
        sys.stdout.write(text)
    return 0


# -------------------------------------------------------------------- cli ---

def _print_theme(g, verbose=True):
    m = g["meta"]
    print(f"{g['id']:<26} seed={m['seed']} hue={m['hue']} "
          f"accent_c={m['accent_chroma']} grey_seed={m['grey_seed']}")
    for t in DATA["tokens"]:
        print(f"    {t:<20} {hexs(g['tokens'][t])}")
    if not verbose:
        return
    for r in g["contrast"]:
        mark = "ok  " if r["ok"] else "FAIL"
        print(f"    {mark} {r['pair']:<38} Lc {r['lc']:>7} (floor {r['floor_lc']:>3})"
              f"   WCAG {r['wcag']:>6} (floor {r['floor_wcag']})")
    for l in g["ladder"]:
        mark = "ok  " if l["distinct"] else "FAIL"
        if l.get("dL") is None:
            print(f"    {mark} {l['step']:<38} Lc {l['lc']}")
        else:
            print(f"    {mark} {l['step']:<38} dL {l['dL']} (floor {l['floor']})")
    for s in g["steps"]:
        print(f"    {'ok  ' if s['ok'] else 'FAIL'} {s['step']:<38} {s['wcag']}:1 (floor {s['floor']})")
    print(f"    gradient bg->surface-3 over 240 px: "
          f"{g['gradient_565_steps_240px']} distinct colours")


def cmd_tokens(a):
    g = graded(a.direction, a.seed, a.mode, a.display, a.palette)
    _print_theme(g)
    return 1 if g["fails"] else 0


def _print_check(graded_theme):
    """One line for a graded theme - FAIL with its failing pairs, or ok with its tightest pair - and its failure count."""
    failures = graded_theme["fails"]
    tag = f"{graded_theme['id']:<28} seed={graded_theme['meta']['seed'] or 'default':<8}"
    if failures:
        print(f"FAIL {tag} {[failure.get('pair') or failure.get('step') for failure in failures]}")
        for failure in failures:
            print(f"       {failure}")
    else:
        ladder = " ".join(str(step.get("dL") if step.get("dL") is not None else step["lc"])
                          for step in graded_theme["ladder"])
        tight = min((row for row in graded_theme["contrast"] if row["floor_lc"] > 0),
                    key=lambda row: abs(row["lc"]) - row["floor_lc"])
        print(f"ok   {tag} tightest {tight['pair']} Lc {tight['lc']} "
              f"(floor {tight['floor_lc']})  ladder {ladder}  "
              f"bands {graded_theme['gradient_565_steps_240px']}")
    return len(failures)


def cmd_check(a):
    seeds = a.seed or [""]
    bad = 0
    for direction in DATA["directions"]:
        for display in DISPLAYS:
            for mode in MODES:
                if effective_mode(mode, display) != mode:
                    continue
                for seed in seeds:
                    bad += _print_check(graded(direction, seed, mode, display, a.palette))
    print(f"\n{'FAILED' if bad else 'all pass'}: {bad} failing check(s)")
    return 1 if bad else 0


def cmd_json(a):
    out = {}
    for direction in DATA["directions"]:
        out[direction] = {}
        for display in DISPLAYS:
            for mode in MODES:
                if effective_mode(mode, display) != mode:
                    continue
                g = graded(direction, a.seed[0] if a.seed else "", mode, display, a.palette)
                g["tokens"] = {k: hexs(v) for k, v in g["tokens"].items()}
                g.pop("fails")
                out[direction][g["id"]] = g
    text = json.dumps(out, indent=1)
    if a.out:
        Path(a.out).write_text(text)
        print(f"wrote {a.out}")
    else:
        print(text)
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[1])
    sub = ap.add_subparsers(required=True)

    def common(s):
        s.add_argument("--seed", action="append", help="seed colour, #rrggbb")
        s.add_argument("--display", default="colour", choices=DISPLAYS)
        s.add_argument("--palette", default="bwr", choices=[k for k in DATA["palettes"] if not k.startswith("_")])

    s = sub.add_parser("tokens", help="one theme, with its checks")
    s.add_argument("direction", nargs="?", default=DATA["default"]["direction"],
                   choices=list(DATA["directions"]))
    s.add_argument("--mode", default="dark", choices=MODES)
    common(s)
    s.set_defaults(fn=lambda a: cmd_tokens(argparse.Namespace(
        **{**vars(a), "seed": (a.seed or [""])[0]})))

    s = sub.add_parser("check", help="every direction x mode x display class")
    common(s)
    s.set_defaults(fn=cmd_check)

    s = sub.add_parser("header", help="regenerate lumilang_theme_data.h")
    s.add_argument("out", nargs="?",
                   default=str(HERE / "engine" / "theme" / "lumilang_theme_data.h"))
    s.set_defaults(fn=lambda a: header(a.out))

    s = sub.add_parser("json", help="every theme as JSON, for a server")
    s.add_argument("out", nargs="?")
    common(s)
    s.set_defaults(fn=cmd_json)

    a = ap.parse_args(argv)
    return a.fn(a)


if __name__ == "__main__":
    sys.exit(main())
