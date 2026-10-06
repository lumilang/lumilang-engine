#!/usr/bin/env python3
"""Generate instrument_attitude.lumi.json - an attitude indicator for a
caravan or boat: sky and ground split by a horizon that pitch moves and roll
turns, a pitch ladder, a roll scale with its pointer, a fixed aircraft symbol,
and the levelling readout beside it.

The dial is one `shapes` group. Every point is in units of the box's shorter
side (`min(vh,vw)`) so the dial stays round in any box. Nothing clips a shape
to a circle, so the ground is a large rectangle turned by `rotate` and four
corner masks in the page colour cover what lies outside the dial - drawn after
the horizon, ladder and pointer, before the bezel.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402
from _instrument import ATTITUDE_CLASSES, attitude_children, inline_single_use  # noqa: E402

R = 45            # the dial's radius, in units of the box's shorter side
P = 1.5           # pitch: units per degree, so the dial shows +-30 degrees


def build_doc():
    dial = {"type": "shapes", "id": "dial", "width": "fill", "height": "fill",
            "binding": {"pitch": {"$": "pitch", "ease": "follow"}, "roll": {"$": "roll", "ease": "follow"}},
            "children": attitude_children(R, P, hide_far_rungs=True)}

    def reading(label, key):
        return {"type": "col", "gap": "0.5mm", "align": "start", "children": [
            {"type": "label", "class": "cap", "text": label},
            {"type": "label", "style": {"font": "title"}, "text": {"$": key}}]}

    advice = {"type": "repeat", "count": 2, "binding": {"line": {"$": "lift_txt"}}, "children": [
        {"type": "label", "style": {"font": "body"}, "width": "fill", "text_overflow": "wrap", "text": {"$": "line"}}]}
    side = {"type": "col", "id": "side", "width": "36%", "height": "fill", "gap": "2mm", "padding": "3mm",
            "align": "start", "justify": "center",
            "when": {"portrait": {"width": "fill", "height": "hug"}, "round": {"hidden": True}},
            "children": [{"type": "label", "style": {"font": "title"}, "text": {"$": "title"}},
                         {"type": "row", "gap": "4mm", "children": [reading("Pitch", "pitch_txt"),
                                                                     reading("Roll", "roll_txt")]},
                         {"type": "label", "class": "cap", "text": "To level"}, advice]}
    overlay = {"type": "label", "id": "overlay", "class": "cap", "text": {"$": "summary_txt"}, "at": [50, 72],
               "hidden": True, "when": {"round": {"hidden": False}}}
    return inline_single_use({
        "lumilang": 1,
        "id": "instrument_attitude",
        "classes": {
            **ATTITUDE_CLASSES,
            "cap": {"font": "caption", "color": "muted"},
        },
        "root": {"type": "row", "width": "fill", "height": "fill", "gap": 0,
                 "when": {"portrait": {"type": "col"}},
                 "children": [{"type": "box", "width": "fill", "height": "fill", "children": [dial, overlay]}, side]},
    })


# A caravan on a pitch with a cross-fall: nose up 2.4 degrees, leaning 3.1 degrees to the left. The lift
# advice is what an RV-levelling integration computes from the axle track and the hitch distance.
STATE = {"title": "Caravan", "pitch": 2.4, "roll": -3.1, "pitch_txt": "+2.4°", "roll_txt": "-3.1°",
         "lift_txt": ["Raise the left wheel 11.8 cm", "Lower the jockey wheel 17.2 cm"],
         "summary_txt": "Raise left 11.8 cm"}
# One chock under the left wheel later.
CHOCKED = dict(STATE, roll=-0.4, roll_txt="-0.4°",
               lift_txt=["Left wheel within 1.5 cm", "Lower the jockey wheel 17.2 cm"],
               summary_txt="Lower jockey 17.2 cm")
# A boat heeling under sail, the same dial driven by an IMU.
HEEL = {"title": "Heel", "pitch": -1.5, "roll": 18, "pitch_txt": "-1.5°", "roll_txt": "+18°",
        "lift_txt": ["Heeling to starboard", "Pitching 1.5° down"], "summary_txt": "18° starboard"}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE,
                  extra={"instrument_attitude-chocked.state.json": CHOCKED,
                         "instrument_attitude-heel.state.json": HEEL}))
