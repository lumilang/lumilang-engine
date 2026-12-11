#!/usr/bin/env python3
"""apiary - a hive monitor on a 3.5" shed panel (boards/dlc35010r.yml: 480x320, 165 dpi, ESP32-S3).

Domain: hive scales and brood sensors (BroodMinder, BEEP, HiveTracks): the readings a beekeeper checks from the shed
are hive weight and its day change (nectar flow, or robbing), brood-nest temperature (34-36 C is a healthy brood),
humidity, and how long since the last inspection. The frame of comb is the picture every one of these apps uses.

What the rand() does: which cells are capped. A frame is never filled in reading order - stores are an arch of
capped honey, heavier at the top, thinning down toward the brood - so cell (row, col) is capped when
`_recipes.class_gate`'s hash clears `stores/100 * (1.4 - row * 0.05)` (the capped-fraction recipe). The capped
fraction IS the stores reading; the hash makes it a frame and not a progress bar; `hive` seeds it so each hive's
frame is its own and stays its own across rebuilds. 180 hexagons (12 x 15, each level under the 127 cap), one
polygon template placed by `at` (the cheap path: literal points, index-driven placement and class only).

Techniques: nested repeat + rand() in `class`; polygon motif; an `arc` for brood temperature banded by `bands()`;
label parts with `step`; a `+` label hidden by sign (no string function); one primary action.

Targets: Log inspection 9 mm high, full width of its column.
"""
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
import _recipes  # noqa: E402
from _surfaces import bands, group as shapes, repeat  # noqa: E402
from _scene import BUTTON_PRIMARY, label  # noqa: E402
from _values import calc, read, template  # noqa: E402

NAME = "apiary"
COLUMNS, ROWS = 12, 15
HEX = [[50, 0], [100, 25], [100, 75], [50, 100], [0, 75], [0, 25]]   # pointy-top, in % of the cell's own box


def comb():
    # x in % of the group: (cols + 0.5) cell widths across; y: (0.75 * (rows - 1) + 1) cell heights down
    x_unit = 100 / (COLUMNS + 0.5)
    y_unit = 100 / (0.75 * (ROWS - 1) + 1)
    cell = {"type": "polygon", "points": HEX, "width": calc(f"{x_unit * 0.92:.2f} * 1%"), "height": calc(f"{y_unit * 0.92:.2f} * 1%"),
            "class": _recipes.class_gate("hive * 7919", "stores / 100 * (1.4 - row * 0.05)", "cell_capped", "cell_open"),
            "at": {"x": calc(f"(i + 0.5 + wrap(row, 2) * 0.5) * {x_unit:.4f}"),
                   "y": calc(f"(0.5 + 0.75 * row) * {y_unit:.4f}")}}
    return shapes([repeat(ROWS, [repeat(COLUMNS, [cell])], "row")])


def frame():
    return {"type": "box", "class": "frame", "width": "54%", "height": "fill", "padding": "2mm", "children": [comb()]}


def readings():
    delta = {"type": "row", "gap": "1mm", "align": "center", "children": [
        label("today", cls="cap"),
        label(template("+", read("delta", step=0.1), " kg"), cls="cap", reserve="+0.0 kg", hidden=read("delta", lt=0)),
        label(template(read("delta", step=0.1), " kg"), cls="cap", reserve="-0.0 kg", hidden=read("delta", ge=0))]}
    brood_class = bands("brood_t", [("ring_cold", {"lt": 33}), ("ring_hot", {"gt": 36.5}), ("ring_ok", None)])
    brood = {"type": "row", "gap": "2mm", "align": "center", "children": [
        {"type": "arc", "class": brood_class, "width": "14mm", "height": "14mm", "value": {"$": "brood_t", "min": 25, "max": 40},
         "children": [label(template(read("brood_t", step=1), "°"), cls="body")]},
        {"type": "col", "gap": "0.5mm", "align": "start", "children": [
            label("brood", cls="cap"),
            label("cold", cls="body", reserve="healthy", hidden=read("brood_t", ge=33)),
            label("healthy", cls="body", reserve="healthy", hidden=calc("brood_t < 33 || brood_t > 36.5")),
            label("hot", cls="body", reserve="healthy", hidden=read("brood_t", le=36.5))]}]}
    return {"type": "col", "width": "fill", "height": "fill", "gap": "2mm", "align": "start", "justify": "space-between",
            "children": [
                {"type": "col", "gap": "0.5mm", "align": "start", "children": [
                    label(template(read("weight", step=0.1), " kg"), cls="numeral", reserve="000.0 kg"), delta]},
                brood,
                {"type": "col", "gap": "0.5mm", "align": "start", "children": [
                    label(template(read("stores", step=1), " % capped stores"), cls="cap", reserve="00 % capped stores"),
                    label(template(read("humidity", step=1), " % RH"), cls="cap", reserve="00 % RH"),
                    label(template("inspected ", read("days", step=1), " d ago"), cls="cap")]},
                {"type": "button", "id": "inspect", "text": "Log inspection", "class": "btn_primary", "width": "fill",
                 "height": "9mm", "on": {"tap": {"emit": "inspection.log"}}}]}


def document():
    classes = {
        "frame": {"background-color": "surface-2", "border-width": 1, "border-color": "outline", "border-radius": "1.5mm"},
        "cell_capped": {"fill-color": "light"},
        "cell_open": {"fill-color": "surface-1", "stroke-color": "outline", "stroke-width": 1},
        "ring_ok": {"arc-color": "ok", "track-color": "surface-3", "arc-width": "1.5mm", "arc-knob": False},
        "ring_cold": {"arc-color": "cool", "track-color": "surface-3", "arc-width": "1.5mm", "arc-knob": False},
        "ring_hot": {"arc-color": "danger", "track-color": "surface-3", "arc-width": "1.5mm", "arc-knob": False},
        "numeral": {"font": "numeral", "color": "fg"},
        "body": {"font": "body", "color": "fg"},
        "cap": {"font": "caption", "color": "muted"},
        "btn_primary": BUTTON_PRIMARY,
    }
    root = {"type": "row", "width": "fill", "height": "fill", "padding": "3mm", "gap": "3mm", "align": "start",
            "style": {"background-color": "bg"}, "children": [frame(), readings()]}
    return _common.tidy({"lumilang": 1, "id": NAME,
            "_design": {"backdrop": "none", "why": "a compact landscape panel with the comb as its one picture; the frame is a "
                        "surface-2 card and the readings sit on bg", "press": "the button flips to the container colour",
                        "focal": "the weight; the comb is the stores reading drawn as a frame"},
            "classes": classes, "root": root})


def state(hive, weight, delta, brood_t, humidity, stores, days):  # namecheck: ok wire state key capped at 15 chars; brood_temperature does not fit
    return {"hive": hive, "weight": weight, "delta": delta, "brood_t": brood_t, "humidity": humidity, "stores": stores, "days": days}


STATES = {
    "summer": state(3, 42.6, 0.8, 35.2, 58, 62, 12),
    "harvest": state(3, 58.1, 1.4, 35.6, 55, 94, 3),
    "winter": state(3, 31.4, -0.3, 31.8, 71, 24, 41),
    "otherhive": state(4, 42.6, 0.8, 35.2, 58, 62, 12),
}

if __name__ == "__main__":
    sys.exit(_common.main(__file__, document, STATES["summer"],
                           extra={f"{NAME}-{name}.state.json": state for name, state in STATES.items() if name != "summer"}))
