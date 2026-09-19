# heatpump

A heat pump's screen, built to match `research/screens/heatpump-800x480.html`,
`heatpump-480x320.html` and `heatpump-round-400.html` (#732) as closely as
the format allows today. `heatpump.md`'s own "expressible today" table and
its H1-H4 gap list are read as settled findings here, not rediscovered.

## What this demonstrates

- **One tree, two branches.** `dashboard` (the card-based rect layout) and
  `round_face` (concentric `arc`s plus a `line.needle` target notch - the
  round mockup's own composition) are siblings under the root, each
  `hidden` unless the device is or is not `round`.
- **A mode key colours four things through one nested condition.** `mode_ref()`
  builds a `{"$":"mode","eq":2,"then":...,"else":{...}}` chain once and
  reuses it for the headline (`INK`), the round gauge's lit arc (`ARC_INK`),
  and which of flow/return reads warm (`FLOW_INK`/`RETURN_INK`) - the round
  mockup's own defrost detail, where the reversing valve briefly pulls heat
  back out of the house and the two numerals swap which one is `cool` and
  which is `heat`. Verified by rendering both scenarios (see below).
- **The round face is two overlaid full-size children of one `box`**,
  exactly `research/screens/verify/mark.lumi.json`'s proven shape: a
  centring `col` around the 44mm gauge `box` (arc + concentric defrost
  ring + sibling `line.needle`, all at identical millimetre size) and a
  second centring `col` around the text stack, later in the list so it
  paints on top.

## Where it had to diverge from the mockup, and why

- **H1 (linear target notch).** The Flow bar's own tick mark (69.4% in the
  mockup) is not built - confirmed again here, not just carried over from
  `heatpump.md`: `panel/main/lumilang_style.inc`'s `apply_style_obj` only calls
  `apply_arc_style`/`apply_scale_style`/`apply_line_style`, nothing bar-
  specific, so a `bar` has no bound-marker property to refuse in the first
  place. Degrade: the notch is dropped from every rect layout; the "target
  44.3° · ΔT 5.3K" caption already carries the number. The round gauge's own
  notch is real (H1's already-solved case, `line.needle` over `arc`).
- **A `bar`'s fill has no *solid* per-node colour** - found here first, then
  confirmed already catalogued: `origin/main` gained `bg_to` (UI-40, a
  two-stop gradient) while this branch was in flight, and `lumilang/GAPS.md`'s
  own new entry for it names this exact hole - "*A `bar_color` key, so a
  bar's fill could state its own near stop.* `bg_to` on a `bar` or `slider`
  ramps from the fill's existing colour, which is the device's `accent`...
  no document has asked for it yet." `bg_to` alone cannot substitute: the
  near stop stays `accent` (`lumilang_style.inc`'s `apply_grad_style`, `@req
  UI-40`), so the best a document gets today is accent-to-something, never
  a solid heat or `accent_container` fill. This document does not reach for
  that gradient either - `espresso`'s own newly-added `ml` bar is UI-40's
  first user and `research/decisions.md` §7 already measures its ramp
  failing the effects policy at this bar's own width (`w: fill`, no
  dithering in LVGL's software renderer); a second policy-failing gradient
  here would cost more render/measure time than the fidelity is worth. So
  Flow and Return stay two identically-`accent` bars - the ΔT gap between
  the fills still reads (`heatpump.md`'s own point about this pair) - and
  the numerals beside each one carry the colour instead
  (`FLOW_INK`/`RETURN_INK`).
- **H2 (a live point on the curve)** is not built. The six-point
  characteristic curve itself renders; the "wants 44.3° / running 42.1°"
  dot-and-line is degraded to the same two numbers as plain captions under
  the curve, dropping the curve-relative position.
- **H3 (24h categorical band)** has no expression in the format. Degraded to
  the mockup's own already-textual summary, "3 defrosts · 11 starts" - the
  three-track visual itself is dropped rather than hand-rolled.
- **Mode-coloured surfaces (#729)** are not built - `heat`/`cool` stay mark
  tokens, so the headline and the round mockup's flow/return numerals use
  the mark-token colour directly rather than a coloured tile with legible
  text on it, which is what `uicheck`'s UI-11 findings below are.
- **No `span`/rich text.** The mockup's `outside <b>−2.0°</b>` inline pairs
  are two `label`s in a row, not one styled run (GAPS.md's already-catalogued
  gap, not a new one).
- **The wide mockup's two-column layout isn't fully reproduced.** `cols`
  is one `col` that becomes a `row` only at `wide`; `colA`/`colB`'s own
  *contents* are fixed at build time, so the control row - inside `colA` in
  the mockup - stays there at every class, and the 480x320 mockup's control
  row (which sits below a `colB` element, the COP row, that mockup does not
  have in a left column at all) is matched by ordering `colA` before `colB`
  in the stacked case, not by a second reparenting `when` cannot do.
- **A defrost round render needed a second state file.** `render.sh` renders
  every geometry in `renders.conf` from one `<name>.state.json`; the round
  panel's own approved scenario is defrost, the two rect mockups are
  heating. `heatpump.state.json` (heating) drives every `renders.conf` row,
  including the round one; `heatpump.defrost.state.json` is a second,
  hand-rendered picture (command below) proving the mode-conditional styling
  on the scenario the round mockup actually shows.

## A renderer limit found here, not in `heatpump.md`

**A `line.points` sized by `grow`/`fill` can silently fail to draw**,
inside certain `when`-conditioned ancestor chains - confirmed by direct
testing, not inferred. The weather curve's line, `w: "fill", "grow": 1`
inside a `col` that only gets its own concrete height at the `wide` class,
warned `line: 'w'/'h' must resolve to pixels or millimetres for 'points' to
mean anything; not drawn` and drew nothing, at `render.sh`'s fixed 150 dpi,
`800x480` - even though the same document's tree dump (`plugin/host/harness.py
render --dump`) showed the line resolving to a concrete, non-zero pixel
size. Absolute mm on both axes (`w: "58mm", h: "26mm"`) draws correctly in
the same position; that is what ships here. `line-gauge`/`espresso`'s own
`grow`-sized lines never hit this because neither renders at 800x480. Not
re-derived further - flagged here as a real, reproducible finding for
whoever owns `lumilang.c`'s line-drawing pass next, with the working
millimetre-stated fallback for anyone who hits it before then.

**A `box` gives a relatively-sized child nothing to resolve against** -
`box`'s own "no layout of its own" (SPEC.md section 2) means a `points`
line inside one needs an ancestor's flex pass to turn `fill`/`grow` into
pixels, and a bare `box` runs no such pass. The curve line is a direct
`col` child instead of `box`-wrapped for this reason (dropping a planned
second gridline, which needed the overlay a `box` was for).

**A `row`/`col` whose children are all containers, or whose parent is the
same orientation, does not reliably hug its own cross-axis size** - hit
four times independently (the state card's two `col`s, the round face's
`row` of three `col`s, the header's `outside`/`inside` `row`-in-`row`
stat, and the kW baseline `row`-in-`col`), each fixed the same way: an
explicit `h: "hug"` (or `w: "hug"`) on the inner container. Cheap once
spotted; costly to find, since the tree dump shows a correctly-positioned
child under a parent reporting height (or width) zero, and LVGL clips to
the zero rectangle rather than to the child's own extent.

**`regular` and `wide` are not exclusive** (TOUCH.md section 4 says so
directly; this is a document bug, not a spec gap) - an 800x480 panel is
both. Three `when` blocks here first wrote `gone_on("compact", "regular")`
meaning "hide below wide," and each one silently stayed hidden at
800x480 too, because nothing in a two-key `when` un-hides a property `wide`
never mentions. Fixed with a small helper, `gone_below_wide()`, that states
the `wide` override explicitly rather than assuming the classes exclude
each other.

## uicheck

Graded at each geometry's **real** density, not `render.sh`'s fixed 150 dpi
and not TOUCH.md section 13's own round-panel figures, which task #116
still has wrong by a factor of `sqrt(2)` as of this writing (confirmed
directly: `tools/test_boards.py`'s `dpi_of()` computes
`hypot(w_px, h_px) / diagonal_inch` unconditionally, which is the *rectangle*
diagonal formula; for a round panel where the resolution is square and
`diagonal_mm` already states the true diameter, the right figure is
`w_px / diameter_inch`, with no `hypot` - the two differ by exactly
`sqrt(2)`, matching the table's 265 vs a computed 187.5 dpi at 240x240 and
461 vs 325.9 at 466x466). Neither of those two rows is this document's own
round geometry, though: **400x400 is the mockup's own stated 150 dpi**
(`heatpump-round-400.html`'s own header comment), an explicit default in
TOUCH.md rule 12's own third sense, not a figure read off the wrong table.

| Geometry | dpi | Class | Errors | Advice |
|---|---|---|---|---|
| 320x240 | 167 (TOUCH.md, bench/small) | compact | 4 | 0 |
| 480x320 | 165 (TOUCH.md, mid) | regular | 5 | 4 |
| 800x480 | 133 (TOUCH.md, large) | regular+wide | 4 | 4 |
| 400x400 round | 150 (mockup's own stated default) | round+regular | 4 | 0 |

Two kinds of finding account for every error:

- **UI-11, a mark-token coloured text pair below its role's floor** - the
  headline, the flow/return numerals and the COP number, in `heat`/`cool`/
  `ok`. This is #729 exactly as this brief describes it: those tokens are
  marks (APCA floor 45), not text (floor 60-75), and there is no `on_heat`/
  `on_cool` container to put legible text on instead. Declined as a fix -
  the brief is explicit that the mark-token colour is the right degrade
  here, not a hand-rolled text-on-mode-colour pairing `uicheck` cannot
  grade. Plain informational colour (the return numeral's non-defrost
  `muted`, the idle headline) was switched to `fg` instead, once it turned
  out `muted`-on-`surface2` does not clear the `label`/`title` floor here
  either - the same fact `espresso/NOTES.md` already recorded for `caption`.
- **TOUCH-14, "the manifest declares no designed_for"** - an artifact of
  grading through `calculator`'s own manifest (the carrier plugin
  `plugin/host/harness.py render --doc` needs), not a finding about this
  document.

The advice at 480x320/800x480 (`TOUCH-16`, four labels not fitting a
129x0-tall reported box) is the COP card's `1`/`poor 2`/`good 4`/`5` scale
row and the axis row; not chased further; both are text overlays that
still read correctly in the rendered PNG.

## What it costs

`lumilangcheck` accepts it: **113 nodes**, ≈65,088 B of widget pool, and
**96,924 B of internal DRAM retained while the screen is up** - 201-263%
of the 36-47 KB an esp32c3 has free. That is the honest figure, not a
target to shrink to: it is what one document costs when it carries a full
rect dashboard *and* a full round face, mutually exclusive on the glass
but both always present in the tree (SPEC's "one tree, only properties
vary" costs both branches structurally, per BUDGET.md rule 1). 910 JSON
values, 1,252 string copies, 36,590 B of document-and-state text kept
verbatim (DEV-9). `lumilangcheck` also reports every state change rebuilding
the whole tree (48 bound properties against the renderer's 32-property
patch-recording limit) - a cost of the document's density, not a bug.

## The grey-level-3 collision (task #106)

Checked with `lumilang/theme.py tokens hearth --mode dark --display grey`:
`accent_container` and `surface2` are both `#333333` on this theme under
`grey` - the collision is real and present. It does not hit this document:
nothing here names `accent_container` (the mockup's own Return-bar colour
choice is exactly the property a `bar` cannot take per-node, see above, so
there was never an opportunity to reach for it). `heatpump-grey.png`
(480x320) is the rendered check - every card, bar and button stays
distinguishable from its neighbour.

## Rendering it

```
python3 generate.py                    # writes heatpump.lumi.json + two state files
python3 generate.py --check            # CI's shape: diff + lumilangcheck, write nothing
sh ../render.sh heatpump               # the four renders.conf geometries
```

`heatpump.png` is 320x240 (compact - COP card and the ± setpoint controls
drop, "Boost water" alone); `-480`/`-800`/`-round` are 480x320, 800x480 and
400x400 round, all under the heating scenario `heatpump.state.json` states.
The defrost round picture is not in `renders.conf` (one state file per
example there); it is rendered by hand from the second state file:

```
lumilang/render_harness/build/render_harness \
    --doc heatpump.lumi.json --state heatpump.defrost.state.json \
    --size 400x400 --dpi 150 --shape round --tick 1000 \
    --out heatpump-round-defrost.png
```

`-grey.png` is `--display grey`, a dither over finished colour pixels, not
the panel deriving its own tokens (`render_harness` unsets `LUMILANG_THEME_DISPLAY`
on purpose) - the collision check above is `lumilang/theme.py`, not this PNG.
