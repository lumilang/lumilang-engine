#!/usr/bin/env python3
"""Generate clock-face.lumi.json - a classical dial with three hands.

The worked example for UI-29/UI-30/UI-32: `components.py`'s `dial()` (a
`line` node's `ticks`) and `hand()` (a `line` node's `needle`), sharing one
pivot through SPEC.md's `box` overlay. The one hand this started with
(`value: 48` literal) could not show a time - it swept a number, not a
clock. All three hands now bind real state (`h12m`/`mm_n`/`sec_n`, the same
0..720 / 0..60 / 0..60 shape `plugin/plugins/clock-faces/classical.lumi.json`
already uses for its own hour/minute arcs), and `clock-face.state.json` plus
the two extra states below (`generate.py --check` validates all three
through lumilangcheck.py) let a reader set the time and see it reflected.

`needle.nudge` (a nearby tick shifting inward as a hand swept past it) was
part of this document until it was removed, having proved out on only this
document and `recede.lumi.json` - not a second, independently-motivated
caller (lumilang/CLAUDE.md's `poc_` note).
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
            "hour_style": {"line_color": "fg", "line_w": 4},
            "minute_style": {"line_color": "fg", "line_w": 2},
            "second_style": {"line_color": "accent", "line_w": 1},
        },
        "root": {
            "t": "box", "w": SIZE, "h": SIZE,
            "children": [
                dial(w=SIZE, h=SIZE, count=12, id="dial", style="dial_style"),
                # Shorter and thicker: the hour hand reads at a glance even
                # where it overlaps the two longer, thinner hands.
                hand(w=SIZE, h=SIZE, value={"$": "h12m", "min": 0, "max": 720},
                     length=40, id="hour", style="hour_style"),
                hand(w=SIZE, h=SIZE, value={"$": "mm_n", "min": 0, "max": 60},
                     length=62, id="minute", style="minute_style"),
                # Longest, thinnest, accent-coloured: the sizing
                # `recede.lumi.json`'s own seconds hand already uses
                # (NOTES.md). Reaches past the dial's tick band on purpose.
                hand(w=SIZE, h=SIZE, value={"$": "sec_n", "min": 0, "max": 60},
                     length=86, id="second", style="second_style"),
            ],
        },
    }


def _reading(hour, minute, second=0):
    return {"h12m": (hour % 12) * 60 + minute, "mm_n": minute, "sec_n": second}


# 10:48:54 - an arbitrary reading that puts all three hands at visibly
# different angles, kept unchanged from before `nudge` was removed.
STATE = _reading(10, 48, 54)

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
