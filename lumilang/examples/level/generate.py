#!/usr/bin/env python3
"""Generate level.lumi.json - a vertical tank level: `drag.y` growing
`to-top` writes `lvl` (UI-57), and the water is a box `lvl * 1%` of the
tank's height placed on its floor with `at`, so the same key sizes and
places it.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc  # noqa: E402


def build_doc():
    return {
        "lumilang": 1,
        "id": "level",
        "root": {
            "type": "row", "width": "fill", "height": "fill", "padding": "3mm", "gap": "4mm",
            "align": "center", "justify": "center",
            "children": [
                {"type": "box", "id": "tank", "width": "16mm", "height": "fill", "padding": "1mm",
                 "style": {"background-color": "surface-2", "border-radius": "2mm"},
                 "drag": {"y": {"set": "lvl", "min": 0, "max": 100, "step": 5, "direction": "to-top"}},
                 "on": {"drag-end": "tank.level"},
                 "children": [
                     # centred halfway up its own height from the floor
                     {"type": "box", "id": "water", "width": "fill", "height": calc("lvl * 1%"),
                      "at": {"x": 50, "y": calc("100 - lvl / 2")},
                      "style": {"background-color": "water", "border-radius": "1.5mm",
                                "while": [{"state": "dragging", "background-color": "accent"}]}},
                 ]},
                {"type": "col", "gap": "1mm", "children": [
                    {"type": "label", "id": "title", "style": {"font": "label", "color": "muted"},
                     "text": "Fill to"},
                    {"type": "row", "width": "hug", "gap": "0.5mm", "align": "end", "children": [
                        {"type": "label", "id": "lvl_txt", "style": {"font": "numeral"}, "text-align": "end",
                         "text": {"$": "lvl", "min": 0, "max": 100, "step": 5}},
                        {"type": "label", "id": "unit", "style": {"font": "title", "color": "muted"}, "text": "%"},
                    ]},
                ]},
            ],
        },
    }


STATE = {"lvl": 60}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
