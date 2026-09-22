# window-blinds

A motorised venetian blind: a drop, a tilt, and the buttons that drive it.
`espresso/` is the example to read for `when` itself. This is the
`repeat` (UI-47) + expr-bound-`h` (UI-41) version - the class-flip original
(`research/screens/window-blinds.md`'s "pop" problem, #710) and the
per-slat-state-push probe that followed it
(`window-blinds-bound-height/`, since deleted) are both superseded: issue
#787 tracked retiring the server-side geometry once this shipped.

## What this demonstrates

- **Nine slats, one `repeat` template.** `generate.py`'s `slats()` is a
  single `{"t": "box", "repeat": {"count": 9}, "h": {"expr": ...}}` -
  `repeat` expands it to nine sibling `box` nodes at build time, each with
  its own `i` (0..8) bound into its `h`-expr. No document-author-time
  Python loop writes N nodes or N state keys; `blind_state.py`'s own
  docstring has the physics and why the expr string is shaped the way it
  is (see below).
- **A slat computes its own height, continuously.** Two bound scalars,
  `edge0`/`pitch`, are pushed to state every frame (`blind_state.derived()`)
  instead of the old per-slat `slat{i}_h` values; the device evaluates
  `max(i*7+7, edge0+(i+1)*pitch) - max(i*7, edge0+i*pitch)` per slat, which
  is the exact same `y(k)=max(k*GATHER, rail-(N-k)*pitch)` recurrence
  algebraically rewritten to fit `LUMIEXPR_MAX_INSTR` (24) - see the PR
  description for the instruction count and what got it under budget.
  Nothing is `hidden`/`opa: 0` and no state key is added or removed as a
  slat collects; `height_i` is provably >= 0 by construction
  (`blind_state.py`'s docstring), so a fully-collected slat is `GATHER`
  (7px) tall, never zero and never absent.
- **The buttons emit; something else owns the state.** `on.tap` sends
  `blind.open`/`.stop`/`.close` and the slider's `on.change` sends the tilt
  (PLG-92). The docs site has no plugin, so its page is the motor
  (`docs/src/acts.js`): a button sets `drive` and the page advances `pos`
  at 12 %/s to a limit or a stop, then derives `edge0`/`pitch` from the
  result the same way `generate.py`'s default `STATE` does.

## What this does NOT carry over from the pre-`repeat` version

- **The window is a fixed 100px tall, not `grow: 1`.** `blind_state.WINDOW_H`
  is baked into every slat's `h`-expr at generate time (a `repeat` count
  and an expr string are both parse-time constants), so nothing in this
  document can size the glass box per panel class the way the class-flip
  original did. Sized against the tightest of the three geometries still
  graded (320x240 @ 167 dpi, whose `stage` has 172px - the 7mm button row
  and a 2mm gap take 59, leaving 113 and 13px of margin taken) - measured
  against real tree dumps (`harness.py render --dump`); 220 (the
  pre-`repeat` probe's own standalone-render value) and an intermediate
  160 both overflowed it, clipping the button row off-canvas. `GATHER`
  (7px) fixed and `WINDOW_H` shrunk from 220 means the collected-stack
  floor (63px) is a much bigger fraction of the window than the probe
  ever showed (63/220 = 29% there, 63/100 = 63% here) - the default demo
  state moved to a more open, shallower tilt (`generate.py`'s own
  comment) because the old 40%/45deg default now gathers to one uniform
  height across all nine slats instead of showing variation; correct
  physics, just a less visually dramatic range than the standalone probe
  could afford.
- **No `round` size class at all.** A fixed PIXEL window height does not
  scale with `dpi` the way the surrounding mm-specified chrome does, so a
  window sized to fit a real round panel's density (240x240 @ 265 dpi,
  TOUCH.md) makes `9*GATHER` (63px) most of the window at every drop -
  measured directly: at `WINDOW_H=75` (the largest value that still fit
  round's own tree dump), the default demo state renders as one solid
  block, not nine visible slats, because the collected-stack floor alone
  is 84% of the window. **This is not a new gap**: the class-flip original
  claimed "clean at four geometries" against `render.sh`'s own uniform 150
  dpi, never TOUCH.md's real round density - re-graded here at 265 dpi, it
  fails the identical way this document would (`side`'s button row alone,
  7mm at 265 dpi = 73px, plus the header and round's 5mm padding does not
  fit in 240px, before the window is even sized). Round was already
  unsupported at its real density; this PR states that plainly and drops
  the `round` `when` patches instead of carrying forward the pretence.
- **No `stage`-becomes-a-row `when` block on a wide panel.** The
  class-flip original turned `stage` into a `row` at `wide` so a dashboard
  put the window beside its controls. A literal-height window's own
  sizing inside a flipped main axis is a second design question this PR
  did not take on (FMT-3 - `repeat`/`expr_binding` generalisation beyond
  this caller is explicitly out of scope); `side` still widens to 60% and
  centres at `wide` instead, so a dashboard is not identical to a phone,
  just not a side-by-side layout.

## uicheck

Clean (0 errors beyond the standing `calculator`-manifest `TOUCH-14`
artifact `heatpump/NOTES.md` already documents, 0 advice) at all three
remaining geometries, graded through `harness.py render calculator --doc
... --dump` at each panel's own real density (TOUCH.md): 320x240 @ 167 dpi,
480x320 @ 165 dpi, 800x480 @ 133 dpi.

## Measured

`sweep.py`, `render_harness`, 480x360, window region only - `../render.sh`
draws the committed PNGs at the sizes in `renders.conf`, `sweep.py` at
480x360 regardless (this is a continuity measurement, not a rendered
example):

| sweep | renders | distinct pictures |
|---|---|---|
| drop 0->100% (2% steps) | 51 | **51** |
| tilt 0->90 deg (2 deg steps) | 46 | **46** |

Against the shipped class-flip baseline (8/51, 3/46,
`research/screens/window-blinds.md`) - full continuity, the same 51/51 and
46/46 the pre-`repeat` per-slat-state probe already measured with N
per-slat state pushes; this version measures identically with two.

`lumilangcheck`'s own count on this document, compared against the deleted
per-slat-state version at the same nine-slat count, is in the PR
description (CAP-3: document/DRAM size; the state payload is now two
scalars a frame instead of nine).

## Look at

```
python3 generate.py            # writes window-blinds.lumi.json + .state.json
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
sh ../render.sh window-blinds  # the four PNGs
python3 sweep.py --harness ../../render_harness/build/render_harness
```

`window-blinds.png` is 320x240, pos 20% (drop 80%), tilt 10deg, motor idle;
`-480` and `-800` are the same file on the other rectangular panels.
