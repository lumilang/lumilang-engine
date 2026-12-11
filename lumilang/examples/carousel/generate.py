#!/usr/bin/env python3
"""Generate carousel.lumi.json - a room picker, one card per swipe.

First real caller of `"snap": "child"` (SPEC.md section 3) on a
hand-authored, horizontally-scrolling card row - the two existing callers
(`lumilang/fixtures/each.lumi.json`, `each_paged.lumi.json`) both scroll an
`each`-bound list vertically instead. Tapping a card emits `room.<id>`, the
same `on.tap`/`emit` shape those fixtures' row buttons use.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

# name, one-line status - plausible readings for a small home, not lorem.
ROOMS = [
    ("living", "Living Room", "72°F · 3 lights on"),
    ("kitchen", "Kitchen", "68°F · 1 light on"),
    ("bedroom", "Bedroom", "70°F · Lights off"),
    ("office", "Office", "71°F · 2 lights on"),
    ("garage", "Garage", "65°F · Door closed"),
]


def room_card(id, name, status):
    return {
        "type": "col", "id": id, "class": "card",
        "on": {"tap": {"emit": f"room.{id}"}},
        "children": [
            {"type": "label", "id": f"{id}_name", "class": "name", "text": name},
            {"type": "label", "id": f"{id}_status", "class": "status", "text": status},
        ],
    }


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "carousel",
        "classes": {
            # w: "100%" of the row's content box, one card per screen -
            # `check_percent()` skips a scrolling container by name, so the
            # five-way overflow this implies is not a warning.
            "card": {"background-color": "surface-1", "border-radius": "2mm", "padding": "3mm",
                     "width": "100%", "height": "fill",
                     "align": "center", "justify": "center", "gap": "1mm",
                     # a tap acknowledged as the finger lands, the only feedback on e-paper (TOUCH.md 6)
                     "while": [{"state": "pressed", "background-color": "surface-2"}]},
            "name": {"font": "title", "color": "fg"},
            "status": {"font": "label", "color": "muted"},
        },
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "2mm", "gap": "2mm",
            "children": [
                {"type": "label", "id": "header", "style": {"font": "title", "color": "fg"},
                 "text": "Rooms"},
                {
                    "type": "row", "id": "rooms", "width": "fill", "height": "fill",
                    "scroll": "x", "scroll-snap": "child",
                    "children": [room_card(*r) for r in ROOMS],
                },
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
