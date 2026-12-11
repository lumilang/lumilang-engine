#!/usr/bin/env python3
"""Generate parking_hud.lumi.json - a garage parking aid as a phosphor docking
scope: a tunnel of frames rushing past, a port that grows as the car closes,
brackets that lock on the mark and an alarm past it.

Every shape is written in units of the glass's shorter side from its centre ("u"): x right, y down,
the glass is 100 u high. One state key: d, the distance to the stop line in cm.

Five shapes groups share that unit. `tunnel` is as wide as the glass and S px high, so 1 u is 1 % of
its height and `min(vh, vw)` percent of its width; `port`, `lock`, `over` and `alarm` are S x S px
squares, so there 1 u is 1 % on both axes and a point is two plain numbers. S is the glass height of
the board class.
"""
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import tidy  # noqa: E402
from _parking import parking  # noqa: E402

# ---------------------------------------------------------------- geometry constants (u)
F = 60            # perspective constant: a thing D cm ahead is drawn at scale F / (D + F)
WT, HT, CH = 106, 62, 14   # tunnel half width, half height and chamfer at scale 1
LANE = 30         # half width of the lane painted on the tunnel floor
R = 28            # port: octagon apothem at lock
B = 31.5          # bracket ring: octagon apothem at lock
T = math.tan(math.radians(22.5))
STUB = 8.5        # the two stubs of a bracket
TX, TY = 28, 11   # how far a bracket is parked from its lock position
S = {"compact": 232, "regular": 308, "wide": 464}   # glass height in px = 100 u
PAD = {"compact": 4, "regular": 6, "wide": 8}        # page margin round the glass

# names bound once per update in a shapes group, each eased towards its new value. A binding cannot
# read another binding, so each is written out from d.
E = "max(d - 15, 0)"
BIND = [
    ("e", E),                                         # cm still to go to the stop zone's edge
    ("p", f"60 / ({E} + 60)"),                        # the port's scale
    ("q", f"clamp((1 - 60 / ({E} + 60)) * 1.25, 0, 1)"),  # how far the brackets are from lock, 0..1
    ("pb", "1.22 + max(-15 - d, 0) * 0.0056"),        # the port's scale in over-travel (1.36 at -40: clear of the text)
]
USES = {"tunnel": ("e", "p", "q"), "port": ("p",), "lock": (), "over": ("pb",)}
SQUARE = ("port", "lock", "over", "alarm")
SHOWN = {"tunnel": "d<=15", "port": "d<=15", "lock": "d>15||d<-15", "over": "d>=-15"}   # each group's `hidden`

ZONE = "d > 100 ? '%s' : '%s'"            # inside the two approach groups: keep coming or slow down


def pick(choice):
    """A class picked by state, as the LumiLang value."""
    return "{" + choice + "}"


def zpick(g, a):
    return pick(ZONE % (g, a))


def num(v):
    v = round(v + 0.0, 2)
    return str(int(v)) if v == int(v) else str(v)


SHAPES = []   # every shape, back to front; "grp" says which shapes group draws it
GROUP = ["tunnel"]


def add(kind, pts=None, cls=None, hidden=None, repeat=None):
    SHAPES.append({"kind": kind, "pts": pts, "cls": cls, "hidden": hidden, "repeat": repeat, "grp": GROUP[0]})


def trace(pts, base, hidden=None, repeat=None, layers="gmc"):
    """A phosphor stroke: wide faint, medium, core. `base` is a class stem or a function of the layer."""
    for layer in layers:
        cls = base(layer) if callable(base) else f"{base}_{layer}"
        add("line", pts, cls, hidden, repeat)


def octagon(a, var=None, close=True):
    """Octagon of apothem a, flat on top; with `var` each coordinate is `a * var`."""
    def m(k):
        return a * k if var is None else f"{num(a * k)} * {var}"
    pts = [(m(-T), m(-1)), (m(T), m(-1)), (m(1), m(-T)), (m(1), m(T)),
           (m(T), m(1)), (m(-T), m(1)), (m(-1), m(T)), (m(-1), m(-T))]
    return pts + pts[:1] if close else pts


# ---------------------------------------------------------------- the stroke alphabet
# On a 4 x 6 grid, bends cut at 45 degrees like the port's corners; the O is the octagon again.
GLYPH = {
    "S": [[(4, .9), (3.1, 0), (.9, 0), (0, .9), (0, 2.1), (.9, 3), (3.1, 3), (4, 3.9), (4, 5.1), (3.1, 6), (.9, 6), (0, 5.1)]],
    "T": [[(0, 0), (4, 0)], [(2, 0), (2, 6)]],
    "O": [[(.9, 0), (3.1, 0), (4, .9), (4, 5.1), (3.1, 6), (.9, 6), (0, 5.1), (0, .9), (.9, 0)]],
    "P": [[(0, 6), (0, 0), (3.1, 0), (4, .9), (4, 2.4), (3.1, 3.3), (0, 3.3)]],
    "B": [[(0, 3), (2.9, 3), (3.7, 2.2), (3.7, .8), (2.9, 0), (0, 0), (0, 6), (3.1, 6), (4, 5.1), (4, 3.9), (3.1, 3)]],
    "A": [[(0, 6), (0, 1.7), (1.7, 0), (2.3, 0), (4, 1.7), (4, 6)], [(0, 3.7), (4, 3.7)]],
    "C": [[(4, .9), (3.1, 0), (.9, 0), (0, .9), (0, 5.1), (.9, 6), (3.1, 6), (4, 5.1)]],
    "K": [[(0, 0), (0, 6)], [(4, 0), (1, 3), (4, 6)], [(0, 3), (1, 3)]],
}


def word(text, base, hidden, cy=0.0, h=16.5, w=9.8, gap=2.5, layers="gc"):
    x0 = -(len(text) * w + (len(text) - 1) * gap) / 2
    for layer in layers:      # all the glow first, so no letter's glow dims its neighbour's core
        for n, ch in enumerate(text):
            for stroke_ in GLYPH[ch]:
                pts = [(x0 + n * (w + gap) + x * w / 4, cy - h / 2 + y * h / 6) for x, y in stroke_]
                add("line", pts, f"{base}_{layer}", hidden)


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


def digits():
    """|d| as three figures of the stroke alphabet, leading zeros dimmed: a shapes group of its own, so
    its px size per board class sets the size of the figures. Cell k (0 hundreds .. 2 units) is 26 % wide."""
    figs = []
    for n, glyph in enumerate(DIGIT):
        line = {"type": "line", "class": "{k < 2 && abs(d) < pow(10, 2 - k) ? 'nz' : 'nd'}" if n == 0 else "nd",
                "hidden": "{wrap(floor(abs(d)/pow(10,2-k)),10)!=%d}" % n,
                "points": [{"x": "{%s+33*k}" % num(4 + x * 6.5), "y": json.loads(num(8 + y * 14))} for x, y in glyph]}
        figs.append({"type": "repeat", "count": 3, "as": "k", "children": [line]})
    return {"type": "shapes", "id": "digits", "width": 60, "height": 31,
            "when": {"regular": {"width": 92, "height": 48}, "wide": {"width": 138, "height": 72}}, "children": figs}


def ring(base, hidden, layers="gmc", latched=False):
    """The bracket ring at lock: four brackets, and four latch bars when it is closed."""
    bt = B * T
    for layer in layers:
        if layer != "c":
            add("line", octagon(B), f"{base}_{layer}", hidden)
            continue
        for sx in (-1, 1):
            for sy in (-1, 1):
                add("line", [(sx * (bt - STUB), sy * B), (sx * bt, sy * B), (sx * B, sy * bt), (sx * B, sy * (bt - STUB))],
                    f"{base}_{layer}", hidden)
        if latched:
            g = bt - STUB - 1.3
            for a, b in (((-g, -B), (g, -B)), ((-g, B), (g, B)), ((-B, -g), (-B, g)), ((B, -g), (B, g))):
                add("line", [a, b], f"{base}_{layer}", hidden)


BACK_CHEVRONS = [[(-10, y0), (0, y0 + 5), (10, y0)] for y0 in (7.5, 13.5, 19.5)]   # three, pointing down


# ---------------------------------------------------------------- the scene, back to front
def scene():
    SHAPES.clear()
    GROUP[0] = "tunnel"
    # tunnel: the end wall (k = 0) and a frame every 50 cm; a thing D cm ahead is at scale 60 / (D + 60)
    den = "(e - 50 * k + 60)"
    def fr(kx, ky):
        return (f"{num(kx * F)} / {den}", f"{num(ky * F)} / {den}")
    frame = [fr(-(WT - CH), -HT), fr(WT - CH, -HT), fr(WT, -(HT - CH)), fr(WT, HT - CH),
             fr(WT - CH, HT), fr(-(WT - CH), HT), fr(-WT, HT - CH), fr(-WT, -(HT - CH)), fr(-(WT - CH), -HT)]
    ahead = "e - 50 * k"
    depth = pick(f"{ahead} < 60 ? 'fn' : {ahead} < 160 ? 'fm' : 'ff'")
    add("line", frame, "fn_g", f"{ahead} < 0 || {ahead} >= 60", repeat=8)
    add("line", frame, depth, f"{ahead} < 0", repeat=8)
    # four rails through the chamfers and the two edges of the lane on the floor
    for sx in (-1, 1):
        for sy in (-1, 1):
            kx, ky = sx * (WT - CH / 2), sy * (HT - CH / 2)
            k = 50 / abs(ky)      # the rail runs on to the glass's top or bottom edge
            add("line", [(f"{num(kx)} * p", f"{num(ky)} * p"), (kx * k, ky * k)], "ff")
    for sx in (-1, 1):
        add("line", [(f"{num(sx * LANE)} * p", f"{HT} * p"), (sx * LANE * 50 / HT, 50)], "fm")

    # floor marks, painted on the garage floor: chevrons in the "keep coming" stretch ...
    tip, wing = "(e - 50 * k - 38)", "(e - 50 * k - 62)"
    chev = [(f"{num(-LANE * F)} / {wing}", f"{num(HT * F)} / {wing}"), (0, f"{num(HT * F)} / {tip}"),
            (f"{num(LANE * F)} / {wing}", f"{num(HT * F)} / {wing}")]
    near = "e - 50 * k - 62 < 170"
    add("line", chev, zpick("mk_g", "mka_g"), "e - 50 * k - 122 < 0 || e - 50 * k - 62 >= 170", repeat=6)
    add("line", chev, pick(f"d <= 100 ? 'mka_c' : {near} ? 'mk_c' : 'mk_f'"),
        "e - 50 * k - 122 < 0", repeat=6)
    # ... cross bars that bunch up towards the stop line in the "slow" stretch, and the stop line
    # (bar k lies 12 + 10 k + k * k cm before the line: 12, 23, 36, 51, 68)
    d_ = "(e + 48 - 10 * k - k * k)"
    bar = [(f"{num(-LANE * F)} / {d_}", f"{num(HT * F)} / {d_}"), (f"{num(LANE * F)} / {d_}", f"{num(HT * F)} / {d_}")]
    near = "e - 12 - 10 * k - k * k < 90"
    add("line", bar, zpick("mk_g", "mka_g"), "e < 12 + 10 * k + k * k || e - 12 - 10 * k - k * k >= 90", repeat=5)
    add("line", bar, pick(f"d <= 100 ? 'mka_c' : {near} ? 'mk_c' : 'mk_f'"),
        "e < 12 + 10 * k + k * k", repeat=5)
    line = [(f"{-LANE} * p", f"{HT} * p"), (f"{LANE} * p", f"{HT} * p")]
    add("line", line, "mka_g", "d > 100")
    add("line", line, zpick("mk_f", "mka_c"))

    # the four brackets while approaching: parked wide, closing with the range (k picks the quadrant)
    brk = lambda layer: zpick(f"bg_{layer}", f"ba_{layer}")
    bt = B * T
    sx, sy = "(2 * (k % 2) - 1)", "(2 * floor(k / 2) - 1)"
    def P(x, y):
        return (f"{sx} * ({num(x)} + q * {TX})", f"{sy} * ({num(y)} + q * {TY})")
    trace([P(bt - STUB, B), P(bt, B), P(B, bt), P(B, bt - STUB)], brk, repeat=4)

    GROUP[0] = "port"
    # the port while approaching: a hollow octagon, a fainter one inside it, a centre cross
    port = lambda layer: zpick(f"pg_{layer}", f"pa_{layer}")
    add("line", octagon(R * 0.74, "p"), zpick("pg_i", "pa_i"))
    trace(octagon(R, "p"), port)
    k = num(R * 0.2)
    for a, b in (((f"-{k} * p", 0), (f"{k} * p", 0)), ((0, f"-{k} * p"), (0, f"{k} * p"))):
        add("line", [a, b], zpick("pg_c", "pa_c"))

    # on the mark: the port lights solid, the ring closes round it, the word is struck across it
    GROUP[0] = "lock"
    add("polygon", octagon(R, close=False), "field")
    add("polygon", octagon(R - 4.5, close=False), "field_hot")
    ring("bw", None, latched=True)
    word("STOP", "lt", None)

    # over-travel: the port has swollen past its ring, its light is out, the latches are open
    GROUP[0] = "over"
    add("polygon", octagon(R, "pb", close=False), "ember")
    trace(octagon(R, "pb"), "ov")
    ring("bd", None, layers="c")
    for pts in BACK_CHEVRONS:
        add("line", pts, "ov_dim")
    word("BACK", "lt", None, cy=-6.5)


# ---------------------------------------------------------------- paint
def stroke(color, compact, regular, wide, opacity=None):
    c = {"stroke-color": color, "stroke-width": compact}
    w = {}
    if regular != compact:
        w["regular"] = {"stroke-width": regular}
    if wide != regular:
        w["wide"] = {"stroke-width": wide}
    if w:
        c["when"] = w
    if opacity is not None:
        c["opacity"] = opacity
    return c


GLASS = "#030605"
G, G_CORE = "#34f59a", "#c8ffe0"
A, A_CORE = "#ffb224", "#ffe9b8"
RED, RED_CORE = "#ff4a38", "#ffd5cd"
WHITE = "#fff4ef"

CLASSES = {
    # tunnel, three depths of field
    "fn_g": stroke("#2fae86", 4, 4, 7, 12), "fn": stroke("#2a9f7b", 1, 1, 2),
    "fm": stroke("#1f7a60", 1, 1, 2), "ff": stroke("#145241", 1, 1, 1),
    # floor marks
    "mk_g": stroke(G, 5, 5, 8, 20), "mk_c": stroke(G, 2, 2, 3), "mk_f": stroke("#22b874", 1, 1, 2),
    "mka_g": stroke(A, 5, 5, 8, 20), "mka_c": stroke(A, 2, 2, 3),
    # port outline
    "pg_g": stroke(G, 8, 8, 14, 13), "pg_m": stroke(G, 4, 4, 6, 45), "pg_c": stroke(G_CORE, 2, 2, 2), "pg_i": stroke("#1c9a66", 1, 1, 2),
    "pa_g": stroke(A, 8, 8, 14, 13), "pa_m": stroke(A, 4, 4, 6, 45), "pa_c": stroke(A_CORE, 2, 2, 2), "pa_i": stroke("#a8740e", 1, 1, 2),
    # brackets: green, amber, locked white, and the dim ring left behind in over-travel
    "bg_g": stroke(G, 10, 10, 16, 13), "bg_m": stroke(G, 5, 5, 8, 45), "bg_c": stroke(G_CORE, 2, 2, 3),
    "ba_g": stroke(A, 10, 10, 16, 13), "ba_m": stroke(A, 5, 5, 8, 45), "ba_c": stroke(A_CORE, 2, 2, 3),
    "bw_g": stroke(RED, 10, 10, 16, 16), "bw_m": stroke("#ff9a8a", 5, 5, 8, 50), "bw_c": stroke(WHITE, 2, 2, 4),
    "bd_c": stroke("#c23a2d", 1, 1, 2),
    # the lit field, and the same field gone out
    "field": {"fill-color": "#b01f16"}, "field_hot": {"fill-color": "#d62f22"}, "ember": {"fill-color": "#360b08"},
    # over-travel
    "ov_g": stroke(RED, 11, 11, 18, 14), "ov_m": stroke(RED, 5, 5, 9, 50), "ov_c": stroke(RED_CORE, 2, 2, 4),
    "ov_dim": stroke("#a02a20", 3, 3, 5), "ov_hot": stroke(WHITE, 3, 3, 6), "ov_flash": stroke(WHITE, 2, 2, 4),
    # lettering
    "lt_g": stroke("#ff9a8a", 8, 8, 14, 35), "lt_c": stroke(WHITE, 5, 5, 9),
    # the one glow
    # (a dithered radial ramp from the zone's phosphor, mixed into the glass, to the glass itself:
    # fill-glow bands into rings)
    **{f"halo_{k}": {"background-color": c, "gradient-to": GLASS, "gradient-shape": "radial", "fill-dither": True,
                     "fill-grain": 2, "fill-seed": 5}
       for k, c in (("g", "#0b2c1d"), ("a", "#2e230a"), ("s", "#591d16"), ("b", "#3a1410"))},
    # raster
    "scan": {"background-color": "#000000", "opacity": 28},
    # annotations
    "cap": {"font": "caption", "color": "#5dc49f"},     # no dimmer: under contrast Lc 60 on the plate it is hard to read
    "nd": stroke("#e6fff2", 2, 3, 4), "nz": stroke("#17604a", 1, 2, 2),
    "phr": {"font": "label", "when": {"regular": {"font": "body"}, "wide": {"font": "title"}}},
    "tg": {"color": "#d8ffea"}, "ta": {"color": "#ffe9b8"}, "tr": {"color": "#ffd5cd"},
    "plate": {"background-color": "#020504", "background-opacity": 80, "border-radius": "1.5mm", "padding": "0.5mm",
              "when": {"regular": {"padding": "1mm"}}},
    "clear": {"background-opacity": 0},
}


# ---------------------------------------------------------------- LumiLang output
def tight(e):
    return e.replace(" ", "")


def coord(v, x_of_scope):
    """One coordinate: a plain percent where it can be, else an expression."""
    if isinstance(v, (int, float)):
        if not x_of_scope or v == 0:
            v = round(50 + v, 1)
            return int(v) if v == int(v) else v
        return "{50+%s*min(vh,vw)}" % num(v)
    v = tight(v)
    if x_of_scope:
        return "{50+(%s)*min(vh,vw)}" % v
    return "{50%s}" % v if v[0] == "-" else "{50+%s}" % v


def point(p, grp):
    x, y = coord(p[0], grp == "tunnel"), coord(p[1], False)
    if isinstance(x, str) or isinstance(y, str):
        return {"x": x, "y": y}
    return [x, y]


def lumilang_shape(s):
    n = {"type": s["kind"]}
    if s["cls"]:
        n["class"] = s["cls"]
    if s["hidden"]:
        n["hidden"] = "{" + tight(s["hidden"]) + "}"
    if s["pts"]:
        n["points"] = [point(p, s["grp"]) for p in s["pts"]]
    # inside `points` a bare i is the point's own index, so the repeat names its index k
    return {"type": "repeat", "count": s["repeat"], "as": "k", "children": [n]} if s["repeat"] else n


def sized(square):
    n = {"width": S["compact"] if square else "100%", "height": S["compact"], "when": {}}
    for k in ("regular", "wide"):
        n["when"][k] = {"width": S[k], "height": S[k]} if square else {"height": S[k]}
    return n


def group(name):
    n = {"type": "shapes", "id": name, "at": [50, 50], **sized(name in SQUARE), "hidden": "{" + SHOWN[name] + "}"}
    if USES[name]:
        n["binding"] = {k: {"expr": tight(v), "ease": "follow"} for k, v in BIND if k in USES[name]}
    n["children"] = [lumilang_shape(s) for s in SHAPES if s["grp"] == name]
    return n


def label(text, cls, **more):
    return {"type": "label", "class": cls, "text": text, **more}


def build_doc():
    scene()
    # over-travel alarm: the only thing on a clock, in a group of its own that exists only past the mark
    alarm = {"type": "shapes", "id": "alarm", "at": [50, 50], **sized(True), "hidden": "{d>=-15}",
             "binding": {"pb": "{1.22+max(-15-d,0)*0.0056}"},
             "children": [
                 {"type": "line", "class": "ov_flash", "hidden": "{g.uptime%800>=400}",
                  "points": [point(p, "over") for p in octagon(R, "pb")]},
                 *[{"type": "line", "class": "ov_hot", "hidden": "{floor(g.uptime%%800/200)!=%d}" % k,
                    "points": [point(q, "over") for q in pts]} for k, pts in enumerate(BACK_CHEVRONS)]]}

    raster = {"type": "shapes", "id": "raster", "at": [50, 50], "width": "100%", "height": "100%", "hidden": True,
              "when": {"wide": {"hidden": False}},
              "_doc": "116 rules, one every 4 px of the 464 px glass of the 800x480 board",
              "children": [{"type": "repeat", "count": 116, "children": [
                  {"type": "box", "class": "scan", "height": 1, "at": {"x": 50, "y": "{i*0.86207+0.431}"}}]}]}

    tones = ("tg", "ta", "tr", "tr")
    # the one glow: haze at the vanishing point, as big as the port is near. A plain box under the
    # shapes groups; a radial ramp ends at half the box's shorter side, so the wide box draws a disc.
    halo = {"type": "box", "id": "halo", "at": [50, 50], "width": "100%",
            "height": "{(d<=15?98:clamp(60/(max(d-15,0)+60)*150,36,86))*1%}",
            "class": "{d > 100 ? 'halo_g' : d > 15 ? 'halo_a' : d >= -15 ? 'halo_s' : 'halo_b'}"}
    # a plate keeps the tunnel's lines off the text; on the mark and past it there are none, so it clears
    left = {"type": "col", "id": "range", "class": ["plate", "{d <= 15 ? 'clear' : ''}"], "at": [12, 50],
            "align": "center", "gap": "0.5mm", "children": [
        label("RANGE", "cap", hidden="{d < -15}"), label("OVER", "cap", hidden="{d >= -15}"), digits(), label("CM", "cap")]}
    phrases = (("{d <= 100}", "KEEP", "COMING"), ("{d > 100 || d <= 15}", "SLOW", "DOWN"),
               ("{d > 15 || d < -15}", "ON", "MARK"), ("{d >= -15}", "PAST", "MARK"))
    right = [{"type": "col", "class": ["plate", "clear"] if t == "tr" else "plate", "at": [88, 50],
              "align": "center", "gap": 0, "hidden": h, "children": [
        label("BAY 1", "cap"), label(a, ["phr", t]), label(b, ["phr", t])]} for (h, a, b), t in zip(phrases, tones)]

    glass = {"type": "box", "id": "glass", "width": "fill", "height": "fill", "padding": 0,
             "background-color": GLASS, "fill-grain": 2, "fill-seed": 5, "border-radius": "2mm", "clip": True,
             "children": [halo, group("tunnel"), group("port"), group("lock"), group("over"), alarm, left, *right, raster,
                          {"type": "box", "id": "rim", "at": [50, 50], "width": "100%", "height": "100%",
                           "background-opacity": 0, "border-width": 1, "border-color": "outline", "border-radius": "2mm"}]}
    return tidy({
        "lumilang": 1, "id": "parking_hud",
        "_doc": "d is the distance to the stop line in cm: above 0 still to go, below 0 past the line.",
        "classes": CLASSES,
        "root": {"type": "col", "width": "fill", "height": "fill", "gap": 0, "padding": PAD["compact"],
                 "when": {"regular": {"padding": PAD["regular"]}, "wide": {"padding": PAD["wide"]}},
                 "background-color": "bg", "children": [glass]}})


if __name__ == "__main__":
    sys.exit(parking(__file__, build_doc))
