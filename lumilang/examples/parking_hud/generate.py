#!/usr/bin/env python3
"""Generate parking_hud.lumi.json - a garage parking aid as a wireframe docking scope: a tunnel of frames
rushing past, a port that grows as the car closes and brackets that meet round it; the port then lights as a
green NICE sign, turns to a red STOP too far in, and to BACK with running chevrons beyond that.

One state key: d, the distance to the mark in cm, below 0 past it.

Every group fills the glass and reads its own size, so one document lays itself out on every panel. The scope
is S px high and drawn in units of S / 100 from its centre ("u": x right, y down). A glass wider than 1.15
times its height is `wide`: the scope is as high as the glass, the figures left of it and a phrase right of it.
Any other glass holds a square as wide as itself: large figures on top, the scope below them.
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
CLOSE_CM, CLOSE_U = 40, 43   # the brackets close over the last 40 cm, travelling 43 u each, and meet at the mark
PORT_CM = 150     # the port's own perspective: ahead of the tunnel's, so it is large while the brackets close
CLEAR = 8.5       # from the port's line to a bracket's: the bracket's core stays off the port's glow

WIDE = "w > h * 1.15"
SCOPE = 67.5      # the scope's height in percent of the square, its centre at SCOPE_Y
SCOPE_Y = 65.4
TO_GO = "max(d, 0)"


def by_shape(wide, square):
    return f"{WIDE} ? {wide} : {square}"


# Names bound once per update; one cannot read another, so each is written out.
LAYOUT = {
    "ux": by_shape("100 * h / w / 100", SCOPE / 100),             # percent of the width per u
    "uy": by_shape("1", f"{SCOPE / 100} * w / h"),                # percent of the height per u
    "reach": by_shape("0.8", "1"),                                # of the glow
    "cy": by_shape("50", f"50 + {round(SCOPE_Y - 50, 2)} * w / h"),
}
FOLLOW = {
    "e": TO_GO,
    "p": f"{F} / ({TO_GO} + {F})",
    "pp": f"{PORT_CM} / ({TO_GO} + {PORT_CM})",
    "q": f"clamp({TO_GO} / {CLOSE_CM}, 0, 1)",
    "s": f"max(1, ({R} * {PORT_CM} / ({TO_GO} + {PORT_CM}) + {CLEAR}) / {B})",
}
FADE = {   # 0 or 1 by zone, eased, so a colour crosses over instead of jumping
    "slow": f"d <= {SLOW} ? 1 : 0", "near": f"d <= {NEAR} ? 1 : 0", "nice": "d <= 0 ? 1 : 0",
    "stop": f"d <= {STOP} ? 1 : 0", "back": f"d <= {BACK} ? 1 : 0",
}
FADE_MS = 260


def tight(e):
    return e.replace(" ", "")


def names(*keys):
    out = {}
    for key in keys:
        if key in LAYOUT:
            out[key] = "{" + tight(LAYOUT[key]) + "}"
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
    return {"x": 50 if x == 0 else "{" + tight(f"50 + {u(x)} * ux") + "}", "y": "{" + tight("cy" if y == 0 else f"cy + {u(y)} * uy") + "}"}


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


def word(text, stem, hidden, cy=0.0, h=17.0, w=10.1, gap=2.5):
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
        return f"{sx} * ({num(x - (bt - STUB))} * s + q * {CLOSE_U})", f"{sy} * {num(y)} * s"   # met at q = 0
    out = trace([at(bt - STUB, B), at(bt, B), at(B, bt), at(B, bt - STUB)], "bk", repeat=4)
    out.append(line(octagon(R * 0.8, "pp"), "pt_i"))
    out += trace(octagon(R, "pp"), "pt")
    arm = num(R * 0.22)
    out += [line([(f"-{arm} * pp", 0), (f"{arm} * pp", 0)], "pt_c"), line([(0, f"-{arm} * pp"), (0, f"{arm} * pp")], "pt_c")]
    return out


CHEVRONS = [[(-8, y0), (0, y0 + 4.3), (8, y0)] for y0 in (7.9, 12.9, 17.9)]   # three, pointing down
RUN = "floor(g.uptime % 800 / 200)"   # the chevron that is lit
LIT, OUT = f"d > 0 || d <= {BACK}", f"d > {BACK}"   # `hidden` of the lit sign and of BACK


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
    lit = [line(octagon(R, close=False), "field", LIT, kind="polygon"), line(octagon(R - 4.5, close=False), "field_hot", LIT, kind="polygon"),
           line(octagon(B), "rg_g", LIT), line(octagon(B), "rg_m", LIT), *ring("rg_c", LIT, latched=True),
           *word("NICE", "lt", f"d > 0 || d <= {STOP}"), *word("STOP", "lt", f"d > {STOP} || d <= {BACK}")]
    out = [line(octagon(R, close=False), "ember", OUT, kind="polygon"), *trace(octagon(R, "(1.125 - 0.125 * back)"), "ov", hidden=OUT),
           *ring("bd_c", OUT), *[line(pts, "ov_dim", OUT) for pts in CHEVRONS], *word("BACK", "lt", OUT, cy=-6.2, h=14.5, w=9.1, gap=2.2)]
    return lit + out


# ---------------------------------------------------------------- the figures and the words
MAGNITUDE = "(d<0?min(abs(d),99):min(d,999))"   # past the mark the first cell is the minus
# the figures' grid in percent of the glass: left edge, step per grid column, per grid row and per figure
FIGURES = {
    "dx": by_shape("12 - 13.7 * h / w", "10.1"), "gx": by_shape("1.93 * h / w", "4.15"), "kx": by_shape("9.8 * h / w", "25.4"),
    "dy": by_shape("50 - 5.3", "50 - 44.4 * w / h"), "gy": by_shape("2.17", "3.42 * w / h"), "sq": f"{WIDE} ? 0 : 1",
}


def figures():
    def cls(stem):
        return f"(sq?'{stem}_big':'{stem}')"
    def at(x, y, k="*k"):
        return {"x": "{dx+%s*gx%s}" % (num(x), "+kx" + k if k else ""), "y": "{dy+%s*gy}" % num(y)}
    out = []
    for n, glyph in enumerate(DIGIT):
        lit = cls("nd")
        out.append({"type": "repeat", "count": 3, "as": "k", "children": [{
            "type": "line",
            "class": "{" + (f"k<2&&{MAGNITUDE}<pow(10,2-k)?{cls('nz')}:{lit}" if n == 0 else lit) + "}",
            "hidden": "{(k==0&&d<0)||wrap(floor(%s/pow(10,2-k)),10)!=%d}" % (MAGNITUDE, n),
            "points": [at(x, y) for x, y in glyph]}]})
    out.append({"type": "line", "class": "{" + cls("nd") + "}", "hidden": "{d>=0}", "points": [at(.4, 3, ""), at(3.6, 3, "")]})
    return out


PHRASES = [(f"d > {SLOW}", "KEEP", "COMING"), (f"d <= {SLOW} && d > 0", "SLOW", "DOWN"), (f"d <= 0 && d > {STOP}", "NICE", "PARK"),
           (f"d <= {STOP} && d > {BACK}", "STOP", "NOW"), (f"d <= {BACK}", "BACK", "UP")]


def words():
    def label(text, cls, x, y, hidden=None):
        n = {"type": "label", "class": cls, "text": text, "at": {"x": x, "y": y}}
        if hidden:
            n["hidden"] = "{" + tight(hidden) + "}"
        return n

    # plates keep the tunnel's lines off the text beside the scope; on the mark there are none
    plates = [{"type": "box", "class": "plate", "at": {"x": x, "y": 50}, "width": "{%s*tall*1%%}" % size, "height": "38%", "hidden": "{sq==1||d<=0}"}
              for x, size in ((12, 32), (88, 30))]
    out = plates + [label("CM", "{sq?'cm':'cap'}", "{sq?89.1:12}", "{sq?50-23.7*r:62}"), label("BAY 1", "cap", 88, 40, "sq==1"),
           label("RANGE", "cap", 12, 38, "sq==1 || d < 0"), label("OVER", "cap", 12, 38, "sq==1 || d >= 0")]
    for (shown, *phrase), tone in zip(PHRASES, ("far", "slow", "near", "stop", "stop")):
        out += [label(text, ["phr", f"tone_{tone}"], 88, y, f"sq==1 || !({shown})") for text, y in zip(phrase, (48, 56))]
    return out


# ---------------------------------------------------------------- paint
GLASS = "#030605"
BLUE, YELLOW, GREEN = "#4aabff", "#ffd439", "#34f59a"
RED, STOP_RED, WHITE = "#ff4a38", "#d62f22", "#fff4ef"


def approach(blue, yellow, green):
    return "{mix(mix(%s,%s,slow),%s,near)}" % (blue, yellow, green)


def over(green, red):
    return "{mix(%s,%s,stop)}" % (green, red)


def lit(dark, green, red):
    return "{mix(mix(%s,%s,nice),%s,stop)}" % (dark, green, red)


def stroke(color, compact, regular, wide, opacity=None):
    """Widths in px on small and middle glass, in mm (`wide`) on large glass, whose density differs most."""
    c = {"stroke-color": color, "stroke-width": compact, "when": {"regular": {"stroke-width": regular}, "wide": {"stroke-width": f"{wide}mm"}}}
    if opacity is not None:
        c["opacity"] = opacity
    return c


GLOW = approach(BLUE, YELLOW, GREEN)
DIM = approach("#2974b8", "#bd9a18", "#1c9a66")
CORE = approach("#d4e8fc", "#fff4c0", "#c8ffe0")
CLASSES = {
    "fn": stroke("#6c98be", 3, 5, .9), "fm": stroke("#4a6e8e", 2, 4, .7), "ff": stroke("#2a4356", 2, 3, .5),
    "mk_g": stroke(GLOW, 14, 22, 4.3, 20), "mk_c": stroke(GLOW, 6, 10, 2), "mk_f": stroke(DIM, 6, 10, 2),
    "pt_g": stroke(GLOW, 20, 36, 7, 14), "pt_m": stroke(GLOW, 12, 22, 4.2, 45), "pt_c": stroke(CORE, 7, 12, 2.3),
    "pt_i": stroke(DIM, 4, 6, 1.2),
    "bk_g": stroke(GLOW, 24, 40, 7.7, 14), "bk_m": stroke(GLOW, 14, 24, 4.7, 45), "bk_c": stroke(CORE, 8, 14, 2.7),
    "rg_g": stroke(over(GREEN, RED), 24, 40, 7.7, 15), "rg_m": stroke(over("#c0eed6", "#ff9a8a"), 14, 24, 4.7, 50), "rg_c": stroke("{mix(#c8ffe0,#fff4ef,nice)}", 8, 14, 2.7),
    "field": {"fill-color": lit("#0a2a1a", "#0a8248", "#b01f16")}, "field_hot": {"fill-color": lit("#0a2a1a", "#12a45c", STOP_RED)},
    "ember": {"fill-color": "{mix(#b01f16,#360b08,back)}"},
    "ov_g": stroke(RED, 24, 40, 7.7, 14), "ov_m": stroke(RED, 14, 22, 4.3, 50), "ov_c": stroke("{g.uptime%800<400?#fff4ef:#ffd5cd}", 8, 12, 2.4),
    "bd_c": stroke("#c23a2d", 4, 6, 1.2), "ov_dim": stroke("#a02a20", 6, 10, 2), "ov_hot": stroke(WHITE, 8, 14, 2.7),
    "lt_g": stroke(over("#c0eed6", "#ff9a8a"), 12, 18, 3.5, 35), "lt_c": stroke(WHITE, 7, 10, 2),
    **{f"halo_{k}": {"background-color": c, "fill-glow": 100}
       for k, c in (("approach", approach("#071c30", "#2a2608", "#0a2a1a")), ("sign", "{mix(mix(mix(#0a2a1a,#082c18,nice),#54190f,stop),#34120c,back)}"))},
    "nd": stroke("{mix(mix(#ecf4fc,#34f59a,nice),#d62f22,stop)}", 5, 8, 1.7), "nz": stroke("{mix(mix(#2a4356,#0c5a32,nice),#5a1712,stop)}", 4, 7, 1.5),
    "nd_big": stroke("{mix(mix(#ecf4fc,#34f59a,nice),#d62f22,stop)}", 10, 28, 3.6), "nz_big": stroke("{mix(mix(#2a4356,#0c5a32,nice),#5a1712,stop)}", 9, 26, 3.4),
    "cap": {"font": "caption", "color": "#93b9d8", "when": {"wide": {"font": "body"}}},
    "cm": {"font": "caption", "color": "#93b9d8", "when": {"regular": {"font": "title"}}},
    "plate": {"background-color": "#020504", "background-opacity": 80, "border-radius": "1.5mm"},
    "phr": {"font": "label", "when": {"regular": {"font": "body"}, "wide": {"font": "title"}}},
    "tone_far": {"color": "#d8ecff"}, "tone_slow": {"color": "#fff5c4"}, "tone_near": {"color": "#c8ffe0"}, "tone_stop": {"color": "#ffd5cd"},
}


def halo(cls, size="104", hidden=None):
    """The one glow, a soft light at the vanishing point, as big as the port is near."""
    n = {"type": "box", "class": cls, "at": {"x": 50, "y": "{cy}"}, "width": "{" + tight(size) + "*reach*ux*1%}", "height": "{" + tight(size) + "*reach*uy*1%}"}
    return {**n, "hidden": "{" + tight(hidden) + "}"} if hidden else n


def group(name, children, keys, hidden=None, **more):
    node = {"type": "shapes", "id": name, "at": [50, 50], "width": "100%", "height": "100%"}
    if hidden:
        node["hidden"] = "{" + tight(hidden) + "}"
    return {**node, "binding": {**names(*keys), **more}, "children": children}


def build_doc():
    layout = ("ux", "uy", "cy")
    text_names = {"sq": "{" + tight(FIGURES["sq"]) + "}"}
    running = [line(pts, "ov_hot", hidden=f"{RUN} != {k}") for k, pts in enumerate(CHEVRONS)]
    glass = {"type": "box", "id": "glass", "width": "fill", "height": "fill", "padding": 0, "background-color": GLASS,
             "border-radius": "2mm", "clip": True, "children": [
             {"type": "box", "id": "scope", "at": [50, 50], "width": "100%", "height": "100%", "padding": 0, "background-opacity": 0,
              "when": {"round": {"width": "78%", "height": "78%"}}, "children": [   # a round glass cuts the corners off
                 group("tunnel", [halo("halo_approach", f"clamp({F} / (e + {F}) * 146, 36, 101)"), *tunnel()], layout + ("reach", "e", "p", "slow", "near"), "d <= 0"),
                 group("port", port(), layout + ("pp", "q", "s", "slow", "near"), "d <= 0"),
                 group("sign", [halo("halo_sign", hidden="d > 0"), *sign()], layout + ("reach", "nice", "stop", "back"), f"d > {NEAR}"),   # awake before the mark: a group just shown does not ease
                 group("alarm", running, layout, f"d > {BACK}"),
                 group("words", words(), (), **text_names, r="{w/h}", tall="{h/w}"),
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
