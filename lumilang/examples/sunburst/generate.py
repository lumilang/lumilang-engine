#!/usr/bin/env python3
"""Generate sunburst.lumi.json - the worked example for `repeat.binding`
(UI-47, POC - lumilang/CLAUDE.md's POC discipline, one caller so far):
`N_SPOKES` lines from one `repeat` template, each reading its own `value`
and `offset` out of two state arrays through the binding dict rather than
a per-instance index key, the same shared-pivot `box` overlay clock-face's
`dial()`/`hand()` already use.

The levels are a synthetic, deterministic stand-in for a real audio
analysis (an FFT band split, an envelope follower) - a few overlaid sine
terms per spoke, not a decoded signal. See NOTES.md.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

N_SPOKES = 16
DIAL_MM = "40mm"

# Spoke k's tip: centre + radius(value) at angle(poc_ri, poc_rtotal) + offset.
# poc_ri/poc_rtotal/value/offset are the repeat.binding-scoped identifiers;
# the point coordinate space is percent-of-box (0..100), the same space
# tank-fill's wave formula already uses. Measured (lumilangcheck.py's real
# node-count, panel/test/test_lumilang_expr.c's lumiexpr_compile): 16
# instructions, 4 names against the 64-instruction/8-name caps.
_X_EXPR = "50 + (10 + value * 0.35) * cos(poc_ri / poc_rtotal * 360 + offset)"
_Y_EXPR = "50 + (10 + value * 0.35) * sin(poc_ri / poc_rtotal * 360 + offset)"


def build_doc():
    return {
        "lumilang": 1,
        "id": "sunburst",
        "styles": {
            "spoke": {"line_color": "accent", "line_w": "0.8mm"},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill",
            "align": "center", "justify": "center",
            "children": [
                {
                    "t": "box", "id": "sunburst_box", "w": DIAL_MM, "h": DIAL_MM,
                    "children": [
                        {
                            "t": "line", "s": "spoke", "w": DIAL_MM, "h": DIAL_MM,
                            "points": [
                                [50, 50],
                                {"each": {"count": 1,
                                          "x": {"expr": _X_EXPR},
                                          "y": {"expr": _Y_EXPR}}},
                            ],
                            # POC only (UI-47): repeat.binding, not a
                            # per-entry index key - every key here
                            # (`value`, `offset`) is reserved-in-scope for
                            # any expr in this instance's own subtree,
                            # resolved once per instance the same way
                            # poc_ri/poc_rtotal already are.
                            "repeat": {
                                "count": N_SPOKES,
                                "binding": {
                                    "value": {"$": "levels"},
                                    "offset": {"$": "offsets"},
                                },
                            },
                        },
                    ],
                },
            ],
        },
    }


def _levels_frame(frame, n=N_SPOKES):
    """A synthetic "music level" reading per spoke - two overlaid sine
    terms at different frequencies/phases so spokes visibly react out of
    step with each other, not one smooth sweep. Not real audio analysis;
    see NOTES.md."""
    out = []
    for k in range(n):
        band = 50 + 34 * math.sin(2 * math.pi * (frame * 0.18 + k / n * 1.7))
        wobble = 12 * math.sin(2 * math.pi * (frame * 0.53 + k * 0.31))
        out.append(round(max(4.0, min(96.0, band + wobble)), 1))
    return out


def _offsets_frame(frame, n=N_SPOKES):
    """A small per-spoke angular wobble, same synthetic-not-real basis."""
    return [round(6 * math.sin(2 * math.pi * (frame * 0.11 + k / n)), 1)
            for k in range(n)]


N_FRAMES = 8
SEQUENCE = [{"levels": _levels_frame(f), "offsets": _offsets_frame(f)}
            for f in range(N_FRAMES)]
STATE = SEQUENCE[-1]


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, SEQUENCE))
