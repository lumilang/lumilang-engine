#!/usr/bin/env python3
"""Generate bind.lumi.json - a thermostat setpoint on one local key: a slider and
an arc `bind` `sp`, so either moves the other, the bar and the readout in the
frame the finger moved, in steps of 0.5, with nothing reported (UI-57).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402


def build_doc():
    return {
        "lumilang": 1,
        "id": "bind",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2mm",
            "align": "center", "justify": "center",
            "children": [
                {"type": "label", "id": "reading", "width": "20mm", "style": {"font": "title"}, "text": "{fixed(sp, 1)}"},
                {"type": "arc", "id": "ring", "width": "18mm", "height": "18mm", "bind": {"$": "sp", "min": 16, "max": 30, "step": 0.5}},
                {"type": "slider", "id": "track", "width": "fill", "bind": {"$": "sp", "min": 16, "max": 30, "step": 0.5}},
                {"type": "bar", "id": "level", "width": "fill", "value": {"$": "sp", "min": 16, "max": 30}},
            ],
        },
    }


STATE = {"sp": 21.5}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
