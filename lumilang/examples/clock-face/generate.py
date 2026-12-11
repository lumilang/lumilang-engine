#!/usr/bin/env python3
"""Generate clock-face.lumi.json - a classical dial with three hands.

The worked example for UI-29/UI-30/UI-32: `components.py`'s `dial()` (a
`line` node's `ticks`) and `hand()` (a `line` node's `needle`), sharing one
pivot through SPEC.md's `box` overlay. All three hands bind real state
(`h12m`/`mm_n`/`sec_n`, the same 0..720 / 0..60 / 0..60 shape
`plugin/plugins/clock-faces/classical.lumi.json` already uses for its own
hour/minute arcs); `clock-face.state.json` plus the two extra states below
let a reader set the time and see it reflected.

Also the first worked example of SPEC.md section 4's `when` breakpoints:
the dial is sized in millimetres, not `fill`/`%` - render_harness refuses
to draw `ticks`/`needle` at all unless the `line` node's own `width`/`height`
resolve to a concrete pixel or millimetre figure. NOTES.md has the
breakpoints' actual numbers.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parents[2]))
from components import dial, hand  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

# The dial's own physical diameter, base/round/wide - NOTES.md has the
# derivation (TOUCH.md rule 13's round-panel inscribed-square budget).
DIAL_MM, ROUND_MM, WIDE_MM = "30mm", "15mm", "60mm"


def _size_when():
    """A fresh `when` patch each call - a shared dict would let an edit to
    one node's `when` reach the other four through the aliased object."""
    return {"round": {"width": ROUND_MM, "height": ROUND_MM},
            "wide": {"width": WIDE_MM, "height": WIDE_MM}}


def _sized(node):
    """A dial/hand `line` node plus the same size breakpoints the
    enclosing box carries - restated on every child since a `box` has no
    layout of its own to share it."""
    node["when"] = _size_when()
    return node


def _stroke(color, base_w, round_w=None, wide_w=None):
    """An inline style's paint plus its own `stroke-width` breakpoints: line_w is a
    constant mm/px figure, not a percentage of the box the way ticks/needle
    are, so it tracks the dial's size itself - half on round, double on wide
    (bar the second hand, already at the 1px floor)."""
    when = {}
    if round_w is not None:
        when["round"] = {"stroke-width": round_w}
    if wide_w is not None:
        when["wide"] = {"stroke-width": wide_w}
    return {"stroke-color": color, "stroke-width": base_w, "when": when}


def _needle(key, max_val, length, id_, style):
    """An hour/minute/second hand: `hand()`, sized and breakpointed like
    the dial itself (`_sized()`)."""
    return _sized(dict(hand(w=DIAL_MM, h=DIAL_MM,
                             value={"$": key, "min": 0, "max": max_val},
                             length=length, id=id_), style=style))


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "clock_face",
        "root": {
            "type": "col", "width": "fill", "height": "fill",
            "align": "center", "justify": "center",
            "children": [
                {
                    "type": "box", "id": "dial_box", "width": DIAL_MM, "height": DIAL_MM,
                    "when": _size_when(),
                    "children": [
                        _sized(dict(dial(w=DIAL_MM, h=DIAL_MM, count=12, id="dial"),
                                    style=_stroke("outline", 2, round_w=1, wide_w=4))),
                        # Shorter, thicker: reads at a glance even where it
                        # overlaps the two longer, thinner hands.
                        _needle("h12m", 720, 20, "hour", _stroke("fg", 4, round_w=2, wide_w=8)),
                        _needle("mm_n", 60, 31, "minute", _stroke("fg", 2, round_w=1, wide_w=4)),
                        # Longest, thinnest, accent-coloured, reaching past
                        # the dial's tick band - recede.lumi.json's own
                        # seconds hand uses the same sizing.
                        _needle("sec_n", 60, 43, "second", _stroke("accent", 1, wide_w=2)),
                    ],
                },
            ],
        },
    }


def _reading(hour, minute, second=0):
    return {"h12m": (hour % 12) * 60 + minute, "mm_n": minute, "sec_n": second}


# 10:48:54 - an arbitrary reading that puts all three hands at visibly
# different angles.
STATE = _reading(10, 48, 54)

# Two further times, neither rendered by render.sh - generate.py --check
# still runs each through lumilangcheck.js (_common.py's `extra`), so a
# reading nobody draws cannot go stale unnoticed.
EXTRA = {
    "clock-face-noon.state.json": _reading(12, 0),
    "clock-face-quarter-past-three.state.json": _reading(3, 15),
}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, extra=EXTRA))
