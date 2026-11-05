#!/usr/bin/env python3
"""Generate orchard.lumi.json - an orchard seen from above whose three blocks are the switches of their frost fans.

A static group draws the yard, shed, windbreak and 72 trees; a fan that runs shows a wedge of warm air that turns one
step a beat, and a block whose fan is off is covered by rime while `frost` is 1. The geometry is designed in pixels of
a 480x320 panel and written in percent of the plan box, so the picture and the targets stay in register at any size.
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402

PANEL_WIDTH, PANEL_HEIGHT = 480.0, 320.0
HOUSE = (12, 8, 128, 56)         # the farmhouse's box: left, top, right, bottom
BLOCK_X = (12, 172, 332)         # three blocks of trees, 136 px wide, 24 px apart
BLOCK_WIDTH, BLOCK_TOP, BLOCK_BOTTOM = 136, 86, 312
NAMES = ("Apples", "Pears", "Plums")
REACH = 64                       # the throw's radius
BEAT = 500                       # ms per step
DISC = 99                        # a radius that rounds any small box into a disc


def number(value):
    value = round(value, 2)
    return int(value) if value == int(value) else value


def percent_x(x):
    return number(x * 100 / PANEL_WIDTH)


def percent_y(y):
    return number(y * 100 / PANEL_HEIGHT)


def width_percent(width):
    return f"{number(width * 100 / PANEL_WIDTH)}%"


def height_percent(height):
    return f"{number(height * 100 / PANEL_HEIGHT)}%"


def at(x, y):
    return [percent_x(x), percent_y(y)]


def head(block):
    """Where block's fan stands: the centre of the block."""
    return (BLOCK_X[block] + BLOCK_WIDTH / 2, (BLOCK_TOP + BLOCK_BOTTOM) / 2)


def across_blocks(x):
    """An x expression that steps by one block with `i`."""
    return {"expr": f"{percent_x(x)} + i * {percent_x(BLOCK_X[1] - BLOCK_X[0])}"}


BLOCK = {"width": width_percent(BLOCK_WIDTH), "height": height_percent(BLOCK_BOTTOM - BLOCK_TOP)}
CLASSES = {
    "yard": {"background-color": "surface-2"},
    "lane": {"background-color": "surface-3"},
    "roof_lit": {"fill-color": "muted", "opacity": 45},
    "roof_mid": {"fill-color": "outline"},
    "hip": {"stroke-color": "bg", "stroke-width": "0.3mm"},
    "turf": {**BLOCK, "background-color": "grass", "background-opacity": 18, "border-radius": "1.5mm"},
    "shadow": {"width": width_percent(28), "height": height_percent(28), "background-color": "bg", "background-opacity": 45,
               "border-radius": DISC},
    "crown": {"width": width_percent(28), "height": height_percent(28), "background-color": "grass", "background-opacity": 70,
              "border-radius": DISC},
    "crown_lit": {"width": width_percent(13), "height": height_percent(13), "background-color": "grass", "border-radius": DISC},
    "rime": {**BLOCK, "background-color": "cool", "background-opacity": 30, "border-radius": "1.5mm"},
    "air": {"fill-color": "heat", "opacity": 40},
    "rim": {"stroke-color": "heat", "stroke-width": "0.6mm"},
    "pad": {"width": "4.6mm", "height": "4.6mm", "background-color": "surface-1", "border-color": "outline",
            "border-width": "0.3mm", "border-radius": DISC},
    "chimney": {"background-color": "surface-2", "border-color": "outline", "border-width": "0.3mm"},
    "chip": {"background-color": "surface-1", "border-radius": "1.2mm", "padding": "0.8mm", "gap": "0.3mm", "align": "center"},
    "chip_on": {"border-color": "heat", "border-width": "0.4mm"},
    "name": {"font": "caption", "color": "muted"},
    "time": {"font": "caption", "color": "fg"},
    "hit": {**BLOCK, "background-color": "fg", "background-opacity": 0, "border-radius": "1.5mm",
            "while": [{"state": "pressed", "background-opacity": 16}],
            "when": {"round": {"width": "25%", "height": "60%"}}},
}


def land():
    """Drawn once: yard, lane, shed, windbreak, the blocks' ground, 72 trees; rime over a block that frosts."""
    step_x, step_y = (BLOCK_WIDTH - 36) / 3, (BLOCK_BOTTOM - BLOCK_TOP - 36) / 5
    # a little jitter from the index, so the rows look planted, not stamped
    tree_x = lambda offset: (f"{percent_x(BLOCK_X[0] + 16 + offset)} + blk * {percent_x(BLOCK_X[1] - BLOCK_X[0])}"
                             f" + i % 4 * {percent_x(step_x)} + (i * 7 + blk) % 5 * 0.4")
    tree_y = lambda offset: f"{percent_y(BLOCK_TOP + 16 + offset)} + floor(i / 4) * {percent_y(step_y)} + i * 3 % 4 * 0.5"
    kids = [
        {"type": "box", "class": "yard", "at": at(240, 32), "height": height_percent(64)},
        {"type": "box", "class": "lane", "at": at(240, 71), "height": height_percent(14)},
        {"type": "box", "class": "lane", "at": at(171, 32), "width": width_percent(50), "height": height_percent(36)},
        {"type": "line", "class": "hip", "at": at(171, 32), "width": width_percent(50), "height": height_percent(36),
         "points": [[0, 50], [100, 50]]},
        {"type": "repeat", "count": 9, "children": [
            {"type": "box", "class": "crown", "at": [{"expr": f"{percent_x(282)} + i * {percent_x(22)}"}, percent_y(32)]}]},
        {"type": "repeat", "count": 3, "children": [
            {"type": "box", "class": "turf", "at": [across_blocks(head(0)[0]), percent_y(head(0)[1])]}]},
        {"type": "repeat", "count": 3, "as": "blk", "children": [{"type": "repeat", "count": 24, "children": [
            {"type": "box", "class": "shadow", "at": [{"expr": tree_x(3)}, {"expr": tree_y(4)}]},
            {"type": "box", "class": "crown", "at": [{"expr": tree_x(0)}, {"expr": tree_y(0)}]},
            {"type": "box", "class": "crown_lit", "at": [{"expr": tree_x(-4)}, {"expr": tree_y(-4)}]}]}]},
        {"type": "repeat", "count": 3, "children": [
            {"type": "box", "class": "pad", "at": [across_blocks(head(0)[0]), percent_y(head(0)[1])]}]},
    ]
    for block in range(3):
        kids.append({"type": "box", "class": "rime", "at": at(*head(block)), "hidden": {"expr": f"frost == 0 || fan{block + 1} == 1"}})
    return {"type": "shapes", "id": "land", "width": "100%", "height": "100%", "children": kids}


def house():
    """A hipped roof from above, drawn in its own box: its points are 0-100 of the house."""
    left, top, right, bottom = HOUSE
    ridge_left, ridge_right = number(24 * 100 / (right - left)), number(100 - 24 * 100 / (right - left))
    return {"type": "shapes", "id": "house", "at": at((left + right) / 2, (top + bottom) / 2),
            "width": width_percent(right - left), "height": height_percent(bottom - top),
            "children": [
                {"type": "box", "class": "lane"},
                {"type": "polygon", "class": "roof_lit", "points": [[0, 0], [100, 0], [ridge_right, 50], [ridge_left, 50]]},
                {"type": "polygon", "class": "roof_mid", "points": [[0, 0], [ridge_left, 50], [0, 100]]},
                {"type": "line", "class": "hip", "points": [[0, 0], [ridge_left, 50], [0, 100], [ridge_left, 50], [ridge_right, 50],
                                                            [100, 0], [ridge_right, 50], [100, 100]]},
                {"type": "box", "class": "chimney", "at": [64, 26], "width": "9%", "height": "20%"}]}


def throw(block):
    """While fan `block` runs: a wedge of warm air and two arcs, turned 30 degrees a beat (a third of a turn apart per fan)."""
    fan = f"fan{block + 1}"
    turn = {"expr": f"ph * 30 + {120 * block}" if block else "ph * 30"}
    arc = lambda radius, angles: [{"radius": radius, "angle": angle} for angle in angles]
    return {"type": "shapes", "id": f"air{block + 1}", "at": at(*head(block)), "width": width_percent(2 * REACH),
            "height": height_percent(2 * REACH), "hidden": {"$": fan, "eq": 0},
            "binding": {"ph": {"expr": f"{fan} == 1 ? floor(g.uptime / {BEAT}) : 0"}},
            "children": [
                {"type": "polygon", "class": "air", "rotate": turn, "points": [[50, 50], *arc(50, (-45, -15, 15, 45))]},
                {"type": "line", "class": "rim", "rotate": turn, "points": arc(30, (-40, -20, 0, 20, 40))},
                {"type": "line", "class": "rim", "rotate": turn, "points": arc(48, (-44, -22, 0, 22, 44))}]}


def icon(block):
    """The fan on its pad: an icon whose picture and tint the key picks."""
    fan = f"fan{block + 1}"
    return {"type": "image", "id": f"icon{block + 1}", "src": {"$": fan, "eq": 1, "then": "mdi:fan", "else": "mdi:fan-off"},
            "alt": "fan", "width": "3.6mm", "height": "3.6mm", "tint": {"$": fan, "eq": 1, "then": "heat", "else": "muted"},
            "at": at(*head(block))}


def chip(block):
    """The block's name, and the time the running fans have left while its own fan runs."""
    fan = f"fan{block + 1}"
    return {"type": "col", "id": f"chip{block + 1}", "class": ["chip", {"$": fan, "eq": 1, "then": "chip_on"}],
            "at": at(head(block)[0], BLOCK_TOP + 18),
            "children": [{"type": "label", "class": "name", "text": NAMES[block]},
                         {"type": "label", "id": f"left{block + 1}", "class": "time", "text": {"$": "run_left"},
                          "hidden": {"$": fan, "eq": 0}}]}


def frost_chip():
    return {"type": "row", "id": "frost", "class": "chip", "at": at(238, 40),
            "hidden": {"$": "frost", "eq": 0}, "when": {"round": {"hidden": True}},
            "children": [{"type": "image", "src": "mdi:snowflake", "alt": "frost", "tint": "cool", "width": "3mm", "height": "3mm"},
                         {"type": "label", "class": "time", "text": "Frost"}]}


def target(block):
    """The block is the switch: a transparent box over it, listed after the drawing, asking for the opposite."""
    return {"type": "box", "id": f"fan{block + 1}", "class": "hit", "at": at(*head(block)), "on": {"tap": "fan.toggle"}}


def build_doc():
    # a round panel draws the plan smaller, with narrower targets (the `hit` class) and no Frost chip
    plan = {"type": "box", "id": "plan", "at": [50, 50], "width": "100%", "height": "100%",
            "when": {"round": {"width": "90%", "height": "64%"}},
            "children": [land(), house(), *(throw(block) for block in range(3)), *(icon(block) for block in range(3)), frost_chip(),
                         *(chip(block) for block in range(3)), *(target(block) for block in range(3))]}
    root = {"type": "box", "width": "fill", "height": "fill", "children": [plan]}
    return _common.tidy({"lumilang": 1, "id": "orchard", "classes": dict(CLASSES), "root": root})


def state(fans=(0, 1, 0), frost=1):
    return {"fan1": fans[0], "fan2": fans[1], "fan3": fans[2], "frost": frost, "run_left": "40 min"}


SCENES = {
    "all": state(fans=(1, 1, 1)),
    "rime": state(fans=(0, 0, 0)),
    "calm": state(fans=(0, 0, 0), frost=0),
}


if __name__ == "__main__":
    sys.exit(_common.main(__file__, build_doc, state(), extra={f"orchard-{name}.state.json": value for name, value in SCENES.items()}))
