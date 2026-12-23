#!/usr/bin/env python3
"""Generate stove.lumi.json: a range seen from above whose pots, pan and oven are the kitchen timers.

A lid is a fan of enamel blades, one a minute: what it covers is the time left, what it bares is the food getting ready.
Everything is drawn in pixels of an 800x480 (or 480x480) sheet and written in per cent of the box it stands in.
"""
import json
import math
import re
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
from _common import main  # noqa: E402

DIGITS = json.loads((HERE / "digits.json").read_text())
DISC = "M0 50 C0 22.39 22.39 0 50 0 C77.61 0 100 22.39 100 50 C100 77.61 77.61 100 50 100 C22.39 100 0 77.61 0 50 Z"
ARROW = ("M50 12 C71 12 88 29 88 50 C88 71 71 88 50 88 C34 88 20 78 14 64 L25 59 C30 69 39 76 50 76 C64 76 76 64 76 50 C76 36 64 24 50 24 "
         "C44 24 38 26 34 30 L44 40 L12 42 L16 10 L26 21 C32 15 41 12 50 12 Z")
FULL = {"width": "100%", "height": "100%", "at": [50, 50]}

INK = {
    "sun": "#FFFDF6", "enamel": "#F9F1DF", "white": "#FFFFFF", "rim": "#DCCFB8", "shade": "#CDC2B2", "iron": "#2C2A30", "iron2": "#47434C", "dark": "#1C1416",
    "tomato": "#E5341F", "tomato2": "#AD1F0F", "tomato3": "#FF7350", "butter": "#FFD04F", "butter2": "#E2A126", "butter3": "#FFE9A6",
    "copper": "#D07A45", "copper2": "#8A4420", "copper3": "#F7BD90", "water": "#F3DA92", "water2": "#CFAA54", "pasta": "#FFEDB4", "pasta2": "#C08A2C", "pasta3": "#D9B25C",
    "sauce": "#D42C17", "sauce2": "#97190C", "sauce3": "#F0573A", "basil": "#3E8E41", "basil2": "#28632F", "ink": "#2A1A16", "steel": "#9A9A9C", "foam2": "#D9D3BE",
    "faint": "#6F655D", "lining": "#E9DFCB", "lining2": "#CDBFA6", "ball2": "#4A2012", "crumb": "#6E3410",
}


def shade(name, step):
    """The class of one of eight shades, every one named."""
    def pick(low, high):
        half = (low + high) // 2
        return f"'{name}{low}_'" if high - low == 1 else f"{step} < {half} ? {pick(low, half)} : {pick(half, high)}"
    return "{" + pick(0, 8) + "}"


def mix(a, b, t):
    a, b = (tuple(int(c[k:k + 2], 16) for k in (1, 3, 5)) for c in (a, b))
    return "#" + "".join(f"{round(p + (q - p) * t):02X}" for p, q in zip(a, b))


for step in range(8):                       # roasting: raw to brown in eight shades, one or two a minute
    INK[f"ball{step}_"] = mix("#D98A78", "#7A3A1E", step / 7)
    INK[f"glint{step}_"] = mix("#EFB1A0", "#B3683C", step / 7)
    INK[f"glow{step}_"] = mix("#4A2512", "#A65214", step / 7)
    INK[f"loaf{step}_"] = mix("#F6DEA6", "#CF7F28", step / 7)
for ink in ("tomato", "butter", "copper"):
    INK[ink + "_fold"] = mix(INK[ink], INK[ink + "2"], .38)


def eased(expr, ms, curve="ease-out"):
    return {"expr": expr, "ease": {"timing-function": curve, "duration": ms}}


def click(key):
    """A mechanical timer's catch: the value clings to each minute and jumps between two."""
    return f"round({key}) + 4 * pow({key} - round({key}), 3)"


def num(v, d=2):
    text = f"{v:.{d}f}".rstrip("0").rstrip(".")
    return "0" if text in ("-0", "") else text


class Sheet:
    """Shapes in pixels of a w x h box. A coordinate may be a number or an expression in the same pixels."""

    def __init__(self, w, h, ox=0, oy=0):
        self.w, self.h, self.ox, self.oy, self.out = w, h, ox, oy, []

    def x(self, v):
        return f"{{({num(self.ox)} + {v}) / {num(self.w / 100)}}}" if isinstance(v, str) else round((v + self.ox) * 100 / self.w, 2)

    def y(self, v):
        return f"{{({num(self.oy)} + {v}) / {num(self.h / 100)}}}" if isinstance(v, str) else round((v + self.oy) * 100 / self.h, 2)

    def size(self, v, side):
        return f"{{({v}) * {num(100 / side, 4)}%}}" if isinstance(v, str) else num(v * 100 / side) + "%"

    def add(self, node, hide=None, turn=None):
        if hide:
            node["hidden"] = "{%s}" % hide
        if turn is not None:
            node["rotate"] = turn
        self.out.append(node)

    def path(self, ink, d, view, x, y, w, h, **more):
        """`d` drawn at the box centred on x, y."""
        self.add({"type": "path", "class": ink, "d": d, "view": view, "width": self.size(w, self.w), "height": self.size(h, self.h), "at": [self.x(x), self.y(y)]}, **more)

    def disc(self, ink, x, y, r, ry=None, **more):
        double = (lambda v: f"2 * ({v})" if isinstance(v, str) else 2 * v)
        if ry is None:
            self.add({"type": "box", "class": ink, "round": 1, "width": self.size(double(r), self.w), "height": self.size(double(r), self.h), "at": [self.x(x), self.y(y)]}, **more)
        else:
            self.path(ink, DISC, [0, 0, 100, 100], x, y, double(r), double(ry), **more)

    def bar(self, ink, x, y, w, h, turn=None, r=None, **more):
        self.path(ink, rounded(w, h, min(w, h) / 2 if r is None else r), [0, 0, w, h], x, y, w, h, turn=turn, **more)

    def poly(self, ink, points, **more):
        self.add({"type": "polygon", "class": ink, "points": [[self.x(a), self.y(b)] for a, b in points]}, **more)

    def line(self, ink, points, **more):
        self.add({"type": "line", "class": ink, "points": points}, **more)

    def moon(self, ink, x, y, r, inner, dx=0, dy=0):
        """A disc less a smaller one moved by dx, dy: a rim, a lit edge, a shadow inside."""
        k = 50 / r
        cx, cy, q = 50 + dx * k, 50 + dy * k, inner * k
        a = .5523 * q
        f = (lambda *v: " ".join(num(t, 1) for t in v))
        d = (f"{DISC} M{f(cx - q, cy)} C{f(cx - q, cy + a, cx - a, cy + q, cx, cy + q)} C{f(cx + a, cy + q, cx + q, cy + a, cx + q, cy)} "
             f"C{f(cx + q, cy - a, cx + a, cy - q, cx, cy - q)} C{f(cx - a, cy - q, cx - q, cy - a, cx - q, cy)} Z")
        self.path(ink, d, [0, 0, 100, 100], x, y, 2 * r, 2 * r)

    def fall(self, ink, x, y, r, height):
        """The shadow of a round thing `height` high, light from the upper left: its disc where it ends. The way there lies under
        the thing itself but for a sliver a pixel wide on two sides."""
        self.disc(ink, x + height * .62, y + height * .78, r)

    def group(self, **more):
        return {"type": "shapes", **FULL, **more, "children": self.out}


def rounded(w, h, r):
    q = r * .4477
    f = (lambda *v: " ".join(num(t, 1) for t in v))
    return (f"M{f(r, 0)} L{f(w - r, 0)} C{f(w - q, 0, w, q, w, r)} L{f(w, h - r)} C{f(w, h - q, w - q, h, w - r, h)} "
            f"L{f(r, h)} C{f(q, h, 0, h - q, 0, h - r)} L{f(0, r)} C{f(0, q, q, 0, r, 0)} Z")


# ---- numbers: one wheel a digit, turning only while the ones below pass nine
def wheel(column, digit, w, digits=11, hide=None, shift="0"):
    """`digits` of the outline, 0 first; its box turns by nought, so the engine lets it leave the group's edge."""
    d = " ".join(DIGITS["wheel"][:digits])
    middle = digits // 2
    return {"type": "path", "class": "{still ? 'faint' : 'ink'}", "view": [0, 0, 56, 100 * digits], "d": d, "width": f"{5600 / w:.2f}%", "height": f"{{line * {digits}}}",
            "rotate": 0, "anchor": [50, round(100 * middle / digits, 4)],
            "at": [f"{{({column + 28} + {shift}) / {w / 100:g}}}", f"{{100 * ({middle} - ({digit}))}}"], **({"hidden": "{%s}" % hide} if hide else {})}


def turning(i):
    t = f"(v / {10 ** i})" if i else "v"
    return f"(floor({t}) + max(0, ({t} % 1 - 1) * {10 ** i} + 1)) % 10" if i else "v % 10"


def figures(binding, children):
    """`h * 1`: a bare `{h}` in a component is a state key, in a sum it is the group's height."""
    return {"params": {"value": 0, "still": 0}, "root": {"type": "shapes", "binding": {**binding, "line": "{h * 1}"}, "children": children}}


def count_component():
    """One or two digits, centred."""
    return figures({"v": "{max(0, value)}"}, [
        wheel(56, turning(0), 112, shift="-28 * (v < 9.5)"), wheel(0, turning(1), 112, 6, hide="v < 9.5")])


def warmth_component():
    """Degrees, centred, the ring after them."""
    c = DIGITS["degree_w"]
    w = 168 + 2 * c
    return figures({"v": "{max(0, value)}"}, [
        wheel(112 + c, turning(0), w, shift="-28 * (v < 99.5)"), wheel(56 + c, turning(1), w, shift="-28 * (v < 99.5)"), wheel(c, turning(2), w, 6, hide="v < 99.5"),
        {"type": "path", "class": "ink", "view": [0, 0, c, 100], "d": DIGITS["degree"], "width": f"{100 * c / w:.2f}%", "at": [f"{{({168 + 1.5 * c:g} - 28 * (v < 99.5)) / {w / 100:g}}}", 50]}])


def clock_component():
    c = DIGITS["colon_w"]
    w = 224 + c
    return figures({"m": "{value % 60}", "o": "{floor(value / 60) % 24}"}, [
        wheel(0, "floor(o / 10)", w, 6), wheel(56, "o % 10", w),
        {"type": "path", "class": "ink", "view": [0, 0, c, 100], "d": DIGITS["colon"], "width": f"{100 * c / w:.2f}%", "at": [round((112 + c / 2) * 100 / w, 2), 50]},
        wheel(112 + c, "floor(m / 10)", w, 6), wheel(168 + c, "floor(m) % 10", w)])


CLOCK_W = 2.24 + DIGITS["colon_w"] / 100


def number(sheet, name, kind, value, x, y, size, **more):
    w = {"clock": CLOCK_W, "count": 1.12, "warmth": 1.68 + DIGITS["degree_w"] / 50}[kind]
    return {"type": kind, "id": name, "value": value, "width": sheet.size(w * size, sheet.w), "height": sheet.size(size, sheet.h), "at": [sheet.x(x), sheet.y(y - .02 * size)], **more}


# ---- what a lid and a done dish share
def ring(radius, angle):
    return [f"{{50 + {num(radius[0])} * cos({angle})}}", f"{{50 + {num(radius[1])} * sin({angle})}}"]


def run(count, xy):
    """`count` points written once: `i` is the point's own number."""
    return {"repeat": {"count": count, "x": xy[0], "y": xy[1]}}


def lid_component():
    """Blades from twelve o'clock to the minute: `a` is the lid's angle. Only the blade under the finger moves. The tab at its edge is what the finger turns."""
    s, r = Sheet(182, 182, 91, 91), 75
    def of(pot, pan, copper):
        return f"{{tone == 0 ? '{pot}' : tone == 1 ? '{pan}' : '{copper}'}}"
    ink, edge = of("tomato", "butter", "copper"), of("tomato_fold", "butter_fold", "copper_fold")
    tab, tab2 = of("butter", "tomato", "butter"), of("butter2", "tomato2", "butter2")
    k = (r * 100 / s.w, r * 100 / s.h)
    drop = [f"min(a + {n}, 359)" for n in (-14, 0)]
    s.add({"type": "polygon", "class": "cast", "points": [[50 + round(4 / s.w * 100, 2), 50 + round(6 / s.h * 100, 2)]] + [
        [f"{{{50 + 400 / s.w:.2f} + {num(k[0])} * cos({d} - 90)}}", f"{{{50 + 600 / s.h:.2f} + {num(k[1])} * sin({d} - 90)}}"] for d in drop]}, hide="a <= 0")
    near = (k[0] * .34, k[1] * .34)
    ends = ("k * 12 - 90", "min(k * 12 + 12, a) - 90")
    for tone, first in ((ink, 0), (edge, 1)):                 # pleats: every other blade lies in its neighbour's shade
        s.add({"type": "repeat", "count": 15, "as": "p", "children": [{"type": "polygon", "class": tone, "hidden": f"{{p * 24 + {12 * first} >= a}}", "points": [
            ring(edge_ring, e.replace("k * 12", f"p * 24 + {12 * first}")) for edge_ring, e in ((near, ends[0]), (k, ends[0]), (k, ends[1]), (near, ends[1]))]}]})
    x, y = f"{num(r + 5)} * cos(a - 90)", f"{num(r + 5)} * sin(a - 90)"
    s.bar("cast", "3 + " + x, "4 + " + y, 26, 20, "{a}", 6)
    s.bar(tab2, x, y, 26, 20, "{a}", 6)
    s.bar(tab, f"{num(r + 6)} * cos(a - 90)", f"{num(r + 6)} * sin(a - 90)", 22, 15, "{a}", 4.5)
    s.path(tab2, "M0 0 L1.6 0 L1.6 8 L0 8 Z M5 0 L6.6 0 L6.6 8 L5 8 Z M10 0 L11.6 0 L11.6 8 L10 8 Z", [0, 0, 11.6, 8], x, y, 11.6, 8, turn="{a}")
    return {"params": {"minutes": None, "tone": 0},
            "root": {"type": "shapes", "binding": {"a": eased("12 * max(0, minutes)", 220)}, "children": s.out}}


def knob(s, r=37):
    s.fall("cast", 0, 0, r, 9)
    s.disc("rim", 0, 0, r)
    s.disc("white", -.5, -.5, r - 1.5)
    s.disc("sun", 1, 1, r - 3)


def face(s):
    """A dish that is done: the nought is an open mouth and two bubbles are its eyes."""
    s.disc("ink", 0, "9 + b * 2 * sin(g.uptime * 0.72)", "b * 11", "b * (15 + 2 * sin(g.uptime * 0.72))", hide="b <= 0")
    s.disc("tomato", 0, "15 + b * 2 * sin(g.uptime * 0.72)", "b * 7", "b * 6", hide="b <= 0")
    for side in (-1, 1):
        s.disc("rim", side * 17, "-26 + b * 2 * sin(g.uptime * 0.72 + %d)" % (90 * side), "b * 17", hide="b <= 0")
        s.disc("white", side * 17 - 1, "-27 + b * 2 * sin(g.uptime * 0.72 + %d)" % (90 * side), "b * 15.5", hide="b <= 0")
        s.disc("ink", f"{side * 17} + 5 * sin(g.uptime * 0.18)", "-25 + 4 * cos(g.uptime * 0.36)", "b * 6.5", hide="b <= 0")


def froth(s, ink, ink2, r, n, lump):
    """What runs over: lumps pushed out over the rim, each breathing on its own."""
    s.disc("cast", "10 * b", "13 * b", f"b * {r + lump * .6:.0f}", hide="b <= 0")
    for dx, tone, less in ((2, ink2, 0), (0, ink, 2)):
        s.disc(tone, dx, dx * 1.3, f"b * {r - less}", hide="b <= 0")
        a, w = f"i * {num(360 / n)} + 9 * sin(i * 77)", f"b * ({r} + 5 * sin(g.uptime * 0.36 + i * 131))"
        q = f"b * ({lump - less} + {lump * .22:.0f} * sin(i * 97) + 3 * sin(g.uptime * 0.36 + i * 71))"
        s.add({"type": "repeat", "count": n, "children": [{"type": "box", "class": tone, "round": 1, "hidden": "{b <= 0}", "width": s.size(f"2 * ({q})", s.w), "height": s.size(f"2 * ({q})", s.h),
               "at": [s.x(f"{dx} + {w} * cos({a})"), s.y(f"{dx * 1.3:g} + {w} * sin({a})")]}]})


def handle(s, r, angle, length, ink, ink2, wide):
    c, q = math.cos(math.radians(angle)), math.sin(math.radians(angle))
    m = r + length / 2 - 8
    s.bar("shadow", m * c + 9, m * q + 12, length, wide, angle)
    s.bar(ink2, m * c + 1.5, m * q + 2, length, wide, angle)
    s.bar(ink, m * c, m * q, length - 2, wide - 4, angle)
    e = r + length - 24
    s.disc(ink2, e * c, e * q, 5.5)
    s.disc("shade", e * c + 1, e * q + 1.5, 4)


def bubbles(places, r, ink, ink2, most):
    """Rings that rise and go while the dish is on the heat."""
    s = Sheet(2 * r, 2 * r, r, r)
    for k, (x, y) in enumerate(places):
        t = f"((g.uptime / 1200 + {k * .37 % 1:.2f}) % 1)"
        s.disc(ink2, x + 1, y + 1.5, f"{most} * {t}", hide=f"{t} > 0.92")
        s.disc(ink, x, y, f"{most - 1.5} * {t}", hide=f"{t} > 0.92")
    return s


def nest():
    """Cooked: 36 ribbons lying in arcs round the pot, one outline of four curves' worth of commands each."""
    d = ""
    for k in range(36):
        r, a, span = 22 + k * 11 % 25, k * 137.5, 88 - k % 4 * 12
        lean = 5 * math.sin(k * 2.3)
        h = 4 / 3 * math.tan(math.radians(span / 4))
        ends = [(math.radians(a), r - lean), (math.radians(a + span), min(47, r + lean))]

        def at(n, wide, reach=0.0):
            th, e = ends[n]
            e += wide
            return f"{500 + 10 * e * (math.cos(th) - reach * math.sin(th)):.0f} {500 + 10 * e * (math.sin(th) + reach * math.cos(th)):.0f}"
        d += f"M{at(0, 1.1)} C{at(0, 1.1, h)} {at(1, 1.1, -h)} {at(1, 1.1)} L{at(1, -1.1)} C{at(1, -1.1, -h)} {at(0, -1.1, h)} {at(0, -1.1)} Z "
    return d.strip()


def spaghetti(s, tone, off):
    """Dry straws stand over the rim and sink as they soften (`t` 0 to 1), the nest spreads under them."""
    if not off:
        s.path(tone, nest(), [0, 0, 1000, 1000], off, off, "2 * round(f * (42 + 31 * t))", "2 * round(f * (42 + 31 * t))", hide="f * t <= 0.05")
    way = "(k * 9 - 114)"
    ends = [[s.x(f"{off} + f * ({e} * (1 - t) * cos{way} - (k - 6) * 3 * sin{way})"), s.y(f"{off} + f * ({e} * (1 - t) * sin{way} + (k - 6) * 3 * cos{way})")] for e in (-84, 102)]
    s.add({"type": "repeat", "count": 13, "as": "k", "children": [{"type": "line", "class": [tone, "straw2" if off else "straw"], "hidden": "{f <= 0 || t > 0.95}", "points": ends}]})


def arms(s, tone, off):
    """Spaghetti that climbs out and waves."""
    sway = "(k * 51 + 20 + b * i * 2.6 * sin(g.uptime * 0.36 + k * 80 - i * 16))"
    reach = "(54 + b * i * 6.5)"
    s.add({"type": "repeat", "count": 7, "as": "k", "children": [{"type": "line", "class": [tone, "straw2" if off else "straw"], "hidden": "{b <= 0}", "points": [
        run(12, [s.x(f"{off} + {reach} * cos{sway}"), s.y(f"{off} + {reach} * sin{sway}")])]}]})


def notches(s, r, ink):
    """Thirty teeth on the rim, one a minute, in one outline."""
    d = ""
    for k in range(30):
        c, q = math.cos(math.radians(k * 12)), math.sin(math.radians(k * 12))
        d += "".join(f"{'L' if n else 'M'}{500 + (a * c - b * q) * 500 / 84:.0f} {500 + (a * q + b * c) * 500 / 84:.0f} " for n, (a, b) in enumerate(((80, -.8), (84, -.8), (84, .8), (80, .8)))) + "Z "
    s.path(ink, d.strip(), [0, 0, 1000, 1000], 0, 0, 2 * r, 2 * r)


def tick(s, dish):
    """Done and calm."""
    grown = "max(0, 1 - 1.6 * b)"
    s.path("basil", "M0 52 L14 38 L36 60 L84 8 L99 22 L37 90 Z", [0, 0, 100, 100], 0, 0, f"36 * {grown}", f"32 * {grown}", hide=f"{dish}_done != 1 || {dish} > 0 || b > 0.6")


def draw_pot(s):
    s.fall("shadow", 0, 0, 86, 30)
    lean = math.radians(-32)
    c, q = 91 * math.cos(lean), 91 * math.sin(lean)
    for ink, w, h, d in (("tomato2", 34, 60, 2), ("tomato", 31, 57, 0), ("tomato2", 14, 34, -1), ("shade", 11, 31, 0)):
        wide, high = (w * abs(math.cos(lean)) + h * abs(math.sin(lean)), w * abs(math.sin(lean)) + h * abs(math.cos(lean)))
        for side in (1, -1):   # an outline an ear, its box no larger than the ear: a turn of the lid between them draws neither
            s.path(ink, slab(0, 0, w, h, min(w / 2 - .1, 14), -32), [round(-wide / 2, 1), round(-high / 2, 1), round(wide, 1), round(high, 1)], side * c + d * .7, side * q + d, round(wide, 1), round(high, 1))
    s.disc("tomato2", 0, 0, 86)
    s.disc("tomato", -1.5, -1.5, 84)
    s.moon("tomato3", -1.5, -1.5, 83, 81.5, 2.5, 2.5)
    notches(s, 84, "tomato2")
    s.disc("tomato2", 0, 0, 77)
    s.disc("lining2", 1, 1, 75.5, hide="f >= 1")
    s.disc("lining", 5, 6, 68, hide="f >= 1")
    s.disc("water2", 0, 0, "73 * f", hide="f <= 0")
    s.disc("water", 3, 4, "68.5 * f", hide="f <= 0")
    s.disc("pasta3", 1, 1, "f * (39 + 30 * t)", hide="f * t <= 0.05")
    spaghetti(s, "pasta2", 1.6)
    spaghetti(s, "pasta", 0)


def boil_pot(s):
    froth(s, "white", "foam2", 78, 13, 30)
    arms(s, "pasta2", 1.6)
    arms(s, "pasta", 0)


def draw_pan(s):
    s.fall("shadow", 0, 0, 86, 15)
    handle(s, 86, 82, 102, "iron2", "dark", 28)
    s.disc("dark", 0, 0, 86)
    s.disc("iron2", -1.5, -1.5, 84)
    notches(s, 84, "dark")
    s.disc("dark", 0, 0, 79)
    s.disc("iron", 2, 2, 77)
    s.moon("iron2", 0, 0, 77, 74, -3, -3)
    meatballs(s, "z", "meat_done > 0")


def meatballs(s, z, hide):
    """Six of them; done, they hop over the rim (`b`)."""
    turn = f"(k * 60 + 12 + 34 * {z} + b * 30 * sin(g.uptime * 0.09))"
    high = "(b * abs(sin(g.uptime * 0.27 + k * 50)))"
    way = f"(55 + 24 * {high})"
    if z == "z":
        turn, high, way = "(k * 60 + 12 + 34 * z)", "0", "55"
    x, y = f"{way} * cos{turn}", f"{way} * sin{turn}"
    kids = []
    for ink, dx, dy, r in (("cast", f"4 + 14 * {high}", f"6 + 18 * {high}", "20"), ("ball2", "0", "0", f"20 + 4 * {high}"), (shade("ball", "c"), "-1.5", "-1.5", f"18 + 4 * {high}"),
                           ("ball2", f"7 - 8.5 * {z}", f"7 - 8.5 * {z}", f"13.5 * {z}"), (shade("glint", "c"), "-6", "-7", f"6.5 + 2 * {high}")):
        kids.append({"type": "box", "class": ink, "round": 1, "hidden": "{f <= 0 || %s}" % hide, "width": s.size(f"2 * f * ({r})", s.w), "height": s.size(f"2 * f * ({r})", s.h), "at": [s.x(f"{dx} + {x}"), s.y(f"{dy} + {y}")]})
    s.add({"type": "repeat", "count": 6, "as": "k", "children": kids})


def boil_pan(s):
    meatballs(s, "turned", "meat_done == 0")


def draw_saucepan(s):
    s.fall("shadow", 0, 0, 80, 24)
    handle(s, 80, 58, 98, "copper", "copper2", 23)
    s.disc("copper2", 0, 0, 80)
    s.disc("copper", -1.5, -1.5, 78)
    s.moon("copper3", -1.5, -1.5, 77, 75, 3, 3)
    notches(s, 78, "copper2")
    s.disc("copper2", 0, 0, 71)
    s.disc("copper3", 2, 2, 68.5)
    s.disc("copper", 0, 0, 66, hide="f >= 1")
    s.disc("sauce2", 0, 0, "65 * f", hide="f <= 0")
    s.disc("sauce", 3, 4, "60 * f", hide="f <= 0")
    for x, y, turn in ((-40, -8, 25), (-47, -2, -35)):
        s.path("basil2", "M0 50 C20 0 75 0 100 50 C75 100 20 100 0 50 Z", [0, 0, 100, 100], x + 1.5, y + 2, "24 * f", "13 * f", turn=turn, hide="f <= 0")
        s.path("basil", "M0 50 C20 0 75 0 100 50 C75 100 20 100 0 50 Z", [0, 0, 100, 100], x, y, "24 * f", "13 * f", turn=turn, hide="f <= 0")


def boil_saucepan(s):
    froth(s, "sauce", "sauce2", 68, 12, 26)
    t = "((g.uptime / 1000 + i * 0.29) % 1)"
    s.add({"type": "repeat", "count": 7, "children": [{"type": "box", "class": "sauce", "round": 1, "hidden": "{b <= 0}", "width": s.size(f"b * 18 * (1 - {t})", s.w), "height": s.size(f"b * 18 * (1 - {t})", s.h),
           "at": [s.x(f"(70 + 66 * {t}) * cos(i * 51 + 10)"), s.y(f"(70 + 66 * {t}) * sin(i * 51 + 10)")]}]})


# ---- the document
POTS = {
    "pasta": {"draw": draw_pot, "boil": boil_pot, "r": 86, "grip": None, "lid": (75, 0), "bubbles": ([(-50, 18), (-22, -52)], 70, "butter3", "water2", 8)},
    "meat": {"draw": draw_pan, "boil": boil_pan, "r": 86, "grip": 82, "lid": (76, 1)},
    "sauce": {"draw": draw_saucepan, "boil": boil_saucepan, "r": 80, "grip": 58, "lid": (69, 2), "bubbles": ([(-38, 20), (-30, -34)], 62, "sauce3", "sauce2", 11)},
}
DISHES = ("pasta", "meat", "sauce", "bread")
LONGEST = "max(round(pasta), max(round(meat), max(round(sauce), round(bread))))"
STATE = {
    "now": 750, "online": 1, "together": 0, "turn": 0, "turned": 0, "nod": 0,
    "pasta": 9, "pasta_x": 0, "pasta_up": 0, "pasta_hold": 0, "pasta_done": 0, "meat": 14, "meat_x": 1, "meat_up": 0, "meat_hold": 0, "meat_done": 0,
    "sauce": 22, "sauce_x": 2, "sauce_up": 0, "sauce_hold": 0, "sauce_done": 0, "bread": 12, "bread_hold": 0, "bread_done": 0,
    "oven": 142, "oven_set": 180,
    "heard": 750, "at1": "12:32", "do1": "Turn the meatballs", "at2": "12:39", "do2": "Drain the pasta", "at3": "12:52", "do3": "Sauce is ready",
}


def runs(dish):
    """On the heat now: set, not paused, and in step with the rest once they are to end together."""
    return f"{dish} > 0 && {dish}_hold == 0 && (together == 0 || round({dish}) >= {LONGEST})"


def pressed(size):
    """Darkens what the finger is on."""
    return {"type": "box", "width": size, "height": size, "at": [50, 50], "style": {"border-radius": "40mm", "while": [{"state": "pressed", "background-color": INK["ink"], "background-opacity": 14}]}}


def touch(dish, w, h):
    """One tap for what is due: calm it, turn what lies in it, else pause it. The server reads which key moved."""
    busy = f"{dish}_done == 2" + (" || turn == 1" if dish == "meat" else "")
    write = {f"{dish}_hold": f"{{{busy} ? {dish}_hold : 1 - {dish}_hold}}", f"{dish}_done": f"{{{dish}_done == 2 ? 1 : {dish}_done}}"}
    if dish == "meat":
        write.update(turned="{turn == 1 ? 1 - turned : turned}", turn=0)
    return {"type": "box", "id": f"{dish}_tap", "width": w, "height": h, "at": [50, 50], "on": {"tap": {"set": write, "emit": f"{dish}.tap"}}, "hidden": f"{{{dish} == 0 && {dish}_done != 2}}", "children": [pressed("13.5mm")]}


def vessel(page, dish, hob0, pitch, row):
    p = POTS[dish]
    w, h = 340, 470
    body, lid, over = (Sheet(w, h, w / 2, h / 2) for _ in range(3))
    s = body
    p["draw"](body)
    knob(lid)
    p["boil"](over)
    knob(over)
    tick(over, dish)
    face(over)
    full = f"{{{dish}_done > 0 ? min(1, {dish}_done) : clamp({dish}, 0, 1)}}"
    look = {"f": full}
    if dish == "pasta":
        look["t"] = "{clamp(1 - (round(pasta) - 1) / 9, 0, 1)}"
    if dish == "meat":
        look.update(z=eased("turned", 700, "ease-in-out"), c="{floor(clamp(7.9 - meat / 2, 0, 7))}")
    boil = {"b": eased(f"{dish}_done == 2", 520, "ease-in-out"), **({"f": full, "c": "{7}"} if dish == "meat" else {})}
    slide = {"mode": "relative", "slop": "2mm", "pressed": f"{dish}_up", "x": {"set": f"{dish}_x", "min": 0, "max": 3, "step": 1, "travel": f"{3 * pitch * 25.4 / 134:.0f}mm", "ease": {"duration": 260}}}
    kids = [body.group(id=f"{dish}_look", binding=look)]
    if "bubbles" in p:
        b = bubbles(*p["bubbles"])
        kids.append({**b.group(id=f"{dish}_bub"), "width": s.size(b.w, w), "height": s.size(b.h, h), "hidden": "{(%s) == 0}" % runs(dish)})
    r, tone = p["lid"]
    kids += [{"type": "lid", "id": f"{dish}_fan", "minutes": "{%s}" % (click(dish) + (" + nod" if dish == "pasta" else "")), "tone": tone,
              "width": s.size(182 * r / 75, w), "height": s.size(182 * r / 75, h), "at": [50, 50]},
             lid.group(id=f"{dish}_knob"),
            over.group(id=f"{dish}_over", binding=boil, hidden="{%s_done == 0 && %s != 1}" % (dish, dish)),
            number(s, f"{dish}_n", "count", "{%s}" % click(dish), 0, 0, 44, still="{(%s) == 0}" % runs(dish),
                   hidden="{%s == 0%s}" % (dish, " || turn == 1" if dish == "meat" else ""))]
    ears = 2 * (p["r"] + 16)
    kids.append({"type": "box", "id": f"{dish}_lid", "width": s.size(ears, w), "height": s.size(ears, h), "at": [50, 50],
                 "hit": [{"shape": "circle", "at": [50, 50], "radius": 50}],
                 "drag": {"mode": "relative", "slop": "1mm", "zone": {"ring": {"inner": "7mm", "outer": f"{ears / 2 * 25.4 / 134:.1f}mm"}},
                          "angle": {"set": dish, "min": 0, "max": 30, "step": 1, "min-angle": 270, "max-angle": 270}},
                 "on": {"drag-end": f"{dish}.set"}})
    kids[-1].pop("hit")
    kids.append({"type": "box", "id": f"{dish}_grip", "width": s.size(76, w), "height": s.size(76, h), "at": [50, 50], "drag": slide, "on": {"drag-end": f"{dish}.hob"}})
    if p["grip"]:
        m = p["r"] + 62
        kids.append({"type": "box", "id": f"{dish}_handle", "width": s.size(80, w), "height": s.size(96, h),
                     "at": [s.x(m * math.cos(math.radians(p["grip"]))), s.y(m * math.sin(math.radians(p["grip"])))], "drag": slide, "on": {"drag-end": f"{dish}.hob"}})
    if dish == "meat":
        arrow = Sheet(60, 60, 30, 30)
        arrow.path("ink", ARROW, [0, 0, 100, 100], 0, 0, 44, 44, turn="{(g.uptime / 1500 % 1 < 0.4 ? sin(g.uptime / 1500 % 1 * 450 - 90) * 90 + 90 : 180) * -1}")
        kids.append({**arrow.group(id="meat_arrow"), "width": s.size(60, w), "height": s.size(60, h), "hidden": "{turn == 0}"})
    kids.append(touch(dish, s.size(f"{ears - 20} + 70 * ({dish}_done == 2)", w), s.size(f"{ears - 20} + 70 * ({dish}_done == 2)", h)))
    return {"type": "box", "id": f"{dish}_box", "width": page.size(w, page.w), "height": page.size(h, page.h),
            "at": {"x": eased(f"({hob0} + {pitch} * {dish}_x) / {page.w / 100:g}", 380, "ease-in-out"),
                   "y": eased(f"({row} + 30 * ({dish}_hold && {dish} > 0) - 7 * {dish}_up) / {page.h / 100:g}", 320)}, "children": kids}


def cloth(s, x, y, w, h, q):
    s.add({"type": "box", "class": "white", "width": s.size(w, s.w), "height": s.size(h, s.h), "at": [s.x(x + w / 2), s.y(y + h / 2)]})
    for i in range(0, math.ceil(w / q), 2):
        e = min(q, w - i * q)
        s.add({"type": "box", "class": "check", "width": s.size(e, s.w), "height": s.size(h, s.h), "at": [s.x(x + i * q + e / 2), s.y(y + h / 2)]})
    for i in range(0, math.ceil(h / q), 2):
        e = min(q, h - i * q)
        s.add({"type": "box", "class": "check", "width": s.size(w, s.w), "height": s.size(e, s.h), "at": [s.x(x + w / 2), s.y(y + i * q + e / 2)]})


FORK = "M6 0 C5 20 6 28 6 34 C6 44 12 46 12 52 L10 150 C10 158 20 158 20 150 L18 52 C18 46 24 44 24 34 C24 28 25 20 24 0 L21 0 L20 30 L16.5 30 L16.5 0 L13.5 0 L13.5 30 L10 30 L9 0 Z"
KNIFE = "M12 0 C22 10 23 50 20 84 L18 84 L20 150 C20 158 10 158 10 150 L12 84 Z"


def plate(page, x, y, r):
    """The table: a stripe a dish on the rim, from its start to its end on a clock's face; all end at one minute once they are tuned."""
    w, h = 270, 230
    s = Sheet(w, h, w / 2, h / 2)
    for d, side in ((FORK, -1), (KNIFE, 1)):
        for ink, off in (("cast", 4), ("shine", 0)):
            s.path(ink, d, [0, 0, 30, 158], side * (r + 20) + off, off * 1.3, 30, 158, turn="{%d * (1 - g)}" % (side * 11))
    s.fall("cast", 0, 0, r, 10)
    s.disc("rim", 0, 0, r)
    s.disc("white", -1, -1, r - 2)
    for k, (dish, ink) in enumerate(zip(DISHES, ("tomato", "butter2", "copper2", "iron2"))):
        q = r - 7 - 7.5 * k
        end = f"(start + round({dish}) + g * (most - round({dish})))"
        s.add({"type": "line", "class": [ink, "stripe"], "hidden": f"{{{dish} == 0}}", "points": [run(14, ring((q * 100 / w, q * 100 / h), f"({end} - round({dish}) * i / 13) * 6 - 90"))]})
    s.disc("rim", 0, 0, r - 35)
    s.disc("sun", 1.5, 1.5, r - 36)
    s.add({"type": "repeat", "count": 12, "as": "k", "children": [{"type": "line", "class": ["steel", "notch"], "points": [ring(((r - 38) * 100 / w, (r - 38) * 100 / h), "k * 30"), ring(((r - 42) * 100 / w, (r - 42) * 100 / h), "k * 30")]}]})
    goal = "(start + most) * 6 - 90"
    s.add({"type": "line", "class": ["ink", "stack"], "points": [ring(((r - 37) * 100 / w, (r - 37) * 100 / h), goal), ring(((r - 1) * 100 / w, (r - 1) * 100 / h), goal)]}, hide="most == 0")
    return {"type": "box", "id": "plate", "width": page.size(w, page.w), "height": page.size(h, page.h), "at": [page.x(x), page.y(y)],
            "on": {"tap": {"set": {"together": "{1 - together}"}, "emit": "dinner.together"}},
            "children": [s.group(id="plate_look", binding={"g": eased("together", 700, "overshoot"), "most": "{%s}" % LONGEST, "start": "{now % 60}"}), number(s, "dinner", "clock", f"{{now + {LONGEST}}}", 0, 1, 38, hidden="{%s == 0}" % LONGEST), pressed("23mm")]}


def slab(x, y, w, h, r, lean=0.0):
    """A rounded bar at x, y as a contour of a larger outline."""
    q = r * .4477
    corners = [(-w / 2 + r, -h / 2), (w / 2 - r, -h / 2), (w / 2 - q, -h / 2), (w / 2, -h / 2 + q), (w / 2, -h / 2 + r), (w / 2, h / 2 - r), (w / 2, h / 2 - q), (w / 2 - q, h / 2), (w / 2 - r, h / 2),
               (-w / 2 + r, h / 2), (-w / 2 + q, h / 2), (-w / 2, h / 2 - q), (-w / 2, h / 2 - r), (-w / 2, -h / 2 + r), (-w / 2, -h / 2 + q), (-w / 2 + q, -h / 2), (-w / 2 + r, -h / 2)]
    c, s = math.cos(math.radians(lean)), math.sin(math.radians(lean))
    at = [f"{num(x + a * c - b * s, 1)} {num(y + a * s + b * c, 1)}" for a, b in corners]
    return "M{} L{} C{} {} {} L{} C{} {} {} L{} C{} {} {} L{} C{} {} {} Z".format(*at)


def loaves(s, iw, ih, hide):
    """Garlic bread, three on a tray. Baking, each colour of all three is one outline; done (`b`), each loaf swells on its own."""
    w, h, gap = iw * .8, ih * .25, ih / 3
    herbs = [[slab((j - 1.5) * iw * .17, 0, 6, ih * .16, 3, 22) for j in range(4) if j % 2 == part] for part in (0, 1)]
    tones = (("dark", 4, slab(0, 0, w, h, 14)), ("crumb", 0, slab(0, 0, w, h, 14)), (shade("loaf", "c"), -1, slab(0, 0, w - 3, h - 3, 13)), ("butter3", 0, " ".join(herbs[0])), ("basil", 0, " ".join(herbs[1])))
    for k in range(3) if "== 0" in hide else (0,):
        for ink, d, outline in tones:
            if "== 0" in hide:
                puff = f"(1 + b * (0.42 + 0.08 * sin(g.uptime * 0.36 + {k * 110})))"
                s.path(ink, outline, [-w / 2, -h / 2, w, h], d, (k - 1) * gap + d * 1.2, f"{w:g} * {puff}", f"{h:g} * {puff}", hide=hide)
            else:
                tray = " ".join(re.sub(r"(-?[\d.]+) (-?[\d.]+)", lambda m, n=n: f"{m[1]} {num(float(m[2]) + n * gap, 1)}", outline) for n in (-1, 0, 1))
                s.path(ink, tray, [-iw / 2, -ih / 2, iw, ih], d, d * 1.2, f"{iw:g} * f", f"{ih:g} * f", hide=hide)


def oven(page, x, y, w, h):
    """The oven's glass from the front: a shutter with a slat a minute, the bread behind it."""
    s, over = (Sheet(w + 40, h, w / 2 + 20, h / 2) for _ in range(2))
    s.path("rim", rounded(w, h, 16), [0, 0, w, h], 0, 0, w, h)
    s.path("dark", rounded(w - 8, h - 8, 13), [0, 0, w - 8, h - 8], 0, 0, w - 8, h - 8)
    iw, ih = w - 26, h - 26
    s.path(shade("glow", "q"), rounded(iw, ih, 7), [0, 0, iw, ih], 0, 0, iw, ih)
    loaves(s, iw, ih, "f <= 0 || bread_done > 0")
    step = ih / 20
    top, part = f"{-ih / 2} + i * {step}", f"{step} * min(1, m - i)"
    s.add({"type": "box", "class": "cast", "width": s.size(iw, s.w), "height": s.size(6, h), "at": [50, s.y(f"{-ih / 2 + 3} + m * {step}")]}, hide="m <= 0")
    s.add({"type": "repeat", "count": 20, "children": [
        {"type": "box", "class": "{i % 2 ? 'slat5' : 'slat'}", "hidden": "{i >= m}", "width": s.size(iw, s.w), "height": s.size(f"{part} + 0.6", h), "at": [50, s.y(f"{top} + {part} / 2")]}]})
    grip = f"{-ih / 2} + m * {step}"
    s.bar("cast", 3, grip + " + 5", 60, 12)
    s.bar("butter2", 0, grip, 60, 12)
    s.bar("butter", 0, grip + " - 1", 58, 9)
    knob(s, 33)
    loaves(over, iw, ih, "bread_done == 0")
    knob(over, 33)
    tick(over, "bread")
    face(over)
    full = "{bread_done > 0 ? min(1, bread_done) : clamp(bread, 0, 1)}"
    look = {"q": "{floor(clamp(oven / max(oven_set, 1) * 8, 0, 7))}", "m": eased(click("bread"), 220), "f": full, "c": "{floor(clamp(7.9 - bread * 0.6, 0, 7))}"}
    pane = {**FULL, "width": s.size(w, s.w)}
    return {"type": "box", "id": "oven", "width": page.size(w + 40, page.w), "height": page.size(h, page.h), "at": [page.x(x), page.y(y)], "children": [
        s.group(id="oven_look", binding=look),
        over.group(id="oven_over", binding={"b": eased("bread_done == 2", 520, "ease-in-out"), "f": full, "c": "{7}"}, hidden="{bread_done == 0 && bread != 1}"),
        number(s, "bread_n", "count", "{%s}" % click("bread"), 0, 0, 38, still="{(%s) == 0}" % runs("bread"), hidden="{bread == 0}"),
        {"type": "box", "id": "bread_shutter", **pane, "drag": {"mode": "relative", "slop": "1mm", "y": {"set": "bread", "min": 0, "max": 20, "step": 1, "travel": f"{ih * 25.4 / 134:.1f}mm"}}, "on": {"drag-end": "bread.set"}},
        touch("bread", s.size(w, s.w), "100%")]}


def oven_knob(page, x, y, r):
    """What it is set to stands on the knob, how far it has come runs round it: 50 to 250 degrees over three quarters of a turn."""
    w = 2 * (r + 14)
    s = Sheet(w, w, w / 2, w / 2)
    a = (lambda v: f"((({v}) - 50) * 1.35 + 135)")
    k = ((r + 6) * 100 / w,) * 2
    s.add({"type": "line", "class": ["rim", "track"], "points": [run(19, ring(k, "135 + i * 15"))]})
    s.add({"type": "line", "class": ["tomato", "track"], "points": [run(19, ring(k, "135 + (clamp(oven, 50, 250) - 50) * 0.075 * i"))]})
    s.fall("cast", 0, 0, r - 2, 12)
    s.disc("tomato2", 0, 0, r - 2)
    s.disc("tomato", -1.5, -1.5, r - 4)
    s.disc("sun", -1, -1, r - 12)
    s.line(["white", "stack"], [ring(((r - 11) * 100 / w,) * 2, a("5 * round(oven_set / 5)")), ring(((r - 4) * 100 / w,) * 2, a("5 * round(oven_set / 5)"))])
    return {"type": "box", "id": "knob", "width": page.size(w, page.w), "height": page.size(w, page.h), "at": [page.x(x), page.y(y)], "children": [
        s.group(id="knob_look"), number(s, "set_n", "warmth", "{5 * round(oven_set / 5)}", 0, 0, 27),
        {"type": "box", "id": "oven_turn", **FULL, "drag": {"mode": "relative", "slop": "1mm", "zone": {"ring": {"inner": "2mm", "outer": f"{w / 2 * 25.4 / 134:.1f}mm"}},
         "angle": {"set": "oven_set", "min": 50, "max": 250, "step": 5, "min-angle": 135, "max-angle": 45}}, "on": {"drag-end": "oven.set"}}]}


def paint(doc):
    """Only what is named, as what it is used for: a box takes a background, a line a stroke, everything else a fill."""
    glass = {"cast": ("#4A2A20", 30), "check": ("#E5341F", 42)}
    inks = {**INK, "shadow": INK["shade"], "shine": "#E9ECEC", "slat": "#5A5560", "slat5": "#4B4650"}
    pens = {"straw": .65, "straw2": .95, "blade": .2, "stack": .6, "stripe": 1.05, "track": 1.3, "notch": .3}
    key = {"box": "background-color", "line": "stroke-color", "disc": "background-color"}
    used = {}

    def name(node, ink):
        kind = "disc" if "round" in node else node["type"]
        if "?" in ink:
            for one in re.findall(r"'(\w+)'", ink):
                name(node, one)
            return ink
        if ink in pens:
            used[ink] = {"stroke-width": f"{pens[ink]}mm"}
            return ink
        tone, share = glass.get(ink) or (inks[ink], None)
        full = ink if re.search(r"slat|\d_$", ink) else ink + {"box": "_b", "line": "_l", "disc": "_o"}.get(kind, "")
        used[full] = {key.get(kind, "fill-color"): tone, **({"opacity": share} if share else {}), **({"border-radius": "40mm"} if kind == "disc" else {})}
        return full

    def walk(node):
        if node["type"] in ("path", "polygon", "line") or node["type"] == "box" and "class" in node:
            c = node["class"]
            node["class"] = [name(node, one) for one in c] if isinstance(c, list) else c if isinstance(c, dict) else name(node, c)
        node.pop("round", None)
        for key_, usual in (("view", [0, 0, 100, 100]), ("at", [50, 50])):      # what a shape has unsaid costs nothing
            if "id" not in node and "style" not in node and node.get(key_) == usual:
                del node[key_]
        for child in node.get("children", ()):
            walk(child)

    trees = (doc["root"], *(c["root"] for c in doc["components"].values()))
    for tree in trees:
        walk(tree)
    doc["classes"].update(used)
    alone = {}

    def count(node):
        c = node.get("class", [])
        for one in c if isinstance(c, list) else [c]:
            for name_ in re.findall(r"'(\w+)'", one) * 2 if "{" in one else [one]:
                alone.setdefault(name_, []).append(node)
        for child in node.get("children", ()):
            count(child)

    for tree in trees:
        count(tree)
    for one, nodes in alone.items():             # a class of one node is written on it
        if len(nodes) == 1:
            rest = [c for c in ([nodes[0]["class"]] if isinstance(nodes[0]["class"], str) else nodes[0]["class"]) if c != one]
            nodes[0].setdefault("style", {}).update(doc["classes"].pop(one))
            nodes[0]["class"] = rest[0] if len(rest) == 1 else rest
            if not rest:
                del nodes[0]["class"]
    lid = doc["components"]["lid"]
    lid["classes"] = {one: doc["classes"].pop(one) for one in [c for c in doc["classes"] if c.endswith("_fold")]}
    return doc


def build_doc(words=("No connection", "Times from")):
    page = Sheet(800, 480)
    hobs, row, pitch = 106, 124, 196
    s = page
    s.poly("cast", [(0, 243), (492, 243), (492, 258), (0, 258)])
    cloth(s, 0, 247, 492, 233, 24)
    s.out.append(s.out.pop(0))
    s.poly("rim", [(0, 238), (496, 238), (496, 480), (492, 480), (492, 245), (0, 245)])
    for a, b in ((60, 236), (252, 428)):
        s.poly("sun", [(a + 190, 0), (b + 190, 0), (b, 238), (a, 238)])
    s.poly("sun", [(520, 480), (640, 238), (800, 238), (800, 480)])
    for k in range(4):
        x = hobs + pitch * k
        s.disc("rim", x + 1, row + 1.5, 91)
        s.disc("white", x - 1, row - 1, 89)
        s.disc("dark", x, row, 84)
        s.disc("iron", x - 1.5, row - 1.5, 82)
        for ink, r in (("iron2", 55), ("iron", 53.5), ("iron2", 30), ("iron", 28.5)):
            s.disc(ink, x, row, r)
        s.disc("tomato2", x, row, 11)
    cw, ch, cx, cy = 184, 196, 108, 366
    s.poly("cast", [(cx - cw / 2 + 5, cy - ch / 2 + 6), (cx + cw / 2 + 5, cy - ch / 2 + 6), (cx + cw / 2 + 5, cy + ch / 2 + 6), (cx - cw / 2 + 5, cy + ch / 2 + 6)])
    s.poly("sun", [(cx - cw / 2, cy + ch / 2), (cx - cw / 2, cy - ch / 2)] + [(cx - cw / 2 + cw * (i + .5) / 23, cy - ch / 2 + (5 if i % 2 else 0)) for i in range(23)] + [(cx + cw / 2, cy - ch / 2), (cx + cw / 2, cy + ch / 2)])
    glow = [{"type": "box", "id": f"{dish}_heat", "width": page.size(184, 800), "height": page.size(184, 480), "at": [f"{{({hobs} + {pitch} * round({dish}_x)) / 8}}", page.y(row)],
             "style": {"border-width": "1.6mm", "border-color": "#FF5A2A", "border-radius": "30mm", "opacity": 0, "while": [{"state": "{%s}" % runs(dish).replace(f"&& {dish}_hold == 0 ", ""), "opacity": 100, "duration": [500, 1200]}]}} for dish in POTS]
    words_on = Sheet(176, 124, -20, -320)   # as wide as the note: a longer line is cut, never over the cloth
    lines = [(f"{{{name}{k + 1}}}", ink, 338 + 42 * k + dy, "online == 0") for k in range(3) for name, ink, dy in (("at", "when", -7), ("do", "what", 11))]
    for text, ink, y, hide in lines + [(words[0], "when", 352, "online == 1"), (words[1] + " {floor(heard / 60)}:{pad(heard % 60, 2)}", "what", 376, "online == 1")]:
        words_on.add({"type": "label", "class": ink, "text": text, "at": [words_on.x(108), words_on.y(y)]}, hide=hide)
    doc = {"lumilang": 1, "id": "stove", "classes": {"when": {"font": "label", "color": "#AD1F0F"}, "what": {"font": "body", "color": "#2A1A16"}},
           "components": {"count": count_component(), "clock": clock_component(), "warmth": warmth_component(), "lid": lid_component()},
           "root": {"type": "box", "id": "range", "width": "fill", "height": "fill", "style": {"background-color": INK["enamel"]}, "children": [
               s.group(id="scene"), *glow, plate(page, 342, 366, 94),
               oven(page, 588, 366, 160, 200), oven_knob(page, 730, 340, 50), number(page, "oven_n", "warmth", "{oven}", 730, 432, 34), *(vessel(page, d, hobs, pitch, row) for d in ("sauce", "pasta", "meat")),
               {"type": "box", "id": "veil", **FULL, "hidden": "{online == 1}", "motion": {"kind": "reveal"}, "style": {"background-color": INK["enamel"], "background-opacity": 42}, "while": [{"state": "pressed", "background-opacity": 60}], "on": {"tap": "panel.refresh"}}, number(page, "clock_n", "clock", "{now}", 108, 299, 42, still="{online == 0}"), {**words_on.group(id="note"), "width": page.size(176, page.w), "height": page.size(124, page.h), "at": [page.x(108), page.y(382)]}]}}
    return paint(doc)


DONE = {dish: 0 for dish in DISHES}
MORE = {
    "stove-together.state.json": {**STATE, "together": 1, "at1": "12:38", "do1": "Meatballs on", "at2": "12:40", "do2": "Bread in the oven", "at3": "12:43", "do3": "Pasta in"},
    "stove-ready.state.json": {**STATE, **DONE, "now": 772, "together": 1, "oven": 180, **{f"{dish}_done": 2 for dish in DISHES}, "at1": "12:52", "do1": "Dinner is ready", "at2": "", "do2": "", "at3": "", "do3": ""},
    "stove-off.state.json": {**STATE, **DONE, "oven": 24, "oven_set": 50, "at1": "", "do1": "", "at2": "", "do2": "", "at3": "", "do3": ""},
    "stove-lost.state.json": {**STATE, "now": 764, "heard": 761, "online": 0, "pasta": 2, "meat": 5, "sauce": 11, "bread": 3, "oven": 180},
    "stove-de.state.json": {**STATE, "do1": "Frikadellen wenden", "do2": "Nudeln abgießen", "do3": "Soße ist fertig"},
}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, extra=MORE, docs={"de": lambda: build_doc(("Keine Verbindung", "Stand von"))}))
