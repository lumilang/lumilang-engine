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
from _instrument import M, inline_single_use, polar, ring  # noqa: E402

R = 45            # the dial's radius, in units of the box's shorter side
P = 1.5           # pitch: units per degree, so the dial shows +-30 degrees
TURN = {"expr": "-roll"}   # rolling right turns the horizon anticlockwise


def at(dx, dy):
    """A point dx, dy units from the centre (dy may be an expression)."""
    return {"x": {"expr": f"50 + {dx}*{M}"}, "y": {"expr": f"50 + ({dy})*{M}"}}


def corner_mask(qx, qy):
    """The part of the box outside the dial in one quadrant: the box corner, the two edge midpoints and
    a 13-point quarter arc between them (16 points, a polygon's limit)."""
    a0 = {(1, 1): 0, (-1, 1): 90, (-1, -1): 180, (1, -1): 270}[(qx, qy)]
    corner = [50 + 50 * qx, 50 + 50 * qy]
    arc = [polar(R, a0 + k * 7.5) for k in range(13)]
    edge_a = {"x": 100 if qx > 0 else 0, "y": arc[0]["y"]} if a0 in (0, 180) else {"x": arc[0]["x"], "y": 100 if qy > 0 else 0}
    edge_b = {"x": arc[-1]["x"], "y": 100 if qy > 0 else 0} if a0 in (0, 180) else {"x": 100 if qx > 0 else 0, "y": arc[-1]["y"]}
    return {"type": "polygon", "class": "mask", "points": [corner, edge_a, *arc, edge_b]}


def build_doc():
    horizon_y = f"pitch*{P}"
    sky = {"type": "box", "class": "sky"}
    ground = {"type": "polygon", "class": "ground", "rotate": TURN,
              "points": [at(-80, horizon_y), at(80, horizon_y), at(80, 90), at(-80, 90)]}
    line = {"type": "line", "class": "horizon", "rotate": TURN, "points": [at(-80, horizon_y), at(80, horizon_y)]}
    # one line per rung: inside `points`, `i` is the point's own index, so a repeat cannot step them
    ladder = [{"type": "line", "class": "rung", "rotate": TURN, "hidden": {"expr": f"abs(pitch - {v}) > 18"},
               "points": [at(-half, f"(pitch - {v})*{P}"), at(half, f"(pitch - {v})*{P}")]}
              for v in (-20, -15, -10, -5, 5, 10, 15, 20) for half in [11 if v % 10 == 0 else 6]]
    roll_marks = [{"type": "line", "class": "mark" if a % 30 else "mark_major", "rotate": a,
                   "points": [polar(R - (5 if a % 30 == 0 else 3), -90), polar(R, -90)]}
                  for a in (-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60)]
    pointer = {"type": "polygon", "class": "pointer", "rotate": TURN,
               "points": [polar(R - 5, -90), polar(R - 9, -93.5), polar(R - 9, -86.5)]}
    plane = [{"type": "line", "class": "plane", "points": [at(-22, 0), at(-8, 0), at(-5, 3)]},
             {"type": "line", "class": "plane", "points": [at(22, 0), at(8, 0), at(5, 3)]},
             {"type": "box", "class": "dot", "width": "1.6mm", "height": "1.6mm"}]
    dial = {"type": "shapes", "id": "dial", "width": "fill", "height": "fill",
            "binding": {"pitch": {"$": "pitch", "ease": "follow"}, "roll": {"$": "roll", "ease": "follow"}},
            "children": [sky, ground, line, *ladder, pointer,
                         *[corner_mask(qx, qy) for qx, qy in ((1, 1), (-1, 1), (-1, -1), (1, -1))],
                         *ring(R, "bezel", 3), *roll_marks, *plane]}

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
            "sky": {"background_color": "#2f6fae"},
            "ground": {"fill_color": "#7a4a22"},
            "horizon": {"stroke_color": "#ffffff", "stroke_width": "0.4mm"},
            "rung": {"stroke_color": "#ffffff", "stroke_width": "0.25mm"},
            "mask": {"fill_color": "bg"},
            "bezel": {"stroke_color": "outline", "stroke_width": "0.6mm"},
            "mark": {"stroke_color": "fg", "stroke_width": "0.25mm"},
            "mark_major": {"stroke_color": "fg", "stroke_width": "0.5mm"},
            "pointer": {"fill_color": "warn"},
            "plane": {"stroke_color": "warn", "stroke_width": "0.8mm"},
            "dot": {"background_color": "warn", "border_radius": "1mm"},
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
