#!/usr/bin/env python3
"""door-today: the day at the front door on a 7.5-inch 1-bit e-paper, 800x480: the sky over the street drawn as an
engraving (hatched sky, clouds, rain or sun), what to take along, today's appointments and the next days.

    python3 generate.py [--check]
"""
import json
import math
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
W, H = 800, 480
WINDOW = (432, 24, 344, 252)       # x, y, w, h of the drawn view over the street, panel pixels


def pct(value, whole):
    return round(value * 100 / whole, 2)


def num(value):
    text = f"{value:.2f}".rstrip("0").rstrip(".")
    return "0" if text == "-0" else text


def path(contours, cls, hidden=None):
    """contours: lists of (cmd, points); one filled path, its view the points' own bounds."""
    xs, ys, parts = [], [], []
    for contour in contours:
        for cmd, points in contour:
            parts.append(cmd + " ".join(f"{num(x)} {num(y)}" for x, y in points))
            xs += [x for x, _ in points]
            ys += [y for _, y in points]
        parts.append("Z")
    # whole-pixel bounds: a fractional width is not a pixel width
    x0, y0, x1, y1 = math.floor(min(xs)), math.floor(min(ys)), math.ceil(max(xs)), math.ceil(max(ys))
    node = {"type": "path", "class": cls, "d": "".join(parts), "view": [x0, y0, x1 - x0, y1 - y0],
            "width": x1 - x0, "height": y1 - y0, "at": [pct((x0 + x1) / 2, W), pct((y0 + y1) / 2, H)]}
    if hidden:
        node["hidden"] = hidden
    return node


def circle(x, y, radius):
    handle = 0.5523 * radius   # a quarter circle as one cubic
    return [("M", [(x + radius, y)]),
            ("C", [(x + radius, y + handle), (x + handle, y + radius), (x, y + radius)]),
            ("C", [(x - handle, y + radius), (x - radius, y + handle), (x - radius, y)]),
            ("C", [(x - radius, y - handle), (x - handle, y - radius), (x, y - radius)]),
            ("C", [(x + handle, y - radius), (x + radius, y - handle), (x + radius, y)])]


def rect(x, y, w, h):
    return [("M", [(x, y), (x + w, y), (x + w, y + h), (x, y + h)])]


def poly(points):
    return [("M", points)]


def box(x, y, w, h, cls, hidden=None):
    node = {"type": "box", "class": cls, "width": w, "height": h, "at": [pct(x + w / 2, W), pct(y + h / 2, H)]}
    if hidden:
        node["hidden"] = hidden
    return node


def cloud(x, y, size, hidden, ink=3, dark=None):
    """A cumulus as a union of discs: ink discs a stroke larger, paper discs over them, a flat base. `dark`: shown instead
    while it holds, a rain cloud: ink all through, a paper rim lit from the upper left."""
    lobes = [(-0.62, 0.12, 0.34), (-0.25, -0.18, 0.46), (0.22, -0.3, 0.52), (0.62, 0.02, 0.38)]   # across, down, radius: shares of size
    outer = [circle(x + across * size, y + down * size, radius * size + ink) for across, down, radius in lobes]
    outer.append(rect(x - 0.62 * size, y + 0.1 * size - ink, 1.24 * size, 0.36 * size + 2 * ink))
    inner = [circle(x + across * size, y + down * size, radius * size) for across, down, radius in lobes]
    inner.append(rect(x - 0.62 * size, y + 0.1 * size, 1.24 * size, 0.36 * size))
    nodes = [path(outer, "ink", hidden), path(inner, "paper", f"{{({hidden[1:-1]})||({dark})}}" if dark else hidden)]
    if dark:
        rim = [circle(x + (across - 0.05) * size, y + (down - 0.07) * size, radius * size * 0.86) for across, down, radius in lobes[1:3]]
        shade = [circle(x + (across + 0.02) * size, y + down * size, radius * size * 0.84) for across, down, radius in lobes[1:3]]
        shown = f"{{({hidden[1:-1]})||!({dark})}}"
        nodes += [path(rim, "paper", shown), path(shade, "ink", shown)]
    return nodes


def sun(cx, cy, r, hidden):
    rays = []
    for index in range(16):
        angle = index * math.pi / 8
        long = 1.8 if index % 2 == 0 else 1.5
        a, b = angle - 0.075, angle + 0.075
        rays.append(poly([(cx + math.cos(a) * r * 1.25, cy + math.sin(a) * r * 1.25), (cx + math.cos(angle) * r * long, cy + math.sin(angle) * r * long),
                          (cx + math.cos(b) * r * 1.25, cy + math.sin(b) * r * 1.25)]))
    halo = [circle(cx, cy, r * 1.25 + 2)]
    return [path(halo, "paper", hidden), path(rays, "ink", hidden), path([circle(cx, cy, r + 3)], "ink", hidden), path([circle(cx, cy, r)], "paper", hidden)]


def rain(x0, y0, x1, y1, hidden, pitch=11, length=14):
    """Slanted strokes in rows, every other row shifted: one path per row."""
    nodes, row = [], 0
    y = y0
    while y < y1:
        strokes, x = [], x0 + (pitch / 2 if row % 2 else 0) + (row * 3) % 7
        while x < x1:
            strokes.append(poly([(x, y), (x + 1.8, y), (x - 3.7, y + length), (x - 5.5, y + length)]))
            x += pitch
        nodes.append(path(strokes, "ink", hidden))
        y += length + 6
        row += 1
    return nodes


def sky(x, y, w, h):
    """An engraver's sky: rules a pixel high, close at the top and opening towards the roofs; the clear sky opens faster."""
    def rules(first, grow, count, hidden):
        return {"type": "repeat", "count": count, "children": [
            {"type": "box", "class": "inkbox", "width": w, "height": 1, "hidden": hidden,
             "at": [pct(x + w / 2, W), f"{{({y} + {first} + i*{first} + i*i*{grow})/{H / 100:g}}}"]}]}
    rain_count = 0
    while 3 + rain_count * 3 + rain_count * rain_count * 0.03 < h - 4:
        rain_count += 1
    clear_count = 0
    while 4 + clear_count * 4 + clear_count * clear_count * 0.35 < h * 0.6:
        clear_count += 1
    return [box(x, y, w, h, "paperbox"), rules(3, 0.03, rain_count, "{cond<3}"), rules(4, 0.35, clear_count, "{cond>2}")]


def street(x0, base, width):
    """Row houses under the sky: gables and flat fronts, chimneys, tiled roofs, windows and a door."""
    ink, paper, tiles = [], [], []
    fronts = [(0, 72, 50, "gable"), (72, 62, 64, "flat"), (134, 78, 54, "gable"), (212, 64, 70, "flat"), (276, 68, 48, "gable")]
    for left, wide, tall, roof in fronts:
        x, top = x0 + left, base - tall
        wide = min(wide, x0 + width - x)
        if roof == "gable":
            ink.append(poly([(x - 4, top), (x + wide / 2, top - 32), (x + wide + 4, top), (x + wide + 2, base), (x - 2, base)]))
            ink.append(rect(x + wide * 0.7, top - 30, 9, 24))
            for row in range(1, 4):
                ry = top - 32 + row * 8
                half = (row * 8) * (wide / 2 + 4) / 32
                tiles.append(rect(x + wide / 2 - half + 4, ry, 2 * half - 8, 1.5))
        else:
            ink.append(rect(x, top, wide, base - top))
            ink.append(rect(x - 3, top - 7, wide + 6, 8))
        rows = 2 if tall < 80 else 3
        for row in range(rows):
            for column in range(2):
                wx = x + wide * (0.18 + 0.44 * column)
                wy = top + 10 + row * 22
                if wy + 14 < base - 6:
                    paper.append(rect(wx, wy, wide * 0.2, 13))
                    ink.append(rect(wx + wide * 0.1 - 0.75, wy, 1.5, 13))
    door = fronts[2]
    dx = x0 + door[0] + door[1] / 2 - 8
    paper.append(rect(dx, base - 26, 16, 26))
    return [path(ink, "ink"), path(tiles, "paper"), path(paper, "paper")]


def scene():
    x, y, w, h = WINDOW
    base = y + h
    nodes = sky(x, y, w, h)
    nodes += sun(x + w * 0.72, y + 70, 32, "{cond>2}")
    nodes += cloud(x + w * 0.40, y + 104, 64, "{cond!=2}", ink=3)
    nodes += cloud(x + w * 0.66, y + 88, 92, "{cond<3}", dark="cond>3")
    nodes += cloud(x + w * 0.22, y + 74, 62, "{cond<3}", dark="cond>3")
    nodes += rain(x + 12, y + 132, x + w - 6, base - 4, "{cond<4}")
    nodes += street(x, base, w)
    nodes += [box(x - 4, y - 4, w + 8, 4, "inkbox"), box(x - 4, y + h, w + 8, 4, "inkbox"),
              box(x - 4, y, 4, h, "inkbox"), box(x + w, y, 4, h, "inkbox")]
    return nodes


def mini(cx, cy, code_key):
    """The next days' pictures, small: a sun, a cloud, rain under a cloud."""
    nodes = sun(cx, cy, 11, f"{{{code_key}!=1}}")
    nodes += [path([circle(cx + 9, cy - 8, 8)], "ink", f"{{{code_key}!=2}}"), path([circle(cx + 9, cy - 8, 6)], "paper", f"{{{code_key}!=2}}")]
    for code in (2, 3, 4):
        nodes += cloud(cx - (4 if code == 2 else 0), cy + (4 if code == 2 else 0), 30 if code > 2 else 24, f"{{{code_key}!={code}}}", ink=2)[:2]
    nodes.append(path([poly([(cx - 9 + 7 * k, cy + 13), (cx - 7.6 + 7 * k, cy + 13), (cx - 11 + 7 * k, cy + 22), (cx - 12.4 + 7 * k, cy + 22)]) for k in range(4)],
                       "ink", f"{{{code_key}!=4}}"))
    return nodes


NUMERALS = json.loads((HERE / "numerals.json").read_text())   # Hanken Grotesk 650 at 150 px, baked once (OFL)


def numeral(left, baseline, key):
    """`key` (-99..99) in large figures with a degree sign, left-aligned at `left`: each figure is ten paths in one place, nine hidden."""
    advance = NUMERALS["advance"]
    negative, tens = f"({key}<0)", f"(abs({key})>=10)"
    slots = [("-", "-", f"{{!{negative}}}", "0"),
             *[(str(d), "t", f"{{!{tens}||floor(abs({key})/10)%10!={d}}}", f"{negative}*{NUMERALS['glyphs']['-'][0]}") for d in range(10)],
             *[(str(d), "o", f"{{abs({key})%10!={d}}}", f"{negative}*{NUMERALS['glyphs']['-'][0]}+{tens}*{advance}") for d in range(10)],
             ("°", "°", None, f"{negative}*{NUMERALS['glyphs']['-'][0]}+{tens}*{advance}+{advance}")]
    nodes = []
    for char, _, hidden, offset in slots:
        d = NUMERALS["glyphs"][char][1]
        values = [float(v) for v in __import__("re").findall(r"-?\d+(?:\.\d+)?", d)]
        xs, ys = values[0::2], values[1::2]
        x0, y0, x1, y1 = math.floor(min(xs)), math.floor(min(ys)), math.ceil(max(xs)), math.ceil(max(ys))
        node = {"type": "path", "class": "ink", "d": d, "view": [x0, y0, x1 - x0, y1 - y0], "width": x1 - x0, "height": y1 - y0,
                "at": [pct(left + (x0 + x1) / 2, W) if offset == "0" else f"{{({left}+{(x0 + x1) / 2:g}+{offset})/{W / 100:g}}}", pct(baseline + (y0 + y1) / 2, H)]}
        if hidden:
            node["hidden"] = hidden
        nodes.append(node)
    return nodes


WORDS = {
    "en": {"today": "Today", "next": "Next days", "updated": "Updated", "battery": "Battery"},
    "de": {"today": "Heute", "next": "Nächste Tage", "updated": "Stand", "battery": "Akku"},
}
# A day under "Next days" is a key: a tap shows that day in the top half (`pick` 1-4) and a second tap brings today back.
DAY_KEY = {"width": 84, "height": 116, "while": [{"state": "pressed", "background-color": "fg"}]}   # the press is the only feedback e-paper gives


def document(lang):
    words = WORDS[lang]
    shapes = scene()
    # the agenda's rule lines and the next days' frames
    for row in range(4):
        shapes.append(box(24, 352 + row * 30, 376, 1, "inkbox", f"{{count<={row}}}"))
    for column in range(4):
        if column:
            shapes.append(box(456 + column * 84, 336, 1, 112, "inkbox"))
        shapes.append(box(456 + column * 84 + 8, 332, 68, 4, "inkbox", f"{{pick!={column + 1}}}"))   # the day shown above
        shapes += mini(456 + column * 84 + 42, 372, f"code{column + 1}")
    shapes.append(box(0, 452, W, 1, "inkbox"))
    battery_x = 700
    shapes += [box(battery_x, 460, 30, 14, "frame"), box(battery_x + 30, 464, 3, 6, "inkbox")]
    shapes.append({"type": "box", "class": "inkbox", "width": "{max(1, round(battery*24/100))}", "height": 8,
                   "at": [f"{{({battery_x + 3}+max(1, round(battery*24/100))/2)/8}}", pct(467, H)]})
    labels = []

    def label(text, x, y, width, cls=None, align="start", hidden=None):
        node = {"type": "label", "text": text, "width": width, "text-align": align, "at": [pct(x + width / 2, W), pct(y, H)]}
        if cls:
            node["class"] = cls
        if hidden:
            node["hidden"] = hidden
        labels.append(node)

    shapes += numeral(22, 168, "temp")
    label("{day}", 28, 40, 380, "data")
    label("{range}", 262, 104, 150, "data")
    label("{feel}", 262, 132, 150, "small")
    label("{say}", 28, 202, 390, "line")
    label("{take}", 28, 234, 390, "data")
    label("{later}", 28, 262, 390, "small")
    label("{when}", 28, 312, 380, "line")
    for row in range(4):
        label(f"{{at{row + 1}}}", 28, 338 + row * 30, 70, "small", hidden=f"{{count<={row}}}")
        label(f"{{what{row + 1}}}", 100, 338 + row * 30, 300, "data", hidden=f"{{count<={row}}}")
    label("{free}", 28, 338, 372, "data", hidden="{count>0}")
    label(words["next"], 456, 312, 300, "line")
    for column in range(4):
        cx = 456 + column * 84
        label(f"{{name{column + 1}}}", cx, 408, 84, "small", "center")
        label(f"{{hi{column + 1}}}° {{lo{column + 1}}}°", cx, 432, 84, "data", "center")
    keys = [{"type": "box", "id": f"day{column + 1}", **DAY_KEY, "at": [pct(456 + column * 84 + 42, W), pct(392, H)],
             "on": {"tap": {"set": {"pick": f"{{pick=={column + 1}?0:{column + 1}}}"}, "emit": "door.day"}}} for column in range(4)]
    label(f"{words['updated']} {{stamp}}", 28, 466, 300, "small")
    label(f"{words['battery']} {{battery}} %", 520, 466, 172, "small", "end")
    return {
        "lumilang": 1, "id": "door_today" + ("_de" if lang == "de" else ""),
        "classes": {
            "ink": {"fill-color": "fg"}, "paper": {"fill-color": "bg"}, "inkbox": {"background-color": "fg"}, "paperbox": {"background-color": "bg"},
            "frame": {"background-color": "bg", "border-color": "fg", "border-width": 2},
            "page": {"background-color": "bg"},
            "line": {"font": "title", "color": "fg"},
            "data": {"font": "body", "color": "fg"}, "small": {"font": "label", "color": "fg"},
        },
        "root": {"type": "box", "class": "page", "width": "fill", "height": "fill", "children": [
            {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%", "children": shapes},
            *labels, *keys]},
    }


DAYS = {
    "en": [
        dict(day="Thursday, 14 November", temp=9, range="11° / 6°", feel="feels like 6°", cond=4, say="Rain from 15:00", take="Take the umbrella.",
             later="Dry again after 19:00", count=3, at1="07:40", what1="School bus", at2="16:30", what2="Swimming lesson", at3="19:00", what3="Choir",
             at4="", what4="", free="Nothing planned", names=["Fri", "Sat", "Sun", "Mon"], codes=[1, 2, 3, 4], his=[12, 10, 8, 9], los=[4, 5, 3, 6]),
        dict(day="Friday, 15 November", temp=7, range="12° / 4°", feel="feels like 5°", cond=1, say="Sunny all day", take="Cold morning: gloves.",
             later="Sunset at 16:41", count=2, at1="08:15", what1="Dentist", at2="17:00", what2="Pick up the cake",
             at3="", what3="", at4="", what4="", free="Nothing planned", names=["Sat", "Sun", "Mon", "Tue"], codes=[2, 3, 4, 3], his=[10, 8, 9, 10], los=[5, 3, 6, 5]),
        dict(day="Saturday, 16 November", temp=8, range="10° / 5°", feel="feels like 5°", cond=2, say="Sun and clouds", take="Wind from the west.",
             later="Clouds after noon", count=0, at1="", what1="", at2="", what2="", at3="", what3="", at4="", what4="",
             free="Nothing planned. A free day.", names=["Sun", "Mon", "Tue", "Wed"], codes=[3, 4, 3, 1], his=[8, 9, 10, 11], los=[3, 6, 5, 4]),
    ],
    "de": [
        dict(day="Donnerstag, 14. November", temp=9, range="11° / 6°", feel="gefühlt 6°", cond=4, say="Regen ab 15 Uhr", take="Schirm mitnehmen.",
             later="Ab 19 Uhr wieder trocken", count=3, at1="07:40", what1="Schulbus", at2="16:30", what2="Schwimmkurs", at3="19:00", what3="Chor",
             at4="", what4="", free="Nichts geplant", names=["Fr", "Sa", "So", "Mo"], codes=[1, 2, 3, 4], his=[12, 10, 8, 9], los=[4, 5, 3, 6]),
        dict(day="Freitag, 15. November", temp=7, range="12° / 4°", feel="gefühlt 5°", cond=1, say="Den ganzen Tag Sonne", take="Kalter Morgen: Handschuhe.",
             later="Sonnenuntergang 16:41", count=2, at1="08:15", what1="Zahnarzt", at2="17:00", what2="Kuchen abholen",
             at3="", what3="", at4="", what4="", free="Nichts geplant", names=["Sa", "So", "Mo", "Di"], codes=[2, 3, 4, 3], his=[10, 8, 9, 10], los=[5, 3, 6, 5]),
        dict(day="Samstag, 16. November", temp=8, range="10° / 5°", feel="gefühlt 5°", cond=2, say="Sonne und Wolken", take="Wind aus Westen.",
             later="Ab Mittag Wolken", count=0, at1="", what1="", at2="", what2="", at3="", what3="", at4="", what4="",
             free="Nichts geplant. Ein freier Tag.", names=["So", "Mo", "Di", "Mi"], codes=[3, 4, 3, 1], his=[8, 9, 10, 11], los=[3, 6, 5, 4]),
    ],
}


# The days after Saturday, for a tap under "Next days": their own weather and plans, as the server would send them.
LATER = {
    "en": [
        dict(day="Sunday, 17 November", temp=5, range="8° / 3°", feel="feels like 2°", cond=3, say="Grey, but dry", take="A warm jacket.",
             later="Fog in the morning", count=1, at1="11:00", what1="Grandma's birthday", at2="", what2="", at3="", what3="", at4="", what4="",
             free="Nothing planned"),
        dict(day="Monday, 18 November", temp=7, range="9° / 6°", feel="feels like 4°", cond=4, say="Rain most of the day", take="Boots and the umbrella.",
             later="Heaviest around noon", count=2, at1="07:40", what1="School bus", at2="18:00", what2="Football", at3="", what3="", at4="", what4="",
             free="Nothing planned"),
        dict(day="Tuesday, 19 November", temp=7, range="10° / 5°", feel="feels like 5°", cond=3, say="Clouds, mild", take="No umbrella needed.",
             later="A little sun at sunset", count=2, at1="07:40", what1="School bus", at2="16:30", what2="Swimming lesson", at3="", what3="", at4="", what4="",
             free="Nothing planned"),
        dict(day="Wednesday, 20 November", temp=4, range="11° / 4°", feel="feels like 1°", cond=1, say="Clear and cold", take="Scrape the car first.",
             later="Frost before 8:00", count=2, at1="07:40", what1="School bus", at2="15:00", what2="Library", at3="", what3="", at4="", what4="",
             free="Nothing planned"),
    ],
    "de": [
        dict(day="Sonntag, 17. November", temp=5, range="8° / 3°", feel="gefühlt 2°", cond=3, say="Grau, aber trocken", take="Warme Jacke.",
             later="Morgens Nebel", count=1, at1="11:00", what1="Omas Geburtstag", at2="", what2="", at3="", what3="", at4="", what4="",
             free="Nichts geplant"),
        dict(day="Montag, 18. November", temp=7, range="9° / 6°", feel="gefühlt 4°", cond=4, say="Fast den ganzen Tag Regen", take="Stiefel und Schirm.",
             later="Am stärksten um Mittag", count=2, at1="07:40", what1="Schulbus", at2="18:00", what2="Fußball", at3="", what3="", at4="", what4="",
             free="Nichts geplant"),
        dict(day="Dienstag, 19. November", temp=7, range="10° / 5°", feel="gefühlt 5°", cond=3, say="Wolken, mild", take="Kein Schirm nötig.",
             later="Zum Sonnenuntergang etwas Sonne", count=2, at1="07:40", what1="Schulbus", at2="16:30", what2="Schwimmkurs", at3="", what3="", at4="", what4="",
             free="Nichts geplant"),
        dict(day="Mittwoch, 20. November", temp=4, range="11° / 4°", feel="gefühlt 1°", cond=1, say="Klar und kalt", take="Erst das Auto freikratzen.",
             later="Bis 8 Uhr Frost", count=2, at1="07:40", what1="Schulbus", at2="15:00", what2="Bücherei", at3="", what3="", at4="", what4="",
             free="Nichts geplant"),
    ],
}
NAMES = {"en": ["Fri", "Sat", "Sun", "Mon", "Tue", "Wed"], "de": ["Fr", "Sa", "So", "Mo", "Di", "Mi"]}
WEEKDAYS = {"en": ["Friday", "Saturday", "Sunday", "Monday", "Tuesday", "Wednesday"], "de": ["Freitag", "Samstag", "Sonntag", "Montag", "Dienstag", "Mittwoch"]}
DETAIL = ("day", "temp", "range", "feel", "cond", "say", "take", "later", "count", *[f"{kind}{row}" for row in range(1, 5) for kind in ("at", "what")], "free")


def state(day, stamp, battery, lang):
    values = {k: v for k, v in day.items() if k not in ("names", "codes", "his", "los")}
    for index in range(4):
        values[f"name{index + 1}"] = day["names"][index]
        values[f"code{index + 1}"] = day["codes"][index]
        values[f"hi{index + 1}"] = day["his"][index]
        values[f"lo{index + 1}"] = day["los"][index]
    values.update(when=WORDS[lang]["today"], pick=0, stamp=stamp, battery=battery)
    return values


def ahead(lang):
    """What a tap under "Next days" shows, by the day's short name: that day's weather and plans in place of today's."""
    days = [*DAYS[lang][1:], *LATER[lang]]
    return {name: {**{key: day[key] for key in DETAIL}, "when": weekday} for name, weekday, day in zip(NAMES[lang], WEEKDAYS[lang], days)}


def main():
    states = {}
    for lang in ("en", "de"):
        days, suffix = DAYS[lang], "" if lang == "en" else "-de"
        dry = dict(days[0], cond=3, say="Rain is over" if lang == "en" else "Der Regen ist vorbei",
                   take="Dry until evening." if lang == "en" else "Trocken bis zum Abend.", later="")
        today = state(days[0], "06:30", 81, lang)
        states.update({f"door-today{suffix}-day2.state.json": state(days[1], "06:30", 80, lang),
                       f"door-today{suffix}-day3.state.json": state(days[2], "06:30", 80, lang),
                       f"door-today{suffix}-dry.state.json": state(dry, "17:15", 81, lang),
                       f"door-today{suffix}-low.state.json": state(days[0], "06:30", 9, lang),
                       f"door-today{suffix}-monday.state.json": {**today, **ahead(lang)[NAMES[lang][3]], "pick": 4},
                       f"door-today{suffix}.days.json": ahead(lang)})
    states["door-today-de.state.json"] = state(DAYS["de"][0], "06:30", 81, "de")
    return _common.main(__file__, lambda: _common.tidy(document("en")), state(DAYS["en"][0], "06:30", 81, "en"),
                        extra=states, docs={"de": lambda: _common.tidy(document("de"))})


if __name__ == "__main__":
    sys.exit(main())
