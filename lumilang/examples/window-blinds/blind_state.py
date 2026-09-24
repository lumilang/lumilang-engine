#!/usr/bin/env python3
"""Window-blinds physics: N slat edges from one rail position and a tilt,
foreshortened by cos(tilt) - research/screens/window-blinds.md's model.

    y(k) = max(k*GATHER + squeeze, 0, rail - (N-k)*pitch)   k = 0 .. N-1
    y(N) = bottom = max(rail, FLOOR)
    squeeze = (bottom - WINDOW_H) * (N*GATHER - FLOOR) / (WINDOW_H - FLOOR)
    pitch = FULL_PITCH * cos(radians(tilt))

Slat i is drawn from y(i) down to `bottom`, and each later slat paints
over the one above it, so what shows of slat i is y(i)..y(i+1).
`squeeze` shrinks the gathered stack linearly with the rail, from
N*GATHER tall when shut to FLOOR at pos 90: the topmost edges pile onto
y=0 first - the top slats overlap, the bottom ones keep GATHER - and
the stack keeps moving the whole way, slower than the rail, with no
point where it switches on. A plain k*GATHER floor instead froze every
pos past 64%.

Until this module's own top_expr() existed, this file (as
blinds_physics.py, lumilang/examples/window-blinds-bound-height/) computed
every slat height server-side and pushed N per-slat state values (issue
#787). UI-47's `repeat` + UI-41's expr-bound `h` move that max()
recurrence onto the device instead - generate.py's slat template runs
top_expr()'s string once per document, and every slat instance evaluates
it itself from `i` (bound by `repeat`) and two scalars, `edge0` and
`pitch`, below - `rail` is `edge0+N*pitch` on the device.

`edge0`/`pitch` exist because LUMIEXPR_MAX_INSTR (24 then, 64 now) did not fit the
formula above transcribed directly - measured at 49 instructions, then 27
even after distributing (total-k) into total*pitch - k*pitch to reuse
`pitch`'s own cos() call. What actually gets it under budget is rewriting
the recurrence to remove `total` from the per-instance expression
entirely: `rail - (N-k)*pitch = rail - N*pitch + k*pitch`, i.e.
`edge0 + k*pitch` with `edge0 = rail - N*pitch = y(0)`, the topmost
edge's own resting position. That reads as pushing more physics off the
device than UI-41's own note pictured ("rail/tilt" as the two scalars,
`cos(tilt)` evaluated on-device) - `pitch` folds `cos(tilt)` in here
instead. What stays genuinely device-side and per-instance is the
`max()` collection logic itself (`top_expr()`'s own string), which
is the actual capability UI-47/UI-41 exist to prove; `edge0`/`pitch` are
the same class of scalar reduction `rail` already was (UI-41's own note:
"`rail_y` computed from `drop`, pushed as `rail`" - not a raw state
value either). See the PR description for the instruction count itself.
"""
import math

N = 9
# px - a collected slat's thickness (~0.68mm @150dpi). Was 7 (~1.15mm);
# PR #798 has why 4.
GATHER = 4
# px - the glass box's own height; a `repeat` count and an expr string are
# both parse-time constants, so nothing here can vary this per size class.
# Sized to fit the tightest real geometry this document is graded at
# (320x240 @ 167 dpi) with margin - NOTES.md has the tree-dump measurement
# and the sizes that didn't fit.
WINDOW_H = 100
FULL_PITCH = WINDOW_H / N
# px - the fully squeezed stack: the picture moves until the last 10% of
# travel, not only until the rail meets an N*GATHER stack.
FLOOR = WINDOW_H // 10


def top_expr():
    """y(i), slat i's top edge - the spacer above it in generate.py, and
    panel/test/test_lumilang_expr.c's fixture. Built, not retyped: GATHER,
    N and FLOOR feed it."""
    ng = N * GATHER
    return (f"max(max(0, i*{GATHER}+({bottom_expr()}-{WINDOW_H})*"
            f"{ng - FLOOR}/{WINDOW_H - FLOOR}), edge0+i*pitch)")


def bottom_expr():
    """y(N), the rail every slat reaches down to."""
    return f"max(edge0+{N}*pitch, {FLOOR})"


def _rail_pitch(pos, tilt):
    """`pos` 0-100 (percent OPEN, the convention window-blinds/ already
    used) and `tilt` 0-90 degrees, reduced to the rail position and the
    cos-foreshortened pitch both `derived()` and `edges_reference()`
    build on."""
    drop = 100 - pos
    rail = drop / 100.0 * WINDOW_H
    pitch = FULL_PITCH * math.cos(math.radians(tilt))
    return rail, pitch


def derived(pos, tilt):
    """Returns the two scalars every slat's h-expr reads - `edge0`/`pitch`,
    this module's own docstring above."""
    rail, pitch = _rail_pitch(pos, tilt)
    edge0 = rail - N * pitch
    return {"edge0": edge0, "pitch": pitch}


def state_for(pos, tilt, drive=0):
    state = {"pos": pos, "tilt": tilt, "drive": drive,
              "pos_txt": f"{pos}%", "tilt_txt": f"{tilt}°"}
    state.update(derived(pos, tilt))
    return state


def edges_reference(pos, tilt):
    """y(0..N) from the formula above, not from top_expr()'s string, and
    rounded per edge - the independent numbers panel/test/test_lumilang_expr.c
    pins the device's continuous arithmetic against (tol 1.0)."""
    rail, pitch = _rail_pitch(pos, tilt)
    bottom = max(rail, FLOOR)
    squeeze = (bottom - WINDOW_H) * (N * GATHER - FLOOR) / (WINDOW_H - FLOOR)
    return [round(max(k * GATHER + squeeze, 0, rail - (N - k) * pitch))
            for k in range(N)] + [round(bottom)]
