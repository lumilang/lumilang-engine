#!/usr/bin/env python3
"""Generate clock-face.lumi.json - a classical dial with two hands.

The worked example for UI-32: `components.py`'s `dial()` and `hand()`, the
hand nudging nearby tick marks inward as it sweeps past them. The one hand
this started with (`value: 48` literal) could not show a time - it swept a
number, not a clock. Both hands now bind real state (`h12m`/`mm_n`, the same
0..720 / 0..60 shape `plugin/plugins/clock-faces/classical.lumi.json`
already uses for its own hour/minute arcs), and `clock-face.state.json` plus
the two extra states below (`generate.py --check` validates all three
through lumilangcheck.py) let a reader set the time and see it reflected.

No third (seconds) hand: see NOTES.md.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from components import dial, hand  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

SIZE = 200

# Both hands nudge the same dial the same way; only their own value, length
# and style differ.
NUDGE = {"nudge_ticks": "dial", "nudge_within": 15, "nudge_shift": 35}


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "clock_face",
        "styles": {
            "dial_style": {"line_color": "outline", "line_w": 2},
            "hour_style": {"line_color": "fg", "line_w": 4},
            "minute_style": {"line_color": "fg", "line_w": 2},
        },
        "root": {
            "t": "box", "w": SIZE, "h": SIZE,
            "children": [
                dial(w=SIZE, h=SIZE, count=12, id="dial", style="dial_style"),
                # Shorter and thicker: the hour hand reads at a glance even
                # where it overlaps the longer, thinner minute hand.
                hand(w=SIZE, h=SIZE, value={"$": "h12m", "min": 0, "max": 720},
                     length=40, id="hour", style="hour_style", **NUDGE),
                hand(w=SIZE, h=SIZE, value={"$": "mm_n", "min": 0, "max": 60},
                     length=62, id="minute", style="minute_style", **NUDGE),
            ],
        },
    }


def _reading(hour, minute):
    return {"h12m": (hour % 12) * 60 + minute, "mm_n": minute}


# 10:48 - both hands land close enough to a different tick each (the hour
# hand near the 8-mark, the minute hand near the 7-mark) to keep the
# proximity effect on the committed picture, the way the single-hand
# version's own value=48 did.
STATE = _reading(10, 48)

# Two further times, neither rendered by render.sh - `generate.py --check`
# still runs each through lumilangcheck.py (_common.py's `extra`: a name ending
# `.state.json` gets the same refusal-gate check the canonical state does),
# so a reading nobody draws cannot go stale unnoticed.
# lumilang/render_harness/build/render_harness --doc clock-face.lumi.json
# --state clock-face-noon.state.json --size 200x200 --dpi 150 --out
# noon.png    renders either by hand - render_harness is the compiled
# binary itself, not a Python script.
EXTRA = {
    "clock-face-noon.state.json": _reading(12, 0),
    "clock-face-quarter-past-three.state.json": _reading(3, 15),
}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, extra=EXTRA))
