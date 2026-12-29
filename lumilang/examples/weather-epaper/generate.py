#!/usr/bin/env python3
"""Generate weather-epaper.lumi.json - a full-screen weather panel for 1-bit e-paper.

@req UI-99

One condition code (`cond`, 1..14; 0 is a day with no forecast) picks the art: every part of every picture is a `shapes`
group hidden unless its condition is current (its shapes are static records, and the strip draws five pictures from one
`repeat` of cells), so the screen changes only when the code does.
The art is boxes and polygons in whole-panel percentages, never a bitmap or an icon font, so
one drawing is crisp at any density. The ink is `fg` and the paper `bg`; `light` is the third
ink and is black on a 1-bit panel, so the sun, the moon's rim and the bolt are solid there and
yellow where the glass has yellow. Text is Hearth's own faces (the temperature in the
digits-only `display`), a sentence in `title`/`label`.

The next 24 hours are a second chart (UI-99, HA-66): the temperature as one level segment an hour, rain as a bar an
hour (solid when it is likely, an outline when only a chance), the scale's ends and 3-hour ticks as text. Two halves of
twelve hours, because a repeat holds sixteen; every array is read from the integration's hourly forecast binding.
Beside the hero on a wide panel; in the days' place on a regular one, a tap or the act key turning between them.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, read  # noqa: E402

# HA's weather states in code order, 1..14: the forecast binding's `map` keeps a falsy 0 from reaching the document.
CONDS = ["sunny", "clear-night", "partlycloudy", "cloudy", "fog", "rainy", "pouring",
         "lightning", "lightning-rainy", "snowy", "snowy-rainy", "hail", "windy", "exceptional"]
# Home Assistant's own English words for these states (weather's `entity_component` strings): the integration gives
# them in the house's language with `translate`, so no table of ours stands behind the document.
WORDS = ["Sunny", "Clear, night", "Partly cloudy", "Cloudy", "Fog", "Rainy", "Pouring",
         "Lightning", "Lightning, rainy", "Snowy", "Snowy, rainy", "Hail", "Windy", "Exceptional"]
SUN, MOON, PARTLY, CLOUDY, FOG, RAIN, POUR, STORM, STORMRAIN, SNOW, SLEET, HAIL, WIND, EXC = range(1, 15)


def num(v):
    return round(v, 2)


def size(v):
    """A shape's width or height in percent of its group: whole percents are a plain string, the rest an `expr`."""
    v = num(v)
    return f"{int(v)}%" if v == int(v) and 1 <= v <= 100 else calc(f"{v}%")


def pts(ps):
    return [[num(min(max(x, 0), 100)), num(min(max(y, 0), 100))] for x, y in ps]




def _outline(parts, grow, n=360, limit=16):
    """The silhouette of `parts` (circles `("c", x, y, r)` and a pill `("p", x, y, w, h)`) grown by `grow`, in at most
    `limit` vertices (a polygon takes 16): rays from the centre meet the edge, then Douglas-Peucker with the least
    tolerance that fits."""
    def f(px, py):
        d = []
        for p in parts:
            if p[0] == "c":
                d.append(math.hypot(px - p[1], py - p[2]) - p[3])
            else:
                _, x, y, w, h = p
                qx, qy = abs(px - x) - (w - h) / 2, abs(py - y)
                d.append(math.hypot(max(qx, 0), qy) - h / 2 if qx > 0 else qy - h / 2)
        return min(d) - grow
    cx = sum(p[1] for p in parts) / len(parts)
    cy = sum(p[2] for p in parts) / len(parts)
    ring = []
    for k in range(n):
        a = 2 * math.pi * k / n
        lo, hi = 0.0, 200.0
        for _ in range(40):
            mid = (lo + hi) / 2
            lo, hi = (mid, hi) if f(cx + mid * math.cos(a), cy + mid * math.sin(a)) <= 0 else (lo, mid)
        ring.append((cx + lo * math.cos(a), cy + lo * math.sin(a)))

    def dp(pts, i, j, out, keep):
        (x1, y1), (x2, y2) = pts[i], pts[j % len(pts)]
        dx, dy = x2 - x1, y2 - y1
        norm = math.hypot(dx, dy) or 1e-9
        far, at = 0.0, -1
        for k in range(i + 1, j):
            px, py = pts[k % len(pts)]
            e = abs(dy * (px - x1) - dx * (py - y1)) / norm
            if e > far:
                far, at = e, k
        if far > keep:
            dp(pts, i, at, out, keep)
            out.append(at)
            dp(pts, at, j, out, keep)

    # split the closed ring at its two extreme points so each half is an open curve
    i0 = max(range(n), key=lambda k: ring[k][0])
    i1 = min(range(n), key=lambda k: ring[k][0])
    seq = ring[i0:] + ring[:i0]
    mid = (i1 - i0) % n
    for keep in [0.2 * 1.15 ** q for q in range(60)]:
        out = [0]
        dp(seq, 0, mid, out, keep)
        out.append(mid)
        dp(seq, mid, n, out, keep)
        if len(out) <= limit:
            return [seq[k] for k in out]


class Pic:
    """One picture in a 100x100 cell, as gates: a `shapes` group per condition, built only while its code is current,
    so its shapes are static records. The strip draws five of them from one repeat of cell boxes. Outlines are strokes
    of a class (a ring, a cloud, a triangle, a bolt), not an ink shape under a paper one."""

    def __init__(self, cv, s):
        self.cv, self.s, self.gates = cv, s, []

    def show(self, codes):
        """`hidden` of a part shown only on `codes`: outside their span, or in a gap of it."""
        codes = sorted(codes)
        cv, lo, hi = self.cv, codes[0], codes[-1]
        if lo == hi:
            return calc(f"{cv} != {lo}")
        terms = [f"({cv} < {lo})", f"({cv} > {hi})"]
        gap = [c for c in range(lo, hi + 1) if c not in codes]
        while gap:
            run = [gap.pop(0)]
            while gap and gap[0] == run[-1] + 1:
                run.append(gap.pop(0))
            terms.append(f"({cv} == {run[0]})" if len(run) == 1 else f"({cv} > {run[0] - 1}) * ({cv} < {run[-1] + 1})")
        return calc(" + ".join(terms) + " > 0")

    def gate(self, codes, shapes):
        self.gates.append({"type": "shapes", "width": "100%", "height": "100%", "hidden": self.show(codes),
                           "children": shapes})

    # --- shapes -------------------------------------------------------------------------

    def disc(self, cls, x, y, d):
        return self.pill(cls, x, y, d, d)

    def pill(self, cls, x, y, w, h):
        return {"type": "box", "class": cls, "at": [num(x), num(y)], "width": size(w), "height": size(h)}

    def poly(self, cls, points):
        return {"type": "polygon", "class": cls, "points": pts(points)}

    def bar(self, x, y, length, t, deg):
        """A straight stroke of thickness t, centred on (x, y), turned `deg` clockwise from vertical."""
        a = math.radians(deg)
        dx, dy = math.sin(a) * length / 2, -math.cos(a) * length / 2
        nx, ny = math.cos(a) * t / 2, math.sin(a) * t / 2
        return self.poly("pink", [(x - dx - nx, y - dy - ny), (x - dx + nx, y - dy + ny),
                                  (x + dx + nx, y + dy + ny), (x + dx - nx, y + dy - ny)])

    # --- parts: each returns the shapes back to front ------------------------------------

    def cloud(self, x, y, k):
        """An outlined cloud, wholly opaque: one polygon, paper inside and inked at the edge by its class."""
        parts = [("p", x, y + 9 * k, 84 * k, 26 * k), ("c", x - 17 * k, y - 2 * k, 17 * k),
                 ("c", x + 3 * k, y - 10 * k, 22 * k), ("c", x + 25 * k, y + 2 * k, 14 * k)]
        return [self.poly("cloud", _outline(parts, 0.0))]

    def sun(self, x, y, r, ray0, ray1, skip=()):
        t = self.s * 1.15
        # one ray drawn upright about the sun's centre, turned into each place
        rays = [{"type": "repeat", "count": 8 - len(skip), "children": [{
            "type": "polygon", "class": "pink", "at": [num(x), num(y)],
            "points": pts([(50 - t / 2, 50 - ray1), (50 + t / 2, 50 - ray1),
                           (50 + t / 2, 50 - ray0), (50 - t / 2, 50 - ray0)]),
            "rotate": calc("(i + 3*(i > 1))*45" if skip else "i*45")}]}]
        return rays + [self.disc("sunring", x, y, 2 * r + 2 * self.s)]

    def drops(self, xs, y0, length, t):
        n = len(xs)
        if n > 2:
            # one drop drawn at the middle, its box moved to each place
            step = (xs[-1] - xs[0]) / (n - 1)
            drop = self.bar(50, y0 + length / 2, length, t, -18)
            drop["at"] = {"x": calc(f"{num(xs[0])} + {num(step)}*i"), "y": 50}
            return [{"type": "repeat", "count": n, "children": [drop]}]
        return [self.bar(x, y0 + length / 2, length, t, -18) for x in xs]

    def flakes(self, xs, y, r, t):
        """An asterisk of three strokes at each x, one stroke turned into place."""
        stroke = self.poly("pink", [(50 - t / 2, 50 - r), (50 + t / 2, 50 - r), (50 + t / 2, 50 + r), (50 - t / 2, 50 + r)])
        stroke["rotate"] = calc("i*60")
        if len(xs) == 1:
            return [{"type": "repeat", "count": 3, "children": [dict(stroke, at=[num(xs[0]), y])]}]
        stroke["at"] = {"x": calc(f"{num(xs[0])} + {num((xs[-1] - xs[0]) / (len(xs) - 1))}*k"), "y": y}
        return [{"type": "repeat", "count": len(xs), "as": "k", "children": [
            {"type": "repeat", "count": 3, "children": [stroke]}]}]

    def bolt(self, x, y, h):
        w = h * 0.52
        pp = [(x - w / 2 + u * w, y - h / 2 + v * h) for u, v in
              [(0.58, 0.0), (0.0, 0.58), (0.42, 0.58), (0.30, 1.0), (1.0, 0.36), (0.58, 0.36)]]
        return [self.poly("pbolt", pp)]


def picture(cv, s):
    """Every condition's art, back to front, in a 100x100 cell."""
    c = Pic(cv, s)
    t = s * 1.2   # a rain stroke, a bar
    c.gate([SUN], c.sun(50, 50, 21, 31, 45))
    # partly cloudy: a smaller sun behind a cloud
    c.gate([PARTLY], c.sun(36, 35, 15, 22, 33, skip=(2, 3, 4)))
    # clear night: a crescent, three stars
    stars = [c.poly("pink", [(sx, sy - sr), (sx + sr * 0.65, sy), (sx, sy + sr), (sx - sr * 0.65, sy)])
             for sx, sy, sr in ((76, 26, 8), (86, 50, 5.5), (72, 72, 6.5))]
    c.gate([MOON], [c.disc("ink", 46, 50, 58), c.disc("paper", 62, 38, 50)] + stars)
    # cloudy: a second cloud behind
    c.gate([CLOUDY], c.cloud(32, 38, 0.62) + c.cloud(56, 60, 0.9))
    # a cloud over every kind of weather that falls; partly cloudy's is the cloudy cloud, lower and to the right
    y = 38 if cv == "code" else 36
    cl = c.cloud(50, y, 0.8)
    cl[0]["at"] = {"x": calc(f"50 + 10*({cv} == {PARTLY})"), "y": calc(f"50 + {62 - y}*({cv} == {PARTLY})")}
    c.gate([PARTLY, FOG, RAIN, POUR, STORM, STORMRAIN, SNOW, SLEET, HAIL], cl)
    c.gate([FOG], [c.pill("ink", 46 + (w - 56) * 0.3, y, w, t * 1.1) for y, w in ((66, 62), (77, 50), (88, 60))])
    c.gate([RAIN], c.drops((30, 50, 70), 64, 24, t))
    c.gate([POUR], c.drops((28, 43, 57, 72) if cv == "code" else (24, 37, 50, 63, 76), 62, 28, t * (0.85 if cv == "code" else 1.15)))
    c.gate([STORM], c.bolt(50, 72, 40))
    c.gate([STORMRAIN], c.bolt(50, 72, 38) + c.drops((24, 76), 66, 20, t))
    c.gate([SNOW], c.flakes((30, 50, 70), 80, 9.5, t * 0.75))
    c.gate([SLEET], c.flakes((50,), 80, 9.5, t * 0.75) + c.drops((28, 72), 66, 20, t))
    c.gate([HAIL], [c.disc("ink", x, y, 9 + s) for x, y in ((32, 76), (50, 88), (68, 76))])
    # windy: three strokes, two with a curl
    c.gate([WIND], [c.disc("ring", 78, 33, 20 + s * 2), c.disc("ring", 68, 74, 18 + s * 2),
                    c.pill("ink", 42, 40, 66, t * 1.2), c.pill("ink", 40, 56, 72, t * 1.2),
                    c.pill("ink", 36, 69, 54, t * 1.2)])
    # exceptional: a warning triangle
    c.gate([EXC], [c.poly("cloud", [(50, 14), (92, 86), (8, 86)]),
                   c.pill("ink", 50, 55, t * 1.5, 26), c.disc("ink", 50, 76, t * 1.9)])
    return c.gates


CLASSES = {
    "ink": {"background-color": "fg", "border-radius": "100mm"},
    "paper": {"background-color": "bg", "border-radius": "100mm"},
    "pink": {"fill-color": "fg"},
    "ring": {"background-color": "bg", "border-color": "fg", "border-width": "0.8mm", "border-radius": "100mm"},
    "sunring": {"background-color": "light", "border-color": "fg", "border-width": "0.8mm", "border-radius": "100mm"},
    "cloud": {"fill-color": "bg", "stroke-color": "fg", "stroke-width": "0.8mm"},
    "pbolt": {"fill-color": "light", "stroke-color": "fg", "stroke-width": "0.5mm"},
    "word": {"font": "title"},
    "small": {"font": "label"},
    "tick": {"font": "body"},
    "cell": {"width": "fill", "text-align": "center"},
    "sq": {"background-color": "fg"},
    "paper_sq": {"background-color": "bg"},
    "left": {"width": "fill", "text-align": "start"},
    "right": {"text-align": "end"},
}

# millimetres, regular and `wide` panels: the strip's cell, the hero picture
CELL, ART, HERO = (12.5, 27), (8, 26), (25, 34)


# the day chart, millimetres: regular and `wide` panels
CHART = {"w": (68, 54), "h": (12.5, 28), "axis": (14, 13)}
HOURS, HALF = 24, 12
TICK_PAD = 2  # mm, right of the track: the last two-digit label is wider than its hour


def chart(gid, wide, hidden):
    """The day chart: a header, the temperature curve over the rain bars in two shapes groups of twelve hours, 3-hour ticks."""
    w, h, ax = (CHART[k][wide] for k in ("w", "h", "axis"))
    half = (w - ax - TICK_PAD) / 2

    def group():
        """Both halves in one group: the rules once, then a repeat of twelve hours for each half."""
        step = 100 / HOURS

        def hours(side):
            k, off = "ab"[side], side * HALF
            x = calc(f"(i + {num(off + 0.5)})*{num(step)}")
            seg = {"type": "box", "class": "sq", "at": {"x": x, "y": calc("4 + p*0.5")},
                   "width": size(step + 0.1), "height": calc("2.5*1%"), "hidden": calc("h < 1")}
            join = {"type": "box", "class": "sq", "at": {"x": calc(f"(i + {off})*{num(step)}"), "y": calc("4 + p*0.5 + j*0.25")}, "width": size(0.7), "height": calc("(max(j, -j)*0.5 + 2.5)*1%"),
                "hidden": calc("j == 0")}
            bar = {"type": "box", "class": "sq", "at": {"x": x, "y": calc("100 - r*0.17")},
                   "width": size(step * 0.6), "height": calc("r*0.34*1%"), "hidden": calc("w < 1")}
            paper = {"type": "box", "class": "paper_sq", "at": {"x": x, "y": calc("100 - r*0.17 + 1.25")},
                     "width": size(step * 0.6 - 1.2), "height": calc("max(r*0.34 - 2.5, 0)*1%"),
                     "hidden": calc("w != 1")}
            # a dotted 1 mm/h line behind the bars; `hmark` is that amount's bar height, so a storm's scale squeezes it onto the baseline and hides it
            dash = {"type": "box", "class": "sq", "at": {"x": x, "y": calc("100 - hmark*0.34")}, "width": size(step * 0.3),
                    "height": calc("1*1%"), "hidden": calc("hmark < 8")}
            return {"type": "repeat", "count": HALF, "binding": {
                "p": {"$": f"hp_{k}"}, "j": {"$": f"hj_{k}"}, "h": {"$": f"hh_{k}"}, "r": {"$": f"hr_{k}"},
                "w": {"$": f"hw_{k}"}}, "children": ([dash] if wide else []) + [seg, join, bar, paper]}

        base = {"type": "box", "class": "sq", "at": [50, 98.4], "width": "100%", "height": calc("1.6*1%")}
        div = {"type": "box", "class": "sq", "at": [50, 62], "width": "100%", "height": calc("1.6*1%")}
        return {"type": "shapes", "id": f"{gid}_h", "width": f"{num(half * 2)}mm", "height": f"{h}mm",
                "children": [div, base, hours(0), hours(1)]}

    def ticks():
        """A label centred on each hour, in one shapes group of the width of the track and its padding (a label of a group costs a
        record, not a widget): the right padding lets the last two-digit label spill past the track without moving any hour."""
        pad = TICK_PAD
        scale = 100 / HOURS * 2 * half / (2 * half + pad)

        def side(half_name, off):
            return {"type": "repeat", "count": HALF, "binding": {"t": {"$": f"ht_{half_name}"}}, "children": [
                {"type": "label", "class": "tick", "at": {"x": calc(f"(i + {off + 0.5})*{num(scale)}"), "y": 50}, "text": read("t")}]}
        return {"type": "shapes", "width": f"{num(2 * half + pad)}mm", "height": "4.5mm", "children": [
            side("a", 0), side("b", HALF)]}

    # the axis column under the temperature labels: "Now" beside the track's left edge, which is the running hour
    spacer = {"type": "label", "class": ["tick", "right"], "width": f"{ax}mm", "text": "Now"}
    return {
        "type": "col", "id": gid, "width": f"{w}mm", "gap": "0.5mm", "hidden": hidden, "children": [
            {"type": "row", "width": "fill", "gap": "2mm", "children": [
                {"type": "label", "class": ["small", "left"], "text": read("htitle")},
                {"type": "label", "class": ["small", "right"], "text": read("htotal")},
                {"type": "label", "class": ["small", "right"], "text": read("hchance")}]},
            {"type": "row", "width": "fill", "gap": 0, "align": "start", "children": [
                {"type": "col", "width": f"{ax}mm", "height": f"{h}mm", "justify": "space-between", "children": [
                    {"type": "col", "width": "fill", "height": f"{num(h * 0.62)}mm", "justify": "space-between", "children": [
                        {"type": "label", "class": ["small", "right"], "width": "fill", "text": read("htop")},
                        {"type": "label", "class": ["small", "right"], "width": "fill", "text": read("hbot")}]},
                    # the rain band's axis: the full-scale amount with its unit at the top, the 1 mm/h line's mark; the integration scales in millimetres an hour whatever the house's unit
                    {"type": "box", "width": "fill", "height": f"{num(h * 0.38)}mm", "children": [
                        {"type": "label", "class": ["small", "right"], "width": "fill", "at": {"x": 50, "y": 16 if wide else 50},
                         "text": read("hscale")}] + ([
                        {"type": "label", "class": ["small", "right"], "width": "fill", "at": {"x": 50, "y": calc("min((100 - hmark*0.34 - 62)/0.38, 78)")},
                         "text": "1", "hidden": calc("hmark < 8")}] if wide else [])}]},
                group()]},
            {"type": "row", "width": "fill", "gap": 0, "children": [spacer, ticks()]},
        ]}


def build_doc():
    big = {"type": "box", "id": "art", "width": f"{HERO[0]}mm", "height": f"{HERO[0]}mm",
           "when": {"wide": {"width": f"{HERO[1]}mm", "height": f"{HERO[1]}mm"}},
           "children": picture("cond", 2.6)}
    # a column is as wide as its day name needs; the picture is a smaller square centred in it
    strip_art = {"type": "row", "id": "fart", "width": f"{CELL[0] * 5}mm", "height": f"{ART[0]}mm", "gap": 0,
                 "when": {"wide": {"width": f"{CELL[1] * 5}mm", "height": f"{ART[1]}mm"}}, "children": [{
                     "type": "repeat", "count": 5, "binding": {"code": {"$": "codes"}}, "children": [{
                         "type": "box", "width": f"{ART[0]}mm", "height": f"{ART[0]}mm",   # centred in a column by its margins
                         "margin-left": f"{num((CELL[0] - ART[0]) / 2)}mm", "margin-right": f"{num((CELL[0] - ART[0]) / 2 - 0.05)}mm",   # 0.05 mm less: five cells must not round past the row
                         "when": {"wide": {"width": f"{ART[1]}mm", "height": f"{ART[1]}mm", "margin-left": "0.4mm",
                                           "margin-right": "0.4mm"}},
                         "children": picture("code", 5.5)}]}]}

    def cells(text, cls, gid, height, wide_height=None, only=None):
        """Five texts in five equal columns, one shapes group (a label of a group costs a record, not a widget); its height is the line's."""
        group = {"type": "shapes", "id": gid, "width": f"{CELL[0] * 5}mm", "height": height, "when": {"wide": {"width": f"{CELL[1] * 5}mm"}},
                 "children": [{"type": "repeat", "count": 5, "binding": {"t": {"$": text}}, "children": [
                     {"type": "label", "class": cls, "at": {"x": calc("(i + 0.5) * 20"), "y": 50}, "text": read("t")}]}]}
        if wide_height:
            group["when"]["wide"]["height"] = wide_height
        if only:   # one of a pair, drawn on the regular panel ("regular") or the wide one: the board's copy drops the other
            group["hidden"] = only == "wide"
            group["when"]["wide"]["hidden"] = only == "regular"
        return group

    day = chart("day", 0, calc("view < 1")) | {"when": {"wide": {"hidden": True}}}
    day_wide = chart("day_wide", 1, True) | {"when": {"wide": {"hidden": False}}}
    strip = {"type": "col", "id": "strip", "width": "hug", "gap": "0.5mm", "align": "center",
             "hidden": calc("view > 0"), "when": {"wide": {"hidden": False}}, "children": [
        cells("days", "tick", "days_row", 18, 22, "regular"),  # day names: body, title on the wide panel
        cells("days", "word", "days_wide", 22, 22, "wide"),
        strip_art,
        cells("his", "word", "his_row", 22),
        cells("los", "small", "los_row", 14),
    ]}
    return {
        "lumilang": 1, "id": "weather_epaper", "classes": CLASSES,
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "2mm", "gap": 0,
            "when": {"wide": {"padding": "3mm", "gap": "1.5mm"}},
            "children": [
                {"type": "row", "width": "fill", "height": "fill", "gap": "4mm", "align": "center",
                 "when": {"wide": {"gap": "5mm", "justify": "center"}}, "children": [
                    big,
                    {"type": "col", "width": "46mm", "gap": "0.5mm", "justify": "center", "when": {
                        "wide": {"width": "44mm"}}, "children": [
                        {"type": "label", "id": "temp", "class": "cell", "style": {"font": "display"},
                         "text": read("temp")},
                        {"type": "label", "id": "word", "class": ["cell", "word"], "text": read("word")},
                        {"type": "label", "id": "place", "class": ["cell", "small"], "text": read("place")},
                        {"type": "label", "id": "detail", "class": ["cell", "small"], "text": read("detail")},
                    ]},
                    day_wide,
                ]},
                {"type": "col", "id": "slot", "width": "fill", "align": "center", "padding": "1.5mm",
                 "when": {"wide": {"padding": "2mm"}},
                 "on": {"tap": {"set": {"view": calc("view > 0 ? 0 : 1")}}},
                 "while": [{"state": "pressed", "background-color": "fg", "color": "bg"}], "children": [strip, day]},
            ],
        },
    }


def _scale(seen):
    """The temperature track's top and bottom: the window's extremes, a degree apart at least."""
    top, bot = (max(seen), min(seen)) if seen else (1.0, 0.0)
    if top - bot < 1:
        top, bot = (top + bot) / 2 + 0.5, (top + bot) / 2 - 0.5
    return top, bot


def _tick(hour):
    """An hour's label on every third hour of the day, else none."""
    return f"{hour % 24:02d}" if hour % 3 == 0 else ""


def _bar(a, c, full):
    """A rain bar's height and kind (2 likely, 1 only a chance) for an amount `a` and a chance `c`."""
    if a:
        return max(16, min(100, round(a * 100 / full))), 2 if c is None or c >= 50 else 1
    if c is not None and c >= 30:
        return 16, 1
    return 0, 0


def _track(temps, top, bot):
    """Each hour's height on the track (top down), whether it has a reading, and the step from the hour before."""
    p, h, j = [50] * 24, [0] * 24, [0] * 24
    for k, tk in enumerate(temps[:24]):
        if tk is not None:
            p[k], h[k] = round((top - tk) * 100 / (top - bot), 2), 1
            j[k] = round(p[k - 1] - p[k], 2) if k and h[k - 1] else 0
    return p, h, j


def day(temps, rain=None, prob=None, start=16, unit="mm"):
    """The hourly parts display-fleet-ha's forecast binding (forecast.py `hourly_parts`) makes of 24 hours from local hour
    `start`: the same rules on the same figures, as the two halves a repeat holds. `temps` may stop short or hold None."""
    rain, prob = rain or {}, prob or {}
    seen = [t for t in temps if t is not None]
    top, bot = _scale(seen)
    full = max([5.0, *rain.values()])
    p, h, j = _track(temps, top, bot)
    r, w, t = [0] * 24, [0] * 24, [""] * 24
    for k in range(24):
        r[k], w[k] = _bar(rain.get(k), prob.get(k), full)
        if (temps[k] if k < len(temps) else None) is not None or k in rain or k in prob:
            t[k] = _tick(start + k)
    out = {}
    for name, v in (("hp", p), ("hj", j), ("hh", h), ("hr", r), ("hw", w), ("ht", t)):
        out[f"{name}_a"], out[f"{name}_b"] = v[:12], v[12:]
    deg = lambda v: f"{math.floor(v + 0.5)}°"
    out["htop"], out["hbot"] = (deg(top), deg(bot)) if seen else ("", "")
    out["htitle"] = "Next 24 hours"
    out["hscale"], out["hmark"] = f"{full:g} mm/h", round(100 / full, 2)
    out["htotal"] = f"{round(sum(rain.values()), 1):g} {unit}" if seen else ""
    out["hchance"] = f"{round(max(prob.values()))} %" if prob else ""
    return out


def _wave(lo, hi, n=24, peak=14, start=16):
    """A day's temperatures from `lo` to `hi`, warmest at local hour `peak`."""
    return [round(lo + (hi - lo) * (1 + math.cos((start + k - peak) / 24 * 2 * math.pi)) / 2, 1) for k in range(n)]


# each scene: its 24 hours; the first is the mild dry day the plain state draws
SCENES = {
    "dry": dict(temps=_wave(9, 21), rain={}, prob={}),
    "drizzle": dict(temps=_wave(8, 13), rain={2: 0.1, 3: 0.2, 4: 0.3, 5: 0.2, 6: 0.1, 14: 0.2}, prob={
        2: 40, 3: 55, 4: 70, 5: 60, 6: 35, 14: 30}),
    "heavy": dict(temps=_wave(10, 15), rain={0: 1.2, 1: 3.4, 2: 6.8, 3: 8.2, 4: 5.1, 5: 2.0, 6: 0.8, 7: 0.3, 20: 1.5, 21: 2.4},
                  prob={k: 95 for k in (0, 1, 2, 3, 4, 5, 6)} | {7: 60, 20: 70, 21: 80}),
    "storm": dict(temps=_wave(17, 29), rain={3: 4.0, 4: 22.0, 5: 11.0, 6: 2.0}, prob={3: 70, 4: 100, 5: 100, 6: 60, 7: 20}),
    "hot": dict(temps=_wave(24, 38), rain={}, prob={}),
    "cold": dict(temps=_wave(-9, -2), rain={9: 0.4, 10: 0.6}, prob={9: 50, 10: 50}),
    "short": dict(temps=_wave(11, 16)[:9], rain={}, prob={}),
}
PLACES = {"dry": "Berlin", "drizzle": "Sankt Gallen-Winkeln", "heavy": "Villingen-Schwenningen-Oberer-Neckar-Süd",
          "storm": "", "hot": "Berlin", "cold": "Berlin", "short": "Berlin"}
FACE = {"dry": (PARTLY, 18), "drizzle": (RAIN, 9), "heavy": (POUR, 11), "storm": (STORMRAIN, 23), "hot": (SUN, 36),
        "cold": (SNOW, -4), "short": (CLOUDY, 12)}


def reading(code, temp, detail="64 %   12 km/h", scene="dry", place="Berlin", view=0):
    return {
        "temp": f"{temp}°", "cond": code, "word": WORDS[code - 1], "place": place, "detail": detail, "view": view,
        **day(**SCENES[scene]),
        "days": ["Today", "Tue", "Wed", "Thu", "Fri"],
        "codes": [code, RAIN, SUN, PARTLY, CLOUDY],
        "his": ["18°", "14°", "21°", "19°", "17°"],
        "los": ["9°", "8°", "11°", "10°", "7°"],
    }


def bindings(entity="weather.home"):
    """The `bindings` of display_fleet.show that feed this document from a weather entity."""
    now = f"state_attr('{entity}', "
    fc = {"forecast": entity, "days": 5}
    code = {c: i + 1 for i, c in enumerate(CONDS)} | {"windy-variant": WIND}
    return {
        "cond": {"entity_id": entity, "as": "number", "map": code, "default": EXC},
        "word": {"entity_id": entity, "as": "string", "translate": True, "default": ""},
        "temp": {"template": "{{ " + now + "'temperature') | round(0) | int }}°", "default": "–"},
        "place": {"entity_id": "zone.home", "attribute": "friendly_name", "as": "string", "map": {"Home": ""},
                  "default": ""},
        "detail": {"template": "{{ " + now + "'humidity') }} %   {{ " + now + "'wind_speed') }} {{ "
                   + now + "'wind_speed_unit') }}", "default": ""},
        "days": {**fc, "part": "days"},
        "codes": {**fc, "part": "glyphs", "map": code},
        "his": {**fc, "part": "highs"},
        "los": {**fc, "part": "lows"},
        **hourly_bindings(entity),
    }


def hourly_bindings(entity):
    """The day chart's: each array part twice (hours 0-11, 12-23 of the next 24), the four texts once."""
    hr = {"forecast": entity, "type": "hourly"}
    out = {}
    for key, part in (("hp", "pos"), ("hj", "jump"), ("hh", "has"), ("hr", "rain"), ("hw", "wet"), ("ht", "ticks")):
        for k, offset in (("a", 0), ("b", 12)):
            out[f"{key}_{k}"] = {**hr, "part": part, "hours": 12, "offset": offset}
    for key, part in (("hscale", "scale"), ("hmark", "mark"), ("htitle", "title"), ("htop", "top"), ("hbot", "bottom"), ("htotal", "total"), ("hchance", "chance")):
        out[key] = {**hr, "part": part}
    return out


STATE = reading(PARTLY, 18)
EXTRA = {}
for _n, (_c, _t) in FACE.items():
    EXTRA[f"weather-epaper-day-{_n}.state.json"] = reading(_c, _t, scene=_n, place=PLACES[_n], view=1)
for _i, _name in enumerate(CONDS):
    EXTRA[f"weather-epaper-{_name}.state.json"] = reading(_i + 1, [24, 6, 18, 12, 4, 11, 9, 16, 14, -3, 0, 2, 13, 35][_i])

if __name__ == "__main__":
    EXTRA["weather-epaper.bindings.json"] = bindings()
    sys.exit(main(__file__, build_doc, STATE, extra=EXTRA))
