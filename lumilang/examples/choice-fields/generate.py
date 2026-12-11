#!/usr/bin/env python3
"""Generate choice-fields.lumi.json - a climate panel's two choices: the mode as a `select` (a list
the field opens, the chosen one lit) and the fan as a `segmented` row picked in place, the heating days as a `multiselect` ticked in a list and sent on OK. Each reports
the option's value as text; the labels are the panel's words, the values the server's.
"""
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
from _common import example_module, main  # noqa: E402

_text_entry = example_module("text-entry")   # the labelled field is text-entry's: one shape

MODES = [{"value": "off", "label": "Off"}, {"value": "heat", "label": "Heat"}, {"value": "cool", "label": "Cool"},
         {"value": "heat_cool", "label": "Auto"}, {"value": "dry", "label": "Dry"}, {"value": "fan_only", "label": "Fan"}]
FAN = [{"value": "low", "label": "Low"}, {"value": "medium", "label": "Mid"}, {"value": "high", "label": "High"},
       {"value": "auto", "label": "Auto"}]

DAYS = [{"value": day.lower(), "label": day} for day in ("Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun")]


def build_doc():
    return {
        "lumilang": 1,
        "id": "choice_fields",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2.5mm",
            "children": [
                {"type": "label", "style": {"font": "title"}, "text": "Bedroom climate"},
                _text_entry.field("mode", "Mode", kind="select", options=MODES, value={"$": "mode"},
                                  placeholder="Choose a mode", on={"submit": "climate.hvac_mode"}),
                _text_entry.field("fan", "Fan", kind="segmented", options=FAN, value={"$": "fan"},
                                  on={"submit": "climate.fan_mode"}),
                _text_entry.field("days", "Heats on", kind="multiselect", options=DAYS, value={"$": "days"},
                                  placeholder="No days", on={"submit": "schedule.days"}),
            ],
        },
    }


STATE = {"mode": "heat", "fan": "auto", "days": "mon,tue,wed,thu,fri"}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
