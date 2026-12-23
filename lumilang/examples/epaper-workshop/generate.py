#!/usr/bin/env python3
"""epaper-workshop: the print job in the garage workshop on a 7.5-inch 1-bit e-paper, 800x480: the printer drawn with
the part growing on its bed layer by layer, the time left in large figures, and a column of the workshop's other
states (the garage door, the tool batteries, the freezer, the air and the compressor's tank), each with its sign.

    python3 generate.py [--check]
"""
import math
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
from _epaper import Sheet, circle, hatch, poly, rect  # noqa: E402

W, H = 800, 440                  # the keyed board's nav bar takes the bottom 40 px of 480
PX, PY = 64, 62                  # the printer's top left
BED = PY + 292                   # the bed's top: the part's first layer sits on it
FLANGE, UPRIGHT, PITCH = 10, 34, 4   # the bracket's layers: a flange, then an upright; each layer 3 px of ink, 1 of paper


def printer(sheet):
    """A gantry printer in front view: a frame with two lead screws, the spool on its arm, the bed on its springs."""
    x, y = PX, PY
    sheet.path([rect(x, y, 12, 316), rect(x + 300, y, 12, 316), rect(x - 14, y + 316, 340, 14), rect(x, y, 312, 10),
                rect(x - 6, y + 330, 30, 6), rect(x + 288, y + 330, 30, 6)])
    screws = []
    for sx in (x + 26, x + 280):   # lead screws: a rod with its thread as short slants
        screws.append(rect(sx, y + 10, 4, 306))
        for k in range(1, 50):
            screws.append(poly([(sx - 3, y + 10 + k * 6), (sx + 7, y + 10 + k * 6 - 3), (sx + 7, y + 10 + k * 6 - 2), (sx - 3, y + 10 + k * 6 + 1)]))
    sheet.path(screws)
    # the spool on an arm off the right upright, its filament running to the head
    sheet.path([rect(x + 312, y + 40, 26, 6), circle(x + 352, y + 42, 32)])
    sheet.path([circle(x + 352, y + 42, 27)], "paper")
    sheet.path(hatch(x + 330, y + 20, 44, 44, 3, 1))
    sheet.path([circle(x + 352, y + 42, 10)], "paper")
    sheet.path([circle(x + 352, y + 42, 5)])
    # the bed: a plate on four springs over the carriage
    sheet.path([rect(x + 40, BED, 232, 8), rect(x + 60, BED + 20, 192, 6), rect(x + 140, BED + 26, 32, 18)])
    for spring_x in (x + 60, x + 240):
        sheet.path([poly([(spring_x + (4 if k % 2 else 0), BED + 8 + k * 3), (spring_x + 8 + (4 if k % 2 else 0), BED + 8 + k * 3),
                          (spring_x + 8 + (0 if k % 2 else 4), BED + 11 + k * 3), (spring_x + (0 if k % 2 else 4), BED + 11 + k * 3)]) for k in range(4)])


def part(sheet):
    """The bracket, layer by layer: a flange the width of the part, then an upright at its left end."""
    left = PX + 96
    sheet.shapes.append({"type": "repeat", "count": FLANGE, "children": [
        {"type": "box", "class": "inkbox", "width": 120, "height": 3, "hidden": "{i>=layers}",
         "at": [sheet.x(left + 60), f"{{({BED - 2}-i*{PITCH})*100/{H}}}"]}]})
    sheet.shapes.append({"type": "repeat", "count": UPRIGHT, "children": [
        {"type": "box", "class": "inkbox", "width": 30, "height": 3, "hidden": f"{{i+{FLANGE}>=layers}}",
         "at": [sheet.x(left + 15), f"{{({BED - 2 - FLANGE * PITCH}-i*{PITCH})*100/{H}}}"]}]})
    # the finished part's outline, so the eye sees how much is still to come
    top = BED - (FLANGE + UPRIGHT) * PITCH
    flange_top = BED - FLANGE * PITCH
    sheet.path([rect(left - 3, top - 3, 1, BED - top + 3), rect(left - 3, top - 3, 37, 1), rect(left + 33, top - 3, 1, flange_top - top),
                rect(left + 33, flange_top - 3, 90, 1), rect(left + 123, flange_top - 3, 1, BED - flange_top + 3)])
    # the gantry and the head ride on the newest layer
    gantry = f"({BED - 22}-layers*{PITCH})"
    sheet.shapes.append({"type": "box", "class": "inkbox", "width": 300, "height": 8, "at": [sheet.x(PX + 156), f"{{{gantry}*100/{H}}}"]})
    head = Sheet(W, H)
    hx = PX + 96 + 12
    head.path([rect(hx - 20, 0, 40, 30), poly([(hx - 8, 30), (hx + 8, 30), (hx + 2, 40), (hx - 2, 40)])])
    head.path([rect(hx - 12, 6, 24, 12)], "paper")
    head.path([rect(hx - 8, 9, 16, 2), rect(hx - 8, 13, 16, 2)])
    for node in head.shapes:
        offset = node["at"][1] * H / 100   # the node's centre below the head's top
        sheet.shapes.append(dict(node, at=[node["at"][0], f"{{({gantry}-8+{offset:g})*100/{H}}}"]))


def sign_door(sheet, x, y):
    sheet.path([rect(x, y, 28, 3), rect(x, y, 3, 24), rect(x + 25, y, 3, 24)])
    sheet.path([rect(x + 3, y + 3 + 5 * k, 22, 3) for k in range(4)], "ink", "{door_open==1}")
    sheet.path([rect(x + 3, y + 3, 22, 4)], "ink", "{door_open!=1}")


def sign_battery(sheet, x, y):
    sheet.path([rect(x + 2, y + 6, 24, 18), rect(x + 9, y + 2, 10, 4)])
    sheet.path([rect(x + 5, y + 9, 18, 12)], "paper")
    sheet.path([poly([(x + 15, y + 9), (x + 9, y + 16), (x + 13, y + 16), (x + 11, y + 21), (x + 18, y + 13), (x + 14, y + 13)])])


def sign_snow(sheet, x, y):
    arms = []
    for arm in range(3):
        angle = arm * math.pi / 3
        dx, dy = math.cos(angle), math.sin(angle)
        arms.append(poly([(x + 14 - dx * 12 - dy, y + 13 - dy * 12 + dx), (x + 14 + dx * 12 - dy, y + 13 + dy * 12 + dx),
                          (x + 14 + dx * 12 + dy, y + 13 + dy * 12 - dx), (x + 14 - dx * 12 + dy, y + 13 - dy * 12 - dx)]))
    sheet.path(arms + [circle(x + 14, y + 13, 4)])


def sign_drop(sheet, x, y):
    sheet.path([[("M", [(x + 14, y + 1)]), ("C", [(x + 22, y + 11), (x + 24, y + 15), (x + 24, y + 18)]),
                 ("C", [(x + 24, y + 24), (x + 19, y + 27), (x + 14, y + 27)]), ("C", [(x + 9, y + 27), (x + 4, y + 24), (x + 4, y + 18)]),
                 ("C", [(x + 4, y + 15), (x + 6, y + 11), (x + 14, y + 1)])]])
    sheet.path([circle(x + 10, y + 19, 2.5)], "paper")


def sign_gauge(sheet, x, y):
    sheet.path([circle(x + 14, y + 14, 13)])
    sheet.path([circle(x + 14, y + 14, 10)], "paper")
    sheet.path([poly([(x + 13, y + 15), (x + 21, y + 6), (x + 22, y + 7), (x + 15, y + 16)]), circle(x + 14, y + 14, 2.5)])


def document():
    sheet = Sheet(W, H)
    printer(sheet)
    part(sheet)
    sheet.label("Workshop", 24, 20, 300, "title")
    sheet.label("{job}", 24, 44, 380, "label")
    x = 470   # the figures leave room for two places of hours clear of the spool
    # the hero: how long the print still takes
    sheet.label("{layers>=44?'Print finished':'Print done in'}", x, 22, 306, "title")
    sheet.numeral("left_h", x + 90, 100, 58, hidden="{layers>=44}")
    sheet.path([rect(x + 96, 62, 8, 8), rect(x + 96, 88, 8, 8)], "ink", "{layers>=44}")
    sheet.numeral("left_m", x + 194, 100, 58, hidden="{layers>=44}", pad=True)
    sheet.label("{layers>=44?'':'h min'}", x + 200, 92, 80, "body")
    sheet.label("{job_when}", x, 126, 306, "body")
    sheet.frame(x, 144, 306, 14, 2)
    sheet.shapes.append({"type": "box", "class": "inkbox", "width": "{max(1, round(percent*298/100))}", "height": 6,
                         "at": [f"{{({x + 4}+max(1, round(percent*298/100))/2)*100/{W}}}", sheet.y(151)]})
    sheet.label("{percent} %", x, 172, 306, "label", "end")
    rows = (("Garage door", "{door_say}", sign_door), ("Batteries", "{bat_say}", sign_battery),
            ("Freezer", "{freezer}°", sign_snow), ("Air", "{humid} %", sign_drop), ("Air tank", "{fixed(tank, 1)} bar", sign_gauge))
    for index, (name, value, sign) in enumerate(rows):
        y = 196 + index * 42
        sheet.box(x, y, 306, 1)
        sign(sheet, x + 2, y + 7)
        sheet.label(name, x + 42, y + 21, 140, "body")
        sheet.label(value, x + 170, y + 21, 136, "title", "end")
    sheet.box(24, 410, 752, 2)
    sheet.label("Updated {stamp}", 24, 424, 300, "label")
    sheet.label("{note}", 330, 424, 446, "label", "end")
    return sheet.document("epaper_workshop")


DATA = dict(
    job="Shelf bracket, PETG, 0.2 mm layers", layers=29, percent=64, left_h=1, left_m=10, job_when="Done at 17:30",
    door_open=0, door_say="Shut", bat_say="1 charging", freezer=-19, humid=54, tank=7.5, stamp="16:20",
    note="Compressor off since 15:52")


def main():
    done = dict(DATA, layers=44, percent=100, left_h=0, left_m=0, job_when="Finished at 17:28. Take it off the bed.",
                door_open=1, door_say="Open", stamp="17:30")
    return _common.main(__file__, lambda: _common.tidy(document()), DATA, extra={"epaper-workshop-done.state.json": done})


if __name__ == "__main__":
    sys.exit(main())
