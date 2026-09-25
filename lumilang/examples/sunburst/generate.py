#!/usr/bin/env python3
"""Generate sunburst.lumi.json - sixteen instances of one `repeat`
template (UI-47), each reading its own `value` and `offset` out of two
state arrays through `repeat.binding`. Each instance is a `box` holding a
`polygon` petal and a `line` peak, both drawn once at three
o'clock and turned into place by `"rotate": {"expr": "i*360/total"}`
(UI-50), with every point polar from the box centre.

- `petal`: two corners at a fixed inner radius, two at the instance's own
  `value` past it, eased over one update interval (UI-49).
- `peak`: a short accent stroke just past the petal's tip, leaning by
  `offset` and lengthening with `value`.

The levels are a synthetic, deterministic stand-in for a real VU meter,
not a decoded signal. See NOTES.md.
"""
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

N_PETALS = 16
DIAL_MM = "40mm"
LEVEL_MAX = 15  # a petal's reach past its base, in percent of the dial

_TURN = {"expr": "i*360/total"}  # each instance's own place on the ring

# --- petal ---------------------------------------------------------------
_INNER_R = 26
_INNER_HALF_DEG = 9.5
_OUTER_HALF_DEG = 10.7  # of an 11.25-degree half-sector (360/16/2)
_OUTER_R = {"expr": "29+value"}  # `value`: this petal's eased slot of `levels`


def _petal_points():
    """Inner-left, outer-left, outer-right, inner-right: a plain quad."""
    return [{"radius": _INNER_R, "angle": -_INNER_HALF_DEG},
            {"radius": _OUTER_R, "angle": -_OUTER_HALF_DEG},
            {"radius": _OUTER_R, "angle": _OUTER_HALF_DEG},
            {"radius": _INNER_R, "angle": _INNER_HALF_DEG}]


# --- peak ----------------------------------------------------------------
# Starts at the petal's maximum reach (29+LEVEL_MAX) so it reads as a
# highlight past the tip; `offset` leans it and snaps, `value` lengthens it.
_PEAK_R0 = 29 + LEVEL_MAX


def _peak_points():
    lean = {"expr": "offset"}
    return [{"radius": _PEAK_R0, "angle": lean},
            {"radius": {"expr": f"{_PEAK_R0}+value*0.4"}, "angle": lean}]


def build_doc():
    return {
        "lumilang": 1,
        "id": "sunburst",
        "styles": {
            "petal": {"fill_color": "#a6baff", "line_color": "outline"},
            "peak": {"line_color": "#a6baff", "line_w": "0.4mm"},
            "disc": {"bg": "#3a3355", "bg_to": "#7a5fa6", "bg_axis": "v",
                     "radius": "30mm"},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill",
            "align": "center", "justify": "center",
            "children": [
                {
                    "t": "box", "id": "sunburst_box", "w": DIAL_MM, "h": DIAL_MM,
                    "children": [
                        {
                            "t": "box", "w": DIAL_MM, "h": DIAL_MM,
                            "children": [
                                {"t": "line", "s": "peak", "w": DIAL_MM, "h": DIAL_MM,
                                 "points": _peak_points(), "rotate": _TURN},
                                {"t": "polygon", "s": "petal", "w": DIAL_MM, "h": DIAL_MM,
                                 "points": _petal_points(), "rotate": _TURN},
                            ],
                            # POC only (UI-47): `value`/`offset` name this
                            # instance's slot of each array in both shapes;
                            # `value` eases over one update interval (UI-49).
                            "repeat": {
                                "count": N_PETALS,
                                "binding": {
                                    "value": {"$": "levels", "ease": "follow"},
                                    "offset": {"$": "offsets"},
                                },
                            },
                        },
                        # Drawn after the repeated instances - a later
                        # sibling paints on top, covering the petals' inner
                        # ends. `box` has no layout of its own (unlike
                        # `col`/`row`), so a smaller child sits at the
                        # box's own origin, not centred - wrapped in a
                        # `col` the same DIAL_MM size as the repeated
                        # instances (so IT overlays them the same trivial
                        # way clock-face's own same-sized `line` siblings
                        # do), whose own align/justify centres the actual,
                        # smaller disc.
                        {"t": "col", "w": DIAL_MM, "h": DIAL_MM,
                         "align": "center", "justify": "center",
                         "children": [
                             {"t": "box", "id": "disc", "s": "disc",
                              "w": "23mm", "h": "23mm"},
                         ]},
                    ],
                },
            ],
        },
    }


N_FRAMES = 8


def _vu_sequence(n=N_PETALS, frames=N_FRAMES, seed=20260924):
    """A per-petal envelope follower - the same shape a real VU meter's
    own ballistics take (fast attack toward a new reading, slower decay
    back down), not a shared sweep: each petal's own target is an
    independent seeded-random draw, so petals visibly jump on their own
    beat rather than in lockstep. Deterministic (fixed seed), not real
    audio analysis; see NOTES.md."""
    rng = random.Random(seed)
    levels = [rng.uniform(2.0, LEVEL_MAX) for _ in range(n)]
    offsets = [0.0] * n
    seq = []
    for _ in range(frames):
        new_levels, new_offsets = [], []
        for k in range(n):
            target = rng.uniform(2.0, LEVEL_MAX)
            rate = 0.85 if target > levels[k] else 0.35  # fast up, slow down
            new_levels.append(round(levels[k] + (target - levels[k]) * rate, 1))
            off_target = rng.uniform(-6.0, 6.0)
            new_offsets.append(round(offsets[k] + (off_target - offsets[k]) * 0.6, 1))
        levels, offsets = new_levels, new_offsets
        seq.append({"levels": levels, "offsets": offsets})
    return seq


SEQUENCE = _vu_sequence()
STATE = SEQUENCE[-1]


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, SEQUENCE))
