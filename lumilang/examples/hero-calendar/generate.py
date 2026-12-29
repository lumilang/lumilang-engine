#!/usr/bin/env python3
"""Generate hero-calendar.lumi.json: the next day with events of a calendar beside the weather, for 1-bit e-paper.

@req UI-117

Every picture is polygons, boxes and lines in percent of its group (no bitmap, no icon font); every word is Hearth's
own face; the countdown and HEUTE/MORGEN are polygon strokes because the `display` face is digits only and 62 px.
The document is written for the 400x300 panel and patched by `when: wide` for 800x480, one structure for both.
`state_for` is the screen's whole state from a date, a list of events, a weather reading and a keyword table: no
clock, no file, no network, so the integration that feeds the panel can copy it.
"""
import datetime
import json
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main, tidy  # noqa: E402
from _values import calc, pick, read  # noqa: E402

BIN, BUNDLE, BOX, SACK, NEUTRAL, NOTHING = 1, 2, 3, 4, 5, 9   # picture codes
PICTURE_CODE = {"bin": BIN, "bundle": BUNDLE, "box": BOX, "sack": SACK}   # what a keyword table may name
MARK = {BIN: 1, BUNDLE: 2, BOX: 2, SACK: 3, NEUTRAL: 1}   # the 14-day strip: 1 solid square, 2 outlined square, 3 disc
WEEKDAY_LONG = ["Montag", "Dienstag", "Mittwoch", "Donnerstag", "Freitag", "Samstag", "Sonntag"]
WEEKDAY_SHORT = ["Mo", "Di", "Mi", "Do", "Fr", "Sa", "So"]
HORIZON = 14   # days the hero and the strip look ahead
LOOKAHEAD = 60   # days of events state_for reads: how far the list can reach
LIST_ROWS = 4
HERO_TITLES = 3   # titles the hero names before "und N weitere"
ROW_TITLES = 2
CONDITION_CODE = {"unknown": 0, "sunny": 1, "partlycloudy": 2, "cloudy": 3, "rainy": 4, "pouring": 5, "snowy": 6, "fog": 7,
                  "lightning": 8, "lightning-rainy": 8, "clear-night": 9}
CONDITION_WORD = {0: "Unbekannt", 1: "Sonnig", 2: "Wolkig", 3: "Bewölkt", 4: "Regen", 5: "Starkregen", 6: "Schnee",
                  7: "Nebel", 8: "Gewitter", 9: "Klar"}


def short_date(day):
    return f"{day.day}.{day.month}."


def due_words(days):
    return "Heute" if days == 0 else "Morgen" if days == 1 else f"in {days} Tagen"


def picture_of(title, icons):
    """The picture of the first keyword of `icons` that `title` contains (case-insensitive), else the neutral one."""
    for keyword, name in icons.items():
        if keyword.casefold() in title.casefold():
            return PICTURE_CODE[name]
    return NEUTRAL


def titles_by_day(events, today):
    """day -> the titles of the events on that day, in the order given, from `today` to LOOKAHEAD days on.

    An event is {"title", "start": "YYYY-MM-DD", "days": how many days it covers, default 1}.
    """
    out = {}
    for event in events:
        start = datetime.date.fromisoformat(event["start"])
        first = max(0, (today - start).days)   # only the days that lie on the screen are walked, however long the event
        for offset in range(first, min(event.get("days", 1), (today - start).days + LOOKAHEAD + 1)):
            out.setdefault(start + datetime.timedelta(offset), []).append(event["title"])
    return out


def joined_titles(titles, limit):
    """Up to `limit` titles as "A / B / C", then "N weitere" in the last place."""
    return " / ".join(titles[:limit] + ([f"{len(titles) - limit} weitere"] if len(titles) > limit else []))


HERO_NOTHING = {"h_state": 0, "h_soon": 0, "h_n": 0, "h_n1": 0, "h_n10": 0, "h_cnt": 1, "h_t": [NOTHING, 0], "h_wdl": "",
                "h_wds": "", "h_date": "", "h_name": f"Keine Termine in den nächsten {HORIZON} Tagen", "h_cap": ""}


HERO_UNREACHABLE = {**HERO_NOTHING, "h_state": 4, "h_t": [NEUTRAL, 0], "h_name": "Kalender nicht erreichbar"}   # state 4 draws no word


def hero_for(today, hero_day, days, icons):
    """The big card: picture, days off, weekday, date and titles of the first day with events; HERO_NOTHING when none is near."""
    if hero_day is None or (hero_day - today).days >= HORIZON:
        return HERO_NOTHING
    days_off = (hero_day - today).days
    titles = days[hero_day]
    pictures = [picture_of(title, icons) for title in titles[:2]]
    return {"h_state": 3 if days_off == 0 else 2 if days_off == 1 else 1, "h_soon": int(days_off < 2), "h_n": days_off,
            "h_n1": days_off % 10, "h_n10": days_off // 10, "h_cnt": len(pictures), "h_t": (pictures + [0])[:2],
            "h_wdl": WEEKDAY_LONG[hero_day.weekday()], "h_wds": WEEKDAY_SHORT[hero_day.weekday()], "h_date": short_date(hero_day),
            "h_name": joined_titles(titles, HERO_TITLES), "h_cap": "Nächster Termin"}


def list_for(today, days, hero_day, icons, readable=True):
    """Up to LIST_ROWS rows, one per day with events after the hero's: the first event's picture, the titles, the day, how far off."""
    rows = []
    for day in [day for day in sorted(days) if day != hero_day][:LIST_ROWS]:
        rows.append((picture_of(days[day][0], icons), joined_titles(days[day], ROW_TITLES),
                     f"{WEEKDAY_SHORT[day.weekday()]} {short_date(day)}", due_words((day - today).days)))
    if not rows and readable:
        rows = [(0, f"Nichts weiter in {LOOKAHEAD} Tagen", "", "")]
    rows += [(0, "", "", "")] * (LIST_ROWS - len(rows))
    return {"l_t1": [row[0] for row in rows], "l_top": [row[1] for row in rows], "l_sub": [row[2] for row in rows],
            "l_due": [row[3] for row in rows], "l_on": [1 if row[1] else 0 for row in rows]}


def weather_for(weather):
    if weather is None:
        return {"w_cond": 0, "w_temp": "--", "w_word": CONDITION_WORD[0], "w_detail": "Wetter fehlt"}
    code = CONDITION_CODE.get(weather["condition"], 0)
    detail = [f"{weather['humidity']} %"] if weather.get("humidity") is not None else []
    detail += [f"{round(weather['wind'])} km/h"] if weather.get("wind") is not None else []
    return {"w_cond": code, "w_temp": f"{round(weather['temperature'])}°", "w_word": CONDITION_WORD[code],
            "w_detail": "  ".join(detail)}


def state_for(today, events, weather, icons, calendar_name):
    """The screen's whole state (27 keys) for the date `today`.

    `events` is a list of {"title", "start": "YYYY-MM-DD", "days": 1 or more}, or None when the calendar cannot be read; `icons` maps a keyword of a title to a picture
    name (bin, bundle, box, sack); `weather` is None or {"condition": a Home Assistant weather state, "temperature": C,
    "humidity": % or None, "wind": km/h or None}; `calendar_name` is the small label at the top right.
    """
    for name in icons.values():
        if name not in PICTURE_CODE:
            raise ValueError(f"icons: {name!r} is not a picture; use one of {', '.join(PICTURE_CODE)}")
    days = titles_by_day(events or [], today)
    hero_day = min(days) if days else None
    hero = HERO_UNREACHABLE if events is None else hero_for(today, hero_day, days, icons)
    horizon = [today + datetime.timedelta(offset) for offset in range(HORIZON)]
    return {"today": f"{WEEKDAY_SHORT[today.weekday()]} {short_date(today)}", "cal": calendar_name, **hero,
            "d_wd": [WEEKDAY_SHORT[day.weekday()][0] for day in horizon], "d_num": [day.day for day in horizon],
            "d_mark": [(MARK[picture_of(days[day][0], icons)] if day in days else 0) for day in horizon],
            **list_for(today, days, hero_day if hero["h_state"] in (1, 2, 3) else None, icons, events is not None), **weather_for(weather)}


# ---------------------------------------------------------------- geometry
def round_two(value):
    return round(value, 2)


def point(x, y):
    return [round_two(min(max(x, 0), 100)), round_two(min(max(y, 0), 100))]


def polygon(cls, points):
    return {"type": "polygon", "class": cls, "points": [point(*corner) for corner in points]}


def disc(cls, x, y, diameter):
    return {"type": "box", "class": cls, "at": [round_two(x), round_two(y)], "width": f"{int(round(diameter))}%", "height": f"{int(round(diameter))}%"}


def line(cls, points):
    return {"type": "line", "class": cls, "points": [point(*corner) for corner in points]}


def rotate(point, centre, degrees):
    angle = math.radians(degrees)
    x, y = point[0] - centre[0], point[1] - centre[1]
    return (centre[0] + x * math.cos(angle) - y * math.sin(angle), centre[1] + x * math.sin(angle) + y * math.cos(angle))


def leaf(centre_x, centre_y, length, width, angle, steps=6):
    """A pointed leaf: a lens, `length` long along `angle` (degrees clockwise from up), two vertices a step."""
    top, bottom = [], []
    for step in range(steps + 1):
        along = -1 + 2 * step / steps
        half_width = width / 2 * (1 - along * along) ** 0.9
        top.append((along * length / 2, -half_width))
        bottom.append((along * length / 2, half_width))
    outline = top + bottom[-2:0:-1]
    return [rotate((centre_x + x, centre_y + y), (centre_x, centre_y), angle - 90) for x, y in outline]


def outline_union(parts, limit=16, rays=240):
    """The silhouette of circles ("c", x, y, r) and a rounded bar ("p", x, y, w, h) as at most `limit` vertices."""
    def edge_distance(sample_x, sample_y):
        best = 1e9
        for part in parts:
            if part[0] == "c":
                value = math.hypot(sample_x - part[1], sample_y - part[2]) - part[3]
            else:
                _, x, y, width, height = part
                offset_x, offset_y = abs(sample_x - x) - (width - height) / 2, abs(sample_y - y)
                value = math.hypot(max(offset_x, 0), offset_y) - height / 2 if offset_x > 0 else offset_y - height / 2
            best = min(best, value)
        return best
    centre_x = sum(part[1] for part in parts) / len(parts)
    centre_y = sum(part[2] for part in parts) / len(parts)
    ring = []
    for ray_index in range(rays):
        angle = 2 * math.pi * ray_index / rays
        inner, outer = 0.0, 200.0
        for _ in range(36):
            mid = (inner + outer) / 2
            inner, outer = (mid, outer) if edge_distance(centre_x + mid * math.cos(angle), centre_y + mid * math.sin(angle)) <= 0 else (inner, mid)
        ring.append((centre_x + inner * math.cos(angle), centre_y + inner * math.sin(angle)))
    # Visvalingam: drop the vertex whose triangle is smallest until `limit` remain
    points = ring[:]
    def area(index):
        before, here, after = points[index - 1], points[index], points[(index + 1) % len(points)]
        return abs((here[0] - before[0]) * (after[1] - before[1]) - (after[0] - before[0]) * (here[1] - before[1])) / 2
    while len(points) > limit:
        ray_index = min(range(len(points)), key=area)
        del points[ray_index]
    return points


def offset_polygon(chain, thickness, closed=False):
    """A polyline thickened to `thickness` as one polygon (miter joins): the left offsets, then the right ones back."""
    points = chain[:-1] if closed else chain
    count = len(points)

    def normal(start, end):
        dx, dy = end[0] - start[0], end[1] - start[1]
        length = math.hypot(dx, dy) or 1e-9
        return (-dy / length, dx / length)

    def side(sign):
        out = []
        for index in range(count):
            if closed:
                before, here, after = points[index - 1], points[index], points[(index + 1) % count]
                normal_before, normal_after = normal(before, here), normal(here, after)
            else:
                here = points[index]
                normal_before = normal(points[index - 1], here) if index > 0 else normal(here, points[index + 1])
                normal_after = normal(here, points[index + 1]) if index < count - 1 else normal_before
            join_x, join_y = normal_before[0] + normal_after[0], normal_before[1] + normal_after[1]
            join_length = math.hypot(join_x, join_y) or 1e-9
            join_x, join_y = join_x / join_length, join_y / join_length
            cosine = (join_x * normal_before[0] + join_y * normal_before[1]) or 1e-9
            scale = min(1 / cosine, 1.5)
            out.append((points[index][0] + sign * join_x * scale * thickness / 2, points[index][1] + sign * join_y * scale * thickness / 2))
        return out
    return side(1), side(-1)


# ---------------------------------------------------------------- stroke glyphs: words and digits, drawn as polygons
GLYPH = {
    "H": [[(0, 0), (0, 1)], [(1, 0), (1, 1)], [(0, .5), (1, .5)]],
    "E": [[(1, 0), (0, 0), (0, 1), (1, 1)], [(0, .5), (.8, .5)]],
    "U": [[(0, 0), (0, .8), (.2, 1), (.8, 1), (1, .8), (1, 0)]],
    "T": [[(0, 0), (1, 0)], [(.5, 0), (.5, 1)]],
    "M": [[(0, 1), (0, 0)], [(1, 1), (1, 0)], [(0, 0), (.5, .62), (1, 0)]],
    "O": [[(.2, 0), (.8, 0), (1, .2), (1, .8), (.8, 1), (.2, 1), (0, .8), (0, .2), (.2, 0)]],
    "R": [[(0, 1), (0, 0), (.8, 0), (1, .16), (1, .38), (.8, .54), (0, .54)], [(.5, .54), (1, 1)]],
    "G": [[(1, .16), (.84, 0), (.2, 0), (0, .2), (0, .8), (.2, 1), (.8, 1), (1, .84)], [(1, .92), (1, .52), (.55, .52)]],
    "N": [[(0, 1), (0, 0)], [(1, 1), (1, 0)], [(0, .03), (1, .97)]],
    "0": [[(.2, 0), (.8, 0), (1, .14), (1, .86), (.8, 1), (.2, 1), (0, .86), (0, .14), (.2, 0)]],
    "1": [[(.12, .24), (.58, 0), (.58, 1)]],
    "2": [[(0, .2), (.18, 0), (.82, 0), (1, .18), (1, .36), (0, 1), (1, 1)]],
    "3": [[(0, .1), (.14, 0), (.86, 0), (1, .14), (1, .36), (.84, .5), (.3, .5)],
          [(.84, .5), (1, .64), (1, .86), (.86, 1), (.14, 1), (0, .9)]],
    "4": [[(.76, 1), (.76, 0), (0, .66), (1, .66)]],
    "5": [[(1, 0), (0, 0), (0, .46), (.8, .46)], [(.8, .46), (1, .62), (1, .86), (.86, 1), (.14, 1), (0, .9)]],
    "6": [[(.94, .06), (.8, 0), (.2, 0), (0, .2), (0, .62)],
          [(.16, .46), (.84, .46), (1, .62), (1, .86), (.84, 1), (.16, 1), (0, .86), (0, .62), (.16, .46)]],
    "7": [[(0, 0), (1, 0), (.4, 1)]],
    "8": [[(.16, 0), (.84, 0), (1, .12), (1, .38), (.84, .5), (.16, .5), (0, .38), (0, .12), (.16, 0)],
          [(.16, .5), (.84, .5), (1, .62), (1, .88), (.84, 1), (.16, 1), (0, .88), (0, .62), (.16, .5)]],
}
GLYPH["9"] = [[(1 - across, 1 - down) for across, down in chain] for chain in GLYPH["6"]]


def glyph_shapes(symbol, x0, y0, cell_width, cell_height, stroke, group_width, group_height, ink="hink", paper="hgap", hidden=None):
    """One glyph in a group of group_width x group_height mm: its cell at (x0, y0) mm, the stroke in mm. A ring is an ink polygon and a paper one."""
    inks, papers = [], []
    for chain in GLYPH[symbol]:
        scaled = [(x0 + across * cell_width, y0 + down * cell_height) for across, down in chain]
        closed = chain[0] == chain[-1]
        left, right = offset_polygon(scaled, stroke, closed)
        if closed:
            inks.append(left if polygon_area(left) > polygon_area(right) else right)
            papers.append(right if polygon_area(left) > polygon_area(right) else left)
        else:
            inks.append(left + right[::-1])
    def fit(corner):
        return [(min(max(x, x0 - stroke / 2), x0 + cell_width + stroke / 2) / group_width * 100, min(max(y, y0 - stroke / 2), y0 + cell_height + stroke / 2) / group_height * 100) for x, y in corner]
    out = [polygon(ink, fit(outline)) for outline in inks]
    out += [polygon(paper, fit(outline)) for outline in papers]
    if hidden is not None:
        for shape in out:
            shape["hidden"] = hidden
    return out


def polygon_area(points):
    return abs(sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(points, points[1:] + points[:1]))) / 2


def word_shapes(text, group_width, group_height, stroke, cls=None):
    """A word, cells as tall as the group less the stroke, 1.5 strokes between the centre lines of neighbours; left aligned."""
    cell_height = group_height - stroke
    cell_width = 0.55 * cell_height
    step = cell_width + 1.5 * stroke
    x = stroke / 2
    out = []
    for symbol in text:
        out += glyph_shapes(symbol, x, stroke / 2, cell_width, cell_height, stroke, group_width, group_height)
        x += step
    return out


# ---------------------------------------------------------------- classes
STROKE = {"1": "1.0mm", "2": "0.8mm", "s": "0.5mm"}   # the hero's one picture and its pair, and the list's
INK = "{mix('fg', 'bg', h_soon)}"   # the hero card turns black when its day is today or tomorrow: ink and paper swap by this
PAPER = "{mix('bg', 'fg', h_soon)}"


def classes():
    """The list's and the weather's classes in plain ink; the hero's, h-prefixed, compute ink and paper from `h_soon`."""
    styles = {"ink": {"fill-color": "fg"}, "pap": {"fill-color": "bg"}, "dink": {"background-color": "fg", "border-radius": "100mm"},
              "dpap": {"background-color": "bg", "border-radius": "100mm"}, "rule": {"background-color": "fg"},
              "ol_s": {"fill-color": "bg", "stroke-color": "fg", "stroke-width": STROKE["s"]},
              "ln_s": {"stroke-color": "fg", "stroke-width": STROKE["s"]},
              "lnp_s": {"stroke-color": "bg", "stroke-width": STROKE["s"]},
              "ol_m": {"fill-color": "bg", "stroke-color": "fg", "stroke-width": "0.8mm"},
              "card": {"border-color": "fg", "border-width": "0.8mm", "border-radius": "2mm", "background-color": "bg"},
              "hink": {"fill-color": INK}, "hpap": {"fill-color": PAPER},
              "hdink": {"background-color": INK, "border-radius": "100mm"}, "htxt": {"color": INK},
              "hcard": {"border-color": "fg", "border-width": "0.8mm", "border-radius": "2mm", "background-color": PAPER},
              "hcell_solid": {"background-color": INK, "border-color": INK, "border-width": "0.6mm", "border-radius": "1mm"},
              "hcell_disc": {"background-color": INK, "border-color": INK, "border-width": "0.6mm", "border-radius": "100mm"},
              "hcell_outline": {"background-color": PAPER, "border-color": INK, "border-width": "0.6mm", "border-radius": "1mm"},
              "hgap": {"fill-color": PAPER},
              "hlab": {"font": "label", "color": INK}, "hn0": {"font": "label", "color": "fg"}, "hn1": {"font": "label", "color": "bg"}}
    for size_key in ("1", "2"):
        styles["hol" + size_key] = {"fill-color": PAPER, "stroke-color": INK, "stroke-width": STROKE[size_key]}
        styles["hln" + size_key] = {"stroke-color": INK, "stroke-width": STROKE[size_key]}
        styles["hlnp" + size_key] = {"stroke-color": PAPER, "stroke-width": STROKE[size_key]}
    styles["f_cap"] = {"font": "caption"}
    styles["f_label"] = {"font": "label"}
    styles["f_body"] = {"font": "body"}
    styles["f_title"] = {"font": "title"}
    styles["f_num"] = {"font": "numeral"}
    styles["f_disp"] = {"font": "display"}
    styles["start"] = {"width": "fill", "text-align": "start"}
    styles["end"] = {"width": "fill", "text-align": "end"}
    styles["mid"] = {"width": "fill", "text-align": "center"}
    return styles


# ---------------------------------------------------------------- the pictures, in a 100 x 100 cell
CNT = "h_cnt"   # the hero's count of pictures; inside the `pictures` component a document key is written /h_cnt


class Ink:
    """The classes one picture is drawn in. The hero's (`hero`) are the computed h-classes, its strokes by `h_cnt`: one
    picture is large (1), two share the zone (2); the list's are plain and small."""
    def __init__(self, hero):
        self.hero = hero
        self.ink, self.pap, self.dink = ("hink", "hpap", "hdink") if hero else ("ink", "pap", "dink")
        large = calc("/h_cnt == 1")   # named in quotes, so the integration's optimiser sees every class it keeps
        self.ol, self.ln, self.lnp = (pick(large, "hol1", "hol2"), pick(large, "hln1", "hln2"), pick(large, "hlnp1", "hlnp2")) if hero else ("ol_s", "ln_s", "lnp_s")


def picture_bin(ink):
    shapes = [polygon(ink.ink, [(16, 25), (84, 25), (88, 34), (12, 34)]),                           # lid
         polygon(ink.ink, [(40, 17), (60, 17), (60, 25), (40, 25)]),                           # its handle
         polygon(ink.ink, [(20, 38), (80, 38), (74, 90), (26, 90)]),                           # body
         polygon(ink.pap, leaf(50, 64, 40, 22, -50)),                                          # the leaf cut out of it
         line(ink.lnp, [rotate((50 - 17, 64), (50, 64), -50 - 90), rotate((50 + 17, 64), (50, 64), -50 - 90)]),
         disc(ink.dink, 30, 93, 9), disc(ink.dink, 70, 93, 9)]
    return shapes


def picture_bundle(ink):
    """A bundle of newspaper tied: the sheet edges as lines; one large picture (h_cnt 1) has a strap each way and a knot,
    a pair's and the list's two straps."""
    shapes = [polygon(ink.ol, [(10, 28), (90, 28), (90, 88), (10, 88)])]
    for y in (40, 52, 64, 76) if ink.hero else (44, 66):
        shapes.append(line(ink.ln, [(10, y), (90, y)]))
    if ink.hero:
        large = calc("/h_cnt != 1")   # hidden unless the hero's one picture
        shapes += [dict(shape, hidden=large) for shape in (
            polygon(ink.pap, [(37, 22), (53, 22), (53, 94), (37, 94)]),                          # a paper margin round each strap
            polygon(ink.pap, [(4, 53), (96, 53), (96, 69), (4, 69)]),
            polygon(ink.ink, [(41, 24), (49, 24), (49, 92), (41, 92)]),
            polygon(ink.ink, [(6, 57), (94, 57), (94, 65), (6, 65)]),
            polygon(ink.ink, [(45, 49), (57, 61), (45, 73), (33, 61)]))]                         # the knot
    strap_width = 5 if not ink.hero else 10
    shapes += [dict(polygon(ink.ink, [(x - strap_width / 2, 22), (x + strap_width / 2, 22), (x + strap_width / 2, 94), (x - strap_width / 2, 94)]),
                    **({"hidden": calc("/h_cnt == 1")} if ink.hero else {})) for x in (30, 70)]
    return shapes


def picture_box(ink):
    dy = -4
    def shifted(point):
        return (point[0], point[1] + dy)
    top = [(6, 54), (50, 30), (94, 50), (50, 74)]
    left = [(6, 54), (50, 74), (50, 92), (6, 72)]
    right = [(50, 74), (94, 50), (94, 68), (50, 92)]
    shapes = [polygon(ink.ol, [shifted(corner) for corner in top]), polygon(ink.ink, [shifted(corner) for corner in left]), polygon(ink.ol, [shifted(corner) for corner in right])]
    for x in (62, 74, 86):                                                                # corrugation on the long side
        top_y = 74 - (x - 50) * 24 / 44
        shapes.append(line(ink.ln, [shifted((x, top_y)), shifted((x, top_y + 18))]))
    shapes.append(polygon(ink.ink, [shifted(corner) for corner in [(28, 46), (38, 40), (80, 60), (70, 66)]]))       # the tape
    return shapes


def picture_sack(ink):
    """A tied sack: a pear of a bag, a gathered neck, two ends of the tie standing out."""
    body = [(41, 34), (59, 34), (67, 44), (78, 58), (82, 74), (74, 88), (50, 94), (26, 88), (18, 74), (22, 58), (33, 44)]
    shapes = [polygon(ink.ink, leaf(38, 20, 22, 9, -62)), polygon(ink.ink, leaf(62, 20, 22, 9, 62)), polygon(ink.ink, body),
         polygon(ink.ink, [(40, 24), (60, 24), (60, 36), (40, 36)])]
    shapes.append(line(ink.lnp, [(38, 32), (62, 32)]))
    shapes.append(line(ink.lnp, [(31, 62), (33, 76)]))
    return shapes


def picture_leaf(ink, tick):
    """A calendar leaf, two rings on top: with a tick when nothing is due, else a dot for an event no keyword names."""
    shapes = [polygon(ink.ol, [(16, 20), (84, 20), (84, 92), (16, 92)]), polygon(ink.ink, [(16, 20), (84, 20), (84, 38), (16, 38)]),
              polygon(ink.ink, [(30, 10), (38, 10), (38, 26), (30, 26)]), polygon(ink.ink, [(62, 10), (70, 10), (70, 26), (62, 26)])]
    if tick:
        shapes.append(polygon(ink.ink, offset_pair([(34, 66), (46, 78), (68, 54)], 6)))
    else:
        shapes.append(disc(ink.dink, 50, 66, 22))
    return shapes


def offset_pair(chain, thickness):
    left, right = offset_polygon(chain, thickness)
    return left + right[::-1]


PICTURES = {BIN: picture_bin, BUNDLE: picture_bundle, BOX: picture_box, SACK: picture_sack, NEUTRAL: lambda ink: picture_leaf(ink, False),
            NOTHING: lambda ink: picture_leaf(ink, True)}
EVENT_PICTURES = (BIN, BUNDLE, BOX, SACK, NEUTRAL)


def picture_groups(code_key, hero, codes=None):
    """The picture of code `code_key` as gated shapes groups, one per code in `codes`."""
    ink = Ink(hero)
    return [{"type": "shapes", "width": "100%", "height": "100%", "hidden": calc(f"{code_key} != {code}"), "children": draw(ink)}
            for code, draw in PICTURES.items() if codes is None or code in codes]


# ---------------------------------------------------------------- weather art, 100 x 100
def cloud(centre_x, centre_y, scale, cls):
    parts = [("p", centre_x, centre_y + 9 * scale, 84 * scale, 26 * scale), ("c", centre_x - 17 * scale, centre_y - 2 * scale, 17 * scale),
             ("c", centre_x + 3 * scale, centre_y - 10 * scale, 22 * scale), ("c", centre_x + 25 * scale, centre_y + 2 * scale, 14 * scale)]
    return polygon(cls, outline_union(parts))


def bar(centre_x, centre_y, length, thickness, degrees, cls):
    angle = math.radians(degrees)
    dx, dy = math.sin(angle) * length / 2, -math.cos(angle) * length / 2
    normal_x, normal_y = math.cos(angle) * thickness / 2, math.sin(angle) * thickness / 2
    return polygon(cls, [(centre_x - dx - normal_x, centre_y - dy - normal_y), (centre_x - dx + normal_x, centre_y - dy + normal_y), (centre_x + dx + normal_x, centre_y + dy + normal_y), (centre_x + dx - normal_x, centre_y + dy - normal_y)])


def stroke_at(cls, length, thickness, at, rotate):
    """One bar drawn upright about the middle of its box, which `at` moves to its place and `rotate` turns there: a
    repeat writes it once for every ray, drop or arm."""
    return {"type": "polygon", "class": cls, "at": at, "rotate": rotate,
            "points": [[round_two(50 - thickness / 2), round_two(50 - length / 2)], [round_two(50 + thickness / 2), round_two(50 - length / 2)],
                       [round_two(50 + thickness / 2), round_two(50 + length / 2)], [round_two(50 - thickness / 2), round_two(50 + length / 2)]]}


def sun(centre_x, centre_y, radius, ray_start, ray_end, thickness, cls, skip=()):
    """Eight rays (less `skip`) as one repeat: a ray upright above the centre, turned about it by 45 degrees an index."""
    ray = {"type": "polygon", "class": cls, "at": [centre_x, centre_y], "rotate": calc("(i + 3 * (i > 1)) * 45" if skip else "i * 45"),
           "points": [[round_two(50 - thickness / 2), round_two(50 - ray_end)], [round_two(50 + thickness / 2), round_two(50 - ray_end)],
                      [round_two(50 + thickness / 2), round_two(50 - ray_start)], [round_two(50 - thickness / 2), round_two(50 - ray_start)]]}
    return [{"type": "repeat", "count": 8 - len(skip), "children": [ray]}, disc("dink", centre_x, centre_y, 2 * radius)]


def drops(xs, y, length, thickness):
    """Slanted rain strokes, evenly spread along x: one stroke moved to each place by a repeat."""
    stroke = stroke_at("ink", length, thickness, {"x": calc(f"{xs[0]} + {xs[1] - xs[0]} * i"), "y": y}, -18)
    return [{"type": "repeat", "count": len(xs), "children": [stroke]}]


def flakes(xs, y, length, thickness):
    """An asterisk of three strokes at each x: the outer repeat moves to a flake, the inner turns a stroke 60 degrees an index."""
    stroke = stroke_at("ink", length, thickness, {"x": calc(f"{xs[0]} + {xs[1] - xs[0]} * k"), "y": y}, calc("i * 60"))
    return [{"type": "repeat", "count": len(xs), "as": "k", "children": [{"type": "repeat", "count": 3, "children": [stroke]}]}]


def weather_art(code_key):
    ink = "ink"
    outline = "ol_m"
    groups = []

    def add_group(codes, shapes):
        hidden_expression = " + ".join(f"({code_key} == {code})" for code in codes) + " < 1"
        groups.append({"type": "shapes", "width": "100%", "height": "100%", "hidden": calc(hidden_expression), "children": shapes})
    add_group([1], sun(50, 50, 20, 30, 45, 6, ink))
    add_group([2], sun(34, 36, 14, 22, 33, 5, ink, skip=(2, 3, 4)) + [cloud(60, 62, 0.78, outline)])
    add_group([3], [cloud(36, 40, 0.6, outline), cloud(58, 60, 0.9, outline)])
    add_group([4, 5, 6, 7, 8], [cloud(50, 38, 0.8, outline)])                                       # the cloud every falling weather shares
    add_group([4], drops((32, 50, 68), 76, 22, 6))
    add_group([5], drops((24, 38, 52, 66, 80), 76, 26, 6.5))
    add_group([6], flakes((30, 50, 70), 78, 20, 4.6))
    add_group([7], [polygon(ink, [(left, y - 3), (left + width, y - 3), (left + width, y + 3), (left, y + 3)]) for y, left, width in ((68, 20, 60), (79, 30, 50), (90, 22, 58))])
    add_group([8], [polygon(ink, [(54, 56), (34, 80), (48, 80), (40, 100), (66, 72), (52, 72), (60, 56)])])
    add_group([9], [disc("dink", 46, 50, 58), disc("dpap", 64, 40, 50)]
      + [polygon(ink, [(x, y - radius), (x + radius * .65, y), (x, y + radius), (x - radius * .65, y)]) for x, y, radius in ((78, 24, 8), (88, 52, 5), (74, 74, 6))])
    # unknown: a cloud outline and a question mark
    add_group([0], [cloud(50, 42, 0.9, outline), polygon(ink, offset_pair([(42, 70), (42, 65), (50, 59), (58, 65), (52, 75), (52, 81)], 5)),
            polygon(ink, [(49.5, 88), (55, 88), (55, 94), (49.5, 94)])])
    return groups


# ---------------------------------------------------------------- document
def digits(key, group_width, group_height, stroke, hidden, chars="0123456789"):
    """One digit cell: a box holding a shapes group per figure, only the one named by `key` showing."""
    ink, paper = "hink", "hpap"
    children = []
    for symbol in chars:
        children.append({"type": "shapes", "width": "100%", "height": "100%", "hidden": calc(f"{key} != {symbol}"),
                     "children": glyph_shapes(symbol, stroke / 2, stroke / 2, group_width - stroke, group_height - stroke, stroke, group_width, group_height)})
    return {"type": "box", "width": None, "height": None, "hidden": hidden, "children": children}


def millimetres(value):
    return f"{value}mm"


def label(text, font, cls=None, **extra):
    node = {"type": "label", "text": text, "class": ([font] + ([cls] if cls else [])) if not isinstance(font, list) else font}
    node.update(extra)
    return node


def build(wide):
    by_width = (lambda narrow, wide_value: wide_value) if wide else (lambda narrow, wide_value: narrow)
    # --- hero
    text_class = "htxt"
    HERO_CODES = EVENT_PICTURES + (NOTHING,)
    countdown_height = 20                                            # wide: the drawn countdown's figures, 12.4 x 20 mm
    countdown_width = round(countdown_height * 0.62, 2)

    def digit_group(key, hidden, chars="0123456789"):
        group = digits(key, 62, 100, 17.0, hidden, chars)
        group["width"], group["height"] = f"{countdown_width}mm", f"{countdown_height}mm"
        return group

    def word(text, state):
        shape_width, shape_height = 94.0, 22.0                           # both boards draw the same 4.3:1 shape; the group's mm size scales it
        return {"type": "shapes", "id": f"w_{text.lower()}", "width": millimetres(by_width(38, 90)), "height": millimetres(by_width(8.9, 22)),
                "hidden": calc(f"h_state != {state}"),
                "children": word_shapes(text, shape_width, shape_height, 0.15 * shape_height, "hword")}
    # narrow: "in 2 Tagen" in the band with the numeral face; wide: drawn figures beside the picture
    count_narrow = {"type": "row", "id": "count_b", "width": "fill", "align": "end", "gap": "1.5mm", "hidden": by_width(calc("h_state != 1"), True), "children": [
        label("in", ["f_title", text_class], id="count_b_in", width="hug"), label(read("h_n"), ["f_num", text_class], id="count_b_n", width="hug"),
        label("Tagen", ["f_title", text_class], id="count_b_tage", width="hug")]}
    count_wide = {"type": "row", "id": "count_w", "width": "fill", "align": "end", "gap": "2mm", "hidden": by_width(True, calc("h_state != 1")), "children": [
        label("in", ["f_title", text_class], id="count_w_in", width="hug"), digit_group("h_n10", calc("h_n < 10"), "1"), digit_group("h_n1", False),
        label("Tagen", ["f_title", text_class], id="count_w_tage", width="hug")]}
    band = {"type": "col", "id": "band", "width": "fill", "height": millimetres(by_width(11, 22)), "justify": "center",
            "hidden": by_width(False, calc("h_state == 1")), "children": [count_narrow, word("MORGEN", 2), word("HEUTE", 3), word("RUHE", 0)]}

    # One picture (large) or two (each 56 % of the zone): a repeat of two over `h_t`, the second shown for a pair. Wide, a
    # single pickup under the countdown (no band over it) takes the room the band does not: a second, larger zone.
    big = calc("((h_state == 1) + (h_cnt == 1)) == 2")
    zone = {"type": "pictures", "id": "pics", "width": millimetres(by_width(21, 31)), "height": millimetres(by_width(21, 31)),
            "hidden": by_width(False, big)}
    zone_single = {"type": "pictures", "id": "pics_b", "width": millimetres(by_width(21, 42)), "height": millimetres(by_width(21, 42)),
                   "hidden": by_width(True, calc(f"!({big.expr})"))}
    info = {"type": "col", "id": "info", "width": "fill", "height": "fill", "gap": millimetres(by_width(1, 1.5)), "justify": by_width("start", "space-between"), "children": [
        label(read("h_cap"), ["f_label", "start", text_class], id="h_cap", hidden=by_width(True, False)),
        count_wide,
        {"type": "col", "id": "when", "width": "fill", "gap": "1mm", "children": [
            label(read("h_wdl"), ["f_title", "start", text_class], id="h_wdl", hidden=by_width(True, False)),
            label(read("h_wds"), ["f_title", "start", text_class], id="h_wds", hidden=by_width(False, True)),
            label(read("h_date"), [by_width("f_title", "f_num"), "start", text_class], id="h_date"),
            label(read("h_name"), ["f_title", "start", text_class], id="h_name", **{"max-lines": 3}, **{"text-overflow": "ellipsis"}, hidden=by_width(True, False))]}]}
    body_row = {"type": "row", "id": "main", "width": "fill", "height": "fill", "gap": millimetres(by_width(1.5, 3)), "align": "center", "children": [zone, zone_single, info]}
    hero = {"type": "col", "id": "hero", "width": "fill", "height": "fill", "padding": millimetres(by_width(2, 4)), "gap": millimetres(by_width(1.5, 4.5)),
            "class": "hcard", "children": [band, body_row,
            label(read("h_name"), ["f_label", "start", text_class], id="h_name_b", **{"max-lines": 3}, **{"text-overflow": "ellipsis"}, hidden=by_width(False, True))]}
    # --- the next 14 days, one shapes group (a label or a box in a group costs a record, not a widget): a solid square is a day with an
    # event whose picture is a bin or the neutral one, an outlined square a bundle or box, a disc a sack; today has a marker for a weekday
    day_x = calc("3.33 + 7.19 * i")   # the centre of day i in percent of the strip: 14 columns of 6.64 % and a gap of 0.5 mm
    cell_classes = [pick(calc("mark == 1"), "hcell_solid"), pick(calc("mark == 2"), "hcell_outline"), pick(calc("mark == 3"), "hcell_disc")]
    day = {"type": "repeat", "count": 14, "binding": {"wd": {"$": "d_wd"}, "num": {"$": "d_num"}, "mark": {"$": "d_mark"}}, "children": [
        {"type": "label", "text": read("wd"), "class": "hlab", "at": {"x": day_x, "y": 13.2}, "hidden": calc("i < 1")},
        {"type": "polygon", "class": "hink", "at": {"x": day_x, "y": 11.3}, "width": "2.4mm", "height": "2.4mm", "hidden": calc("i > 0"),
         "points": [[0, 0], [100, 0], [50, 100]]},
        {"type": "box", "class": cell_classes, "at": {"x": day_x, "y": 61.3}, "width": "6.64%", "height": "6.2mm"},
        {"type": "label", "text": read("num"), "class": pick(calc("((h_soon != 0) + (mark == 1) + (mark == 3)) == 1"), "hn1", "hn0"), "at": {"x": day_x, "y": 61.3}}]}
    ribbon = {"type": "shapes", "id": "ribbon", "width": "fill", "height": "10.6mm", "hidden": by_width(True, False), "children": [day]}
    hero["children"].append(ribbon)
    tint(hero, "htxt")
    # --- right column
    art = {"type": "box", "id": "wart", "width": millimetres(by_width(7.5, 17)), "height": millimetres(by_width(7.5, 17)), "children": weather_art("w_cond")}
    weather_card = {"type": "col", "id": "weather", "width": "fill", "class": "card", "padding": millimetres(by_width(1.5, 3)), "gap": 0, "children": [
        {"type": "row", "width": "fill", "gap": millimetres(by_width(1.5, 3)), "align": "center", "children": [art, {
            "type": "col", "width": "fill", "gap": 0, "children": [
                label(read("w_temp"), [by_width("f_num", "f_disp"), "start"], id="w_temp"),
                label(read("w_word"), [by_width("f_label", "f_title"), "start"], id="w_word"),
                label(read("w_detail"), [by_width("f_cap", "f_label"), "start"], id="w_detail")]}]}]}
    picture_cell = {"type": "box", "width": millimetres(by_width(6.2, 9)), "height": millimetres(by_width(6.2, 9)), "hidden": calc("t1 < 1"), "children": picture_groups("t1", False, EVENT_PICTURES)}
    row = {"type": "repeat", "count": 4, "binding": {
        "t1": {"$": "l_t1"}, "top": {"$": "l_top"}, "sub": {"$": "l_sub"}, "due": {"$": "l_due"}, "on": {"$": "l_on"}}, "children": [
        {"type": "col", "width": "fill", "gap": 0, "hidden": calc("on < 1"), "children": [
            {"type": "box", "width": "fill", "height": 1, "class": "rule", "hidden": calc("i < 1")},
            {"type": "row", "width": "fill", "height": millimetres(by_width(8.5, 10.2)), "gap": millimetres(by_width(1, 2)), "align": "center", "children": [
                picture_cell, {"type": "col", "width": "fill", "gap": millimetres(by_width(0, 0.5)), "children": [
                    label(read("top"), ["f_label", "start"], **{"max-lines": 2}, **{"text-overflow": "ellipsis"}),
                    {"type": "row", "width": "fill", "gap": 0, "children": [label(read("sub"), ["f_cap", "start"]),
                                                                           label(read("due"), ["f_cap", "end"], hidden=by_width(True, False))]}]}]}]}]}
    list_column = {"type": "col", "id": "list", "width": "fill", "gap": 0, "children": [row]}
    calendar_line = {"type": "row", "id": "calline", "width": "fill", "hidden": by_width(True, False), "children": [
        label(read("cal"), ["f_label", "start"], id="cal"), label(read("today"), ["f_label", "end"], id="today")]}
    right = {"type": "col", "id": "right", "width": millimetres(by_width(34, 50)), "height": "fill", "gap": millimetres(by_width(1.5, 2.5)), "children": [calendar_line, weather_card, label("Danach", ["f_label", "start"], id="after", hidden=by_width(True, False)), list_column]}
    return {"type": "row", "id": "root", "width": "fill", "height": "fill", "padding": millimetres(by_width(2, 3)), "gap": millimetres(by_width(2, 3)), "children": [hero, right]}


def add_class(node, name):
    """Add class `name` to a node's classes (uicheck reads a container's colour from its own class, not its label's)."""
    current = node.get("class")
    if current is None:
        node["class"] = name
    elif isinstance(current, list):
        node["class"] = current + [name]
    else:
        node["class"] = [current, name]


def tint(node, name):
    if isinstance(node, dict):
        if node.get("type") in ("row", "col", "box") and "class" not in node or node.get("type") in ("row", "col", "box") and node.get("id") == "hero":
            add_class(node, name)
        for child in node.get("children", []) or []:
            tint(child, name)


def merge(narrow, wide):
    if isinstance(narrow, dict):
        out, patch = {}, {}
        for key, value in narrow.items():
            if key == "children":
                out[key] = [merge(x, y) for x, y in zip(value, wide[key])]
            elif value != wide.get(key):
                out[key] = value
                if key in wide:
                    patch[key] = wide[key]
            else:
                out[key] = value
        for key in wide:
            if key not in narrow and key != "when":
                patch[key] = wide[key]
        if patch:
            out["when"] = {"wide": patch}
        return out
    if isinstance(narrow, list):
        return [merge(x, y) for x, y in zip(narrow, wide)]
    return narrow


def strip(node):
    if isinstance(node, dict):
        return {key: strip(value) for key, value in node.items() if value is not None}
    if isinstance(node, list):
        return [strip(x) for x in node]
    return node


PICTURE_OWNED = ("hpap", "hdink", "hol1", "hol2", "hln1", "hln2", "hlnp1", "hlnp2")   # only the pictures component draws with these


def pictures_component():
    """The hero's pictures, one component used by a zone of each size: a repeat of two over `h_t` (the document's own
    keys are written /key inside a component), the second shown for a pair, each picture by its code."""
    owned = {name: body for name, body in classes().items() if name == "hink" or name in PICTURE_OWNED}
    owned = json.loads(json.dumps(owned).replace("h_soon", "/h_soon"))
    return {"params": {}, "classes": owned, "root": {"type": "box", "children": [
        {"type": "repeat", "count": 2, "binding": {"code": {"$": "/h_t"}}, "children": [
            {"type": "box", "width": calc("/h_cnt == 1 ? 100% : 56%"), "height": calc("/h_cnt == 1 ? 100% : 56%"),
             "at": {"x": calc("/h_cnt == 1 ? 50 : 28 + 44 * i"), "y": 50}, "hidden": calc("i >= /h_cnt"),
             "children": picture_groups("code", True, EVENT_PICTURES + (NOTHING,))}]}]}}


def build_doc():
    return tidy(strip({"lumilang": 1, "id": "hero_calendar", "classes": {name: body for name, body in classes().items() if name not in PICTURE_OWNED},
                       "components": {"pictures": pictures_component()}, "root": strip(merge(build(False), build(True)))}))


# ---------------------------------------------------------------- scenarios
# Made-up household events: no real place or source. The keyword table is the screen's data, not code.
ICONS = {"Restmüll": "sack", "Grün": "bin", "Papier": "bundle", "Karton": "box"}
CALENDAR = "Haushalt"
TODAY = datetime.date(2026, 10, 19)
RAIN = {"condition": "rainy", "temperature": 10.8, "humidity": 99, "wind": 16.2}


def weekly(title, first, count):
    """One event a week, `count` weeks from the ISO day `first`."""
    start = datetime.date.fromisoformat(first)
    return [{"title": title, "start": str(start + datetime.timedelta(7 * week))} for week in range(count)]


def dated(title, *days):
    return [{"title": title, "start": day} for day in days]


EVENTS = (weekly("Grünabfälle", "2026-10-21", 6) + weekly("Restmüll", "2026-10-22", 10) + dated("Zahnarzt", "2026-10-25")
          + dated("Karton und Altpapier", "2026-11-13", "2026-12-11"))
CROWD = dated("Restmüll", "2026-11-26") + dated("Zahnarzt", "2026-11-26") + dated("Elternabend", "2026-11-26") + dated("Grünabfälle", "2026-11-26") \
    + dated("Karton und Altpapier", "2026-11-26")

SCENARIOS = {
    "normal": (TODAY, EVENTS, RAIN),
    "tomorrow": (datetime.date(2026, 10, 20), EVENTS, RAIN),
    "today": (datetime.date(2026, 10, 21), EVENTS, RAIN),
    "unknown": (datetime.date(2026, 10, 23), EVENTS, RAIN),
    "twoday": (datetime.date(2026, 11, 10), EVENTS + dated("Karton und Altpapier", "2026-11-11"), RAIN),
    "far": (datetime.date(2026, 12, 3), dated("Zahnarzt", "2026-12-15") + dated("Restmüll", "2026-12-24", "2026-12-31"), RAIN),
    "quiet": (datetime.date(2026, 12, 3), dated("Elternabend", "2026-12-22", "2027-01-14"), RAIN),
    "empty": (datetime.date(2026, 12, 3), [], RAIN),
    "long": (TODAY, dated("Elektro-Kleingeräte-Sammlung am Werkhof", "2026-10-21") + dated("Restmüll", "2026-10-22") + dated("Kleingeräte-Sammlung", "2026-10-24"), RAIN),
    "longword": (TODAY, dated("Elektrokleingerätesammlung", "2026-10-21") + dated("Restmüll", "2026-10-22"), RAIN),
    "crowd": (datetime.date(2026, 11, 22), CROWD, RAIN),
    "running": (datetime.date(2026, 11, 6), [{"title": "Klassenfahrt", "start": "2026-11-05", "days": 3}] + dated("Restmüll", "2026-11-12"), RAIN),
    "nowx": (TODAY, EVENTS, None),
    "offline": (TODAY, None, RAIN),
    "partly": (TODAY, EVENTS, {**RAIN, "condition": "partlycloudy", "temperature": 14.4}),
}
STATE = state_for(*SCENARIOS["normal"], ICONS, CALENDAR)
EXTRA = {f"hero-calendar-{name}.state.json": state_for(*scenario, ICONS, CALENDAR) for name, scenario in SCENARIOS.items() if name != "normal"}
# the inputs and the states they give, for the integration that feeds a panel to hold its own state_for to
EXTRA["hero-calendar.scenarios.json"] = {"icons": ICONS, "calendar": CALENDAR, "scenarios": {
    name: {"today": str(today), "events": events, "weather": weather, "state": state_for(today, events, weather, ICONS, CALENDAR)}
    for name, (today, events, weather) in SCENARIOS.items()}}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, extra=EXTRA))
