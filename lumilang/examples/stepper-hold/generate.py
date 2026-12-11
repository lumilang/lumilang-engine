#!/usr/bin/env python3
"""Generate stepper-hold.lumi.json - a heating setpoint stepped by two big keys: a tap steps half a degree,
a hold runs (`on.repeat`, every 200 ms, at most 50 steps a hold), the value clamped to 5..30 by the `set`.
The steps stay on the panel; the Set key reports the number once.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, read  # noqa: E402

STEP = 0.5


def key(id_, text, delta):
    step = {"set": {"t": calc(f"clamp(t + {delta}, 5, 30)")}}
    return {"type": "button", "id": id_, "text": text, "width": "16mm", "height": "16mm",
            "style": {"font": "display", "background-color": "surface-2", "border-radius": "3mm"},
            "while": [{"state": "pressed", "background-color": "accent"}], "on": {"tap": step, "repeat": step}}


def build_doc():
    return {
        "lumilang": 1,
        "id": "stepper_hold",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "4mm", "align": "center",
            "children": [
                {"type": "label", "style": {"font": "title"}, "text": "Living room"},
                {"type": "row", "gap": "3mm", "align": "center", "justify": "center", "children": [
                    key("down", "-", -STEP),
                    {"type": "label", "id": "value", "width": "24mm", "style": {"font": "display", "text-align": "center"},
                     "text": read("t")},
                    key("up", "+", STEP),
                ]},
                {"type": "label", "style": {"color": "muted"}, "text": "Hold a key to run"},
                {"type": "button", "id": "apply", "text": "Set", "width": "40mm", "height": "12mm",
                 "style": {"background-color": "accent", "color": "on-accent", "border-radius": "3mm"},
                 "on": {"tap": {"set": {"t": calc("t")}, "emit": "climate.setpoint"}}},   # reports t once
            ],
        },
    }


STATE = {"t": 21}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
