#!/usr/bin/env python3
"""Generate thermostat.lumi.json - a thermostat: an `angle` drag over a
270-degree gesture range, 135 to 45 clockwise, mapped onto 16-30 degrees C
in 0.5 steps, and + and - keys that step it by 0.5 (UI-57). The ring is an
`arc` over the same range, the dot's `at` angle is the same mapping
inverted, and the label reads the number.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

LO, HI, STEP, FROM, SWEEP = 16, 30, 0.5, 135, 270
VERB = "heat.setpoint"


def key(node_id, text, delta):
    # icon glyphs: Phosphor `plus` and `minus`; `set` steps the value on the device in the tap's frame; the `emit` beside it reports it as drag_end does
    return {"type": "row", "id": node_id, "class": "step",
            "on": {"tap": {"set": {"sp": {"expr": f"clamp(sp {delta}, {LO}, {HI})"}}, "emit": VERB}},
            "children": [{"type": "label", "class": "glyph", "text": text}]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "thermostat",
        "classes": {"step": {"width": "10mm", "height": "10mm", "align": "center", "justify": "center",
                             "background_color": "surface_2", "color": "fg", "border_radius": "5mm",
                             "while": [{"state": "pressed", "background_color": "surface_3"}]},
                    "glyph": {"font": "icon"}},
        "root": {
            "type": "row", "width": "fill", "height": "fill", "padding": "2mm", "gap": "3mm", "align": "center",
            "justify": "center",
            "children": [
                {"type": "box", "id": "sp", "width": "34mm", "height": "34mm", "padding": "1.5mm",
                 # absolute: a ring this size is aimed at; its middle, where the angle is noise, holds the value
                 "drag": {"zone": {"ring": {"inner": "5mm"}},
                          "angle": {"set": "sp", "min": LO, "max": HI, "step": STEP,
                                    "min_angle": FROM, "max_angle": (FROM + SWEEP) % 360}},
                 "on": {"drag_end": VERB},
                 "children": [
                     {"type": "arc", "id": "ring", "width": "fill", "height": "fill",
                      "style": {"arc_width": "2mm", "arc_color": "heat", "track_color": "surface_3",
                                "from": FROM, "to": (FROM + SWEEP) % 360, "arc_knob": False},
                      "value": {"$": "sp", "min": LO, "max": HI}},
                     {"type": "box", "id": "dot", "width": "5mm", "height": "5mm",
                      # on the arc's centre line: 2 mm of stroke inside a 31 mm ring
                      "at": {"radius": 47, "angle": {"expr": f"{FROM} + (sp - {LO}) / {HI - LO} * {SWEEP}"}},
                      "style": {"background_color": "fg", "border_radius": "2.5mm",
                                "while": [{"state": "dragging", "background_color": "heat"}]}},
                     {"type": "row", "id": "readout", "gap": "0.5mm", "align": "start", "at": [50, 50],
                      "children": [
                          {"type": "label", "id": "sp_txt", "style": {"font": "numeral"}, "text_align": "end",
                           "text": {"$": "sp", "min": LO, "max": HI, "step": STEP}},
                          {"type": "label", "id": "unit", "style": {"font": "label", "color": "muted"}, "text": "°C"},
                      ]},
                 ]},
                {"type": "col", "id": "keys", "height": "fill", "gap": "3mm", "justify": "center",
                 "children": [key("up", "\ue3d4", f"+ {STEP}"), key("down", "\ue32a", f"- {STEP}")]},
            ],
        },
    }


STATE = {"sp": 21.5}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
