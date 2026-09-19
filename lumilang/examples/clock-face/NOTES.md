# clock-face

A classical dial: twelve evenly-spaced tick marks (`lumilang/components.py`'s
`dial()`, a `line` node's `ticks`, UI-32) and two hands (`hand()`, a `line`
node's `needle`, UI-30) that nudge the nearby marks inward as they sweep
past them - a remark of the owner that is not kept

It started with exactly one hand, bound to a literal `value: 48` - a
number swept to an angle, not a time. Both hands now bind real state
(`h12m` for the hour hand, `mm_n` for the minute hand), the same 0..720 /
0..60 shape `plugin/plugins/clock-faces/classical.lumi.json`'s own
hour/minute arcs already use, so a reader can set the time through state
and see it reflected.

## What this demonstrates

- **`ticks`, not a connected polyline** - unchanged from the single-hand
  version; see `line_draw_t.paired` (`lumilang_style.inc`) for why `ticks`
  must not join consecutive marks the way `points` does.
- **A shared anchor with no new mechanism** - unchanged: the dial and both
  hands are direct children of one 200x200 `box` (SPEC.md's overlay
  container), so all three share one pivot, their own box's centre, by
  construction.
- **Two needles, one dial, independent proximity effects.** Each hand
  states its own `nudge: {"ticks": "dial", ...}` - `line_nudge_ticks()`
  (lumilang_style.inc) recomputes every tick fresh from the dial's own stated
  shape on every frame of every needle's sweep, so one hand nudging a mark
  and the other hand sweeping past a different one do not interfere,
  *unless* both hands are within `within` degrees of the very same mark at
  once, in which case whichever needle's animation frame runs last decides
  that tick's shape for that frame - an existing property of the
  mechanism (it was already true with a hypothetical two-needle nudge
  before this document had a second hand), not something this document
  introduces or works around.
- **Real times, not one frozen angle.** `clock-face.state.json` (10:48,
  the committed picture) and two further readings -
  `clock-face-noon.state.json` and `clock-face-quarter-past-three.state.json`
  - are all written by `generate.py` and all put through `lumilangcheck.py`
  by `generate.py --check` (`_common.py`'s `extra`, shared with
  `heatpump/`'s defrost state - a name ending `.state.json` gets the same
  refusal-gate check the canonical state does), so a
  reading nobody renders still cannot go stale unnoticed. Neither extra
  state has a committed PNG - `render_harness`'s own `--state` flag renders
  either by hand, the same compiled binary `render.sh` calls (not a Python
  script): `lumilang/render_harness/build/render_harness --doc
  clock-face.lumi.json --state clock-face-noon.state.json --size 200x200
  --dpi 150 --out noon.png`.
- **No third (seconds) hand.** Declined: this directory's only rendering
  path is one static picture per state, not a live clock - a seconds hand
  frozen mid-sweep reads as a stopped clock, the one thing a seconds hand
  is supposed to *not* say. It would also be the second extra bound
  `needle` line added in this change (each already costs its own
  per-instance heap - the ring's own point buffer grew for exactly this,
  see "Cost" below) sharing an already-tight pivot at 200x200 with two
  hands whose own length already has to clear the dial's `inner=70`; a
  third hand buys little legibility at that scale for real cost.

## Cost

Three nodes became four: the dial and two hands, still well inside
`lumilang/BUDGET.md`'s per-document figures. `lumilangcheck` reports 2,304 B of
widget pool and 5,904 B of internal DRAM retained while this screen is up
(12-16% of the 36-47 KB an esp32c3 has free) for the committed state; the
two extra states cost the same, ±4 B, since neither changes which
properties are bound, only their values.

## What the grade said

`uicheck` returns 0 errors, 0 advice for `clock_face` at 200x200; one
advisory only (`TOUCH-14`, checked below the declared 320x240 minimum),
present before this change and unrelated to it - this document's own panel
is a fixed 200x200 square, not a full-screen layout.

## Look at

```
python3 generate.py            # (re)writes clock-face.lumi.json + 3 state files
python3 generate.py --check    # CI's shape: diff + lumilangcheck (every state), write nothing
sh ../render.sh clock-face     # writes clock-face.png
```

`clock-face.png`: a twelve-mark dial at 200x200, hour and minute hands at
10:48 - the hour hand short and thick, the minute hand long and thin, both
in the upper-left quadrant, each nudging a different nearby mark inward.
