#!/usr/bin/env python3
"""epaper-energy: the house's warmth and power on a 7.5-inch 1-bit e-paper, 800x480: the house drawn in section with
each room's temperature and humidity, the solar roof, the battery in the cellar and the heat pump outside, and the
day's energy as totals and an hour-by-hour chart.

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
LEFT, RIGHT = 52, 352            # the outer walls' inner faces
EAVE, RIDGE_Y, OVERHANG = 136, 52, 18
FLOOR, GROUND, CELLAR = 246, 352, 396   # the upper floor, the ground floor's floor, the cellar's floor
WALL = 5
CHART_X, CHART_Y, CHART_H, BAR = 500, 382, 110, 11   # the hours' chart: left, baseline, height of 3 kW, pitch


def roof(sheet):
    ridge_x = (LEFT + RIGHT) / 2
    left, right = (LEFT - WALL - OVERHANG, EAVE), (RIGHT + WALL + OVERHANG, EAVE)
    top = (ridge_x, RIDGE_Y)
    # the gable in ink, then paper inside it, then tile courses: horizontal rules that end at the slopes
    sheet.path([poly([left, top, right])])
    inner = [(left[0] + 9, EAVE - 3), (ridge_x, RIDGE_Y + 7), (right[0] - 9, EAVE - 3)]
    sheet.path([poly(inner)], "paper")
    courses = []
    y = RIDGE_Y + 16
    while y < EAVE - 6:
        half = (y - RIDGE_Y - 7) * (ridge_x - inner[0][0]) / (EAVE - 3 - RIDGE_Y - 7)
        courses.append(rect(ridge_x - half + 2, y, 2 * half - 4, 2))
        y += 7
    sheet.path(courses)
    sheet.path([rect(278, 58, 20, 44), rect(274, 54, 28, 6)])   # the chimney, through the right slope
    # solar panels lying on the left slope: quads along the slope, lifted off it by the frame's depth
    run = (top[0] - left[0], top[1] - left[1])
    length = math.hypot(*run)
    along = (run[0] / length, run[1] / length)
    out = (along[1], -along[0])                 # the slope's outward normal, up and to the left
    panels, cells = [], []
    def at(distance, lift):
        return (left[0] + along[0] * distance + out[0] * lift, left[1] + along[1] * distance + out[1] * lift)
    for index in range(3):
        start, end = 22 + index * 40, 22 + index * 40 + 36
        panels.append(poly([at(start, -6), at(end, -6), at(end, -20), at(start, -20)]))
        for part in (1, 2):
            middle = start + 12 * part
            cells.append(poly([at(middle - 0.8, -8), at(middle + 0.8, -8), at(middle + 0.8, -18), at(middle - 0.8, -18)]))
        cells.append(poly([at(start + 2, -12.2), at(end - 2, -12.2), at(end - 2, -13.8), at(start + 2, -13.8)]))
    sheet.path([poly([at(start - 2, -4), at(end + 2, -4), at(end + 2, -22), at(start - 2, -22)]) for start, end in
                ((22 + k * 40, 58 + k * 40) for k in range(3))], "paper")   # a paper margin round each panel over the tiles
    sheet.path(panels)
    sheet.path(cells, "paper")


def shell(sheet):
    sheet.path([rect(LEFT - WALL, EAVE, WALL, CELLAR - EAVE + WALL), rect(RIGHT, EAVE, WALL, CELLAR - EAVE + WALL),
                rect(LEFT, FLOOR - 2, RIGHT - LEFT, 5), rect(LEFT - WALL, GROUND - 2, RIGHT - LEFT + 2 * WALL, 5),
                rect(LEFT - WALL, CELLAR, RIGHT - LEFT + 2 * WALL, WALL),
                rect(196, EAVE, 3, FLOOR - EAVE), rect(184, FLOOR, 3, GROUND - FLOOR)])
    # windows: a gap in the wall with a frame across it
    for x in (LEFT - WALL, RIGHT):
        for y in (176, 286):
            sheet.box(x, y, WALL, 34, "paperbox")
            sheet.box(x + 1, y, 1, 34)
            sheet.box(x + WALL - 2, y, 1, 34)
    # the ground: a lawn line, earth hatched round the cellar down to the frame of the picture
    sheet.box(0, GROUND - 1, LEFT - WALL, 3)
    sheet.box(RIGHT + WALL, GROUND - 1, 470 - RIGHT - WALL, 3)
    sheet.path(hatch(0, GROUND + 2, LEFT - WALL, CELLAR + WALL - GROUND - 2, 5) +
               hatch(RIGHT + WALL, GROUND + 2, 470 - RIGHT - WALL, CELLAR + WALL - GROUND - 2, 5))


def furniture(sheet):
    """One piece per room, in silhouette on its floor: a bed, a child's bed with a ball, a stove and counter, a sofa
    and a lamp."""
    floor1, floor0 = FLOOR - 3, GROUND - 3
    sheet.path([rect(64, floor1 - 22, 6, 22), rect(70, floor1 - 12, 96, 8), rect(162, floor1 - 16, 5, 16), rect(70, floor1 - 4, 4, 4),
                rect(158, floor1 - 4, 4, 4)])                                                            # bed
    sheet.path([rect(76, floor1 - 18, 22, 6)], "ink")                                                    # pillow
    sheet.path([rect(212, floor1 - 18, 4, 18), rect(216, floor1 - 10, 66, 6), rect(278, floor1 - 14, 4, 14)])   # child's bed
    sheet.path([circle(312, floor1 - 9, 9)])
    sheet.path([poly([(305, floor1 - 12), (319, floor1 - 6), (318, floor1 - 4), (304, floor1 - 10)])], "paper")   # the ball's stripe
    sheet.path([rect(62, floor0 - 34, 110, 4), rect(64, floor0 - 30, 106, 30)])                            # counter
    sheet.path([rect(70, floor0 - 24, 30, 20), rect(108, floor0 - 24, 26, 20), rect(142, floor0 - 24, 24, 20)], "paper")
    sheet.path([rect(66, floor0 - 39, 22, 5), rect(88, floor0 - 38, 10, 2)])   # a low pan, clear of the figure above
    sheet.path([rect(206, floor0 - 22, 92, 14), rect(202, floor0 - 30, 10, 26), rect(292, floor0 - 30, 10, 26),
                rect(212, floor0 - 34, 80, 12), rect(208, floor0 - 6, 4, 6), rect(292, floor0 - 6, 4, 6)])  # sofa
    sheet.path([rect(225, floor0 - 22, 2, 12), rect(250, floor0 - 22, 2, 12), rect(275, floor0 - 22, 2, 12)], "paper")
    sheet.path([poly([(318, floor0 - 72), (336, floor0 - 72), (340, floor0 - 58), (314, floor0 - 58)]), rect(326, floor0 - 58, 2, 54),
                rect(318, floor0 - 4, 18, 4)])                                                           # lamp


def battery(sheet):
    """The home battery in the cellar: a cabinet with vents, its charge as a bar of ink that grows to the right."""
    x, y, w, h = 70, GROUND + 9, 130, 30
    sheet.path([rect(x, y, w, h), rect(x + w, y + 10, 5, 10)])
    sheet.path([rect(x + 3, y + 3, w - 6, h - 6)], "paper")
    sheet.shapes.append({"type": "box", "class": "inkbox", "width": "{max(1, round(battery*118/100))}", "height": h - 12,
                         "at": [f"{{({x + 6}+max(1, round(battery*118/100))/2)*100/{W}}}", sheet.y(y + h / 2)]})
    sheet.label("Battery {battery} %", 210, y + 8, 138, "label")
    sheet.label("{battery_flow}", 210, y + 24, 138, "caption")


def heat_pump(sheet, x, y):
    """The outdoor unit on its pad beside the house, its pipes into the wall: a cabinet, a fan behind a grille."""
    sheet.path([rect(x, y, 70, 52), rect(x - 6, y + 52, 82, 6)])
    sheet.path([rect(x + 3, y + 3, 64, 46)], "paper")
    sheet.path([circle(x + 28, y + 26, 19)])
    sheet.path([circle(x + 28, y + 26, 16)], "paper")
    blades = []
    for blade in range(3):
        angle = blade * 2 * math.pi / 3
        tip = (x + 28 + 14 * math.cos(angle), y + 26 + 14 * math.sin(angle))
        side = (x + 28 + 10 * math.cos(angle + 0.7), y + 26 + 10 * math.sin(angle + 0.7))
        blades.append(poly([(x + 28, y + 26), tip, side]))
    sheet.path(blades + [circle(x + 28, y + 26, 3)])
    sheet.path([rect(x + 52, y + 10 + 7 * k, 12, 3) for k in range(5)])
    sheet.path([rect(RIGHT + WALL, y + 14, x - RIGHT - WALL, 3), rect(RIGHT + WALL, y + 22, x - RIGHT - WALL, 3)])


def sun(sheet, cx, cy, r):
    rays = []
    for index in range(12):
        angle = index * math.pi / 6
        a, b = angle - 0.09, angle + 0.09
        rays.append(poly([(cx + math.cos(a) * r * 1.35, cy + math.sin(a) * r * 1.35), (cx + math.cos(angle) * r * 1.8, cy + math.sin(angle) * r * 1.8),
                          (cx + math.cos(b) * r * 1.35, cy + math.sin(b) * r * 1.35)]))
    sheet.path(rays + [circle(cx, cy, r)])


def rooms(sheet):
    for name, x0, x1, y0 in (("bed", LEFT, 196, EAVE), ("kids", 199, RIGHT, EAVE), ("kitchen", LEFT, 184, FLOOR), ("living", 187, RIGHT, FLOOR)):
        top = y0 + 16
        sheet.label(f"{{{name}_name}}  {{{name}_humid}} %", x0 + 6, top, x1 - x0 - 12, "label", "center")
        sheet.label(f"{{fixed({name}_temp, 1)}}°", x0 + 6, top + 30, x1 - x0 - 12, "numeral", "center")


def chart(sheet):
    """Each hour: a filled bar for what the house used, and the roof's output as a stepped outline over the bars."""
    scale = CHART_H / 30
    sheet.box(CHART_X - 4, CHART_Y, 24 * BAR + 8, 2)
    for hour in range(24):
        x = CHART_X + hour * BAR
        used = f"max(1, round(use{hour}*{scale:g}))"
        sheet.shapes.append({"type": "box", "class": "inkbox", "width": BAR - 4, "height": f"{{{used}}}",
                             "at": [sheet.x(x + BAR / 2), f"{{({CHART_Y}-{used}/2)*100/{H}}}"]})
        made = f"round(sun{hour}*{scale:g})"
        sheet.shapes.append({"type": "box", "class": "inkbox", "width": BAR, "height": 2,
                             "at": [sheet.x(x + BAR / 2), f"{{({CHART_Y}-{made}-1)*100/{H}}}"]})
        if hour:
            before = f"round(sun{hour - 1}*{scale:g})"
            sheet.shapes.append({"type": "box", "class": "inkbox", "width": 2, "height": f"{{abs({made}-{before})+2}}",
                                 "at": [sheet.x(x), f"{{({CHART_Y}-(({made})+({before}))/2-1)*100/{H}}}"]})
    for hour in (0, 6, 12, 18, 24):
        sheet.box(CHART_X + hour * BAR - 0.5, CHART_Y + 2, 1, 5)
        sheet.label(f"{hour:02d}", CHART_X + hour * BAR - 16, CHART_Y + 16, 32, "caption", "center")
    # the time of the reading: hours to its right are still to come
    sheet.shapes.append({"type": "box", "class": "inkbox", "width": 2, "height": CHART_H + 8,
                         "at": [f"{{({CHART_X}+now_h*{BAR})*100/{W}}}", sheet.y(CHART_Y - CHART_H / 2 - 4)]})
    sheet.labels.append({"type": "label", "text": "now", "width": 40, "text-align": "start", "class": "caption",
                         "at": [f"{{({CHART_X}+now_h*{BAR}+24)*100/{W}}}", sheet.y(CHART_Y - CHART_H - 4)]})
    sheet.label("3 kW", CHART_X + 4, CHART_Y - CHART_H, 60, "caption")
    sheet.box(CHART_X - 4, CHART_Y - CHART_H, 6, 1)
    sheet.box(CHART_X - 4, CHART_Y - CHART_H, 1, CHART_H)
    # the legend: the same two forms, side by side
    y = CHART_Y - CHART_H - 26
    sheet.path([rect(CHART_X, y + 4, 10, 2), rect(CHART_X + 10, y - 4, 2, 10), rect(CHART_X + 10, y - 4, 12, 2)])
    sheet.label("the roof made", CHART_X + 28, y, 110, "label")
    sheet.box(CHART_X + 146, y - 6, 7, 12)
    sheet.label("the house used", CHART_X + 160, y, 120, "label")


def totals(sheet):
    x, width = 500, 276
    sheet.label("Energy today", x, 20, width, "title")
    sheet.label("{day}", x, 44, width, "label")
    sheet.box(x, 58, width, 2)
    for index, (text, key) in enumerate((("From the roof", "made"), ("Used in the house", "used"), ("Bought", "bought"), ("Sold", "sold"))):
        y = 78 + index * 30
        sheet.label(text, x, y, 170, "body")
        sheet.label(f"{{fixed({key}, 1)}}", x + 150, y, 86, "title", "end")
        sheet.label("kWh", x + 240, y + 2, 36, "label")
        if index < 3:
            sheet.box(x, y + 15, width, 1)


def document():
    sheet = Sheet(W, H)
    roof(sheet)
    shell(sheet)
    furniture(sheet)
    battery(sheet)
    heat_pump(sheet, 384, GROUND - 58)
    rooms(sheet)
    sun(sheet, 420, 52, 13)
    sheet.label("{fixed(roof_now, 1)} kW", 374, 98, 92, "body", "center")
    sheet.label("Outside {fixed(outside, 1)}°", 12, 20, 170, "body")
    sheet.label("{hp_say}", 374, GROUND - 76, 96, "caption", "center")
    totals(sheet)
    chart(sheet)
    sheet.box(24, 410, 752, 2)
    sheet.label("Updated {stamp}", 24, 424, 300, "label")
    sheet.label("{note}", 330, 424, 446, "label", "end")
    return sheet.document("epaper_energy")


SUN = [0, 0, 0, 0, 0, 0, 0.1, 0.6, 1.2, 1.8, 2.3, 2.6, 2.7, 2.5, 2.1, 1.6, 1.0, 0.4, 0.1, 0, 0, 0, 0, 0]
USE = [0.3, 0.2, 0.2, 0.2, 0.2, 0.3, 0.7, 1.1, 0.6, 0.4, 0.4, 0.5, 0.9, 0.5, 0.4, 0.4, 0.6, 1.0, 1.4, 1.2, 0.8, 0.6, 0.4, 0.3]
NOW = 14                         # the hour of the reading: later hours are not yet known and draw nothing


def day_state(hour, stamp):
    return dict(
        day="Saturday, 14 June", outside=24.0, roof_now=2.1, hp_say="Hot water 48°",
        bed_name="Bedroom", bed_temp=22.5, bed_humid=48, kids_name="Kids' room", kids_temp=23.0, kids_humid=46,
        kitchen_name="Kitchen", kitchen_temp=23.5, kitchen_humid=52, living_name="Living room", living_temp=22.0, living_humid=49,
        battery=64, battery_flow="charging, 1.3 kW",
        now_h=hour + 0.25, made=18.4, used=11.2, bought=1.8, sold=9.0, stamp=stamp, note="Next reading in 15 min",
        **{f"sun{h}": SUN[h] * 10 if h <= hour else 0 for h in range(24)},
        **{f"use{h}": USE[h] * 10 if h <= hour else 0 for h in range(24)},
    )


DATA = day_state(NOW, "14:15")


def main():
    later = dict(day_state(NOW, "14:30"), now_h=NOW + 0.5, roof_now=1.9, battery=67, made=18.9, used=11.3, sold=9.3)
    return _common.main(__file__, lambda: _common.tidy(document()), DATA, extra={"epaper-energy-later.state.json": later})


if __name__ == "__main__":
    sys.exit(main())
