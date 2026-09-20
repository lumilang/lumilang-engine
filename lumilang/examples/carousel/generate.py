#!/usr/bin/env python3
"""Generate carousel.lumi.json - a room picker, one card per swipe.

`"snap": "child"` (SPEC.md section 3: "aligns the child nearest the
container's start to it when the finger lifts, immediately") has had no real
caller before this - only `lumilang/fixtures/each.lumi.json` and
`each_paged.lumi.json` set it, on an `each`-bound list that scrolls
*vertically*. This is the property's first worked example, and the shape
`each` doesn't cover: a small, fixed, hand-authored set of cards scrolling
*horizontally*, one full-width card per swipe, no `each` in sight.

Real content, not lorem: a wall panel's room picker, the same `rooms`
concept `each.lumi.json`'s own fixture already names, sized so a swipe
never leaves a card half-shown. Tapping one emits `room.<id>`, the same
`on.tap`/`emit` shape `each.lumi.json`'s row buttons use.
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
            # `w: "100%"` is the container's whole content box, one card
            # per screen on purpose: `check_percent()` (lumilangcheck.py) skips
            # a scrolling container by name, so five 100%-wide siblings
            # overflowing the row (SPEC.md "Percent is of the content box")
            # is exactly the shape a snap carousel wants, not a warning.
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
