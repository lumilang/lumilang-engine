#!/usr/bin/env python3
"""Generate text-list.lumi.json - a text joined from parts (UI-132).

A dishwasher's start time is dragged along a lane; the label above it reads `07:45` from the minutes the finger
writes, on every move, with no string from the server. Beside it: a count (`2 of 4 home`), a count with a unit,
and a decimal at a stated precision (`step`), all one label each.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, read, template  # noqa: E402

# Minutes since midnight: the finger writes `start` in quarter hours.
CLOCK = template(calc("floor(start / 60)", digits=2), ":", calc("wrap(start, 60)", digits=2))

CLASSES = {
    "muted": {"font": "label", "color": "muted"},
}


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "text_list",
        "classes": CLASSES,
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "5mm", "gap": "1.5mm", "align": "center", "justify": "center",
            "children": [
                {"type": "label", "id": "home", "class": "muted", "reserve": "00 of 00 home",
                 "text": template(read("home"), " of ", read("people"), " home")},
                {"type": "label", "id": "start", "style": {"font": "numeral"}, "reserve": "00:00", "text": CLOCK},
                {"type": "box", "id": "lane", "style": {"background-color": "surface-2", "border-radius": "2mm"}, "width": "fill", "max-width": "70mm", "height": "9mm",
                 "padding": "3mm",
                 "drag": {"x": {"set": "start", "min": 0, "max": 1425, "step": 15}},
                 "on": {"drag-end": "start.set"},
                 "children": [{"type": "box", "id": "knob", "style": {"background-color": "accent", "border-radius": "2mm", "while": [{"state": "dragging", "background-color": "accent-container"}]}, "width": "3mm", "height": "6mm",
                               "at": {"x": calc("start / 14.25"), "y": 50}}]},
                {"type": "col", "id": "readings", "gap": "0.5mm", "align": "center",
                 "children": [
                     {"type": "label", "id": "left", "class": "muted", "reserve": "00 min left", "text": template(read("left"), " min left")},
                     {"type": "label", "id": "energy", "class": "muted", "reserve": "0.00 kWh", "text": template(read("energy", step=0.01), " kWh")},
                     {"type": "label", "id": "temp", "class": "muted", "text": template(read("temp", step=0.1), " °C")},
                 ]},
            ],
        },
    }


STATE = {"home": 2, "people": 4, "start": 465, "left": 38, "energy": 1.2, "temp": 21.5}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
