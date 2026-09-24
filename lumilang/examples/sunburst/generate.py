#!/usr/bin/env python3
"""Generate sunburst.lumi.json - the worked example for `repeat.binding`
(UI-47, POC - lumilang/CLAUDE.md's POC discipline, one caller so far):
sixteen instances of one `repeat` template, each reading its own `value`
and `offset` out of two state arrays through the binding dict rather than
a per-entry index key. Each instance is a `box` holding two `line`s, one
per style:

- `petal`: the visible rotated-trapezoid polygon (UI-43's `line.points`
  + `fill_color`, not a rotated `box` -
  `lv_obj_set_style_transform_rotation()` is a no-op for a plain rect fill
  in this LVGL build). Its two outer corners are one `each` block at the
  instance's own `value`, eased (UI-49); its two inner corners are fixed.
- `peak`: a short accent stroke just past each petal's own tip, length
  and angle from `value`/`offset` - repeat.binding's own demonstration.

No stroke on the petals themselves (`line_color` unset) - fill only,
petals near-touching, so the ring reads as one continuous shape with
seams between neighbours rather than sixteen individually outlined
shapes.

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

_STEP_DEG = 360 / N_PETALS  # a document-author-time constant, not poc_rtotal
_BASE_ANGLE = f"poc_ri*{_STEP_DEG}"

# --- petal ---------------------------------------------------------------
_INNER_R = 26
_INNER_HALF_DEG = 9.5
_OUTER_HALF_DEG = 10.7  # of an 11.25-degree half-sector (360/16/2)
_OUTER_R = "(29+value)"  # `value`: this petal's eased slot of `levels`


def _polar(r, ang):
    return {"x": {"expr": f"50+{r}*cos({ang})"},
            "y": {"expr": f"50+{r}*sin({ang})"}}


def _inner_corner(sign):
    p = _polar(_INNER_R, f"{_BASE_ANGLE}{sign}{_INNER_HALF_DEG}")
    return [p["x"], p["y"]]


def _petal_points():
    """Inner-left -> outer-left -> outer-right -> inner-right, closing
    back to inner-left (fill_color, UI-43) - a plain quad, no self-cross.
    The outer pair is one `each` block, `i` 0/1 picking the side."""
    outer = _polar(_OUTER_R, f"{_BASE_ANGLE}+(2*i-1)*{_OUTER_HALF_DEG}")
    return [
        _inner_corner("-"),
        {"each": {"count": 2, **outer}},
        _inner_corner("+"),
    ]


# --- peak ----------------------------------------------------------------
# Starts at the petal's maximum reach (29+LEVEL_MAX) so it reads as a
# highlight past the tip; `offset` leans it and snaps, `value` lengthens it.
_PEAK_R0 = 29 + LEVEL_MAX


def _peak_points():
    return [{"each": {"count": 2,
                      **_polar(f"({_PEAK_R0}+i*value*0.4)", f"{_BASE_ANGLE}+offset")}}]


def build_doc():
    return {
        "lumilang": 1,
        "id": "sunburst",
        "styles": {
            # No line_color/line_w: fill only. A stroke on every petal
            # reads as sixteen outlined shapes; the reference reads as one
            # ring with seams, which near-touching fills already give for
            # free (the hairline background gap between neighbours).
            "petal": {"fill_color": "#a6baff"},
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
                                 "points": _peak_points()},
                                {"t": "line", "s": "petal", "w": DIAL_MM, "h": DIAL_MM,
                                 "points": _petal_points()},
                            ],
                            # POC only (UI-47): `value`/`offset` name this
                            # instance's slot of each array in both lines;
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
