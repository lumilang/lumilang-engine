#!/usr/bin/env python3
# @req UI-11
"""
The token model: one seed becomes sixteen colours, three times over.

A document never names a colour. It names `fg`, `surface2`, `danger` - and the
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
import json
import math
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


def lin_to_srgb(c):
    return 12.92 * c if c <= 0.0031308 else 1.055 * c ** (1 / 2.4) - 0.055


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
    return tuple(round(min(1, max(0, lin_to_srgb(v))) * 255) for v in (r, g, bl))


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


# --------------------------------------------------------------- derivation --

def _colour_tokens(direction, seed_hex, mode):
    d = DATA["directions"][direction]
    Ls, Cs, hs = rgb_to_oklch(unhex(seed_hex))
    grey_seed = Cs < DATA["grey_seed_chroma"]
    hue = d["default_hue"] if grey_seed else hs
    lo, hi = d["accent_c"]
    accC = DATA["grey_seed_accent_c"] if grey_seed else min(max(Cs, lo), hi)
    t = {}
    if mode == "night":
        n = DATA["night"]
        r, nh, tint = n["L"], n["hue"], n["tint"]
        pull = ((hue - nh + 540) % 360) - 180
        m = n["hue_pull_max"]
        ah = (nh + max(-m, min(m, pull)) * n["hue_pull_factor"]) % 360
        def neutral(L, k=1.0):
            return oklch_to_rgb(L, tint * k, nh)
        t["fg"] = oklch_to_rgb(r["fg"], 0.045, 75.0)
        t["accent"] = oklch_to_rgb(r["accent"], 0.09, ah)
        t["accent_container"] = oklch_to_rgb(r["acc_c"], 0.05, ah)
        t["on_accent_container"] = oklch_to_rgb(r["on_acc_c"], 0.06, ah)
        muted_k, sem_c = 2.2, DATA["night"]["semantic_chroma"]
    else:
        r, tint = d[mode], d["tint"]
        def neutral(L, k=1.0):
            return oklch_to_rgb(L, tint * k, hue)
        t["fg"] = neutral(r["fg"], 0.6)
        t["accent"] = oklch_to_rgb(r["accent"], accC, hue)
        t["accent_container"] = oklch_to_rgb(r["acc_c"], accC * 0.5, hue)
        t["on_accent_container"] = oklch_to_rgb(r["on_acc_c"], accC * 0.6, hue)
        muted_k, sem_c = 2.0, 1.0
    t["bg"] = neutral(r["bg"])
    t["surface1"] = neutral(r["s1"])
    t["surface2"] = neutral(r["s2"])
    t["surface3"] = neutral(r["s3"])
    t["outline"] = neutral(r["outline"], 1.6)
    t["muted"] = neutral(r["muted"], muted_k)
    # on_accent is whichever of near-black and near-white reads better on the
    # accent. Deciding it rather than fixing it is what keeps a yellow seed
    # legible: a fixed white would be unreadable on it and a fixed black
    # unreadable on a navy one.
    nh_ = DATA["night"]["hue"] if mode == "night" else hue
    nt = DATA["night"]["tint"] if mode == "night" else d["tint"]
    cand = [oklch_to_rgb(0.16, nt, nh_), oklch_to_rgb(0.985, nt * 0.5, nh_)]
    t["on_accent"] = max(cand, key=lambda c: abs(apca(c, t["accent"])))
    for k, s in DATA["semantic"].items():
        if k.startswith("_"):
            continue
        t[k] = oklch_to_rgb(s["L"][mode], s["c"] * sem_c, s["h"])
    return t, dict(hue=round(hue), accent_chroma=round(accC, 3), grey_seed=grey_seed)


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
    """
    pal = [unhex(h) for h in DATA["palettes"][palette]]
    paper = max(pal, key=lambda c: rgb_to_oklch(c)[0])
    ink = min(pal, key=lambda c: rgb_to_oklch(c)[0])
    base, meta = _colour_tokens(direction, seed_hex, "light")
    marks = [c for c in pal if c != paper]
    danger_ink = snap_palette(base["danger"], marks)
    free = [c for c in marks if c != danger_ink] or [ink]
    t = {k: paper for k in ("bg", "surface1", "surface2", "surface3")}
    t.update({k: ink for k in ("outline", "muted", "fg")})
    t["danger"] = danger_ink
    for k in ("accent", "ok", "warn", "heat", "cool"):
        t[k] = snap_palette(base[k], free)
    t["on_accent"] = max((paper, ink), key=lambda c: abs(apca(c, t["accent"])))
    # A container is the accent itself: a tinted fill needs a tone between
    # paper and ink and there isn't one, so an "on" tile is drawn in the ink.
    t["accent_container"] = t["accent"]
    t["on_accent_container"] = t["on_accent"]
    meta = dict(meta)
    meta.update(hue=meta["hue"], accent_chroma=0.0)
    return t, meta


def derive(direction, seed_hex="", mode="dark", display="colour", palette="bwr"):
    """The sixteen tokens, snapped to what the panel can show.

    `mode` is dark/light/night and `display` is what the glass is. They are not
    the same axis and collapsing them is the mistake this signature exists to
    prevent: night on an e-paper panel is meaningless (there is no light to
    turn down, only a front light), and a 1-bit panel has no dark theme, it has
    a polarity. So a display class that cannot express a mode says so here
    rather than rendering something that looks deliberate and is not.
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
        t, meta = _colour_tokens(direction, seed_hex, mode)
    snap = snapper(display, palette)
    tok = {k: snap(v) for k, v in t.items()}
    for a, real in DATA["aliases"].items():
        tok[a] = tok[real]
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


def theme_id(direction, mode, display="colour"):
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
    keys = ["bg", "surface1", "surface2", "surface3"]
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
        bands.add(snap(tuple(round(tok["bg"][k] + (tok["surface3"][k] - tok["bg"][k]) * f)
                             for k in range(3))))
    return rows, ladder, len(bands)


def graded(direction, seed="", mode="dark", display="colour", palette="bwr"):
    tok, meta = derive(direction, seed, mode, display, palette)
    rows, ladder, bands = check(tok, meta["mode"], display)
    return dict(id=theme_id(direction, meta["mode"], display), tokens=tok, meta=meta,
                contrast=rows, ladder=ladder, gradient_565_steps_240px=bands,
                fails=[r for r in rows if not r["ok"]] + [l for l in ladder if not l["distinct"]])


# --------------------------------------------------------------- generation --

def header(out=None):
    """Emit panel/main/theme/lumilang_theme_data.h - the same numbers, in C.

    The panel derives rather than carries a table, so what crosses into C is
    the direction constants and not the answers. A table would have been
    smaller; it would also have meant a seed the server never sent could not
    be honoured, which is the entire user-facing promise of the model.
    """
    d, n, s = DATA["directions"], DATA["night"], DATA["semantic"]
    L = []
    w = L.append
    w("/* GENERATED by lumilang/theme.py header - do not edit.")
    w(" * The numbers behind the token model, from lumilang/theme.json. The")
    w(" * derivation that uses them is in lumilang_theme.c, and lumilang/theme.py is")
    w(" * the same derivation on a host; lumilang/test_theme.py holds them to the")
    w(" * same answer. Regenerate with:  python3 lumilang/theme.py header  */")
    w("#pragma once")
    w("")
    w("typedef struct { double bg, s1, s2, s3, outline, muted, fg, accent, acc_c, on_acc_c; } lumilang_ramp_t;")
    w("typedef struct { const char *id; double default_hue, tint, accent_c_lo, accent_c_hi;")
    w("                 const char *seed; lumilang_ramp_t dark, light; } lumilang_dir_t;")
    w("typedef struct { const char *name; double h, c, L_dark, L_light, L_night; } lumilang_sem_t;")
    w("")
    def ramp(r):
        return ("{%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g,%.17g}" %
                (r["bg"], r["s1"], r["s2"], r["s3"], r["outline"], r["muted"],
                 r["fg"], r["accent"], r["acc_c"], r["on_acc_c"]))
    w("static const lumilang_dir_t LUMILANG_DIRS[] = {")
    for k, v in d.items():
        w('  {"%s", %.17g, %.17g, %.17g, %.17g, "%s",' %
          (k, v["default_hue"], v["tint"], v["accent_c"][0], v["accent_c"][1], v["seed"]))
        w("   %s," % ramp(v["dark"]))
        w("   %s}," % ramp(v["light"]))
    w("};")
    w("#define LUMILANG_N_DIRS (sizeof(LUMILANG_DIRS) / sizeof(LUMILANG_DIRS[0]))")
    w("")
    w("static const lumilang_ramp_t LUMILANG_NIGHT = %s;" % ramp(n["L"]))
    w("#define LUMILANG_NIGHT_HUE %.17g" % n["hue"])
    w("#define LUMILANG_NIGHT_TINT %.17g" % n["tint"])
    w("#define LUMILANG_NIGHT_PULL_MAX %.17g" % n["hue_pull_max"])
    w("#define LUMILANG_NIGHT_PULL_FACTOR %.17g" % n["hue_pull_factor"])
    w("#define LUMILANG_NIGHT_SEM_C %.17g" % n["semantic_chroma"])
    w("#define LUMILANG_GREY_SEED_C %.17g" % DATA["grey_seed_chroma"])
    w("#define LUMILANG_GREY_SEED_ACCENT_C %.17g" % DATA["grey_seed_accent_c"])
    w("")
    w("static const lumilang_sem_t LUMILANG_SEM[] = {")
    for k, v in s.items():
        if k.startswith("_"):
            continue
        w('  {"%s", %.17g, %.17g, %.17g, %.17g, %.17g},' %
          (k, v["h"], v["c"], v["L"]["dark"], v["L"]["light"], v["L"]["night"]))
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
    w("/* Aliases: a second name for a token that already exists. `surface` is")
    w(" * the pre-ladder name and is kept so documents written against it keep")
    w(" * rendering; the rest are what a device state is called in a document")
    w(" * that would rather say what it means than which colour it wants. */")
    w("static const struct { const char *from, *to; } LUMILANG_ALIASES[] = {")
    for a, b in DATA["aliases"].items():
        w('  {"%s", "%s"},' % (a, b))
    w("};")
    w("#define LUMILANG_N_ALIASES (sizeof(LUMILANG_ALIASES) / sizeof(LUMILANG_ALIASES[0]))")
    w("")
    w("/* 4-bit grey and 1-bit: not derived, chosen. See theme.json. */")
    for pol in ("light", "dark"):
        w("static const unsigned char LUMILANG_GREY_%s[LUMILANG_N_TOKENS] = {%s};" %
          (pol.upper(), ",".join(str(DATA["grey"][pol][t]) for t in DATA["tokens"])))
    m = DATA["mono"]
    for pol in ("light", "dark"):
        bits = ["1" if t in m["ink_tokens"] else "0" for t in DATA["tokens"]]
        w("static const unsigned char LUMILANG_MONO_INK_%s[LUMILANG_N_TOKENS] = {%s};" %
          (pol.upper(), ",".join(bits)))
    w('#define LUMILANG_MONO_LIGHT_INK 0x%sU' % m["light"]["ink"].lstrip("#"))
    w('#define LUMILANG_MONO_LIGHT_PAPER 0x%sU' % m["light"]["paper"].lstrip("#"))
    w('#define LUMILANG_MONO_DARK_INK 0x%sU' % m["dark"]["ink"].lstrip("#"))
    w('#define LUMILANG_MONO_DARK_PAPER 0x%sU' % m["dark"]["paper"].lstrip("#"))
    w("")
    w("static const struct { const char *name; int n; unsigned int c[8]; } LUMILANG_PALETTES[] = {")
    for k, v in DATA["palettes"].items():
        if k.startswith("_"):
            continue
        w('  {"%s", %d, {%s}},' % (k, len(v), ",".join("0x%sU" % h.lstrip("#") for h in v)))
    w("};")
    w("#define LUMILANG_N_PALETTES (sizeof(LUMILANG_PALETTES) / sizeof(LUMILANG_PALETTES[0]))")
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
    print(f"    gradient bg->surface3 over 240 px: "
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
                   default=str(HERE.parent / "panel" / "main" / "theme" / "lumilang_theme_data.h"))
    s.set_defaults(fn=lambda a: header(a.out))

    s = sub.add_parser("json", help="every theme as JSON, for a server")
    s.add_argument("out", nargs="?")
    common(s)
    s.set_defaults(fn=cmd_json)

    a = ap.parse_args(argv)
    return a.fn(a)


if __name__ == "__main__":
    sys.exit(main())
