# clock-face

A classical dial: twelve evenly-spaced tick marks (`lumilang/components.py`'s
`dial()`, a `line` node's `ticks`, UI-32) and three hands (`hand()`, a
`line` node's `needle`, UI-30).

It started with exactly one hand, bound to a literal `value: 48` - a
number swept to an angle, not a time. All three hands now bind real state
(`h12m` for the hour hand, `mm_n` for the minute hand, `sec_n` for the
second hand), the same 0..720 / 0..60 / 0..60 shape
`plugin/plugins/clock-faces/classical.lumi.json`'s own hour/minute arcs
and `recede.lumi.json`'s own three-needle hour/minute/second hands
already use, so a reader can set the time through state and see it
reflected.

**`needle.nudge`** (a nearby tick mark shifting inward as a hand swept past
it) was part of this document until 2026-09-20, when it was removed: it had
proved out on exactly this document and `recede.lumi.json`'s second hand,
never a second, independently-motivated caller - `lumilang/CLAUDE.md`'s
`poc_` convention. Nothing else about the document changed; the hands still bind
the same state at the same lengths, and only the ticks no longer draw
inward as a hand sweeps past them.

## What this demonstrates

- **`ticks`, not a connected polyline** - `line_draw_t.paired`
  (`lumilang_style.inc`) is why `ticks` must not join consecutive marks the
  way `points` does.
- **A shared anchor with no new mechanism** - the dial and all three hands
  are direct children of one `box` (SPEC.md's overlay container), so they
  share one pivot, their own box's centre, by construction.
- **The first worked example of a `when` breakpoint (SPEC.md section 4).**
  Until 2026-09-20 the whole document was a fixed 200x200 px `box` -
  meaningless across panels (200 px is 30mm on the bench and 11mm on the
  1.43" round AMOLED TOUCH.md lists) and unresponsive to any of them.
  `fill`/`%` were tried first and do not work: render_harness refuses to
  draw `ticks`/`needle` at all unless the `line` node's own `w`/`h` resolve
  to a concrete pixel or millimetre figure - verified by rendering, not
  assumed, since a relative size passed `lumilangcheck`/`uicheck` and still
  drew nothing (`generate.py`'s own comment has the warning text). The
  dial's own diameter is millimetres instead (SPEC.md section 3: sized by
  what an eye measures), patched by two real classes:
  - **`round`** shrinks it from the 30mm base to 15mm, so it clears the
    ~16mm inscribed-square budget TOUCH.md rule 13 gives the smallest round
    panel in its own table (the 1.28" GC9A01, 23mm across) - a fixed 30mm
    dial would clip past the curve on that panel.
  - **`wide`** (a long side over 100mm) doubles it to 60mm, since that
    class has the physical room and a 30mm dial reads small on an 800x480
    dashboard.
  Every style's `line_w` is patched the same two ways (half on `round`,
  double on `wide`) for the same reason `dial()`/`hand()`'s own docstrings
  give for restating `w`/`h` on every child: a stroke's width is a constant
  pixel/mm count, not a percentage of the box the way `ticks`/`needle`
  already are, so left alone it does not track the dial's own size change.
  Verified by rendering both breakpoints, not just by `lumilangcheck`/
  `uicheck` passing: a 240x240 @265dpi round panel (`round`+`compact`) and
  an 800x480 @133dpi rectangular one (`regular`+`wide`) produce visibly
  different dials - `dial_box` comes out 157x157 px (15.0mm) on the first
  and 315x315 px (60.2mm) on the second, in the tree dump `uicheck.py`
  grades, both centred with no clipping.
- **The seconds hand is the longest, thinnest, and its own colour.** Hour
  (`length=40`, `line_w=4`) and minute (`length=62`, `line_w=2`) both stay
  short of the dial's own `inner=70` tick radius; the second hand
  (`length=86`, `line_w=1`, `line_color: accent`) reaches past it, into the
  tick band itself (`inner=70`..`outer=92`), the same choice the shipped
  `plugin/plugins/clock-faces/recede.lumi.json` seconds hand already makes.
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
- **The live-ticking docs page.** `docs/src/acts.js`'s `readClock()` plus
  `docs/src/lib/cycles.js`'s `clock-face` case drive the example page and
  the index card from the real wall clock, the way `blindMotor()` drives
  window-blinds - so the docs site's clock-face page ticks about once a
  second instead of standing at one committed reading.

## Cost

Six nodes now (the dial and three hands, the `box` overlay, plus the `col`
that centres the box on whatever panel it is given - added with the
`round`/`wide` breakpoints, 2026-09-20), still well inside `lumilang/BUDGET.md`'s
per-document figures: `lumilangcheck` reports 3,456 B of widget pool and
13,012 B of internal DRAM retained while this screen is up (measured via
`lumilangcheck.py examples/clock-face/clock-face.lumi.json --manifest
manifest.example.json --state examples/clock-face/clock-face.state.json`),
27-35% of the 36-47 KB a real board has free - the same command names the
range.

`lumilangcheck` also warns that the `w`/`h`/`when` triple sizing the dial and
its three hands (`generate.py`'s `_SIZE_WHEN`) is written on 5 nodes and a
named style would carry it once instead. It already is one constant in
`generate.py` - the duplication left is in the emitted document, not the
source - and turning it into an actual shared style would need each `line`
node to carry no literal `w`/`h` of its own (SPEC.md section 5, "which
value wins": a node's own property always beats a class it references, so
one would make the class's `when` dead weight). `dial()`/`hand()`
(`components.py`) always set `w`/`h` on the node they build - shared with
`recede.lumi.json` and the `clock-faces` plugin, out of scope for this
change - so the warning is accepted rather than fixed here.

## Patch, not rebuild

`lumilangcheck.py`'s `fastpath_verdict()` only recognises a bound `text`,
`value`, `disabled` or `h` at a node's own top level (`check_fastpath()`'s
loop reads `n.get(k)` for those four keys) - a `line` node's needle value
sits nested at `n["needle"]["value"]`, so this static check reports
`patchable: 0` for this document whether it has one hand or three, an
undercount worth knowing about rather than trusting at face value. What it
does answer correctly is `blockers: []` - none of the four document
properties (`layers`, an `each`, a state-bound `emit`, more than 32
recorded properties) that force every state change to rebuild are present.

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
same fast path one does. An ordinary single-second tick (`sec_n` alone
moving) patches the same way.

## What the grade said

`uicheck` (`plugin/host/harness.py render clock-faces`'s own tree dump,
against the generic `manifest.example.json` that carries no
`designed_for`) reports one error, `TOUCH-14` ("the manifest declares no
designed_for, so nothing can say whether this panel is one it was drawn
for"), unchanged by the `round`/`wide` breakpoints above and at both a
240x240 round and an 800x480 rectangular panel - the document itself now
adapts to either; `TOUCH-14` is about the generic manifest naming neither,
which is a property of `manifest.example.json`, not of this document.

## Look at

```
python3 generate.py            # (re)writes clock-face.lumi.json + 3 state files
python3 generate.py --check    # CI's shape: diff + lumilangcheck (every state), write nothing
sh ../render.sh clock-face     # the three PNGs
```

`clock-face.png` is 200x200 (base/compact-rect, unpatched): a twelve-mark
dial, hour, minute and second hands at 10:48:54 - the hour hand short and
thick, the minute hand longer and thinner, the second hand longest,
thinnest and in the accent colour, all three in the upper-left quadrant.
Every tick mark is its full, resting length - none of them draw inward as
a hand passes, since `nudge` is gone. `-800` (800x480, `wide`) is the same
reading on a visibly bigger, thicker-stroked dial; `-round` (240x240,
`round`+`compact`) is the same reading on a visibly smaller one, both
still centred with no clipping - the two breakpoints above, committed so
a future change to either renders a visible diff instead of nothing.
