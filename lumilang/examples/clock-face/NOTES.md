# clock-face

A classical dial: twelve evenly-spaced tick marks (`lumilang/components.py`'s
`dial()`, a `line` node's `ticks`, UI-32) and three hands (`hand()`, a
`line` node's `needle`, UI-30) that nudge the nearby marks inward as they
sweep past them - a remark of the owner that is not kept

It started with exactly one hand, bound to a literal `value: 48` - a
number swept to an angle, not a time. All three hands now bind real state
(`h12m` for the hour hand, `mm_n` for the minute hand, `sec_n` for the
second hand), the same 0..720 / 0..60 / 0..60 shape
`plugin/plugins/clock-faces/classical.lumi.json`'s own hour/minute arcs
and `recede.lumi.json`'s own three-needle hour/minute/second hands
already use, so a reader can set the time through state and see it
reflected.

## What this demonstrates

- **`ticks`, not a connected polyline** - unchanged; see `line_draw_t.paired`
  (`lumilang_style.inc`) for why `ticks` must not join consecutive marks the
  way `points` does.
- **A shared anchor with no new mechanism** - unchanged: the dial and all
  three hands are direct children of one 200x200 `box` (SPEC.md's overlay
  container), so they share one pivot, their own box's centre, by
  construction.
- **Three needles, one dial, independent proximity effects.** Each hand
  states its own `nudge: {"ticks": "dial", ...}` - `line_nudge_ticks()`
  (lumilang_style.inc) recomputes every tick fresh from the dial's own stated
  shape on every frame of every needle's sweep, so one hand nudging a mark
  and another hand sweeping past a different one do not interfere, *unless*
  two hands are within `within` degrees of the very same mark at once, in
  which case whichever needle's animation frame runs last decides that
  tick's shape for that frame - an existing property of the mechanism, not
  something a third hand introduces.
- **The seconds hand is the longest, thinnest, and its own colour.** Hour
  (`length=40`, `line_w=4`) and minute (`length=62`, `line_w=2`) both stay
  short of the dial's own `inner=70` tick radius; the second hand
  (`length=86`, `line_w=1`, `line_color: accent`) reaches past it, into the
  tick band itself (`inner=70`..`outer=92`), the same choice the shipped
  `plugin/plugins/clock-faces/recede.lumi.json` seconds hand already makes
  (`length=88` against that document's own `outer=92`, half the minute
  hand's `line_w`, `accent`). It is the hand this document's `nudge`
  mechanic exists for: sweeping past a tick every five seconds, so its own
  proximity effect is the one a reader watching the live page actually
  sees happen, continuously, rather than once a minute or once an hour.
- **Real times, not one frozen angle.** `clock-face.state.json` (10:48:54,
  the committed picture) and two further readings -
  `clock-face-noon.state.json` and `clock-face-quarter-past-three.state.json`
  - are all written by `generate.py` and all put through `lumilangcheck.py`
  by `generate.py --check` (`_common.py`'s `extra`, shared with
  `heatpump/`'s defrost state - a name ending `.state.json` gets the same
  refusal-gate check the canonical state does), so a reading nobody renders
  still cannot go stale unnoticed. Neither extra state has a committed PNG -
  `render_harness`'s own `--state` flag renders either by hand, the same
  compiled binary `render.sh` calls (not a Python script): `lumilang/
  render_harness/build/render_harness --doc clock-face.lumi.json --state
  clock-face-noon.state.json --size 200x200 --dpi 150 --out noon.png`.
- **A seconds hand was declined once, on this document, on grounds now
  overridden directly.** The two-hand version's own NOTES.md argued a
  frozen mid-sweep second hand reads as a *stopped* clock, and that this
  directory's one-static-picture-per-state rendering could never avoid
  that look. the owner's instruction is to build the hand and report the
  cost rather than let either concern block it. The pictures below are
  still one instant each, exactly as the other two hands always have been
  - a seconds hand pinned to one committed reading is not a new problem
  this document did not already have. **The live-ticking fix for that
  look is not in this change.** It belongs in the docs site
  (`docs/src/acts.js` reading the real wall clock, the way
  `blindMotor()` drives window-blinds today), but
  `docs/src/components/LumiLangScreen.jsx`/`docs/src/lib/lumilang.js` - the
  files a live driver needs - are mid-fix for an unrelated docs-site
  freeze incident right now, so that piece is deliberately deferred to
  land once that fix is in, rather than colliding with it. Until then the
  docs site's clock-face page renders this document exactly like every
  other static example: one committed reading, not a sweep.

## Cost

Four nodes became five: the dial and three hands, still well inside
`lumilang/BUDGET.md`'s per-document figures. `lumilangcheck` reports 2,880 B of
widget pool (up from 2,304 B with two hands) and 7,844 B of internal DRAM
retained while this screen is up (16-21% of the 36-47 KB an esp32c3 has
free), up from 5,904 B with two hands - **the third hand costs 1,940 B of
internal DRAM and 576 B of widget pool**, reported as measured, not shrunk
to keep the number down. The two extra states cost the document the same
±4-8 B either way, since neither changes which properties are bound, only
their values.

## Patch, not rebuild

`lumilangcheck.py`'s `fastpath_verdict()` only recognises a bound `text`,
`value`, `disabled` or `h` at a node's own top level (`check_fastpath()`'s
loop reads `n.get(k)` for those four keys) - a `line` node's needle value
sits nested at `n["needle"]["value"]`, so this static check reports
`patchable: 0` for a needle document whether it has one hand or three, an
undercount worth knowing about rather than trusting at face value. What it
does answer correctly is `blockers: []` - none of the four document
properties (`layers`, an `each`, a state-bound `emit`, more than 32
recorded properties) that force every state change to rebuild are present,
with or without the third hand.

The real answer is the runtime one, via `plugin/host/harness.py render
clock-faces`'s compiled `render` binary (host_render.c's `@@FRAME`/`@@AGAIN`,
the same screen-object-identity check PR #727's resident renderer and
PR #744/UI-41's bound box height were proved with) pointed at this
document directly with `--doc`:

    render --size 200x200 --doc clock-face.lumi.json \
           --state '{"h12m":649,"mm_n":49,"sec_n":59}' \
           --again --again-state '{"h12m":650,"mm_n":50,"sec_n":0}'
    @@FRAME {"rebuilt":true}                    # cold boot - expected
    @@AGAIN {"rebuilt":false,"state_changed":true}   # minute rollover - a patch

That second state changes all three bound values in the same frame (a
10:49:59 -> 10:50:00 minute rollover: the hour hand's `h12m`, the minute
hand's `mm_n`, and the second hand's `sec_n` all move at once) and still
patches rather than rebuilds - three simultaneous needle updates take the
same fast path two did. An ordinary single-second tick (`sec_n` alone
moving) patches the same way.

## What the grade said

`uicheck` (`plugin/host/harness.py render clock-faces`'s own tree dump,
against the generic `manifest.example.json` that carries no
`designed_for`) reports one error, `TOUCH-14` ("the manifest declares no
designed_for, so nothing can say whether this panel is one it was drawn
for"), identically for the two-hand document and the three-hand one - the
third hand changes nothing about this check's verdict. This document's own
panel is a fixed 200x200 square, not a full-screen layout designed against
a real panel's manifest, so the finding is pre-existing and not this
change's to fix.

## Look at

```
python3 generate.py            # (re)writes clock-face.lumi.json + 3 state files
python3 generate.py --check    # CI's shape: diff + lumilangcheck (every state), write nothing
sh ../render.sh clock-face     # writes clock-face.png
```

`clock-face.png`: a twelve-mark dial at 200x200, hour, minute and second
hands at 10:48:54 - the hour hand short and thick, the minute hand longer
and thinner, the second hand longest, thinnest and in the accent colour,
all three in the upper-left quadrant, each nudging a different nearby mark
inward.
