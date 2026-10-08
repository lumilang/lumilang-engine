#!/usr/bin/env python3
"""Generate weather-epaper.lumi.json - a full-screen weather panel for 1-bit e-paper.

@req UI-99

One condition code (`cond`, 1..14; 0 is a day with no forecast) picks the art: every part of every picture is a `shapes`
child hidden unless its condition is current, so the screen changes only when the code does.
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

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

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
    return f"{int(v)}%" if v == int(v) and 1 <= v <= 100 else {"expr": f"{v}%"}


def pts(ps):
    return [[num(min(max(x, 0), 100)), num(min(max(y, 0), 100))] for x, y in ps]


class Canvas:
    """One picture's shapes. `strip` draws into a five-cell group read through `repeat`: the
    picture is a 100x100 cell and cell `i` of five sits at 20*i; else the group is the picture."""

    def __init__(self, cv, strip, s):
        self.cv, self.strip, self.s, self.out = cv, strip, s, []

    def show(self, codes):
        """`hidden` for a child shown only on `codes`; None when a part is always shown."""
        codes = sorted(codes)
        cv = self.cv
        if codes == list(range(codes[0], codes[-1] + 1)):
            lo, hi = codes[0], codes[-1]
            if lo == hi:
                return {"$": cv, "ne": lo}
            return {"expr": f"({cv} < {lo}) + ({cv} > {hi}) > 0"}
        return {"expr": " + ".join(f"({cv} == {c})" for c in codes) + " < 1"}

    def at(self, x, y):
        if not self.strip:
            return [num(x), num(y)]
        return {"x": {"expr": f"20*i + {num(x * 0.2)}"}, "y": num(y)}

    def disc(self, codes, cls, x, y, d):
        w, h = (d * 0.2, d) if self.strip else (d, d)
        self.out.append({"type": "box", "class": cls, "at": self.at(x, y), "width": size(w),
                         "height": size(h), "hidden": self.show(codes)})

    def pill(self, codes, cls, x, y, w, h):
        self.out.append({"type": "box", "class": cls, "at": self.at(x, y),
                         "width": size(w * 0.2 if self.strip else w), "height": size(h),
                         "hidden": self.show(codes)})

    def poly(self, codes, cls, points):
        """A polygon whose own box is the picture (a cell of the strip), so its points are the picture's."""
        node = {"type": "polygon", "class": cls, "points": pts(points), "hidden": self.show(codes)}
        if self.strip:
            node.update(at={"x": {"expr": "(i + 0.5) * 20"}, "y": 50}, width="20%", height="100%")
        self.out.append(node)

    def bar(self, codes, cls, x, y, length, t, deg):
        """A straight stroke of thickness t, centred on (x, y), turned `deg` clockwise from vertical."""
        a = math.radians(deg)
        dx, dy = math.sin(a) * length / 2, -math.cos(a) * length / 2
        nx, ny = math.cos(a) * t / 2, math.sin(a) * t / 2
        self.poly(codes, cls, [(x - dx - nx, y - dy - ny), (x - dx + nx, y - dy + ny),
                               (x + dx + nx, y + dy + ny), (x + dx - nx, y + dy - ny)])

    # --- parts -------------------------------------------------------------------------

    def cloud(self, codes, x, y, k):
        """An outlined cloud, wholly opaque: an inked silhouette grown by the stroke, then the paper one."""
        for grow, cls in ((self.s * 2, "ink"), (0, "paper")):
            g = grow
            self.pill(codes, cls, x, y + 9 * k, 84 * k + g, 26 * k + g)
            self.disc(codes, cls, x - 17 * k, y - 2 * k, 34 * k + g)
            self.disc(codes, cls, x + 3 * k, y - 10 * k, 44 * k + g)
            self.disc(codes, cls, x + 25 * k, y + 2 * k, 28 * k + g)

    def sun(self, codes, x, y, r, ray0, ray1, skip=()):
        t = self.s * 1.15
        for n in (n for n in range(8) if n not in skip):
            a = math.radians(n * 45)
            m = (ray0 + ray1) / 2
            self.bar(codes, "pink", x + math.sin(a) * m, y - math.cos(a) * m, ray1 - ray0, t, n * 45)
        self.disc(codes, "ink", x, y, 2 * r + 2 * self.s)
        self.disc(codes, "sun", x, y, 2 * r)

    def drops(self, codes, xs, y0, length, t):
        for x in xs:
            self.bar(codes, "pink", x, y0 + length / 2, length, t, -18)

    def flake(self, codes, x, y, r, t):
        for deg in (0, 60, 120):
            self.bar(codes, "pink", x, y, 2 * r, t, deg)

    def bolt(self, codes, x, y, h):
        w = h * 0.52
        p = [(0.62, 0), (0.08, 0.56), (0.46, 0.56), (0.30, 1.0), (0.94, 0.38), (0.54, 0.38), (1.0, 0)]
        pp = [(x - w / 2 + u * w, y - h / 2 + v * h) for u, v in p[:6]]
        pp = [(x - w / 2 + u * w, y - h / 2 + v * h) for u, v in
              [(0.58, 0.0), (0.0, 0.58), (0.42, 0.58), (0.30, 1.0), (1.0, 0.36), (0.58, 0.36)]]
        cx = sum(a for a, _ in pp) / len(pp)
        cy = sum(b for _, b in pp) / len(pp)
        grow = 1 + self.s * 0.075
        self.poly(codes, "pink", [(cx + (a - cx) * grow, cy + (b - cy) * grow) for a, b in pp])
        self.poly(codes, "psun", pp)


def picture(cv, strip, s):
    """Every condition's art, back to front, in a 100x100 cell."""
    c = Canvas(cv, strip, s)
    t = s * 1.2   # a rain stroke, a bar
    # sunny: the sun, large; partly cloudy: a smaller one behind a cloud
    c.sun([SUN], 50, 50, 21, 31, 45)
    c.sun([PARTLY], 36, 35, 15, 22, 33, skip=(2, 3, 4))
    c.cloud([PARTLY], 60, 62, 0.8)
    # clear night: a crescent, three stars
    c.disc([MOON], "ink", 46, 50, 58)
    c.disc([MOON], "paper", 62, 38, 50)
    for sx, sy, sr in ((76, 26, 7), (86, 50, 4.5), (72, 72, 5.5)):
        c.poly([MOON], "pink", [(sx, sy - sr), (sx + sr * 0.35, sy - sr * 0.35), (sx + sr, sy),
                                (sx + sr * 0.35, sy + sr * 0.35), (sx, sy + sr),
                                (sx - sr * 0.35, sy + sr * 0.35), (sx - sr, sy), (sx - sr * 0.35, sy - sr * 0.35)])
    # cloudy: a second cloud behind
    c.cloud([CLOUDY], 32, 38, 0.62)
    c.cloud([CLOUDY], 56, 60, 0.9)
    # a cloud over every kind of weather that falls
    c.cloud([FOG, RAIN, POUR, STORM, STORMRAIN, SNOW, SLEET, HAIL], 50, 38 if strip else 36, 0.8)
    for y, w in ((66, 62), (77, 50), (88, 60)):
        c.pill([FOG], "ink", 46 + (w - 56) * 0.3, y, w, t * 1.1)
    c.drops([RAIN], (30, 50, 70), 64, 24, t)
    c.drops([POUR], (28, 43, 57, 72) if strip else (24, 37, 50, 63, 76), 62, 28, t * (0.85 if strip else 1.15))
    c.drops([STORMRAIN], (24, 76), 66, 20, t)
    c.bolt([STORM], 50, 72, 40)
    c.bolt([STORMRAIN], 50, 72, 38)
    for x in (30, 50, 70):
        c.flake([SNOW], x, 80, 9.5, t * 0.75)
    c.flake([SLEET], 50, 80, 9.5, t * 0.75)
    c.drops([SLEET], (28, 72), 66, 20, t)
    for x, y in ((32, 76), (50, 88), (68, 76)):
        c.disc([HAIL], "ink", x, y, 9 + s)
    # windy: three strokes, two with a curl
    c.disc([WIND], "ink", 78, 33, 20 + s * 2)
    c.disc([WIND], "paper", 78, 33, 20 - s * 2)
    c.disc([WIND], "ink", 68, 74, 18 + s * 2)
    c.disc([WIND], "paper", 68, 74, 18 - s * 2)
    c.pill([WIND], "ink", 42, 40, 66, t * 1.2)
    c.pill([WIND], "ink", 40, 56, 72, t * 1.2)
    c.pill([WIND], "ink", 36, 68 + 1, 54, t * 1.2)
    # exceptional: a warning triangle
    c.poly([EXC], "pink", [(50, 8), (95, 88), (5, 88)])
    c.poly([EXC], "ppaper", [(50, 8 + s * 2.6), (95 - s * 2.9, 88 - s * 1.2), (5 + s * 2.9, 88 - s * 1.2)])
    c.pill([EXC], "ink", 50, 55, t * 1.5, 26)
    c.disc([EXC], "ink", 50, 76, t * 1.9)
    return c.out


CLASSES = {
    "ink": {"background_color": "fg", "border_radius": "100mm"},
    "paper": {"background_color": "bg", "border_radius": "100mm"},
    "sun": {"background_color": "light", "border_radius": "100mm"},
    "pink": {"fill_color": "fg"},
    "ppaper": {"fill_color": "bg"},
    "psun": {"fill_color": "light"},
    "word": {"font": "title"},
    "small": {"font": "label"},
    "cell": {"width": "fill", "text_align": "center"},
    "sq": {"background_color": "fg"},
    "paper_sq": {"background_color": "bg"},
    "left": {"width": "fill", "text_align": "start"},
    "right": {"text_align": "end"},
}

# millimetres, regular and `wide` panels: the strip's cell, the hero picture
CELL, HERO = (12.5, 27), (25, 40)


def group(gid, size, shapes):
    return {"type": "shapes", "id": gid, "width": f"{size[0]}mm", "height": f"{size[1]}mm", "children": shapes}


# the day chart, millimetres: regular and `wide` panels
CHART = {"w": (66, 52), "h": (16, 34), "axis": (6.5, 8)}
HOURS, HALF = 24, 12


def chart(gid, wide, hidden):
    """The day chart: a header, the temperature curve over the rain bars in two shapes groups of twelve hours, 3-hour ticks."""
    w, h, ax = (CHART[k][wide] for k in ("w", "h", "axis"))
    half = (w - ax) / 2
    step = 100 / HALF

    def group(side):
        k = "ab"[side]
        seg = {"type": "box", "class": "sq", "at": {"x": {"expr": f"(i + 0.5)*{num(step)}"}, "y": {"expr": "4 + p*0.5"}},
               "width": size(step + 0.1), "height": {"expr": "2.5*1%"}, "hidden": {"expr": "h < 1"}}
        join = {"type": "box", "class": "sq", "at": {"x": {"expr": f"i*{num(step)}"}, "y": {
            "expr": "4 + p*0.5 + j*0.25"}}, "width": size(1.4), "height": {"expr": "(max(j, -j)*0.5 + 2.5)*1%"},
            "hidden": {"expr": "j == 0"}}
        bar = {"type": "box", "class": "sq", "at": {"x": {"expr": f"(i + 0.5)*{num(step)}"},
                    "y": {"expr": "100 - r*0.17"}}, "width": size(step * 0.6),
                    "height": {"expr": "r*0.34*1%"}, "hidden": {"expr": "w < 1"}}
        paper = {"type": "box", "class": "paper_sq", "at": {"x": {"expr": f"(i + 0.5)*{num(step)}"},
                 "y": {"expr": "100 - r*0.17 + 1.25"}}, "width": size(step * 0.6 - 2.4),
                 "height": {"expr": "max(r*0.34 - 2.5, 0)*1%"}, "hidden": {"expr": "w != 1"}}
        base = {"type": "box", "class": "sq", "at": [50, 98.4], "width": "100%", "height": {"expr": "1.6*1%"}}
        div = {"type": "box", "class": "sq", "at": [50, 62], "width": "100%", "height": {"expr": "1.6*1%"}}
        return {"type": "shapes", "id": f"{gid}_{k}", "width": f"{num(half)}mm", "height": f"{h}mm", "children": [
            div, base, {"type": "repeat", "count": HALF, "binding": {
                "p": {"$": f"hp_{k}"}, "j": {"$": f"hj_{k}"}, "h": {"$": f"hh_{k}"}, "r": {"$": f"hr_{k}"}, "w": {"$": f"hw_{k}"}},
                "children": [seg, join, bar, paper]}]}

    def ticks(k):
        """A label three columns wide centred on each hour, so two digits fit where one column holds one."""
        pad = 3  # mm: the last label is wider than its column and spills past the half
        return {"type": "box", "width": f"{num(half + pad)}mm", "height": "4mm", "children": [{
            "type": "repeat", "count": HALF, "binding": {"t": {"$": f"ht_{k}"}}, "children": [
                {"type": "label", "class": ["cell", "small"], "width": f"{num(half / 4)}mm",
                 "at": {"x": {"expr": f"(i + 0.5)*{num(step * half / (half + pad))}"}, "y": 50},
                 "text": {"$": "t"}}]}]}

    spacer = {"type": "box", "width": f"{ax}mm", "height": 1}
    return {
        "type": "col", "id": gid, "width": f"{w}mm", "gap": "0.5mm", "hidden": hidden, "children": [
            {"type": "row", "width": "fill", "gap": "2mm", "children": [
                {"type": "label", "class": ["small", "left"], "text": {"$": "htitle"}},
                {"type": "label", "class": ["small", "right"], "text": {"$": "htotal"}},
                {"type": "label", "class": ["small", "right"], "text": {"$": "hchance"}}]},
            {"type": "row", "width": "fill", "gap": 0, "align": "start", "children": [
                {"type": "col", "width": f"{ax}mm", "height": f"{num(h * 0.62)}mm", "justify": "space_between", "children": [
                    {"type": "label", "class": ["small", "right"], "width": "fill", "text": {"$": "htop"}},
                    {"type": "label", "class": ["small", "right"], "width": "fill", "text": {"$": "hbot"}}]},
                group(0), group(1)]},
            {"type": "row", "width": "fill", "gap": 0, "children": [spacer, ticks("a"), ticks("b")]},
        ]}


def build_doc():
    big = group("art", (HERO[0], HERO[0]), picture("cond", False, 2.6))
    big["when"] = {"wide": {"width": f"{HERO[1]}mm", "height": f"{HERO[1]}mm"}}
    big["binding"] = {}
    del big["binding"]
    strip_art = group("fart", (CELL[0] * 5, CELL[0]), [{
        "type": "repeat", "count": 5, "binding": {"code": {"$": "codes"}},
        "children": picture("code", True, 5.5)}])
    strip_art["when"] = {"wide": {"width": f"{CELL[1] * 5}mm", "height": f"{CELL[1]}mm"}}

    def cells(text, cls, gid):
        return {"type": "row", "id": gid, "width": f"{CELL[0] * 5}mm", "gap": 0, "when": {
            "wide": {"width": f"{CELL[1] * 5}mm"}}, "children": [{
                "type": "repeat", "count": 5, "binding": {"t": {"$": text}}, "children": [
                    {"type": "label", "class": ["cell", cls], "text": {"$": "t"}}]}]}

    day = chart("day", 0, {"expr": "view < 1"}) | {"when": {"wide": {"hidden": True}}}
    day_wide = chart("day_wide", 1, True) | {"when": {"wide": {"hidden": False}}}
    strip = {"type": "col", "id": "strip", "width": "hug", "gap": "0.5mm", "align": "center",
             "hidden": {"expr": "view > 0"}, "when": {"wide": {"hidden": False}}, "children": [
        cells("days", "small", "days_row"),
        strip_art,
        cells("his", "word", "his_row"),
        cells("los", "small", "los_row"),
    ]}
    return {
        "lumilang": 1, "id": "weather_epaper", "classes": CLASSES,
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "1.5mm",
            "children": [
                {"type": "row", "width": "fill", "height": "fill", "gap": "4mm", "align": "center",
                 "when": {"wide": {"gap": "5mm", "justify": "center"}}, "children": [
                    big,
                    {"type": "col", "width": "46mm", "gap": "0.5mm", "justify": "center", "when": {
                        "wide": {"width": "44mm"}}, "children": [
                        {"type": "label", "id": "temp", "class": "cell", "style": {"font": "display"},
                         "text": {"$": "temp"}},
                        {"type": "label", "id": "word", "class": ["cell", "word"], "text": {"$": "word"}},
                        {"type": "label", "id": "place", "class": ["cell", "small"], "text": {"$": "place"}},
                        {"type": "label", "id": "detail", "class": ["cell", "small"], "text": {"$": "detail"}},
                    ]},
                    day_wide,
                ]},
                {"type": "box", "id": "rule", "width": "fill", "height": 2, "style": {"background_color": "outline"}},
                {"type": "col", "id": "slot", "width": "fill", "align": "center",
                 "on": {"tap": {"set": {"view": {"expr": "view > 0 ? 0 : 1"}}}},
                 "while": [{"state": "pressed", "background_color": "fg", "color": "bg"}], "children": [strip, day]},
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
    for key, part in (("htitle", "title"), ("htop", "top"), ("hbot", "bottom"), ("htotal", "total"), ("hchance", "chance")):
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
