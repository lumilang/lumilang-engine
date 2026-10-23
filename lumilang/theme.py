#!/usr/bin/env python3
# @req UI-11
# @req UI-45
"""
The token model: one seed becomes twenty colours, three times over.

A document never names a colour. It names `fg`, `surface_2`, `danger` - and the
device decides what those are, from a seed the user picked, for the mode it is
in and for the panel it has. That is what makes one document readable on a
warm OLED at midnight and on a 1-bit e-paper panel in a sunlit kitchen without
the document knowing either of them exists.

This file is the derivation on a host. `panel/main/theme/lumilang_theme.c` is the
same derivation on the panel, in C, and it has to give the same answer down to
the byte or the whole model is a lie told twice: `lumilang/test_theme.py` compiles
that file and compares it against this one for every direction, mode, display
class and a spread of awkward seeds. The two do not share code, on purpose -
they share `lumilang/theme.json`, which is the numbers, and a test, which is the
agreement. A shared implementation would have hidden the one bug this
arrangement is here to catch, which is a device that quietly themes itself
differently from the server that told it what to look like.

The maths is OKLCH, not HSL and not Material's HCT: perceptual lightness is
the only thing a contrast floor can be stated in, chroma is the only thing a
gamut map can shrink without changing the colour a person names, and the whole
of it fits in sixty lines. Every colour is snapped to what the panel can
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
import functools
import json
import math
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
DATA = json.loads((HERE / "theme.json").read_text())

MODES = ("dark", "light", "night")
DISPLAYS = ("colour", "grey", "mono", "palette")


# ------------------------------------------------------------------ colour --
# sRGB <-> linear <-> OKLab. Bjorn Ottosson's matrices, unchanged; the only
# thing worth saying about them is that they are the same constants in
# lumilang_theme.c and a typo in one of them is exactly what test_theme.py finds.

def srgb_to_lin(c):
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def lin_to_srgb(linear, power=pow):  # namecheck: ok the name displaysim already calls
    return 12.92 * linear if linear <= 0.0031308 else 1.055 * power(linear, 1 / 2.4) - 0.055


def oklab_to_lin(L, a, b):
    l_ = L + 0.3963377774 * a + 0.2158037573 * b
    m_ = L - 0.1055613458 * a - 0.0638541728 * b
    s_ = L - 0.0894841775 * a - 1.2914855480 * b
    l, m, s = l_ ** 3, m_ ** 3, s_ ** 3
    return (4.0767416621 * l - 3.3077115913 * m + 0.2309699292 * s,
            -1.2684380046 * l + 2.6097574011 * m - 0.3413193965 * s,
            -0.0041960863 * l - 0.7034186147 * m + 1.7076147010 * s)


def lin_to_oklab(r, g, b):
    l = 0.4122214708 * r + 0.5363325363 * g + 0.0514459929 * b
    m = 0.2119034982 * r + 0.6806995451 * g + 0.1073969566 * b
    s = 0.0883024619 * r + 0.2817188376 * g + 0.6299787005 * b
    l_, m_, s_ = l ** (1 / 3), m ** (1 / 3), s ** (1 / 3)
    return (0.2104542553 * l_ + 0.7936177850 * m_ - 0.0040720468 * s_,
            1.9779984951 * l_ - 2.4285922050 * m_ + 0.4505937099 * s_,
            0.0259040371 * l_ + 0.7827717662 * m_ - 0.8086757660 * s_)


def oklch_to_rgb(L, C, h):
    """Gamut map by shrinking chroma until the colour fits sRGB.

    Lightness is never touched: it is what the contrast floors are stated in,
    so a mapper that dimmed a colour to fit would trade a failing check for a
    passing one by moving the thing being checked. Chroma is the property a
    person is least able to name, so it is the one that gives.
    """
    for _ in range(40):
        a, b = C * math.cos(math.radians(h)), C * math.sin(math.radians(h))
        r, g, bl = oklab_to_lin(L, a, b)
        if all(-0.0005 <= v <= 1.0005 for v in (r, g, bl)):
            break
        C *= 0.92
    return tuple(bisect.bisect_right(encode_thresholds(), channel) for channel in (r, g, bl))


def rgb_to_oklch(rgb):
    L, a, b = lin_to_oklab(*[srgb_to_lin(v / 255) for v in rgb])
    return L, math.hypot(a, b), math.degrees(math.atan2(b, a)) % 360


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
    lvl = min(15, max(0, round(y / 17)))
    return (lvl * 17,) * 3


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
    L, C, h = rgb_to_oklch(rgb)
    chromatic = [p for p in palette if rgb_to_oklch(p)[1] >= 0.03]
    if C >= 0.03 and chromatic:
        def dh(p):
            ph = rgb_to_oklch(p)[2]
            return abs(((h - ph + 540) % 360) - 180)
        near = min(chromatic, key=dh)
        # More than 60 degrees away and the panel is not carrying that colour,
        # it is carrying a different one with the same name. Better to draw the
        # mark in ink and let the icon say what it is than to call blue yellow.
        if dh(near) <= 60.0:
            return near
    grey = [p for p in palette if rgb_to_oklch(p)[1] < 0.03] or palette
    return min(grey, key=lambda p: abs(rgb_to_oklch(p)[0] - L))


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
    r, g, b = [srgb_to_lin(v / 255) for v in rgb]
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def wcag(a, b):
    la, lb = lum(a), lum(b)
    hi, lo = max(la, lb), min(la, lb)
    return (hi + 0.05) / (lo + 0.05)


def apca(txt, bg):
    """APCA 0.0.98G-4g, Lc. Signed: negative is light text on a dark ground.

    WCAG 2's ratio is kept alongside it rather than replaced, because it is
    what an auditor will ask for and because the two disagree in a way that is
    itself informative: WCAG is generous to light-on-dark, which is most of
    this design language, so a pair that passes WCAG and fails APCA is a pair
    that will read badly at two metres in a lit room.
    """
    def Y(rgb):
        r, g, b = [(v / 255) ** 2.4 for v in rgb]
        y = 0.2126729 * r + 0.7151522 * g + 0.0721750 * b
        return y + (0.022 - y) ** 1.414 if y < 0.022 else y
    yt, yb = Y(txt), Y(bg)
    if yb > yt:
        s = (yb ** 0.56 - yt ** 0.57) * 1.14
        return 0 if s < 0.1 else (s - 0.027) * 100
    s = (yb ** 0.65 - yt ** 0.62) * 1.14
    return 0 if s > -0.1 else (s + 0.027) * 100


# ---------------------------------------------------------- the lattice ----
#
# The panel cannot show anything but a lattice point. There is no "intended
# colour" that differs from the one on the glass, so the ideal OKLCH value is
# an intermediate and not the answer: a constraint is evaluated on the
# REPRESENTABLE value, and the token walks until the representable value
# satisfies it. Snapping afterwards and checking that nothing broke is the
# same work in the wrong order, and the record of what that cost is in
# ~/research/hearth.md - two source constants hand-tuned until a snap happened
# to land clear of a floor.

LAT = DATA["lattice"]
SURFACES = ("bg", "surface_1", "surface_2", "surface_3")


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
        flc, fw = _pair_floor(fl, a, b)
        if a == name and b in placed:
            out.append(("apca", f"{a}/{b}", placed[b], True, flc, fw))
        elif b == name and a in placed:
            out.append(("apca", f"{a}/{b}", placed[a], False, flc, fw))
    if name in ladder:
        prev, floor, sign = ladder[name]
        out.append(("ladder", f"{prev}->{name}", placed[prev], sign, floor, None))
        # A step against the surface below is not enough on a coarse lattice.
        # The ramp is deliberately not monotone - light mode raises surface_1
        # ABOVE the page and sends surface_2 and surface_3 below it - so three
        # consecutive steps can be satisfied by a ladder that folds back onto
        # itself. On 565 the tint keeps the two apart; on a 16-level grey
        # panel there is no tint, and the first derived light ladder put
        # surface_2 on exactly the level bg was already using. A card that is
        # the same colour as the page is not an elevation.
        for other in SURFACES:
            if other == name:
                break
            out.append(("distinct", f"{other}!={name}", placed[other],
                        None, floor, None))
    if name == "accent" and tint is not None:
        # The one binding that looks forward rather than back. `on_accent` is
        # placed after `accent`, so without this the accent could settle on a
        # colour no representable label reads on - which is exactly what
        # Instrument light did at L 0.55 on a yellow-green seed, and was
        # answered by hand-tuning the source constant to 0.52 for every seed.
        flc, fw = _pair_floor(fl, "on_accent", "accent")
        out.append(("legible", "on_accent/accent", tint, None, flc, fw))
    return out


def _poles(tint):
    """The two colours `on_accent` is chosen between: near-black and
    near-white at the theme's own tint, so the label on a button belongs to
    the same room as the button. The hue is the caller's."""
    return ((0.16, tint), (0.985, tint * 0.5))


def _pole_reaches(accent, i, tint, nh, snap, flc, fw):
    """Whether pole `i` can reach the floor on this accent AT ALL.

    A pole's |Lc| only grows as it walks outward, so its extreme - the darkest
    black or the lightest white this panel has - is the whole answer, in one
    evaluation rather than a walk. Everything else here rests on that: the
    pole to walk is chosen by reachability, so the walk that runs is the one
    that succeeds, and `accent` can be asked the forward-looking question
    below without nesting one search inside another.
    """
    c = snap(oklch_to_rgb(0.0 if i == 0 else 1.0, _poles(tint)[i][1], nh))
    return abs(apca(c, accent)) >= flc and wcag(c, accent) >= fw


def _legible_on(accent, tint, nh, snap, flc, fw):
    """Whether ANY representable on_accent reaches the floor on this accent.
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
            if c == other or sense * (rgb_to_oklch(c)[0] -
                                      rgb_to_oklch(other)[0]) < flc:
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
    step, n = LAT["step_L"], LAT["max_steps"]
    for k in range(n + 1):
        for sgn in ((0,) if k == 0 else (1, -1)):
            L = L0 + sgn * k * step
            if L < 0.0:
                L = 0.0
            elif L > 1.0:
                L = 1.0
            c = snap(oklch_to_rgb(L, C, h))
            if _unmet(c, bindings, snap) is None:
                return c, k
    return None, -1


def _refuse(name, L0, C, h, snap, bindings, display):
    """Say which token, which floor and which display class - the closest miss
    is the one thing that must not be returned."""
    c = snap(oklch_to_rgb(L0, C, h))
    label, floor = _unmet(c, bindings, snap)
    raise Unsatisfiable(name, label, floor, display, hexs(c))


# --------------------------------------------------------------- derivation --

def _given_spec(spec, given, snap, ladder):
    """A server's colour as the ideal its token walks from, the lattice it walks
    on - a grey keeps to the neutral axis - and the ladder it answers to: a
    given surface is the server's elevation, HA's card 0.02 L off its page. @req UI-61"""
    name = spec[0] if spec else "on_accent"
    if name not in given:
        return spec, snap, ladder
    g, lad = given[name], {k: v for k, v in ladder.items() if k != name}
    if g[0] == g[1] == g[2]:
        return (name, rgb_to_oklch(g)[0], 0.0, 0.0), snap565_axis if snap is snap565 else snap, lad
    return (name, *rgb_to_oklch(g)), snap, lad


def _colour_tokens(direction, seed_hex, mode, snap=lambda c: c,
                   display="colour", constrain=True, given=()):
    """Every token, derived ONTO what the panel can show.

    Each token gets an ideal (L, C, h) from the direction's ramp exactly as
    before; what changed is that it is then placed on the lattice by `_walk`,
    against partners that are themselves already lattice points. `surface_3` is
    the nearest representable colour a full ladder step from the SNAPPED
    `surface_2`, and `on_accent` is the nearest representable near-black or
    near-white that reaches its floor on the SNAPPED `accent`, because that
    pair is what a person actually looks at.

    Order is the whole mechanism: a pair binds when the later of its two
    tokens is placed, so the neutrals go down first and everything that has to
    read against them follows. `constrain=False` is the palette path's
    unbounded derivation: its lattice is the ink set, `snap_palette` its walk.
    """
    d = DATA["directions"][direction]
    Ls, Cs, hs = rgb_to_oklch(unhex(seed_hex))
    grey_seed = Cs < DATA["grey_seed_chroma"]
    hue = d["default_hue"] if grey_seed else hs
    lo, hi = d["accent_c"]
    accC = DATA["grey_seed_accent_c"] if grey_seed else min(max(Cs, lo), hi)
    if mode == "night":
        n = DATA["night"]
        r, nh, tint = n["L"], n["hue"], n["tint"]
        pull = ((hue - nh + 540) % 360) - 180
        m = n["hue_pull_max"]
        ah = (nh + max(-m, min(m, pull)) * n["hue_pull_factor"]) % 360
        muted_k, sem_c = 2.2, n["semantic_chroma"]
        acc = [("accent", r["accent"], 0.09, ah),
               ("accent_container", r["acc_c"], 0.05, ah),
               ("on_accent_container", r["on_acc_c"], 0.06, ah)]
        fg = ("fg", r["fg"], 0.045, 75.0)
    else:
        r, tint, nh = d[mode], d["tint"], hue
        muted_k, sem_c = 2.0, 1.0
        acc = [("accent", r["accent"], accC, hue),
               ("accent_container", r["acc_c"], accC * 0.5, hue),
               ("on_accent_container", r["on_acc_c"], accC * 0.6, hue)]
        fg = ("fg", r["fg"], tint * 0.6, hue)

    # The ladder, as a signed step against the surface below. The floor is the
    # panel's, and the sign comes from the ramp so a solved surface can never
    # end up on the wrong side of its neighbour: light mode's s1 sits ABOVE
    # bg and its s3 BELOW s2, and both of those are elevation.
    lad_floor = DATA["ladder"]["grey_dL" if display == "grey" else "colour_dL"]
    ladder = {}
    for prev, cur, pk, ck in (("bg", "surface_1", "bg", "s1"),
                              ("surface_1", "surface_2", "s1", "s2"),
                              ("surface_2", "surface_3", "s2", "s3")):
        ladder[cur] = (prev, lad_floor, 1.0 if r[ck] >= r[pk] else -1.0)

    specs = [("bg", r["bg"], tint, nh),
             ("surface_1", r["s1"], tint, nh),
             ("surface_2", r["s2"], tint, nh),
             ("surface_3", r["s3"], tint, nh),
             fg,
             ("muted", r["muted"], tint * muted_k, nh),
             ("outline", r["outline"], tint * 1.6, nh),
             acc[0], None, acc[1], acc[2]]
    for k, sm in DATA["semantic"].items():
        if not k.startswith("_"):
            specs.append((k, sm["L"][mode], sm["c"] * sem_c, sm["h"]))

    fl = floors_for(mode, display)
    t, steps = {}, {}
    for spec in specs:
        spec, ts, lad = _given_spec(spec, given, snap, ladder)
        if spec is None:
            # on_accent is DECIDED, not fixed: whichever of near-black and
            # near-white has the larger |Lc| on the accent the panel will
            # SHOW, not on the one that was meant. Then it walks that pole
            # outward toward the panel's own black or white, and if that pole
            # cannot reach the floor the other one is tried - the choice is
            # between two families of representable colours, so both get
            # asked before anything is called impossible.
            poles = _poles(tint)
            c0 = snap(oklch_to_rgb(poles[0][0], poles[0][1], nh))
            c1 = snap(oklch_to_rgb(poles[1][0], poles[1][1], nh))
            first = 1 if abs(apca(c1, t["accent"])) > abs(apca(c0, t["accent"])) else 0
            if not constrain:
                t["on_accent"], steps["on_accent"] = (c1 if first else c0), 0
                continue
            bind = _bindings("on_accent", t, fl, ladder)
            flc, fw = _pair_floor(fl, "on_accent", "accent")
            if not _pole_reaches(t["accent"], first, tint, nh, snap, flc, fw):
                first = 1 - first
            if not _pole_reaches(t["accent"], first, tint, nh, snap, flc, fw):
                _refuse("on_accent", poles[first][0], poles[first][1], nh, snap,
                        bind, display)
            c, k = _walk("on_accent", poles[first][0], poles[first][1], nh,
                         snap, bind, display)
            t["on_accent"], steps["on_accent"] = c, k
            continue
        name, L, C, h = spec
        if not constrain:
            t[name], steps[name] = snap(oklch_to_rgb(L, C, h)), 0
            continue
        bind = _bindings(name, t, fl, lad, (tint, nh))
        c, k = _walk(name, L, C, h, ts, bind, display)
        if c is None:
            _refuse(name, L, C, h, ts, bind, display)
        t[name], steps[name] = c, k
    return t, dict(hue=round(hue), accent_chroma=round(accC, 3),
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
    paper = max(pal, key=lambda c: rgb_to_oklch(c)[0])
    ink = min(pal, key=lambda c: rgb_to_oklch(c)[0])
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
    t = {k: paper for k in ("bg", "surface_1", "surface_2", "surface_3")}
    t.update({k: ink for k in ("outline", "muted", "fg")})
    t["danger"] = danger_ink
    # @req UI-62
    for k in ["accent", *DATA["semantic"]]:
        if not k.startswith("_") and k != "danger":
            t[k] = snap_palette(base[k], free)
    t["on_accent"] = max((paper, ink), key=lambda c: abs(apca(c, t["accent"])))
    # A container is the accent itself: a tinted fill needs a tone between
    # paper and ink and there isn't one, so an "on" tile is drawn in the ink.
    t["accent_container"] = t["accent"]
    t["on_accent_container"] = t["on_accent"]
    meta = dict(meta)
    meta.update(hue=meta["hue"], accent_chroma=0.0)
    return t, meta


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
    keys = ["bg", "surface_1", "surface_2", "surface_3"]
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
            La, Lb = rgb_to_oklch(tok[a])[0], rgb_to_oklch(tok[b])[0]
            ladder.append(dict(step=f"{a}->{b}", dL=round(abs(Lb - La), 3),
                               floor=floor,
                               distinct=tok[a] != tok[b] and abs(Lb - La) >= floor,
                               rgb_delta=[tok[b][i] - tok[a][i] for i in range(3)]))
    snap = snapper(display, "bwr")
    bands = set()
    for i in range(240):
        f = i / 239
        bands.add(snap(tuple(round(tok["bg"][k] + (tok["surface_3"][k] - tok["bg"][k]) * f)
                             for k in range(3))))
    return rows, ladder, len(bands)


def graded(direction, seed="", mode="dark", display="colour", palette="bwr"):
    tok, meta = derive(direction, seed, mode, display, palette)
    rows, ladder, bands = check(tok, meta["mode"], display)
    return dict(id=theme_id(direction, meta["mode"], display, palette), tokens=tok, meta=meta,
                contrast=rows, ladder=ladder, gradient_565_steps_240px=bands,
                fails=[r for r in rows if not r["ok"]] + [l for l in ladder if not l["distinct"]])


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


def channel_tables(literal):
    """Each 8-bit channel's linear value, by the derivation's own expressions (srgb_to_lin(), apca()'s
    (v / 255) ** 2.4): the panel looks them up rather than run a soft-double pow per channel. @req UI-11"""
    def linear(channel):
        return channel / 12.92 if channel <= 0.04045 else exact_power((channel + 0.055) / 1.055, 2.4)
    gamma_linear = ",".join(literal(linear(value / 255)) for value in range(256))
    contrast_linear = ",".join(literal(exact_power(value / 255, 2.4)) for value in range(256))
    return ["static const double LUMILANG_SRGB_LIN[256] = {%s};" % gamma_linear,
            "static const double LUMILANG_APCA_LIN[256] = {%s};" % contrast_linear,
            "static const double LUMILANG_SRGB_ENC[255] = {%s};" % ",".join(map(literal, encode_thresholds())),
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


def header(out=None):
    """Emit lumilang/engine/theme/lumilang_theme_data.h - the same numbers, in C.

    The panel derives rather than carries a table, so what crosses into C is
    the direction constants and not the answers. A table would have been
    smaller; it would also have meant a seed the server never sent could not
    be honoured, which is the entire user-facing promise of the model.
    """
    d, n, s = DATA["directions"], DATA["night"], DATA["semantic"]
    L = []
    w = L.append

    def dbl(x):
        """A literal C will read as a double.

        `%.17g` of 68.0 is `68`, and `#define LUMILANG_NIGHT_HUE 68` is an int
        macro whose type depends on where it lands - the same class of defect
        as LUMILANG_PALETTES being `unsigned int` (24f08f4): fine on the host,
        fine here by promotion, and a trap the day somebody writes integer
        arithmetic with it. A generated declaration should be typed by its
        declaration and never by its literal.
        """
        t = "%.17g" % x
        return t if ("." in t or "e" in t or "E" in t) else t + ".0"

    def u32(h):
        return "((uint32_t)0x%su)" % h.lstrip("#")
    L.extend(HEADER_PREAMBLE)
    w("typedef struct { float bg, s1, s2, s3, outline, muted, fg, accent, acc_c, on_acc_c; } lumilang_ramp_t;")
    w("typedef struct { const char *id; float default_hue, tint, accent_c_lo, accent_c_hi;")
    w("                 const char *seed; lumilang_ramp_t dark, light; } lumilang_dir_t;")
    w("typedef struct { const char *name; float h, c, L_dark, L_light, L_night; } lumilang_sem_t;")
    w("")
    def ramp(r):
        return "{%s}" % ",".join(
            dbl(r[k]) for k in ("bg", "s1", "s2", "s3", "outline", "muted",
                                "fg", "accent", "acc_c", "on_acc_c"))
    w("static const lumilang_dir_t LUMILANG_DIRS[] = {")
    for k, v in d.items():
        w('  {"%s", %s, %s, %s, %s, "%s",' %
          (k, dbl(v["default_hue"]), dbl(v["tint"]), dbl(v["accent_c"][0]),
           dbl(v["accent_c"][1]), v["seed"]))
        w("   %s," % ramp(v["dark"]))
        w("   %s}," % ramp(v["light"]))
    w("};")
    w("#define LUMILANG_N_DIRS (sizeof(LUMILANG_DIRS) / sizeof(LUMILANG_DIRS[0]))")
    w("")
    L.extend(channel_tables(dbl))
    w("static const lumilang_ramp_t LUMILANG_NIGHT = %s;" % ramp(n["L"]))
    w("#define LUMILANG_NIGHT_HUE %s" % dbl(n["hue"]))
    w("#define LUMILANG_NIGHT_TINT %s" % dbl(n["tint"]))
    w("#define LUMILANG_NIGHT_PULL_MAX %s" % dbl(n["hue_pull_max"]))
    w("#define LUMILANG_NIGHT_PULL_FACTOR %s" % dbl(n["hue_pull_factor"]))
    w("#define LUMILANG_NIGHT_SEM_C %s" % dbl(n["semantic_chroma"]))
    w("#define LUMILANG_GREY_SEED_C %s" % dbl(DATA["grey_seed_chroma"]))
    w("#define LUMILANG_GREY_SEED_ACCENT_C %s" % dbl(DATA["grey_seed_accent_c"]))
    w("")
    w("static const lumilang_sem_t LUMILANG_SEM[] = {")
    for k, v in s.items():
        if k.startswith("_"):
            continue
        w('  {"%s", %s},' % (k, ",".join(
            dbl(x) for x in (v["h"], v["c"], v["L"]["dark"], v["L"]["light"],
                             v["L"]["night"]))))
    w("};")
    w("#define LUMILANG_N_SEM (sizeof(LUMILANG_SEM) / sizeof(LUMILANG_SEM[0]))")
    w("")
    w("/* The closed set. A name not here is not a token, and lumilang_token()")
    w(" * says so rather than guessing. Order is the lookup order and index 6")
    w(" * is `fg`, which is what an unknown name falls back to. */")
    w("static const char *const LUMILANG_TOKENS[] = {")
    for t in DATA["tokens"]:
        w('  "%s",' % t)
    w("};")
    w("#define LUMILANG_N_TOKENS (sizeof(LUMILANG_TOKENS) / sizeof(LUMILANG_TOKENS[0]))")
    w("")
    w("/* 4-bit grey and 1-bit: not derived, chosen. See theme.json. */")
    for pol in ("light", "dark"):
        w("static const uint8_t LUMILANG_GREY_%s[LUMILANG_N_TOKENS] = {%s};" %
          (pol.upper(), ",".join(str(DATA["grey"][pol][t]) for t in DATA["tokens"])))
    m = DATA["mono"]
    for pol in ("light", "dark"):
        bits = ["1" if t in m["ink_tokens"] else "0" for t in DATA["tokens"]]
        w("static const uint8_t LUMILANG_MONO_INK_%s[LUMILANG_N_TOKENS] = {%s};" %
          (pol.upper(), ",".join(bits)))
    w("#define LUMILANG_MONO_LIGHT_INK %s" % u32(m["light"]["ink"]))
    w("#define LUMILANG_MONO_LIGHT_PAPER %s" % u32(m["light"]["paper"]))
    w("#define LUMILANG_MONO_DARK_INK %s" % u32(m["dark"]["ink"]))
    w("#define LUMILANG_MONO_DARK_PAPER %s" % u32(m["dark"]["paper"]))
    w("")
    w("static const struct { const char *name; int n; uint32_t c[8]; } LUMILANG_PALETTES[] = {")
    for k, v in DATA["palettes"].items():
        if k.startswith("_"):
            continue
        w('  {"%s", %d, {%s}},' % (k, len(v), ",".join(u32(h) for h in v)))
    w("};")
    w("#define LUMILANG_N_PALETTES (sizeof(LUMILANG_PALETTES) / sizeof(LUMILANG_PALETTES[0]))")
    w("")
    w("/* The floors, as the DERIVATION reads them and not only the check.")
    w(" * A token is placed on the lattice by walking until the representable")
    w(" * value clears its floor, so the two implementations and the checker")
    w(" * all have to be reading one table - which is this one, generated from")
    w(" * lumilang/theme.json, with the `*` fallback already resolved per pair so")
    w(" * the panel carries no lookup logic of its own. */")
    w("typedef struct { uint8_t a, b; } lumilang_pair_t;")
    idx = {t: i for i, t in enumerate(DATA["tokens"])}
    w("static const lumilang_pair_t LUMILANG_PAIRS[] = {%s};" %
      ",".join("{%d,%d}" % (idx[a_], idx[b_]) for a_, b_ in DATA["pairs"]))
    w("#define LUMILANG_N_PAIRS (sizeof(LUMILANG_PAIRS) / sizeof(LUMILANG_PAIRS[0]))")
    w("")
    w("typedef struct { const char *id; uint8_t lc[LUMILANG_N_PAIRS];")
    w("                 float wc[LUMILANG_N_PAIRS]; } lumilang_floors_t;")
    w("static const lumilang_floors_t LUMILANG_FLOORS[] = {")
    classes = ("colour", "night", "grey", "mono", "palette")
    for cls in classes:
        fl = DATA["floors"][cls]
        res = [fl.get("%s/%s" % (a_, b_), fl.get("*", (30, 3.0)))
               for a_, b_ in DATA["pairs"]]
        w('  {"%s", {%s},' % (cls, ",".join(str(int(r[0])) for r in res)))
        w("   {%s}}," % ",".join(dbl(float(r[1])) for r in res))
    w("};")
    for i, cls in enumerate(classes):
        w("#define LUMILANG_FLOOR_%s %d" % (cls.upper(), i))
    w("")
    w("/* The walk. Fixed step, fixed count, no tolerance and no convergence")
    w(" * test, so this file and lumilang/theme.py take the same path. */")
    w("#define LUMILANG_LATTICE_STEP %s" % dbl(DATA["lattice"]["step_L"]))
    w("#define LUMILANG_LATTICE_MAX_STEPS %d" % int(DATA["lattice"]["max_steps"]))
    w("#define LUMILANG_LADDER_DL %s" % dbl(DATA["ladder"]["colour_dL"]))
    w("#define LUMILANG_LADDER_GREY_DL %s" % dbl(DATA["ladder"]["grey_dL"]))
    text = "\n".join(L) + "\n"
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
    print(f"    gradient bg->surface_3 over 240 px: "
          f"{g['gradient_565_steps_240px']} distinct colours")


def cmd_tokens(a):
    g = graded(a.direction, a.seed, a.mode, a.display, a.palette)
    _print_theme(g)
    return 1 if g["fails"] else 0


def cmd_check(a):
    seeds = a.seed or [""]
    bad = 0
    for direction in DATA["directions"]:
        for display in DISPLAYS:
            for mode in MODES:
                if effective_mode(mode, display) != mode:
                    continue
                for s in seeds:
                    g = graded(direction, s, mode, display, a.palette)
                    f = g["fails"]
                    bad += len(f)
                    tag = f"{g['id']:<28} seed={g['meta']['seed'] or 'default':<8}"
                    if f:
                        print(f"FAIL {tag} {[x.get('pair') or x.get('step') for x in f]}")
                        for x in f:
                            print(f"       {x}")
                    else:
                        lad = " ".join(str(l.get("dL") if l.get("dL") is not None else l["lc"])
                                       for l in g["ladder"])
                        tight = min((r for r in g["contrast"] if r["floor_lc"] > 0),
                                    key=lambda r: abs(r["lc"]) - r["floor_lc"])
                        print(f"ok   {tag} tightest {tight['pair']} Lc {tight['lc']} "
                              f"(floor {tight['floor_lc']})  ladder {lad}  "
                              f"bands {g['gradient_565_steps_240px']}")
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
