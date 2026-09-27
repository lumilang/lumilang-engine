#!/usr/bin/env python3
"""Generate mixer.lumi.json - a mixing desk's EQ knob and channel fader.

The knob is a 300-degree `drag.angle` onto -12..+12 dB in 0.5 steps, 0 dB at
twelve o'clock, read by an indicator `line` whose `rotate` binds the value
(UI-57, UI-50). The fader is a `drag.y` onto -60..+10 dB whose cap follows
through `at` (UI-55). Both light through `states.dragging` (UI-54) and ease
a server's value through `ease` (UI-49). The LED meter beside the fader is a
simulated signal computed on the panel from `tick` and `rand`, scaled by
the fader, so it moves with no server at all.
"""
from pathlib import Path
import sys

EXAMPLES = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(EXAMPLES))
from _common import main  # noqa: E402

# Knob: clockwise from 120 to 60 degrees, so its middle, 0 dB, is 270 - twelve o'clock.
EQ_LO, EQ_HI, EQ_FROM, EQ_TO = -12, 12, 120, 60
EQ_DEG = 300 / (EQ_HI - EQ_LO)
# Fader and meter, both in dB; the meter's 14 cells are 3 dB each up to +3.
F_LO, F_HI = -60, 10
F_MARKS = (10, 0, -10, -20, -30, -40, -50, -60)
CELLS, CELL_DB, METER_FLOOR = 14, 3, -39
ZONES = (("ok", 10), ("warn", 2), ("danger", 2))

# A fader at 0 dB reaches yellow, +10 dB red: a kick every 500 ms decaying over
# it, plus noise stepping every 125 ms and interpolated between steps.
SIGNAL = ("fader - 14 + 8*pow(1 - (tick%500)/500, 2)"
          " + 6*(rand(floor(tick/125))*(1 - (tick%125)/125) + rand(floor(tick/125) + 1)*((tick%125)/125))")
LIT = f"clamp(floor(({SIGNAL} - {METER_FLOOR}) / {CELL_DB}), 0, {CELLS})"


CLASSES = {
    "reading": {"font": "title"},
    "unit": {"color": "muted", "font": "label"},
    "legend": {"font": "caption", "color": "muted"},
    "grip": {"stroke_color": "outline", "stroke_width": 1},
    "cell": {"width": "2.2mm", "height": "1.2mm", "border_radius": "0.3mm"},
    "cap": {"background_color": "surface_3", "gradient_to": "surface_1", "gradient_direction": "to_bottom",
            "border_width": 1, "border_color": "outline", "states": {"dragging": {"border_color": "accent"}}},
}


CENTRE = [50, 50]


def polar(r, a):
    return {"radius": r, "angle": a}


def full(node):
    """A shape drawn over the whole knob, sharing its centre."""
    return {"width": "100%", "height": "100%", "at": CENTRE, **node}


def readout(key):
    return {"type": "row", "gap": "0.5mm", "align": "end", "children": [
        {"type": "label", "id": f"{key}_txt", "class": "reading", "text": {"$": key}},
        {"type": "label", "class": "unit", "text": "dB"}]}


def channel(key, control, legend):
    """A control with its reading above it, clear of the finger, and its legend below."""
    parts = [readout(key), control, {"type": "label", "class": "legend", "text": legend}]
    return dict(type="col", gap="1mm", align="center", children=parts)


def knob():
    return channel("gain", {"type": "box", "id": "eq_low", "width": "25mm", "height": "25mm", "padding": 0,
         "drag": {"angle": {"set": "gain", "min": EQ_LO, "max": EQ_HI, "step": 0.5,
                            "min_angle": EQ_FROM, "max_angle": EQ_TO}},
         "on": {"drag_end": "eq.low"},
         "children": [
             full({"type": "line", "id": "minor", "style": {"stroke_color": "muted", "stroke_width": 1},
                   "ticks": {"count": 13, "from": EQ_FROM, "to": EQ_TO, "inner": 40, "outer": 44}}),
             full({"type": "line", "id": "major", "style": {"stroke_color": "fg", "stroke_width": 2},
                   "ticks": {"count": 5, "from": EQ_FROM, "to": EQ_TO, "inner": 38, "outer": 45}}),
             # the centre detent: a notch outside the scale at 0 dB
             full({"type": "polygon", "id": "detent", "style": {"fill_color": "fg"},
                   "points": [polar(50, 265), polar(50, 275), polar(46, 270)]}),
             {"type": "box", "id": "skirt", "width": "16mm", "height": "16mm", "at": CENTRE,
              "style": {"background_color": "surface_2", "border_radius": "8mm", "border_width": 1,
                        "border_color": "outline", "states": {"dragging": {"border_color": "accent"}}}},
             {"type": "box", "id": "cap", "class": "cap", "width": "12.5mm", "height": "12.5mm", "at": CENTRE,
              "style": {"border_radius": "6.25mm"}},
             full({"type": "line", "id": "pointer", "style": {"stroke_color": "fg", "stroke_width": "0.7mm"},
                   "points": [polar(8, 270), polar(30, 270)],
                   "rotate": {"expr": f"gain * {EQ_DEG:g}", "ease": {}}}),
         ]}, "LOW")


def cell_y(base):
    return {"expr": f"100 - ({base} + i + 0.5) * 100 / {CELLS}"}


def meter():
    """Lit cells, a mask over the ones above the level, then every cell dimmed in its zone's colour."""
    def cells(ident, style):
        out, base = [], 0
        for zone, n in ZONES:
            cell = {"type": "box", "id": f"{ident}_{zone}", "class": "cell", "at": {"x": 94, "y": cell_y(base)},
                    "style": {"background_color": zone, **style}}
            out.append({"type": "repeat", "count": n, "children": [cell]})
            base += n
        return out
    mask = {"type": "line", "id": "vu_mask", "width": "3mm", "height": "100%", "at": [94, 50],
            "style": {"stroke_color": "bg", "stroke_width": "3mm"},
            "points": [[50, 0], {"x": 50, "y": {"expr": f"100 - {LIT} * 100 / {CELLS}"}}]}
    return cells("lit", {}) + [mask] + cells("led", {"background_opacity": 25})


def grip(y):
    return {"type": "line", "class": "grip", "width": "100%", "height": "100%", "at": CENTRE,
            "points": [[15, y], [85, y]]}


def fader():
    kids = [{"type": "scale", "id": "f_scale", "width": "3mm", "height": "100%", "at": [30, 50],
             "style": {"scale_color": "muted", "scale_width": 1, "scale_tick_length": "1.5mm"},
             "scale_mode": "vertical_left", "scale_labels": False, "min": F_LO, "max": F_HI,
             "scale_ticks": 15, "scale_major_every": 2}]
    kids += [{"type": "label", "class": "legend", "text": f"+{m}" if m > 0 else str(m),
              "at": {"x": 8, "y": {"expr": f"{F_HI - m} * 100 / {F_HI - F_LO}"}}} for m in F_MARKS]
    kids.append({"type": "box", "id": "slot", "width": "1.6mm", "height": "100%", "at": [58, 50],
                 "style": {"background_color": "bg", "border_radius": "0.8mm", "border_width": 1,
                           "border_color": "outline"}})
    kids += meter()
    index = {"type": "line", "id": "index", "width": "100%", "height": "100%", "at": CENTRE,
             "style": {"stroke_color": "fg", "stroke_width": 2}, "points": [[5, 50], [95, 50]]}
    kids.append({"type": "box", "id": "f_cap", "class": "cap", "width": "7.5mm", "height": "6mm", "padding": 0,
                 "at": {"x": 58, "y": {"expr": f"({F_HI} - fader) * 100 / {F_HI - F_LO}", "ease": {}}},
                 "style": {"border_radius": "1mm"},
                 "children": [grip(22), index, grip(78)]})
    # padding: half the cap, so its centre reaches +10 and -60 without leaving the glass
    return channel("fader", {
        "type": "box", "id": "ch1", "width": "24mm", "height": "27mm", "padding": "3mm",
        "drag": {"y": {"set": "fader", "min": F_LO, "max": F_HI, "step": 0.5, "direction": "to_top"}},
        "on": {"drag_end": "fader.set"}, "children": kids}, "CH 1")




def build_doc():
    root = dict(type="row", width="fill", height="fill", padding="1.5mm", align="center",
                justify="space_between", children=[knob(), fader()])
    return dict(lumilang=1, id="mixer", classes=CLASSES, root=root)


STATE = {"gain": 3.5, "fader": 0}

if __name__ == "__main__":
    raise SystemExit(main(__file__, build_doc, STATE))
