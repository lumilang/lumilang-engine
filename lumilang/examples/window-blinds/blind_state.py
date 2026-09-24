#!/usr/bin/env python3
"""Window-blinds physics: N slat edges from one rail position and a tilt,
foreshortened by cos(tilt) - research/screens/window-blinds.md's model.

    y(k) = max(k*GATHER, rail - (N-k)*pitch)      k = 0 .. N   (N+1 edges)
    pitch = FULL_PITCH * cos(radians(tilt))
    height_i = y(i+1) - y(i)                       i = 0 .. N-1

Until this module's own repeat_h_expr() existed, this file (as
blinds_physics.py, lumilang/examples/window-blinds-bound-height/) computed
every height_i above server-side and pushed N per-slat state values
(issue #787). UI-47's `repeat` + UI-41's expr-bound `h` move that max()
recurrence onto the device instead - generate.py's slat template runs
repeat_h_expr()'s string once per document, and every slat instance
evaluates it itself from `i` (bound by `repeat`) and two scalars, `edge0`
and `pitch`, below.

`edge0`/`pitch` exist because LUMIEXPR_MAX_INSTR (24) does not fit the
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
`max()` collection logic itself (`repeat_h_expr()`'s own string), which
is the actual capability UI-47/UI-41 exist to prove; `edge0`/`pitch` are
the same class of scalar reduction `rail` already was (UI-41's own note:
"`rail_y` computed from `drop`, pushed as `rail`" - not a raw state
value either). See the PR description for the instruction count itself.
"""
import math

# slats - was 9 (GATHER=4, below). Cut to 3 alongside GATHER so the
# collected stack (N*GATHER, GATHER's own comment) stays small enough to
# hit the pos>=90 freeze-point floor without the per-slat border
# vanishing - PR report has the measurement.
N = 3
# px - a collected slat's thickness (~0.51mm @150dpi). Was 7 (~1.15mm),
# then 4 (~0.68mm): N*GATHER is the floor y(k) can't cross, so it also
# sets how much of the pos-sweep renders as one static picture once
# collapsed. GATHER=4/N=9 froze past pos~64%; getting that to >=90%
# needs N*GATHER<=10, and measured directly, a slat's border_w:1 stops
# rendering at all below 3px - GATHER can't drop further, so N (9->3)
# is what closes the rest of the gap. PR report has both measurements.
GATHER = 3
# px - the glass box's own height; a `repeat` count and an expr string are
# both parse-time constants, so nothing here can vary this per size class.
# Sized to fit the tightest real geometry this document is graded at
# (320x240 @ 167 dpi) with margin - NOTES.md has the tree-dump measurement
# and the sizes that didn't fit.
WINDOW_H = 100
FULL_PITCH = WINDOW_H / N


def repeat_h_expr():
    """The one expression string every slat's `h` compiles to, shared
    verbatim by generate.py, panel/test/test_lumilang_expr.c's fixture and
    this module's own docstring - GATHER above is the one number that
    can drift it, so it is built, not retyped."""
    g = GATHER
    return f"max(i*{g}+{g}, edge0+(i+1)*pitch) - max(i*{g}, edge0+i*pitch)"


def _rail_pitch(pos, tilt):
    """`pos` 0-100 (percent OPEN, the convention window-blinds/ already
    used) and `tilt` 0-90 degrees, reduced to the rail position and the
    cos-foreshortened pitch both `derived()` and `slat_heights_reference()`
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


def slat_heights_reference(pos, tilt):
    """The pre-repeat reference: y(k) computed and ROUNDED per edge before
    differencing, exactly as blinds_physics.py's slat_heights() did - kept
    here (not reused from history) as the independent numbers
    panel/test/test_lumilang_expr.c's window_blinds_expr() pins as its own
    expected values, cross-checking the device expr's CONTINUOUS,
    unrounded arithmetic against them (tol 1.0, ~1px of rounding
    difference measured directly)."""
    rail, pitch = _rail_pitch(pos, tilt)
    y = [round(max(k * GATHER, rail - (N - k) * pitch)) for k in range(N + 1)]
    return [max(0, y[i + 1] - y[i]) for i in range(N)]
