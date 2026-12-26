#!/usr/bin/env python3
"""Generate arc-native-vs-repeat.lumi.json - one value turned on an `arc`
beside the same value drawn as the round cookbook's recipe 3: a `shapes`
group of 51 hatch polygons under a `drag` box (UI-124, DEC-204).

Both read and write `v`; the arc reports a turn through `on.change`, the
repeat through its drag box's `on.drag-end`. The repeat is the recipe's
2.7-degree pitch over 270 degrees, so it moves in steps of 2.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, pick  # noqa: E402

DIAL = "24mm"   # millimetres, so both dials are the same size on every board
HATCH = [[49.4, 7.6], [50.2, 7.6], [50.9, 12.6], [50.1, 12.6]]   # recipe 3's polygon, percent of the group


def native():
    """The value as an arc: one widget, drawn by the device."""
    return {"type": "arc", "id": "native", "width": DIAL, "height": DIAL,
            "value": {"$": "v", "min": 0, "max": 100}, "on": {"change": "demo.native"}}


def repeat():
    """The value as 51 polygons and a drag box; a hatch past the value takes the track's colour."""
    hatch = {"type": "polygon", "points": HATCH,
             "class": ["lit", pick(calc("(k*13+i)*2>v"), "dim")],
             "rotate": calc("225+(k*13+i)*5.4"),   # 0 is twelve o'clock here, so 225 is the arc's 135
             "hidden": calc("k*13+i>50")}
    return {"type": "box", "width": DIAL, "height": DIAL, "children": [
        {"type": "shapes", "id": "repeat", "width": "100%", "height": "100%", "at": [50, 50], "children": [
            {"type": "repeat", "count": 4, "as": "k", "children": [{"type": "repeat", "count": 13, "children": [hatch]}]}]},
        {"type": "box", "id": "turn", "width": "100%", "height": "100%", "at": [50, 50],
         "drag": {"angle": {"set": "v", "min": 0, "max": 100, "gesture": "circle", "min-angle": 135, "max-angle": 45}},
         "on": {"drag-end": "demo.repeat"}}]}


def column(child, caption):
    return {"type": "col", "align": "center", "gap": "1mm", "children": [
        child, {"type": "label", "class": "caption", "text": caption}]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "arc_native_vs_repeat",
        "classes": {"lit": {"fill-color": "accent"}, "dim": {"fill-color": "surface-3"},
                    "caption": {"font": "caption", "color": "muted"}},
        "root": {"type": "col", "width": "fill", "height": "fill", "align": "center", "justify": "center", "children": [
            {"type": "row", "justify": "center", "gap": "3mm", "children": [column(native(), "Arc"), column(repeat(), "51 polygons")]}]},
    }


STATE = {"v": 62}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
