#!/usr/bin/env python3
"""Generate knob.lumi.json - a thermostat knob: an `angle` drag over a
270-degree gesture range, 135 to 45 clockwise, mapped onto 16-30 degrees C
in 0.5 steps (UI-57). The ring is an `arc` over the same range, the dot's
`at` angle is the same mapping inverted, and the label reads the number.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

LO, HI, FROM, SWEEP = 16, 30, 135, 270


def build_doc():
    return {
        "lumilang": 1,
        "id": "knob",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "2mm", "align": "center",
            "justify": "center",
            "children": [
                {"type": "box", "id": "sp", "width": "34mm", "height": "34mm", "padding": 0,
                 "drag": {"angle": {"set": "sp", "min": LO, "max": HI, "step": 0.5,
                                    "min_angle": FROM, "max_angle": (FROM + SWEEP) % 360}},
                 "on": {"drag_end": "heat.setpoint"},
                 "children": [
                     {"type": "arc", "id": "ring", "width": "fill", "height": "fill",
                      "style": {"arc_width": "2mm", "arc_color": "heat", "track_color": "surface_3",
                                "from": FROM, "to": (FROM + SWEEP) % 360, "arc_knob": False},
                      "value": {"$": "sp", "min": LO, "max": HI}},
                     {"type": "box", "id": "dot", "width": "5mm", "height": "5mm",
                      # on the arc's centre line: 2 mm of stroke inside a 34 mm ring
                      "at": {"radius": 47, "angle": {"expr": f"{FROM} + (sp - {LO}) / {HI - LO} * {SWEEP}"}},
                      "style": {"background_color": "fg", "border_radius": "2.5mm",
                                "states": {"dragging": {"background_color": "heat"}}}},
                     {"type": "row", "id": "readout", "gap": "0.5mm", "align": "start", "at": [50, 50],
                      "children": [
                          {"type": "label", "id": "sp_txt", "style": {"font": "numeral"}, "text": {"$": "sp"}},
                          {"type": "label", "id": "unit", "style": {"font": "label", "color": "muted"}, "text": "°C"},
                      ]},
                 ]},
            ],
        },
    }


STATE = {"sp": 21.5}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
