#!/usr/bin/env python3
"""Generate xy-pad.lumi.json - a camera aim pad: one `drag` with an `x`
and a `y` part writes `pan` and `tilt` together (UI-57), each over its own
range, and the puck's `at` turns them back into a position of the pad.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc  # noqa: E402


def build_doc():
    return {
        "lumilang": 1,
        "id": "xy_pad",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "2mm", "gap": "1.5mm",
            "children": [
                {"type": "row", "width": "fill", "gap": "2mm", "children": [
                    {"type": "label", "id": "title", "style": {"font": "title"}, "text": "Camera"},
                    {"type": "spacer"},
                    {"type": "label", "id": "pan_txt", "style": {"font": "label", "color": "muted"},
                     "text-align": "end", "text": {"$": "pan", "min": -90, "max": 90, "step": 1}},
                    {"type": "label", "id": "tilt_txt", "style": {"font": "label", "color": "muted"},
                     "text-align": "end", "text": {"$": "tilt", "min": -45, "max": 45, "step": 1}},
                ]},
                {"type": "box", "id": "pad", "width": "fill", "height": "fill", "padding": "4mm",
                 "style": {"background-color": "surface-2", "border-radius": "2mm"},
                 "drag": {"x": {"set": "pan", "min": -90, "max": 90, "step": 1},
                          "y": {"set": "tilt", "min": -45, "max": 45, "step": 1, "direction": "to-top"}},
                 "on": {"drag-end": "camera.aim"},
                 "children": [
                     {"type": "box", "id": "h_axis", "width": "fill", "height": 1, "at": [50, 50],
                      "style": {"background-color": "outline"}},
                     {"type": "box", "id": "v_axis", "width": 1, "height": "fill", "at": [50, 50],
                      "style": {"background-color": "outline"}},
                     # pan -90..90 onto 0..100 across, tilt 45..-45 onto 0..100 down
                     {"type": "box", "id": "puck", "width": "8mm", "height": "8mm",
                      "at": {"x": calc("(pan + 90) / 1.8"), "y": calc("(45 - tilt) / 0.9")},
                      "style": {"background-color": "accent", "border-radius": "4mm",
                                "while": [{"state": "dragging", "background-color": "fg"}]}},
                 ]},
            ],
        },
    }


STATE = {"pan": 30, "tilt": 10}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
