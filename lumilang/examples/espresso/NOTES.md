# espresso

An espresso machine's screen: the motion model's worked example (UI-35), and
the first example here that **adapts**. A boiler arc, a pressure needle, a
tank that draws down as the shot pulls, water moving to the cup while a shot
pulls, a pill that changes colour with the phase, and one control.

**The whole document contains two motion words and no duration.** The two are
the `flow` on the pour and the `transition` on the pill. Everything else that
moves does so because of what it is - a bound value sweeps, a trend steps.

## What this demonstrates

- **A bound value sweeps because it is a bound value.** The boiler `arc` and
  the pressure `needle` carry no motion property at all. The `value` role in
  `lumilang/motion.json` gives them 300 ms ease-out on a panel that animates and
  0 ms on a reflective one, and the one animation bridge in `lumilang.c`
  retargets them from wherever they visibly are.
- **`transition` names a property, not a time.** The pill takes a second
  class while brewing (`"s": ["pill", {"$": "brewing", "eq": 1, "then":
  "pill_on"}]`) and `{"transition": {"prop": "bg"}}` says the colour should
  ease rather than jump. How fast is the `state` role's business.
- **The pour is a route and a flow together.** `{"route": {"from": "tank.e",
  "to": "shot.w"}}` gives it its points on any panel, `flow` makes the dots
  travel at the rate the pump reports, and `"hidden": {"$": "brewing", "eq":
  0}` takes it off the screen when no shot is pulling - one line doing three
  things, none of them a coordinate or a duration.
- **The tank is a genuine animated liquid-fill gauge now (UI-43, issue
  #774), not a plain `bar`.** It went caption -> `bar` -> this in three
  steps; the `bar` reused `gauge_card()`'s row shape with `h: fill` for a
  bottom-up fill and no orientation property of its own - accurate as a
  level, but a flat rectangle, not a tank. `_tank_meter()` now calls
  `components.tank()`: a closed `line` whose `points` mix two literal
  bottom corners with one `each`-generated wave along the top (UI-42's
  evaluator, wired into the render path) - `each.x` is `i/(total-1)*100`
  (pure `i`/`total`, evaluated once at build and never touched again - one
  of UI-43's three trigger classes), `each.y` reads both `tick` and the
  live `tank_l` state key directly (no `{"$":...}` wrapper - lumilang_expr
  resolves a named identifier straight against the state) alongside the
  box-relative `vh` identifier, so the whole line re-evaluates every frame
  off `tick` (UI-43's `line_pt_expr_run()`, the same "one infinite lv_anim"
  `flow` already uses) and the wave's own base level tracks `tank_l` for
  free, in the same expression. `fill_color` (a style property, decoupled
  from the stroke's own `line_color`) fills the closed polygon those points
  describe - the corners come from the document's own literal points now,
  not an assumed box shape. `tank_l`/`tank_txt` keep the same "numeric
  drives the visual, string drives the label" split `bar_dbar`/`bar_txt`
  and `shot_ml`/`shot_txt` already use, not a new convention. A first fix
  (PR #789) made only the CARD grow (the left column had no other grower)
  rather than the GRAPHIC inside it - real, and it also fixed a `points`
  line's refusal of a relative `w`/`h` the old `h="fill"` had silently
  never resolved (`GAUGE`'s own comment in `generate.py`) - but it left
  `_pour()` starting at a `surface2` card's edge, which read as the flow
  leaving a wall rather than the water. `_tank_meter()` now drops the card
  entirely: no `gauge_card()` call, no `surface2` background, border or
  padding - the graphic sits bare on the sheet, `grow: 1` still (the left
  column has no other grower). `_tank_meter()` is a `row` now, not a `col`:
  the caption+reading block sits beside the graphic, not stacked above it,
  with `align: start` (a row's own cross-axis alignment) pinning both to
  the row's own top edge - fixing the same drift-to-centre a `justify:
  center`-d `col` had, and a plainer fix than the `align: start`-with-`pad`
  `col` PR #797 had used for it. `_pour()`'s route still names the
  graphic's own `tank_bar` id directly rather than a card's edge, so the
  flow visibly starts at the water, and still leaves from its SOUTH side -
  a reading placed to the tank's EAST does not sit in that route's way, so
  the route needed no change here. `tankborder` gained a `radius` (2mm,
  the same value `key`'s own style already uses for a similarly-sized
  element) - the rim was square before - and now also `clip: true`, so the
  wave's own fill is masked to that same radius at scanline-fill time
  (`lumilang.schema.json`'s `clip`) rather than spilling square past a round
  rim or (a rejected interim shape, #806) tracing its own angular polygon
  arc to match it. Recoloured the same change:
  `line_color`/`fill_color` were `cool`/`accent`
  (a state token and the seeded one), which is why the water read orange in
  Hearth; both are `water` now (UI-45) - there is no lighter `water_bright`
  companion in the register, so the fill and its highlight stroke share the
  one hue rather than a hex literal standing in for one. POC
  (lumilang/CLAUDE.md's FMT-3): this meter is `tank()`'s, `each` on `points`,
  and `fill_color`'s only real caller.
- **It draws down across the sequence, not just the settled reading.**
  `_tank_reading(shot_ml)` maps the pour's own `shot_ml` (0 to 36 across the
  sixteen readings) onto a 1.6 L -> 1.4 L level - 80% to 70% of the assumed
  2.0 L capacity - so `espresso.sequence.json` shows the tank falling
  through the same pour that fills the cup, ending on the level
  `espresso.state.json` already carried.
- **A trend is history the device keeps.** The trace in the shot card is
  `{"trend": {"value": {"$": "shot_ml"}, "count": 16, "min": 0, "max": 40}}` -
  the document names the newest reading and nothing else. `../render.sh` hands
  the harness `espresso.sequence.json`, a whole pour as sixteen readings, each
  applied through the ordinary patch path - so the trace in the committed
  picture is one that actually happened.
- **The `ml` bar's fill is a ramp, not a colour.** `{"bg_to": "heat",
  "bg_axis": "h"}` is the whole of it: on a `bar` the fill that carries the
  value is the indicator, so the near stop is its own `accent` and `bg` is
  left painting the track behind it. The ramp spans what is *filled*, not the
  whole track - so it is the fill that is graded, and the tip is `heat` at any
  volume rather than warming as the shot grows. Two stops on one axis is every
  gradient this LVGL build can draw (`SPEC.md` section 5).
- **What the ramp costs, and what it costs the picture.** Sixteen bytes on the
  object - two style properties - plus four bytes per pixel of its extent
  while the frame draws, released with the frame. The picture is the part that
  does not come free: `lumilang/vivid/analyse.py` measures **11 distinct colours
  and a widest band of 41 px** across the committed 149 px ramp, against the
  ~4 px the effects policy asks (`research/decisions.md` section 7). Nothing
  here can fix that - LVGL 9.4's software renderer has no dithering at all -
  and the example keeps it rather than hiding it, because showing where a
  capability's cost lands is what these documents are for. `GAPS.md` carries
  the full reasoning.
- **A mono panel drops it, and says so.** `-mono.png` is committed beside the
  colour and grey renders. On a real 1-bit class the renderer refuses the ramp
  outright, logs `bg_to: a mono panel has no ramp to draw; the fill is flat`
  and counts it in the report's `ignored_props`, rather than flattening it
  quietly - `SPEC.md` section 10's rule that every degradation is named.
- **The same file on e-paper.** The arc is at 93 degrees rather than sweeping
  to it and the pour has no dots. Nothing in the document had to know which
  panel it landed on.

## The same file on six panels

This example was rewritten in September 2026 because it did not adapt, and
neither did any other example here: not one carried a `when` block, so a
reader learning the format from this directory learned that it could not.
What was wrong was the documents, not the renderer - `320x240` clipped "1.4 L"
through the middle of the glyphs, `800x480` marooned a 65 px ring in a
380x180 px card, and a 240x240 disc showed captions and no values at all.

Three rules did all of it, and they are the ones to copy:

1. **Anything that can be relative is relative.** The boiler `arc` is
   `{"w": "40%", "h": "fill"}` and the shot trace is `{"w": "fill", "grow":
   1}`; both recompute from the box they land in, so the arc is a small ring
   on the bench and a large one at 800x480 without saying so twice. The
   previous version pinned every graphic to `11mm` and the trace to `5mm`,
   which is why both were wrong at every size but one.
2. **What cannot be relative is millimetres plus `when`.** A `line` carrying
   `ticks` or `needle` refuses a relative size - it warns and is *not drawn* -
   so the pressure dial is the one thing here stated as a length, in the
   `gauge` class, with `when` varying it per size class. That is TOUCH.md rule
   15's own prescription, and one class covers all three nodes that need it.
3. **A smaller panel shows less, and says which less.** `when` patches
   `hidden` rather than restructuring: the gauge captions go on `compact`, the
   phase pill and the dose bar go with them, and a round panel keeps only the
   shot and the control. The alternative - one document per panel - is the
   thing the format exists to avoid.
4. **A column is a node, not an agreement between rows.** The screen reads as
   a two-by-two grid, and the obvious way to build that is two rows. It is
   wrong: each row then divides its own width, and two rows divide it
   differently the moment they hold different numbers of children. The shot
   card was stated as `46%` under a `grow` split, which put its left edge
   12 px right of the pressure card above it at 400x400 and 15 px at 480x320 -
   proportional to the width, so it drifted further the bigger the panel.
   Here the two cards in a column are **siblings of one `col`**, so there is
   no arithmetic left to disagree about.

**The pour is a child of the root, not of the row holding the columns.** A
route has to be a child of an ancestor of both its ends, listed before them.
The row is the nearest one - but LVGL allots a flex gap to it there even
though a route takes no width, so the columns divided `W - 2g` while the
button below them divided `W - g`, and the whole block stopped a gap short of
the right margin. In the root the same phantom gap costs 1.5 mm of height,
which nothing lines up against. (`cols: 2` is the third way to say it and is
worse: a route *does* take a grid cell, whatever SPEC.md says, so it pushed
the tank into the right column and the shot card onto a second row.)

**Round is the case worth reading.** A 240x240 round panel at 265 dpi is
**23 mm across**, and its usable area is the inscribed square, about 16 mm.
The renderer does not inset to it (TOUCH.md rule 13 records the intent), so
the document does: `"when": {"round": {"pad": "3.4mm"}}` on the sheet. Both
round panels in rule 13 are 23-26 mm across, so one number serves both. What
is left is a reading and a 7 mm control - three or four targets, which is what
rule 13 says a disc holds.

Checked at 320x240/167, 400x400/150, 480x320/165, 800x480/133 rect and
240x240/265, 466x466/461 round: nothing clipped, no text truncated, no target
under the floor. **The committed pictures are not that sweep** - `render.sh`
draws every row of every `renders.conf` at a fixed `--dpi 150`, so a committed
320x240 is a 40.6 mm panel rather than the bench's 36.5 mm. Both are
`compact`, so the patches still exercise, but the densities where a
millimetre-stated box stops fitting are the real ones, and they have to be
rendered on purpose.

That is not hypothetical here. The gauge band took a `grow` share of what was
left, which gave it 8.4 mm at 320x240/167 and clipped the outer tick ring off
the dial inside it - while the committed 150 dpi picture fit, by 0.13 mm. The
cards state their own height per size class now, in the `gaugecard` style
class, and the dial's
millimetres are checked against it rather than against whatever flex had
spare.

## What it costs

`lumilangcheck` accepts it and warns that it retains **40,076 B** of internal
DRAM while it is up - 83-109%, down slightly from **40,088 B** once the
reading moved beside the graphic instead of above it (the outer `row`/
`align: start` costs one fewer property than the `col`/`justify: center`/
`pad` it replaced; the inner `_reading_block()` keeps its own `align:
start` unchanged, needed there because SPEC.md section 3's default
cross-axis align is `center`, which would otherwise centre the narrower
"Tank" caption under the wider reading rather than keeping both flush
left. `radius` on `tankborder` costs nothing new - it is a value on an
existing style property, not a new one). Before that it was up from
**39,504 B** for
the one new `tankborder` style class (the tank's rim, below); before that
from **40,184 B** immediately before the tank card was dropped for a bare
`_tank_meter()` (fewer style/literal bytes with `gauge_card()`'s `card`/
`gaugecard` styles and its row wrapper gone from the tank's own subtree,
outweighing the one extra `col` node the caption+reading stack adds - see
`_tank_meter()`'s own docstring for the layout). The figures below this line
predate several
intervening commits and are not re-verified here: **21 KB** for the version
that did not adapt, and **35,992 B** before the tank gained a bar and a
bound `tank_l`. Of that, the gradient on the `ml` bar is **384 B**, measured
directly (A/B
against the same document with the style removed) rather than
assumed - four JSON values and one class, which is document cost rather
than capability cost; the ramp itself is sixteen bytes on the object it
paints. Weigh the total before shipping something this busy; the checker's
job is to say so rather than this directory's to hide it.

**Most of the rest is whitespace, and it is worth knowing why.** The renderer
keeps the document text it was handed, verbatim, for DEV-9 - so what it holds
is the *file*, indentation and all. Making the two columns real nodes added
one level of nesting: measured against the version before that change, this
is **116 bytes of content and 1,134 bytes of indentation** across the whole
document, because `json.dumps(indent=2)` charges every descendant line for
the extra level. A server sending the same document compact would hand the
device 3,965 bytes where the committed file is 11,763 (the larger figure in
lumilangcheck's warning is document *and* state). So the total above is honest
about this artefact and pessimistic about a real deployment, and a structural
change that looks expensive here may cost almost nothing on the wire. What
genuinely costs regardless of formatting is nodes: 33 of them, 19,008 bytes
of widget pool.

**A reading and the value it reads are different keys**, as in `energy-flow`:
`bar_dbar` is the number the needle is bound to, `bar_txt` is the string a
person reads. LumiLang has no number formatting - the server owns the screen, so
the server owns the units - so moving `bar_dbar` alone (a slider on the docs
site, say) sweeps the needle and leaves the text where it was. That is the
format working as intended and it surprises everyone once.

**They are in different units too, and that is not cosmetic.** A bound
magnitude is resolved as an integer, so a needle bound to 0-12 bar can only
ever point at a whole bar: "7.2 bar" drew at 7.0, and the sequence's pressure
decay came out as a two-step staircase beside a number that changed every
frame. Binding decibars, 0-120, buys the tenth back. The units a document
binds are its own choice and they set the resolution it gets - worth knowing
before putting a formatted string next to a dial.

**A control is not a reading, and does not get the same treatment.** The
Brew/Stop control is *two* `button` nodes, each with a bound `hidden`, rather
than one whose `text` comes from the state. A bound label can go stale on its
own the way `bar_txt` can - but a stale *control* is a different kind of
wrong: the first version of this screen read "Stop" and emitted `brew`, so
the word and the verb could disagree, and a state that set `brewing: 0`
without also setting the label left a button offering to stop a machine that
had finished. Two nodes cost 1,084 B of the DRAM above and make both
impossible: the label and the verb travel together, exactly one is on the
glass, and a state carrying no `brewing` at all shows the harmless one.

Every text pair the document names clears its floor on all four display
classes and every mode it has, graded on `lumilang/theme.py`'s derivation against
`lumilang/theme.json`'s own floors. The thinnest margin is 1.5 Lc, on the card
captions at grey/light. The captions are `fg`, not `muted`: the model states
no floor for `muted/surface2`, so `uicheck` grades that pair against the
caption role's 75 and the previous version's captions failed it at Lc 60.

## Rendering it

`sh ../render.sh espresso` draws it at every size in `renders.conf`, from the
whole pour in `espresso.sequence.json`: `espresso.png` is the committed one
(400x400, the pour complete), `-tick300.png` is 300 ms in, `-480.png` /
`-480-tick300.png` are the same document at 480x320, and `-320.png` is
320x240 - the `compact` class, where the captions, the pill and the dose bar
have gone. All of them at `render.sh`'s fixed 150 dpi, which is not any
board's density; see above.

**`-grey.png` is a dither preview, not an e-paper render.** `render_harness
--display` post-processes finished colour pixels; it never derives the theme's
own grey tokens (#687, and `docs/README.md` says the same). The real check is
`LUMILANG_THEME_DISPLAY`, which `lumilang_theme_init()` reads - `plugin/host/
harness.py render --display grey|mono`, or the display picker on the docs
site, which is the same renderer compiled to wasm.

A document's `designed_for` belongs in a plugin's manifest, not here; this
one is drawn for a rectangular panel and degrades onto a round one rather
than being composed for it.

## The route leaves from the tank's south side, and the tank has a rim

`_pour()`'s route reads `tank_bar.s`, not `.e`: the flow visibly exits the
bottom of the water rather than its right edge. `_tank_meter()`'s children
sit side by side now (graphic, then the reading block) rather than
stacked - the reading is to the tank's EAST, so it was never in that
route's way, and the route needed no change when the layout moved from a
`col` to a `row`. `tankborder` (a style of its own, not folded into the
shared `gauge` - Pressure's dial also uses that one, for sizing only) puts
`border`/`border_w`/`radius` on the tank's own outer `box`, the same
"bordered container instead of a second stroked shape"
`components.tank()`'s docstring already called for; `outline`, the token
`dial`'s own rim already reads, so the tank's boundary is a structural mark
next to the water's state colour, not a second one. Each has its own
docstring in `generate.py`; see those for the reasoning, not here.
