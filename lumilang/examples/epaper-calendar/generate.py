#!/usr/bin/env python3
"""epaper-calendar: the month on the kitchen wall with the bin collections, on a 7.5-inch 1-bit e-paper, 800x480: today
as a large figure, which bin goes out tonight drawn as a bin, and the month as a grid where each collection is a shape
(black square, ring, triangle, leaf).

    python3 generate.py [--check]
"""
import calendar
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
from _epaper import Sheet, circle, poly, rect  # noqa: E402

W, H = 800, 440                  # the keyed board's nav bar takes the bottom 40 px of 480
GX, GY, CW, GRID_H = 296, 52, 68, 324   # the month grid: left, top of the first week, cell width, height of all weeks
RESIDUAL, PAPER, PACKAGING, ORGANIC = 1, 2, 4, 8   # one bit each in a day's collection code


def symbol(sheet, kind, cx, cy, size, hidden=None):
    """The four collections as shapes that need no colour: residual a black square, paper a ring, packaging a triangle,
    organic a leaf."""
    half = size / 2
    if kind == RESIDUAL:
        return [sheet.path([rect(cx - half, cy - half, size, size)], "ink", hidden)]
    if kind == PAPER:
        return [sheet.path([circle(cx, cy, half + 0.5)], "ink", hidden), sheet.path([circle(cx, cy, half - 2.5)], "paper", hidden)]
    if kind == PACKAGING:
        return [sheet.path([poly([(cx, cy - half - 1), (cx + half + 1, cy + half), (cx - half - 1, cy + half)])], "ink", hidden)]
    leaf = [("M", [(cx - half, cy + half)]), ("C", [(cx - half, cy - half * 0.6), (cx + half * 0.2, cy - half), (cx + half, cy - half)]),
            ("C", [(cx + half, cy + half * 0.2), (cx + half * 0.6, cy + half), (cx - half, cy + half)])]
    return [sheet.path([leaf], "ink", hidden), sheet.path([poly([(cx - half + 1, cy + half - 1), (cx - half + 2.5, cy + half - 1),
                                                                 (cx + half - 3, cy - half + 3), (cx + half - 4.5, cy - half + 3)])], "paper", hidden)]


def bin_drawing(sheet, x, y, k=0.72):
    """A wheelie bin drawn in line, `k` times 108 by 170 px: lid, body narrowing to the foot, ribs, handle, wheel, and a
    plate on its front that carries tonight's symbol."""
    def at(px, py):
        return (x + px * k, y + py * k)

    def box(px, py, w, h):
        return poly([at(px, py), at(px + w, py), at(px + w, py + h), at(px, py + h)])
    sheet.path([poly([at(-6, 0), at(106, 0), at(108, 10), at(-8, 10)]), box(74, -8, 30, 6), box(100, -8, 4, 10),
                poly([at(0, 12), at(100, 12), at(92, 150), at(8, 150)]), box(2, 150, 96, 6)])
    sheet.path([poly([at(5, 17), at(95, 17), at(88, 145), at(12, 145)])], "paper")
    sheet.path([box(16 + 12 * rib, 24, 2.8, 114) for rib in range(7) if rib not in (2, 3, 4)])
    sheet.path([poly([at(24, 52), at(76, 52), at(76, 112), at(24, 112)])])
    sheet.path([poly([at(28, 56), at(72, 56), at(72, 108), at(28, 108)])], "paper")
    sheet.path([circle(*at(86, 158), 12 * k)])
    sheet.path([circle(*at(86, 158), 5 * k)], "paper")
    for kind in (RESIDUAL, PAPER, PACKAGING, ORGANIC):
        symbol(sheet, kind, *at(50, 82), 30 * k, f"{{tonight!={kind}}}")


def grid(sheet):
    for column, name in enumerate(["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"]):
        sheet.label(name, GX + column * CW, GY - 16, CW, "label", "center")
    sheet.box(GX, GY - 4, 7 * CW, 2)
    for week in range(1, 6):   # rows share the grid's height, so a five-week month has taller rows
        sheet.shapes.append({"type": "box", "class": "inkbox", "width": 7 * CW, "height": 1, "hidden": f"{{weeks<={week}}}",
                             "at": [sheet.x(GX + 7 * CW / 2), f"{{({GY}+{week}*row)*100/{H}}}"]})
    for column in range(1, 7):
        sheet.shapes.append({"type": "box", "class": "inkbox", "width": 1, "height": "{weeks*row}",
                             "at": [sheet.x(GX + column * CW), f"{{({GY}+weeks*row/2)*100/{H}}}"]})
    sheet.shapes.append({"type": "box", "class": "inkbox", "width": 7 * CW, "height": 2,
                         "at": [sheet.x(GX + 7 * CW / 2), f"{{({GY}+weeks*row+1)*100/{H}}}"]})
    cx = f"({GX}+(i%7)*{CW}+{CW / 2:g})*100/{W}"
    cy = f"({GY}+floor(i/7)*row+row/2)*100/{H}"
    cells = [
        {"type": "box", "class": "today", "width": CW - 3, "height": "{row-3}", "hidden": "{i!=today}", "at": [f"{{{cx}}}", f"{{{cy}}}"]},
    ]
    for bit, kind in ((1, RESIDUAL), (2, PAPER), (4, PACKAGING), (8, ORGANIC)):
        temp = Sheet(W, H)
        slot = [1, 2, 4, 8].index(bit)
        for node in symbol(temp, kind, 0, 0, 13):
            node = dict(node)
            node["hidden"] = f"{{floor(waste/{bit})%2<1}}"
            node["at"] = [f"{{({GX}+(i%7)*{CW}+{11 + slot * 16})*100/{W}}}", f"{{({GY}+floor(i/7)*row+row-11)*100/{H}}}"]
            if kind == PAPER and node["class"] == "paper":
                node["hidden"] = f"{{floor(waste/{bit})%2<1}}"
            cells.append(node)
    sheet.shapes.append({"type": "repeat", "count": 42, "binding": {"day": {"$": "days"}, "waste": {"$": "wastes"}}, "children": cells})
    sheet.labels.append({"type": "repeat", "count": 42, "binding": {"name": {"$": "names"}}, "children": [
        {"type": "label", "text": "{name}", "width": 30, "class": "body",
         "at": [f"{{({GX}+(i%7)*{CW}+23)*100/{W}}}", f"{{({GY}+floor(i/7)*row+18)*100/{H}}}"]}]})


def document():
    sheet = Sheet(W, H)
    sheet.label("{month}", 24, 28, 250, "title")
    sheet.numeral("dom", 214, 168, 110)
    sheet.label("{weekday}", 24, 196, 250, "title")
    sheet.box(24, 216, 250, 2)
    sheet.label("{tonight_say}", 24, 238, 250, "title")
    sheet.label("{tonight_when}", 24, 262, 250, "body")
    bin_drawing(sheet, 110, 290)
    grid(sheet)
    for index, (kind, text) in enumerate(((RESIDUAL, "Rest"), (PAPER, "Paper"), (PACKAGING, "Packaging"), (ORGANIC, "Organic"))):
        x = GX + index * 120
        symbol(sheet, kind, x + 8, 398, 12)
        sheet.label(text, x + 20, 398, 100, "label")
    sheet.label("Updated {stamp}", GX, 424, 200, "label")
    sheet.label("Act: the bin is out", GX + 200, 424, 7 * CW - 200, "label", "end")
    sheet.key("done", 24, 222, 250, 180, {"set": {"tonight": 0}, "emit": "bins.out"}, hidden="{tonight<1}")
    return sheet.document("epaper_calendar", {"today": {"background-color": "bg", "border-color": "fg", "border-width": 4}})


COLLECT = {3: PAPER, 4: RESIDUAL | ORGANIC, 10: PACKAGING, 11: ORGANIC, 17: RESIDUAL | PAPER, 18: ORGANIC, 23: PACKAGING,
           24: PAPER, 31: RESIDUAL | ORGANIC}   # December: day -> collections that morning


def month_state(year, month, today, tonight, say, when):
    first, length = calendar.monthrange(year, month)
    days = [0] * 42
    for day in range(1, length + 1):
        days[first + day - 1] = day
    weeks = (first + length + 6) // 7
    return dict(
        month=f"{calendar.month_name[month]} {year}", month_name=calendar.month_name[month], weeks=weeks, row=GRID_H // weeks,
        dom=today, weekday=calendar.day_name[calendar.weekday(year, month, today)], today=first + today - 1,
        days=days, names=[str(d) if d else "" for d in days], wastes=[COLLECT.get(d, 0) if d else 0 for d in days],
        tonight=tonight, tonight_say=say, tonight_when=when, stamp="05:00")


DATA = month_state(2026, 12, 23, PAPER, "Paper out tonight", "Picked up Thursday at 7")


def main():
    done = dict(DATA, tonight=0, tonight_say="Nothing tonight", tonight_when="Next: rest and organic, 31st")
    return _common.main(__file__, lambda: _common.tidy(document()), DATA, extra={"epaper-calendar-done.state.json": done})


if __name__ == "__main__":
    sys.exit(main())
