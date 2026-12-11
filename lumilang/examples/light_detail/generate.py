#!/usr/bin/env python3
"""Generate light_detail.lumi.json - a ceiling light whose controls show only
while it is on: `drag.x` on the brightness track writes `lvl` on the panel
(UI-57), an "Off" badge shows at 0 and a detail panel (colour temperature,
scenes, the power the server reports) at 1 and above, each by its own `hidden`. A finger
taking the light to 0 and back flips both mid-drag (#1769).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, pick, read  # noqa: E402

CT = [2700, 3000, 4000, 5000]
SCENES = [("Read", "light.scene_read"), ("Relax", "light.scene_relax"), ("Night", "light.scene_night")]


def chip(k):
    return {"type": "row", "id": f"ct_{k}", "width": "fill", "height": "8mm", "justify": "center", "align": "center",
            "on": {"tap": f"light.ct_{k}"},
            "class": ["chip", pick(read("ct", eq=k), "chip_on")],
            "children": [{"type": "label", "text": f"{k} K", "style": {"font": "caption"}}]}


def scene(name, verb):
    return {"type": "row", "id": f"scene_{name.lower()}", "width": "fill", "height": "8mm", "justify": "center",
            "align": "center", "class": "chip",
            "on": {"tap": verb},
            "children": [{"type": "label", "text": name}]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "light_detail",
        "classes": {
            "chip": {"background-color": "surface-2", "border-radius": "2mm",
                     "while": [{"state": "pressed", "background-color": "surface-3"}]},
            "chip_on": {"background-color": "accent", "color": "on-accent"},
        },
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2mm",
            "children": [
                {"type": "row", "width": "fill", "children": [
                    {"type": "label", "id": "title", "style": {"font": "title"}, "text": "Ceiling light"},
                    {"type": "spacer"},
                    {"type": "label", "id": "lvl_txt", "style": {"font": "title", "color": "accent"},
                     "text-align": "end", "text": {"$": "lvl", "min": 0, "max": 100, "step": 1}},
                ]},
                {"type": "box", "id": "lvl", "width": "fill", "height": "9mm", "padding": "3.5mm",
                 "drag": {"x": {"set": "lvl", "min": 0, "max": 100, "step": 1}},
                 "on": {"drag-end": "light.brightness"},
                 "children": [
                     {"type": "box", "id": "rail", "width": "fill", "height": "fill",
                      "style": {"background-color": "surface-3", "border-radius": "1mm"}},
                     {"type": "box", "id": "fill", "height": "fill", "width": calc("lvl * 1%"),
                      "style": {"background-color": "accent", "border-radius": "1mm"}},
                     {"type": "box", "id": "thumb", "width": "7mm", "height": "7mm",
                      "at": {"x": calc("lvl"), "y": 50},
                      "style": {"background-color": "fg", "border-radius": "3.5mm"}},
                 ]},
                # at 0 the light is off: a badge says so and the controls go
                {"type": "row", "id": "off", "width": "fill", "gap": "2mm", "hidden": calc("lvl > 0"), "children": [
                    {"type": "box", "padding": "1.5mm", "style": {"background-color": "surface-3", "border-radius": "2mm"},
                     "children": [{"type": "label", "text": "Off"}]},
                    {"type": "label", "style": {"color": "muted"}, "text": "Drag right to turn it on"},
                ]},
                {"type": "col", "id": "detail", "width": "fill", "gap": "2mm", "hidden": calc("lvl < 1"), "children": [
                    {"type": "row", "width": "fill", "gap": "1.5mm", "children": [chip(k) for k in CT]},
                    {"type": "row", "width": "fill", "gap": "1.5mm", "children": [scene(n, v) for n, v in SCENES]},
                    {"type": "row", "width": "fill", "children": [
                        {"type": "label", "style": {"color": "muted"}, "text": "Drawing"},
                        {"type": "spacer"},
                        {"type": "label", "text": read("w")},
                        {"type": "label", "style": {"color": "muted"}, "text": " W"},
                    ]},
                ]},
            ],
        },
    }


STATE = {"lvl": 8, "ct": 3000, "w": 0.7}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
