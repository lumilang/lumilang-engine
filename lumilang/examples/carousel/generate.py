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

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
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
        "t": "col", "id": id, "s": "card",
        "on": {"tap": {"emit": f"room.{id}"}},
        "children": [
            {"t": "label", "id": f"{id}_name", "s": "name", "text": name},
            {"t": "label", "id": f"{id}_status", "s": "status", "text": status},
        ],
    }


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "carousel",
        "styles": {
            "header": {"font": "lg", "color": "fg"},
            # w: "100%" of the row's content box, one card per screen -
            # `check_percent()` skips a scrolling container by name, so the
            # five-way overflow this implies is not a warning.
            "card": {"bg": "surface", "radius": "2mm", "pad": "3mm",
                     "w": "100%", "h": "fill",
                     "align": "center", "justify": "center", "gap": "1mm"},
            "name": {"font": "lg", "color": "fg"},
            "status": {"font": "sm", "color": "muted"},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill", "pad": "2mm", "gap": "2mm",
            "children": [
                {"t": "label", "id": "header", "s": "header", "text": "Rooms"},
                {
                    "t": "row", "id": "rooms", "w": "fill", "h": "fill",
                    "scroll": "x", "snap": "child",
                    "children": [room_card(*r) for r in ROOMS],
                },
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
