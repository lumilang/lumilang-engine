#!/usr/bin/env python3
"""Generate sunburst.lumi.json - the worked example for `repeat.binding`
(UI-47, POC - lumilang/CLAUDE.md's POC discipline, one caller so far):
sixteen instances of one `repeat` template, each reading its own `value`
and `offset` out of two state arrays through the binding dict rather than
a per-entry index key. The template is a `box` wrapping two `line`
children so each repeated instance can carry both a state-driven mark and
a render-clock-driven one WITHOUT mixing the two triggers in one
points-expr - reproduced in isolation: a `line` with even one `progress`-
referencing point stops re-reading ANY OTHER point's repeat.binding name
from state too, not just that one expression's own. So:

- `petal`: the visible rotated-trapezoid polygon (UI-43's `line.points`
  `each` blocks + `fill_color`, not a rotated `box` -
  `lv_obj_set_style_transform_rotation()` is a no-op for a plain rect fill
  in this LVGL build) - every corner driven by the render clock
  (`progress`/`floor()`/`rand()`) and this instance's own `poc_ri`, no
  binding names at all.
- `peak`: a short accent stroke just past each petal's own tip, length
  and angle from `value`/`offset` - repeat.binding's own demonstration,
  correctly state-reactive because it shares no line with `progress`.

No stroke on the petals themselves (`line_color` unset) - fill only,
petals near-touching, so the ring reads as one continuous shape with
seams between neighbours rather than sixteen individually outlined
shapes.

The levels are a synthetic, deterministic stand-in for a real VU meter -
a seeded per-petal envelope follower (fast attack toward a random target,
slower decay), not a decoded signal. See NOTES.md.
"""
import random
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

N_PETALS = 16
DIAL_MM = "40mm"
PERIOD_MS = 2400  # one render-clock cycle
N_STEPS = 10       # `floor(progress*N_STEPS)` - a new reading every 240ms

_STEP_DEG = 360 / N_PETALS  # a document-author-time constant, not poc_rtotal
_BASE_ANGLE = f"poc_ri*{_STEP_DEG}"

# --- petal: render-clock only, no repeat.binding name in this line -------
_INNER_R = 26
_INNER_HALF_DEG = 9.5
_OUTER_HALF_DEG = 10.7  # of an 11.25-degree half-sector (360/16/2)
# 29 + 0..15 from a fresh, independently-seeded `rand()` reading every
# render-clock step - `poc_ri` is part of the seed, so no two petals draw
# the same reading on the same step: sixteen channels jumping on their own
# beat, not one synchronised wave (the VU-meter shape this demonstrates).
_OUTER_R = f"(29+rand(poc_ri*97+floor(progress*{N_STEPS}))*15)"


def _petal_corner(r, half_deg, sign, period=None):
    ang = f"({_BASE_ANGLE}){'+' if sign >= 0 else '-'}{half_deg}"
    d = {"x": {"expr": f"50+{r}*cos({ang})"},
         "y": {"expr": f"50+{r}*sin({ang})"}}
    if period is not None:
        d["period"] = period
    return d


def _petal_points():
    """Inner-left -> outer-left -> outer-right -> inner-right, closing
    back to inner-left (fill_color, UI-43) - a plain quad, no self-cross."""
    return [
        {"each": {"count": 1, **_petal_corner(_INNER_R, _INNER_HALF_DEG, -1)}},
        {"each": {"count": 1, **_petal_corner(_OUTER_R, _OUTER_HALF_DEG, -1, PERIOD_MS)}},
        {"each": {"count": 1, **_petal_corner(_OUTER_R, _OUTER_HALF_DEG, +1, PERIOD_MS)}},
        {"each": {"count": 1, **_petal_corner(_INNER_R, _INNER_HALF_DEG, +1)}},
    ]


# --- peak: repeat.binding only, no `progress` in this line ---------------
# Starts right at the petal's own maximum reach (29+15=44) so it reads as
# a small highlight past the tip, not a mark buried under the petal - kept
# short (value scaled down, `*0.4`) and coloured like the petal fill
# itself, on purpose: this is `repeat.binding`'s own demonstration, real
# and independently verifiable (render two states, diff the pixels), but
# not meant to compete with the reference's clean petal-ring silhouette.
_PEAK_R0 = 44
_PEAK_THETA = f"({_BASE_ANGLE}+offset)"


def _peak_points():
    return [
        {"each": {"count": 1,
                  "x": {"expr": f"50+{_PEAK_R0}*cos({_PEAK_THETA})"},
                  "y": {"expr": f"50+{_PEAK_R0}*sin({_PEAK_THETA})"}}},
        {"each": {"count": 1,
                  "x": {"expr": f"50+({_PEAK_R0}+value*0.4)*cos({_PEAK_THETA})"},
                  "y": {"expr": f"50+({_PEAK_R0}+value*0.4)*sin({_PEAK_THETA})"}}},
    ]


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
                            # POC only (UI-47): repeat.binding, not a
                            # per-entry index key - `value`/`offset` are
                            # reserved-in-scope for any expr anywhere in
                            # this instance's own subtree (both lines
                            # above), resolved once per instance the same
                            # way poc_ri/poc_rtotal already are.
                            "repeat": {
                                "count": N_PETALS,
                                "binding": {
                                    "value": {"$": "levels"},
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
    levels = [rng.uniform(3.0, 9.0) for _ in range(n)]
    offsets = [0.0] * n
    seq = []
    for _ in range(frames):
        new_levels, new_offsets = [], []
        for k in range(n):
            target = rng.uniform(3.0, 9.0)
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
