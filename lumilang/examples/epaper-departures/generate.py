#!/usr/bin/env python3
"""epaper-departures: the next trams and buses from the stop by the house on a 7.5-inch 1-bit e-paper, 800x480: the
line drawn as a map with the tram on it, five departures with minutes in large figures, and when to leave.

    python3 generate.py [--check]
"""
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
from _epaper import Sheet, circle, poly, rect  # noqa: E402

W, H = 800, 440                  # the keyed board's nav bar takes the bottom 40 px of 480
ROWS = 4
STOPS = ["Ferry Pier", "Rope Walk", "Linden Sq.", "Old Mill", "Market", "Central"]   # the line's stops, west to east
HOME = 2                                     # the stop by the house
LINE_Y, LINE_X0, LINE_X1 = 122, 56, 744


def tram(sheet, cx, base, hidden=None):
    """A two-car tram in profile: body in ink, windows and door in paper, a pantograph above."""
    ink = [rect(cx - 46, base - 26, 92, 22), poly([(cx - 46, base - 26), (cx - 52, base - 18), (cx - 52, base - 6), (cx - 46, base - 4)]),
           poly([(cx + 46, base - 26), (cx + 52, base - 18), (cx + 52, base - 6), (cx + 46, base - 4)]),
           rect(cx - 2, base - 32, 4, 6), poly([(cx - 12, base - 40), (cx + 12, base - 40), (cx + 2, base - 32), (cx - 2, base - 32)]),
           rect(cx - 30, base - 4, 10, 4), rect(cx + 20, base - 4, 10, 4)]
    paper = [rect(cx - 42 + 13 * k, base - 22, 9, 8) for k in range(7)] + [rect(cx - 1, base - 22, 2, 18)]
    sheet.path(ink, "ink", hidden)
    sheet.path(paper, "paper", hidden)


def line_map(sheet):
    """The line as a map: a heavy rule, a stop every so often, the home stop ringed and named in reverse."""
    span = (LINE_X1 - LINE_X0) / (len(STOPS) - 1)
    sheet.box(LINE_X0 - 24, LINE_Y - 3, LINE_X1 - LINE_X0 + 48, 6)
    sheet.path([poly([(LINE_X1 + 22, LINE_Y - 9), (LINE_X1 + 34, LINE_Y), (LINE_X1 + 22, LINE_Y + 9)])])   # the direction it runs
    for index, name in enumerate(STOPS):
        cx = LINE_X0 + index * span
        big = index == HOME
        sheet.path([circle(cx, LINE_Y, 13 if big else 8)], "ink")
        sheet.path([circle(cx, LINE_Y, 8 if big else 4)], "paper")
        if big:
            sheet.box(cx - 58, LINE_Y + 18, 116, 26)
            sheet.label(name, cx - 58, LINE_Y + 31, 116, "body_on", "center")
        else:
            sheet.label(name, cx - 60, LINE_Y + 30, 120, "label", "center")
    # the next tram's place on the line, from 0 (Ferry Pier) to the home stop; hidden once it has passed
    x = f"({LINE_X0}+tram_at*{span:g})*100/{W}"
    group = {"type": "shapes", "width": 110, "height": 44, "at": [f"{{{x}}}", sheet.y(LINE_Y - 20)], "hidden": "{tram_at<0}", "children": []}
    inner = Sheet(110, 44)
    tram(inner, 55, 44)
    group["children"] = inner.shapes
    sheet.groups.append(group)


def badge(sheet, x, y, row):
    """The line's number in a reversed block, a tram's square, a bus's with cut corners."""
    sheet.box(x, y, 64, 36, "inkbox", hidden=f"{{kind{row}!=1}}")
    c = 8   # a bus's block has its corners cut
    sheet.path([poly([(x + c, y), (x + 64 - c, y), (x + 64, y + c), (x + 64, y + 36 - c), (x + 64 - c, y + 36), (x + c, y + 36), (x, y + 36 - c), (x, y + c)])],
               "ink", hidden=f"{{kind{row}!=2}}")
    sheet.label(f"{{line{row}}}", x, y + 18, 64, "title_on", "center")


def document():
    sheet = Sheet(W, H)
    sheet.label("{stop}", 24, 24, 420, "title")
    sheet.label("{toward}", 24, 46, 420, "label")
    # the door's question first: when to leave, in figures that read across the hall
    sheet.box(536, 4, 240, 80)
    sheet.label("{leave<1?'Leave now':'Leave in'}", 550, 26, 210, "title_on")
    sheet.numeral("leave", 700, 76, 40, hidden="{leave<1}", paper=True)
    sheet.label("min", 708, 62, 60, "title_on", hidden="{leave<1}")
    sheet.label("Updated {stamp}", 550, 72, 104, "label_on")   # beside what changes each minute: one small window
    sheet.label("{leave_for}", 24, 72, 480, "body")
    line_map(sheet)
    top, pitch = 186, 50
    sheet.box(24, top - 10, 752, 2)
    sheet.label("Line", 24, top + 2, 64, "caption", "center")
    sheet.label("To", 104, top + 2, 200, "caption")
    sheet.label("Stop", 470, top + 2, 60, "caption", "center")
    sheet.label("Due", 560, top + 2, 80, "caption", "center")
    sheet.label("min", 680, top + 2, 96, "caption", "end")
    for row in range(1, ROWS + 1):
        y = top + 16 + (row - 1) * pitch
        hidden = f"{{count<{row}}}"
        if row > 1:
            sheet.box(24, y - 7, 752, 1, hidden=hidden)
        group = Sheet(W, H)
        badge(group, 24, y, row)
        sheet.shapes += [dict(node, hidden=hidden) if "hidden" not in node else dict(node, hidden=f"{{count<{row}||{node['hidden'][1:-1]}}}") for node in group.shapes]
        sheet.labels += [dict(node, hidden=hidden) for node in group.labels]
        sheet.label(f"{{to{row}}}", 104, y + 10, 350, "title", hidden=hidden)
        sheet.label(f"{{via{row}}}", 104, y + 32, 350, "label", hidden=hidden)
        sheet.label(f"{{bay{row}}}", 470, y + 18, 60, "body", "center", hidden=hidden)
        sheet.label(f"{{due{row}}}", 548, y + 10, 104, "body", "center", hidden=hidden)
        sheet.label(f"{{late{row}}}", 548, y + 32, 104, "label", "center", hidden=hidden)
        sheet.label(f"{{min{row}<1?'now':min{row}}}", 664, y + 18, 112, "numeral", "end", hidden=hidden)
    sheet.box(24, 410, 752, 2)
    sheet.label("{note}", 24, 424, 752, "label", "end")
    return sheet.document("epaper_departures")


DATA = dict(
    stop="Linden Square", toward="Trams and buses from both stops", leave=3, leave_for="Catch the 4 at 07:47 from stop A",
    tram_at=1.4, count=4, stamp="07:41", note="Walk to the stop: 4 min",
    kind1=1, line1="4", to1="Central Station", via1="Old Mill, Market", bay1="A", due1="07:47", late1="on time", min1=6,
    kind2=2, line2="27", to2="Hill Hospital", via2="Rope Walk, North Gate", bay2="B", due2="07:50", late2="+2 min", min2=9,
    kind3=1, line3="4", to3="Ferry Pier", via3="Rope Walk", bay3="B", due3="07:54", late3="on time", min3=13,
    kind4=1, line4="11", to4="University", via4="Old Mill", bay4="A", due4="07:58", late4="on time", min4=17,
)


def main():
    soon = dict(DATA, leave=0, leave_for="Catch the 4 at 07:47 from stop A", tram_at=1.9, stamp="07:44", min1=3, min2=6, min3=10, min4=14,
                late2="+3 min")
    return _common.main(__file__, lambda: _common.tidy(document()), DATA, extra={"epaper-departures-soon.state.json": soon})


if __name__ == "__main__":
    sys.exit(main())
