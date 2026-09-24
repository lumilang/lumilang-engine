# sunburst

A radial level meter: 16 spokes from one `repeat` template, sharing a
`box` overlay pivot the way clock-face's dial and hands do — but each
spoke's own length and angle come from state, not a fixed ring.

**The levels are synthetic, not real audio analysis.** `generate.py`'s
`_levels_frame()`/`_offsets_frame()` are two overlaid `sin()` terms per
spoke at different frequencies and phases — a deterministic stand-in
chosen so spokes visibly react out of step with each other, not a decoded
FFT band or an envelope follower on an actual signal. `sunburst.sequence.json`
is eight such frames, applied in turn through the ordinary patch path, the
same history-replay `espresso.sequence.json` already uses.

## What this demonstrates

- **`repeat.binding` (UI-47, POC — lumilang/CLAUDE.md's POC discipline, one
  real caller so far).** The template's `repeat` carries a `binding` dict
  instead of a per-entry index key:
  ```json
  "repeat": {"count": 16,
             "binding": {"value": {"$": "levels"}, "offset": {"$": "offsets"}}}
  ```
  `value` and `offset` are reserved-in-scope for any `lumilang_expr` in that
  instance's own subtree, resolved once per instance to `levels[poc_ri]`/
  `offsets[poc_ri]` — the same ambient per-instance identity `poc_ri`/
  `poc_rtotal` already carry, not a second mechanism.
- **A whole spoke's shape from two named bindings and the enclosing
  `repeat`'s own identity**, no per-instance state key:
  ```
  x = 50 + (10 + value * 0.35) * cos(poc_ri / poc_rtotal * 360 + offset)
  y = 50 + (10 + value * 0.35) * sin(poc_ri / poc_rtotal * 360 + offset)
  ```
  Measured (`lumilangcheck.py`'s real node-count, and `lumiexpr_compile()`
  directly, `panel/test/test_lumilang_expr.c`): 16 instructions, 4 distinct
  names (`poc_ri`, `poc_rtotal`, `value`, `offset`) against the
  64-instruction / 8-name caps (`LUMIEXPR_MAX_INSTR`/`LUMIEXPR_MAX_NAMES`,
  `panel/main/lumilang_expr.h`) — comfortable headroom, not a close call.
- **16 spokes move on two state pushes, not sixteen.** A frame change is
  one push of `levels` and one of `offsets`; every spoke recomputes its
  own tip from its own array slot, the same "N instances, two shared
  scalars" shape window-blinds already proved for a scalar `h`, extended
  here to an array-indexed per-instance binding a `line`'s own points can
  read too.

## Look at

Sixteen spokes radiating from a shared centre, tips at varying distance
and angle — a stopped frame of the synthetic "music" run's last reading.
