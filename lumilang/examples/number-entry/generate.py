#!/usr/bin/env python3
"""Generate number-entry.lumi.json - three number fields a wall panel types on its number pad: a
thermostat setpoint the server knows, with one place (the pad gets a point key); a timer in whole
minutes (no point, no sign); a freezer offset that may go below zero (the pad gets a sign key).
Enter reports a number inside min..max; outside it the range turns red and nothing is sent.
"""
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
from _common import main  # noqa: E402

# The labelled field is text-entry's, so the two examples keep one shape.
_spec = importlib.util.spec_from_file_location("text_entry_generate", HERE.parent / "text-entry" / "generate.py")
_text_entry = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_text_entry)


def field(id_, label, **props):
    return _text_entry.field(id_, label, kind="number", **props)


def build_doc():
    return {
        "lumilang": 1,
        "id": "number_entry",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2.5mm",
            "children": [
                {"type": "label", "style": {"font": "title"}, "text": "Kitchen"},
                field("setpoint", "Heating to (\u00b0C)", value={"$": "setpoint"}, min=5, max=30, decimals=1,
                      on={"submit": "climate.setpoint"}),
                field("timer", "Oven timer (minutes)", placeholder="0 to 240", min=0, max=240,
                      on={"submit": "oven.timer"}),
                field("offset", "Freezer offset (K)", value=0, min=-10, max=10, on={"submit": "freezer.offset"}),
            ],
        },
    }


STATE = {"setpoint": 21.5}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
