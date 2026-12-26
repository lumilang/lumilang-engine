#!/usr/bin/env python3
"""Generate parking_hud.lumi.json - a garage parking aid as a wireframe docking scope: a tunnel of frames
rushing past, a port that grows as the car closes and brackets that meet round it; the port then lights as a
green NICE sign, turns to a red STOP too far in, and to BACK with running chevrons beyond that.

One state key: d, the distance to the mark in cm, below 0 past it. While it has no value the glass shows three
dashes and no sign, so a silent sensor never says that the car stands well.

Every group fills the glass and reads its own size, so one document lays itself out on every panel. The scope
is drawn in units of 1 / 100 of its own height from its centre ("u": x right, y down). A glass wider than high has
the figures and a phrase in a column at the left and the scope beside it, as high as the glass; any other glass has
large figures on top and the scope below them.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import tidy  # noqa: E402
from _parking import parking  # noqa: E402

# ---------------------------------------------------------------- the zones, in cm to the mark
SLOW, NEAR, STOP, BACK = 50, 5, -5, -10   # yellow from 50, green from 5, NICE from 0, STOP from -5, BACK from -10
STATES = {"far": 150, "slow": 30, "near": 5, "nice": 0, "stop": -5, "back": -10}
DEFAULT = "nice"

# ---------------------------------------------------------------- geometry (u)
WT, HT, CH = 106, 62, 14   # tunnel half width, half height and chamfer at scale 1
F = 60            # a thing D cm ahead is drawn at scale F / (D + F)
LANE = 30         # half width of the lane painted on the tunnel floor
R = 28            # port: octagon apothem at the mark
B = 31.5          # bracket ring: octagon apothem at the mark
T = math.tan(math.radians(22.5))
STUB = 8.5        # the two stubs of a bracket
CLOSE_CM, CLOSE_U = 40, 43   # the brackets close over the last 40 cm, travelling 43 u each (less in a narrow view), and meet at the mark
PORT_CM = 150     # the port's own perspective: ahead of the tunnel's, so it is large while the brackets close
CLEAR = 8.5       # from the port's line to a bracket's: the bracket's core stays off the port's glow

TO_GO = "max(d, 0)"
KNOWN = "has(d)"
COLUMN = 33       # a wide glass: the figures' column, in percent of its width


def by_shape(wide, square, tall):
    return f"w > h ? {wide} : w < h ? {tall} : {square}"


# Names bound once per update; one cannot read another, so each is written out.
LAYOUT = {
    "ux": by_shape("h / w", "0.675", "0.44 * h / w"),      # percent of the width per u
    "uy": by_shape("1", "0.675", "0.44"),                  # percent of the height per u: the scope's share of it
    "cx": by_shape(50 + COLUMN / 2, 50, 50),               # the scope's centre
    "cy": by_shape("50", "65.4", "62"),
}
CENTRE = tuple(LAYOUT)
LAYOUT |= {
    "out": f"min({CLOSE_U}, (" + by_shape(f"{(100 - COLUMN) / 2} * w / h", "50 / 0.675", "50 / 0.44 * w / h") + ") - 31)",   # the brackets' travel: they stay beside the column
    "reach": "w > h ? 0.82 : 1",                           # of the light: less on a wide glass, where every u has most pixels
}
ZONE = [f"(d <= {limit})" for limit in (SLOW, NEAR, 0, STOP, BACK)]   # one flag for each zone the car has reached
FOLLOW = {
    "e": TO_GO,
    "size": f"clamp(13800 / ({TO_GO} + {F}), 66, 146)",
    "p": f"{F} / ({TO_GO} + {F})",
    "pp": f"{PORT_CM} / ({TO_GO} + {PORT_CM})",
    "q": f"clamp({TO_GO} / {CLOSE_CM}, 0, 1)",
}
FADE = {   # 0 or 1 by zone, eased, so a colour crosses over instead of jumping
    "zone": " + ".join(ZONE[:2]), "mood": " + ".join(ZONE),      # 0 far, 1 slow, 2 near, and 3 nice, 4 stop, 5 back
    "nice": "d <= 0 ? 1 : 0", "stop": f"d <= {STOP} ? 1 : 0", "back": f"d <= {BACK} ? 1 : 0",
}
FADE_MS = 260
AT_ONCE = {"stop"}   # a stop signal is red from its first frame


def tight(e):
    return e.replace(" ", "")


def names(*keys):
    out = {}
    for key in keys:
        if key in LAYOUT:
            out[key] = "{" + tight(LAYOUT[key]) + "}"
        elif key in AT_ONCE:
            out[key] = "{" + tight(FADE[key]) + "}"
        elif key in FOLLOW:
            out[key] = {"expr": tight(FOLLOW[key]), "ease": "follow"}
        else:
            out[key] = {"expr": tight(FADE[key]), "ease": {"timing-function": "ease-out", "duration": FADE_MS}}
    return out


def num(v):
    v = round(v + 0.0, 2)
    return str(int(v)) if v == int(v) else str(v)


def u(v):
    return num(v) if isinstance(v, (int, float)) else f"({v})"


def point(p):
    """A point in u as percent of the glass."""
    x, y = p
    return {"x": "{" + tight("cx" if x == 0 else f"cx + {u(x)} * ux") + "}", "y": "{" + tight("cy" if y == 0 else f"cy + {u(y)} * uy") + "}"}


def line(pts, cls, hidden=None, repeat=None, kind="line"):
    n = {"type": kind, "class": cls}
    if hidden:
        n["hidden"] = "{" + tight(hidden) + "}"
    n["points"] = [point(p) for p in pts]
    # inside `points` a bare i is the point's own index, so the repeat names its index k
    return {"type": "repeat", "count": repeat, "as": "k", "children": [n]} if repeat else n


def trace(pts, stem, layers="gmc", **more):
    """A phosphor stroke: wide faint, medium, core."""
    return [line(pts, f"{stem}_{layer}", **more) for layer in layers]


def octagon(a, scale=None, close=True):
    def m(k):
        return a * k if scale is None else f"{num(a * k)} * {scale}"
    pts = [(m(-T), m(-1)), (m(T), m(-1)), (m(1), m(-T)), (m(1), m(T)), (m(T), m(1)), (m(-T), m(1)), (m(-1), m(T)), (m(-1), m(-T))]
    return pts + pts[:1] if close else pts


S = f"max(1, {num(R * 1.0 / B)} * pp + {num(CLEAR / B)})"   # the brackets' scale, never closer to the port than CLEAR


# ---------------------------------------------------------------- the stroke alphabet
# On a 4 x 6 grid, bends cut at 45 degrees like the port's corners.
GLYPH = {
    "N": [[(0, 6), (0, 0), (4, 6), (4, 0)]],
    "I": [[(1, 0), (3, 0)], [(2, 0), (2, 6)], [(1, 6), (3, 6)]],
    "E": [[(4, 0), (0, 0), (0, 6), (4, 6)], [(0, 3), (3.3, 3)]],
    "S": [[(4, .9), (3.1, 0), (.9, 0), (0, .9), (0, 2.1), (.9, 3), (3.1, 3), (4, 3.9), (4, 5.1), (3.1, 6), (.9, 6), (0, 5.1)]],
    "T": [[(0, 0), (4, 0)], [(2, 0), (2, 6)]],
    "O": [[(.9, 0), (3.1, 0), (4, .9), (4, 5.1), (3.1, 6), (.9, 6), (0, 5.1), (0, .9), (.9, 0)]],
    "P": [[(0, 6), (0, 0), (3.1, 0), (4, .9), (4, 2.4), (3.1, 3.3), (0, 3.3)]],
    "B": [[(0, 3), (2.9, 3), (3.7, 2.2), (3.7, .8), (2.9, 0), (0, 0), (0, 6), (3.1, 6), (4, 5.1), (4, 3.9), (3.1, 3)]],
    "A": [[(0, 6), (0, 1.7), (1.7, 0), (2.3, 0), (4, 1.7), (4, 6)], [(0, 3.7), (4, 3.7)]],
    "C": [[(4, .9), (3.1, 0), (.9, 0), (0, .9), (0, 5.1), (.9, 6), (3.1, 6), (4, 5.1)]],
    "K": [[(0, 0), (0, 6)], [(4, 0), (1, 3), (4, 6)], [(0, 3), (1, 3)]],
}
DIGIT = [
    [(.9, 0), (3.1, 0), (4, .9), (4, 5.1), (3.1, 6), (.9, 6), (0, 5.1), (0, .9), (.9, 0)],
    [(1.3, 1.3), (2.6, 0), (2.6, 6)],
    [(0, .9), (.9, 0), (3.1, 0), (4, .9), (4, 2.2), (3.1, 3.1), (.9, 3.1), (0, 4), (0, 6), (4, 6)],
    [(0, .9), (.9, 0), (3.1, 0), (4, .9), (4, 2.1), (3.1, 3), (1.5, 3), (3.1, 3), (4, 3.9), (4, 5.1), (3.1, 6), (.9, 6), (0, 5.1)],
    [(3.1, 6), (3.1, 0), (2.7, 0), (0, 3.7), (0, 4.3), (4, 4.3)],
    [(4, 0), (0, 0), (0, 2.8), (3.1, 2.8), (4, 3.7), (4, 5.1), (3.1, 6), (.9, 6), (0, 5.1)],
    [(4, .9), (3.1, 0), (.9, 0), (0, .9), (0, 5.1), (.9, 6), (3.1, 6), (4, 5.1), (4, 3.7), (3.1, 2.8), (0, 2.8)],
    [(0, 0), (4, 0), (4, .9), (1.7, 6)],
    [(.9, 3), (0, 2.1), (0, .9), (.9, 0), (3.1, 0), (4, .9), (4, 2.1), (3.1, 3), (.9, 3), (0, 3.9), (0, 5.1), (.9, 6), (3.1, 6), (4, 5.1), (4, 3.9), (3.1, 3)],
    [(0, 5.1), (.9, 6), (3.1, 6), (4, 5.1), (4, .9), (3.1, 0), (.9, 0), (0, .9), (0, 2.3), (.9, 3.2), (4, 3.2)],
]


def word(text, stem, hidden, cy=0.0, h=17.0, w=9.7, gap=3.0):
    x0 = -(len(text) * w + (len(text) - 1) * gap) / 2
    return [line([(x0 + n * (w + gap) + x * w / 4, cy - h / 2 + y * h / 6) for x, y in stroke], f"{stem}_{layer}", hidden=hidden)
            for layer in "gc"      # all the glow first, so no letter's glow dims its neighbour's core
            for n, letter in enumerate(text) for stroke in GLYPH[letter]]


# ---------------------------------------------------------------- the scene, back to front
def tunnel():
    out = []
    # the end wall (k = 0) and a frame every 50 cm; a frame wider than the scope runs along its edge
    ahead, den = "e - 50 * k", f"(e - 50 * k + {F})"

    def corner(kx, ky):
        return f"{num(kx * F)} / {den}", f"clamp({num(ky * F)} / {den}, -50, 50)"
    frame = [corner(-(WT - CH), -HT), corner(WT - CH, -HT), corner(WT, -(HT - CH)), corner(WT, HT - CH),
             corner(WT - CH, HT), corner(-(WT - CH), HT), corner(-WT, HT - CH), corner(-WT, -(HT - CH)), corner(-(WT - CH), -HT)]
    out.append(line(frame, "{" + tight(f"{ahead} < 60 ? 'fn' : {ahead} < 160 ? 'fm' : 'ff'") + "}", hidden=f"{ahead} < 0", repeat=8))
    # four rails through the chamfers and the two edges of the lane
    for sx in (-1, 1):
        for sy in (-1, 1):
            kx, ky = sx * (WT - CH / 2), sy * (HT - CH / 2)
            k = 50 / abs(ky)
            out.append(line([(f"{num(kx)} * min(p, {num(k)})", f"{num(ky)} * min(p, {num(k)})"), (kx * k, ky * k)], "ff"))
    for sx in (-1, 1):
        out.append(line([(f"{num(sx * LANE)} * min(p, {num(50 / HT)})", f"min({HT} * p, 50)"), (sx * LANE * 50 / HT, 50)], "fm"))
    # chevrons on the floor far out; cross bars that bunch up towards the mark (bar k lies 12 + 10 k + k * k cm before it)
    tip, wing = "(e - 50 * k - 38)", "(e - 50 * k - 62)"
    chevron = [(f"{num(-LANE * F)} / {wing}", f"min({num(HT * F)} / {wing}, 50)"), (0, f"min({num(HT * F)} / {tip}, 50)"),
               (f"{num(LANE * F)} / {wing}", f"min({num(HT * F)} / {wing}, 50)")]
    away = "e - 50 * k - 62"
    out.append(line(chevron, "mk_g", hidden=f"{away} < 60 || {away} >= 170", repeat=6))
    out.append(line(chevron, "{" + tight(f"{away} < 170 ? 'mk_c' : 'mk_f'") + "}", hidden=f"{away} < 60", repeat=6))
    d_ = "(e + 48 - 10 * k - k * k)"
    bar = [(f"{num(-LANE * F)} / {d_}", f"min({num(HT * F)} / {d_}, 50)"), (f"{num(LANE * F)} / {d_}", f"min({num(HT * F)} / {d_}, 50)")]
    away = "e - 12 - 10 * k - k * k"
    out.append(line(bar, "mk_g", hidden=f"{away} < 0 || {away} >= 90", repeat=5))
    out.append(line(bar, "{" + tight(f"{away} < 90 ? 'mk_c' : 'mk_f'") + "}", hidden=f"{away} < 0", repeat=5))
    mark = [(f"{-LANE} * p", f"min({HT} * p, 50)"), (f"{LANE} * p", f"min({HT} * p, 50)")]
    out += [line(mark, "mk_g", hidden="e > 12"), line(mark, "{e>12?'mk_f':'mk_c'}")]
    return out


def port():
    # the four brackets close with the distance (k picks the quadrant)
    bt = B * T
    sx, sy = "(2 * (k % 2) - 1)", "(2 * floor(k / 2) - 1)"

    def at(x, y):
        return f"{sx} * ({num(x - (bt - STUB))} * {S} + q * out)", f"{sy} * {num(y)} * {S}"   # met at q = 0
    out = trace([at(bt - STUB, B), at(bt, B), at(B, bt), at(B, bt - STUB)], "bk", repeat=4)
    out.append(line(octagon(R * 0.8, "pp"), "pt_i"))
    out += trace(octagon(R, "pp"), "pt")
    arm = num(R * 0.22)
    out += [line([(f"-{arm} * pp", 0), (f"{arm} * pp", 0)], "pt_c"), line([(0, f"-{arm} * pp"), (0, f"{arm} * pp")], "pt_c")]
    return out


CHEVRONS = [[(-8, y0), (0, y0 + 4.3), (8, y0)] for y0 in (7.9, 12.9, 17.9)]   # three, pointing down
RUN = "floor(g.uptime % 800 / 200)"   # the chevron that is lit
LIT, OUT = f"d > 0 || d <= {BACK}", f"d > {BACK}"   # `hidden` of the lit sign and of BACK
GONE = "d > 0 || nice == 1"


def ring(cls, hidden, latched=False):
    """The brackets where they met, with the bars that latch them."""
    bt, g = B * T, B * T - STUB - 1.3
    out = [line([(sx * (bt - STUB), sy * B), (sx * bt, sy * B), (sx * B, sy * bt), (sx * B, sy * (bt - STUB))], cls, hidden)
           for sx in (-1, 1) for sy in (-1, 1)]
    if latched:
        out += [line([a, b], cls, hidden) for a, b in (((-g, -B), (g, -B)), ((-g, B), (g, B)), ((-B, -g), (-B, g)), ((B, -g), (B, g)))]
    return out


def sign():
    """NICE and STOP are one lit octagon in its ring: the colour crosses over and the word changes. For BACK its light
    goes out, the latches open and the outline draws in from the ring to the port."""
    left = [line([(-80, y), (80, y)], "bye_fn", GONE) for y in (-50, 50)] + [line([(-LANE, 50), (LANE, 50)], "bye_mk", GONE)]   # the tunnel's mouth goes out softly
    lit = [*left, line(octagon(R, close=False), "field", LIT, kind="polygon"), line(octagon(R - 4.5, close=False), "field_hot", LIT, kind="polygon"),
           line(octagon(B), "rg_g", LIT), line(octagon(B), "rg_m", LIT), *ring("rg_c", LIT, latched=True),
           *word("NICE", "lt", f"d > 0 || d <= {STOP}"), *word("STOP", "lt", f"d > {STOP} || d <= {BACK}")]
    out = [line(octagon(R, close=False), "ember", OUT, kind="polygon"), *ring("bd_c", OUT), *trace(octagon(R, "(1.125 - 0.125 * back)"), "ov", hidden=OUT),
           *[line(pts, "ov_dim", OUT) for pts in CHEVRONS], *word("BACK", "lt", OUT, cy=-6.2, h=14.5, w=8.6, gap=2.8)]
    return lit + out


# ---------------------------------------------------------------- the figures and the words
DIGITS = 3
# the figures' grid in percent of the glass: left edge, step per grid column and row, step per figure
FIGURES = {
    "gx": "w > h ? 1.6 : 4.15",   # above 2 on a glass with the large figures
    "dy": "w > h ? 44 - 4.8 * w / h : 50 - 44.4 * w / h", "gy": "(w > h ? 1.6 : 3.42) * w / h",
    "v": "clamp(ceil(d), -99, 999)",   # whole cm, in the same zone as d
}
OFF = "!has(d)"


def figures():
    def cls(stem):
        return f"(gx>2?'{stem}_big':'{stem}')"
    def at(x, y):
        return {"x": "{(%s+6.12*k)*gx}" % num(x + 2.45), "y": "{dy+%s*gy}" % num(y)}
    out = []
    for n, glyph in enumerate(DIGIT):
        lit = cls("nd")
        out.append({"type": "repeat", "count": DIGITS, "as": "k", "children": [{
            "type": "line",
            "class": "{" + (f"k<2&&abs(v)<pow(10,2-k)?{cls('nz')}:{lit}" if n == 0 else lit) + "}",
            "hidden": "{" + tight(f"{OFF} || (k == 0 && v < 0) || wrap(floor(abs(v) / pow(10, 2 - k)), 10) != {n}") + "}",
            "points": [at(x, y) for x, y in glyph]}]})
    # the minus; without a reading a dash in every cell
    out.append({"type": "repeat", "count": DIGITS, "as": "k", "children": [{
        "type": "line", "class": "{" + tight(OFF) + "?" + cls("nz") + ":" + cls("nd") + "}", "hidden": "{" + tight("has(d) && (v >= 0 || k > 0)") + "}", "points": [at(.4, 3), at(3.6, 3)]}]})
    return out


PHRASES = [(f"d > {SLOW}", "KEEP", "COMING"), (f"d <= {SLOW} && d > {NEAR}", "SLOW", "DOWN"), (f"d <= {NEAR} && d > 0", "ALMOST", "THERE"),
           (f"d <= 0 && d > {STOP} && {KNOWN}", "WELL", "PARKED"), (f"d <= {STOP} && d > {BACK}", "STOP", "NOW"), (f"d <= {BACK}", "BACK", "UP"),
           (f"!{KNOWN}", "NO", "SIGNAL")]
TONES = ("far", "slow", "near", "near", "stop", "stop", "far")


def words():
    def label(text, cls, x, y, hidden=None):
        n = {"type": "label", "class": cls, "text": text, "at": {"x": x, "y": y}}
        if hidden:
            n["hidden"] = "{" + tight(hidden) + "}"
        return n

    mid = 17   # the column's middle
    # the tunnel ends at the column
    out = [{"type": "box", "class": "column", "at": {"x": COLUMN / 2, "y": 50}, "width": f"{COLUMN}%", "height": "100%", "hidden": "{sq==1||d<=0}"},
           {"type": "line", "class": "fm", "points": [[COLUMN, 0], [COLUMN, 100]], "hidden": "{sq==1||d<=0}"},
           label("CM", "{sq?'cm':'cap'}", "{sq?89.1:%d}" % mid, "{sq?50-23.7*r:59}"),
           label("RANGE", "cap", mid, 27, "sq==1 || d < 0"), label("OVER", "cap", mid, 27, "sq==1 || d >= 0")]
    for (shown, *phrase), tone in zip(PHRASES, TONES):
        out += [label(text, ["phr", f"tone_{tone}"], mid, y, f"sq==1 || !({shown})") for text, y in zip(phrase, (72, 80))]
    return out


# ---------------------------------------------------------------- paint
GLASS = "#030605"
BLUE, YELLOW, GREEN = "#4aabff", "#ffd439", "#34f59a"
RED, STOP_RED, WHITE = "#ff4a38", "#d62f22", "#fff4ef"


def approach(blue, yellow, green):
    return "{ramp(zone,0,%s,1,%s,2,%s)}" % (blue, yellow, green)


def over(green, red):
    return "{mix(%s,%s,stop)}" % (green, red)


def lit(dark, green, red):
    return "{mix(mix(%s,%s,nice),%s,stop)}" % (dark, green, red)


def stroke(color, px, compact=.6, small=.42):
    """`px` is the width on a 480x480 glass. A px width per size class follows the scope: a wide panel's u has 1.47 times
    the pixels of that glass, a small round one's 0.42 times."""
    def w(f):
        return max(1, math.floor(px * f + .5))
    return {"stroke-color": color, "stroke-width": w(compact),
            "when": {"round": {"stroke-width": w(small)}, "regular": {"stroke-width": px}, "wide": {"stroke-width": w(1.47)}}}


GLOW = approach(BLUE, YELLOW, GREEN)
DIM = approach("#2974b8", "#bd9a18", "#1c9a66")
CORE = approach("#d4e8fc", "#fff4c0", "#c8ffe0")
def see_through(color, px, opacity):
    return {**stroke(color, px), "opacity": opacity}


CLASSES = {
    "fn": stroke("#6c98be", 4), "fm": stroke("#4a6e8e", 4), "ff": stroke("#2a4356", 3),
    "bye_fn": stroke("{mix(#6c98be,%s,nice)}" % GLASS, 4), "bye_mk": stroke("{mix(#34f59a,%s,nice)}" % GLASS, 10),
    "mk_g": see_through(GLOW, 22, 20), "mk_c": stroke(GLOW, 10), "mk_f": stroke(DIM, 10),
    "pt_g": see_through(GLOW, 36, 14), "pt_m": see_through(GLOW, 22, 45), "pt_c": stroke(CORE, 12), "pt_i": stroke(DIM, 6),
    "bk_g": see_through(GLOW, 40, 14), "bk_m": see_through(GLOW, 24, 45), "bk_c": stroke(CORE, 14),
    "rg_g": see_through(over(GREEN, RED), 40, 15), "rg_m": see_through(over("#c0eed6", "#ff9a8a"), 24, 50), "rg_c": stroke("{mix(#c8ffe0,#fff4ef,nice)}", 14),
    "field": {"fill-color": lit("#0a2a1a", "#0a8248", "#b01f16")}, "field_hot": {"fill-color": lit("#0a2a1a", "#12a45c", STOP_RED)},
    "ember": {"fill-color": "{mix(#b01f16,#360b08,back)}"},
    "ov_g": see_through(RED, 40, 14), "ov_m": see_through(RED, 22, 50), "ov_c": stroke("{g.uptime%800<400?#fff4ef:#ffd5cd}", 12),
    "bd_c": stroke("#c23a2d", 6), "ov_dim": stroke("#a02a20", 10), "ov_hot": stroke(WHITE, 14),
    "lt_g": see_through(over("#c0eed6", "#ff9a8a"), 18, 35), "lt_c": stroke(WHITE, 10),
    "halo": {"background-color": "{ramp(mood,0,#071c30,1,#2a2608,2,#0a2a1a,3,#082c18,4,#54190f,5,#34120c)}", "fill-glow": 100},
    "nd": stroke("{mix(mix(#ecf4fc,#34f59a,nice),#d62f22,stop)}", 9), "nz": stroke("{mix(mix(#2a4356,#0c5a32,nice),#5a1712,stop)}", 8),
    "nd_big": stroke("{mix(mix(#ecf4fc,#34f59a,nice),#d62f22,stop)}", 28, .47, .36), "nz_big": stroke("{mix(mix(#2a4356,#0c5a32,nice),#5a1712,stop)}", 26, .47, .36),
    "cap": {"font": "caption", "color": "#93b9d8", "when": {"wide": {"font": "body"}}},
    "cm": {"font": "caption", "color": "#93b9d8", "when": {"regular": {"font": "title"}}},
    "column": {"background-color": GLASS},
    "phr": {"font": "label", "when": {"regular": {"font": "body"}, "wide": {"font": "title"}}},
    "tone_far": {"color": "#d8ecff"}, "tone_slow": {"color": "#fff5c4"}, "tone_near": {"color": "#c8ffe0"}, "tone_stop": {"color": "#ffd5cd"},
}


def light():
    """The one light, soft and wide, behind the port and the sign: it widens as the car comes near."""
    return [{"type": "box", "class": "halo", "at": {"x": "{cx}", "y": "{cy}"}, "width": "{size*reach*ux*1%}", "height": "{size*reach*uy*1%}", "hidden": "{!%s}" % KNOWN}]


def group(name, children, keys, hidden=None, **more):
    node = {"type": "shapes", "id": name, "at": [50, 50], "width": "100%", "height": "100%"}
    if hidden:
        node["hidden"] = "{" + tight(hidden) + "}"
    return {**node, "binding": {**names(*keys), **more}, "children": children}


def build_doc():
    running = [line(pts, "ov_hot", hidden=f"{RUN} != {k}") for k, pts in enumerate(CHEVRONS)]
    glass = {"type": "box", "id": "glass", "width": "fill", "height": "fill", "padding": 0, "background-color": GLASS,
             "border-radius": "2mm", "clip": True, "children": [
             {"type": "box", "id": "scope", "at": [50, 50], "width": "100%", "height": "100%", "padding": 0, "background-opacity": 0,
              "when": {"round": {"width": "78%", "height": "78%"}}, "children": [   # a round glass cuts the corners off
                 group("light", light(), (*CENTRE, "reach", "size", "mood")),
                 group("tunnel", tunnel(), (*CENTRE, "e", "p", "zone"), "d <= 0"),
                 group("port", port(), (*CENTRE, "pp", "q", "out", "zone"), "d <= 0"),
                 group("sign", sign(), (*CENTRE, "nice", "stop", "back"), f"d > {NEAR} || !{KNOWN}"),   # awake before the mark: a group just shown does not ease
                 group("alarm", running, CENTRE, f"d > {BACK}"),
                 group("words", words(), (), sq="{w>h?0:1}", r="{w/h}"),
                 group("figures", figures(), ("nice", "stop"), **{k: "{" + tight(v) + "}" for k, v in FIGURES.items()})]},
             {"type": "box", "id": "rim", "at": [50, 50], "width": "100%", "height": "100%", "background-opacity": 0,
                  "border-width": 1, "border-color": "outline", "border-radius": "2mm", "when": {"round": {"hidden": True}}}]}
    return tidy({
        "lumilang": 1, "id": "parking_hud", "_doc": "d is the distance to the mark in cm: above 0 still to go, below 0 past it.",
        "classes": CLASSES,
        "root": {"type": "col", "width": "fill", "height": "fill", "gap": 0, "padding": 4,
                 "when": {"regular": {"padding": 6}, "wide": {"padding": 8}}, "background-color": "bg", "children": [glass]}})


if __name__ == "__main__":
    sys.exit(parking(__file__, build_doc, zones=STATES, default=DEFAULT))
