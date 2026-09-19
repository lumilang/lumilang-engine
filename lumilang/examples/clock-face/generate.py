#!/usr/bin/env python3
"""Generate clock-face.lumi.json - a classical dial and one hand.

The worked example for UI-32: `components.py`'s `dial()` and `hand()`, the
hand nudging nearby tick marks inward as it sweeps past them. `value` is 48
rather than a round number so the hand lands 82 degrees - close enough to
the 90-degree mark to nudge it, far enough from the 60 not to - which puts
a single frame's nudge on exactly one tick. `length` 55 stays clear of the
dial's `inner` 70 so the hand's stroke never overlaps a tick's own pixels.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from components import dial, hand  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

SIZE = 200


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "clock_face",
        "styles": {
            "dial_style": {"line_color": "outline", "line_w": 2},
            "hand_style": {"line_color": "fg", "line_w": 3},
        },
        "root": {
            "t": "box", "w": SIZE, "h": SIZE,
            "children": [
                dial(w=SIZE, h=SIZE, count=12, id="dial", style="dial_style"),
                hand(w=SIZE, h=SIZE, value=48, length=55, id="hand",
                     style="hand_style", nudge_ticks="dial",
                     nudge_within=15, nudge_shift=35),
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
