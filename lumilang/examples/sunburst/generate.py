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
  in this LVGL build). Its two outer corners are one `each` block on the
  render clock (`progress`); its two inner corners are fixed.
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
PERIOD_MS = 2400  # one render-clock cycle
N_STEPS = 10       # a fresh target every PERIOD_MS / N_STEPS = 240ms

_STEP_DEG = 360 / N_PETALS  # a document-author-time constant, not poc_rtotal
_BASE_ANGLE = f"poc_ri*{_STEP_DEG}"

# --- petal ---------------------------------------------------------------
_INNER_R = 26
_INNER_HALF_DEG = 9.5
_OUTER_HALF_DEG = 10.7  # of an 11.25-degree half-sector (360/16/2)
# 29 + 0..15, eased from this step's random target to the next one's -
# `poc_ri` is part of the seed, so no two petals share a reading. Step k
# is `floor(progress*N)`, `t` its fraction `progress*N % 1`, and
# `(1+cos(180t))/2` the cosine ease from 1 to 0 across it; `(k+1) % N`
# wraps the last step's target back to the first, so the loop is seamless.
# (`% 1` and `% N` with spaces: `10%` unspaced is a percent literal.)
_K = f"floor(progress*{N_STEPS})"
_C = f"cos(progress*{N_STEPS} % 1*180)"
_OUTER_R = (f"(29+7.5*(rand(poc_ri*97+{_K})*(1+{_C})"
            f"+rand(poc_ri*97+({_K}+1) % {N_STEPS})*(1-{_C})))")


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
        {"each": {"count": 2, **outer, "period": PERIOD_MS}},
        _inner_corner("+"),
    ]


# --- peak ----------------------------------------------------------------
# Starts right at the petal's own maximum reach (29+15=44) so it reads as
# a small highlight past the tip, not a mark buried under the petal - kept
# short (value scaled down, `*0.4`) and coloured like the petal fill
# itself, on purpose: this is `repeat.binding`'s own demonstration, real
# and independently verifiable (render two states, diff the pixels), but
# not meant to compete with the reference's clean petal-ring silhouette.
# One `each` block, `i` 0/1 its base and tip.
_PEAK_R0 = 44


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
