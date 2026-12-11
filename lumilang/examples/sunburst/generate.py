#!/usr/bin/env python3
"""Generate sunburst.lumi.json - sixteen instances of one `repeat` node
(UI-51), each reading its own `value` out of the `levels` array through its
`binding`. Each instance is a `polygon` petal drawn once at three o'clock and
turned into place by `"rotate": {"expr": "i*360/total"}` (UI-50), with every
point polar from the box centre: two corners at a fixed inner radius, two at
the instance's own `value` past it, eased over one update interval (UI-49).

The levels are a synthetic, deterministic stand-in for a real VU meter,
not a decoded signal. See NOTES.md.
"""
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc  # noqa: E402

N_PETALS = 16
# Of the screen: square on a 4:3 panel. The two sides resolve independently.
DIAL_W, DIAL_H = "66%", "88%"
LEVEL_MAX = 15  # a petal's reach past its base, in percent of the dial

_TURN = calc("i*360/total")  # each instance's own place on the ring

# --- petal ---------------------------------------------------------------
_INNER_R = 26
_INNER_HALF_DEG = 9.5
_OUTER_HALF_DEG = 10.7  # of an 11.25-degree half-sector (360/16/2)
_OUTER_R = calc("29+value")  # `value`: this petal's eased slot of `levels`


def _petal_points():
    """Inner-left, outer-left, outer-right, inner-right: a plain quad."""
    return [{"radius": _INNER_R, "angle": -_INNER_HALF_DEG},
            {"radius": _OUTER_R, "angle": -_OUTER_HALF_DEG},
            {"radius": _OUTER_R, "angle": _OUTER_HALF_DEG},
            {"radius": _INNER_R, "angle": _INNER_HALF_DEG}]


def build_doc():
    return {
        "lumilang": 1,
        "id": "sunburst",
        "root": {
            "type": "col", "width": "fill", "height": "fill",
            "align": "center", "justify": "center",
            "children": [
                {
                    "type": "box", "id": "sunburst_box", "width": DIAL_W, "height": DIAL_H,
                    "children": [
                        {
                            # `value` eases over one update interval (UI-49).
                            "type": "repeat", "count": N_PETALS,
                            "binding": {"value": {"$": "levels", "ease": "follow"}},
                            "children": [
                                # No line_color: a polygon without one skips the stroke pass.
                                {"type": "polygon", "style": {"fill-color": "#a6baff"},
                                 "width": "fill", "height": "fill",
                                 "points": _petal_points(), "rotate": _TURN},
                            ],
                        },
                        # After the petals, so it covers their inner ends;
                        # `at` centres it in the box (UI-51).
                        {"type": "box", "id": "disc", "width": "58%", "height": "58%", "at": [50, 50],
                         "style": {"background-color": "#3a3355", "gradient-to": "#7a5fa6", "gradient-direction": "to-bottom",
                                   "border-radius": "30mm"}},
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
    seq = []
    for _ in range(frames):
        new_levels = []
        for k in range(n):
            target = rng.uniform(2.0, LEVEL_MAX)
            rate = 0.85 if target > levels[k] else 0.35  # fast up, slow down
            new_levels.append(round(levels[k] + (target - levels[k]) * rate, 1))
            rng.uniform(-6.0, 6.0)  # a dropped per-petal draw: removing it changes every level
        levels = new_levels
        seq.append({"levels": levels})
    return seq


SEQUENCE = _vu_sequence()
STATE = SEQUENCE[-1]


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, SEQUENCE))
