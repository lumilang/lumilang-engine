# lumilang/examples/ — worked examples

One directory per capability, each regenerable and re-rendered rather than
hand-typed once (issue #332, design doc §3 —
`research/lumilang-widget-expansion-design.md`). Every directory here holds
`generate.py` (writes the committed `.lumi.json`, and a `.state.json` if the
example is bound to state), `renders.conf` (the sizes and ticks the shared
`render.sh` draws it at), and `NOTES.md` (what it demonstrates, what it
costs).

`python3 lumilang/examples/check_examples.py` runs every `generate.py --check` or `generate.mjs --check`
in one command and refuses if this file's listing drifts from the
directories on disk. `lumilang/fixtures/` is the sibling role for parser and
renderer test coverage ("assert this parses"); this directory shows what
LumiLang draws and is measured while it does, so an example earns its place
by the coverage it adds (`CLAUDE.md`).

## LumiLang capabilities

- `bar-progress/` — a firmware download screen: a version, a `bar` bound to
  a sequence of readings, and bytes downloaded against the total. The
  worked example for #332 itself: proves the `generate.py` / `--check` /
  `render.sh` / `NOTES.md` pipeline against a node kind that already ships,
  before the first new kind (`line`, #333) needs it to already work. Also
  on `docs/src/lib/cycles.js`'s index-card list (the same sequence glob
  `espresso/` uses), so the card shows the download climbing rather than a
  frozen percentage.
- `button-compare/` — the native `button` beside one composed from `row` +
  `label`, at rest, held (`press`: render.sh holds those ids down), checked
  and disabled: a class's `while` looks (UI-66) and a bound `checked` (UI-56),
  with the LVGL pool per button measured in `NOTES.md` (#887). The docs
  page lets a reader press both.
- `arc-native-vs-repeat/` — one value on an `arc` the device draws itself
  (UI-124) beside the round cookbook's recipe 3: 51 polygons from a `repeat`
  turned by a `drag.angle` box. Both write `v`; the arc reports through
  `on.change`, the drag box through `on.drag-end`.
- `shipped-icons/` — five Material Design icons the panel does not carry, shipped in the document as vector paths at two
  sizes, each one `d` from `lumilang-icons shape`.
- `vector-path/` — a shapes group of `path` children: one Material Design outline at three sizes from one `d`
  on its `view`, a ring holed by its winding (`non-zero`) beside one holed by `even-odd`, and a star of cubics;
  the outline form every built-in icon can take.
- `turning-path/` — a dial whose needle is a `path` turned by a bound, eased `rotate`, beside a gear `path` with a
  hole turned the same way: curves turn as polygons do, about the centre of their box.
- `widget_drag_surfaces/` — a slider, an arc and an X/Y pad as plain nodes, the way a panel has them; a widget's
  app lays dense tap areas over each, so one document serves both.
- `toggle-settings/` — a settings card of native `toggle`s, on, off and
  disabled, each `value` bound to state and its `change` only asking: the
  example the toggle LumiLang draws itself (UI-124) is held to, as no other
  example draws one.
- `animations/` — every way a look moves (UI-66): a press, a switch whose
  knob slides on an eased `at` (UI-49), `while` entries layered in list order,
  a pulse and a spin while a key holds (the fan finishes its cycle forward, UI-67), a counted entry that holds and runs
  back, one-shots on a tap and on a watched change up or down, a property
  with its own timing, and picked content fading through. A scrolling grid
  laid out on all five boards; rendered mid-motion and on grey, where every
  look snaps. `test_animations.mjs` taps every card through render.wasm.
- `scale-gauge/` — a `scale` node in `horizontal-bottom` mode: graduated
  ticks under a `bar` fill, no needles (LVGL positions those on a round
  scale only). The second demonstration of the `scale` node kind (#363,
  UI-31) - the shipped clock face
  (`plugin/plugins/clock-faces/greenglow.lumi.json`) is the first, round
  and needle-bound; this one is linear and needle-free, the primitive's
  other real shape.
- `scale-repeat/` — a 270-degree dial of 41 ticks and nine numbers, drawn by
  one `shapes` group: the ticks as repeats of `line`, the numbers as `label`
  records the group draws itself (UI-128), and a needle on top. The repeat
  twin of an `lv_scale` dial that `benchmarks/arc-scale` measures.
- `line-gauge/` — a tank-level gauge: a `bar` and, under it, a tick-mark
  scale built from nine `line` nodes through `lumilang/components.py`'s
  `axis()`. `line`'s first shipped use (#333), and deliberately the
  composite case rather than a bare `line` fixture.
- `line-opacity/` — a dial and a trend whose quieter lines fade by their class's
  `opacity` (UI-29): shadowed ticks, a ghost needle, faint gridlines and a
  translucent flow line, nothing pre-mixed against the card beneath.
- `tank-fill/` — `components.py`'s `tank()` (UI-43, issue #774) on its own:
  a `polygon` (UI-50) mixing two literal corner points with one `repeat`-generated
  wave, filled via `fill-color` (decoupled from the outline's `stroke-color`),
  animating for real off `g.uptime` rather than a frozen ripple. `espresso/`'s
  Water card is the only other real caller - both are POC
  (lumilang/CLAUDE.md's FMT-3).
- `clock-face/` — a classical dial: twelve `line` ticks (`components.py`'s
  `dial()`) and three hands (`hand()`), hour, minute and second, each bound
  to real state (`h12m`/`mm_n`/`sec_n`). The tick ring's `ticks` shape
  (independent radial segments, not a connected polyline) and the
  shared-anchor mechanism both worked out for issue #363's clock face.
  `clock-face.state.json` and two further times
  (`clock-face-noon.state.json`, `clock-face-quarter-past-three.state.json`)
  let a reader set the time and see it reflected.
- `meadow_cats_clock/` — an idle clock as a painted scene, generated by
  `@lumilang/scenes` from its meadow ingredients (meadow, flower
  cluster, seated cat, outlined digits, veil, night sky): HH:MM read from
  the panel's own clock (`g.time.*` globals), each digit a stroked glyph
  picked by `hidden`, and the hour bringing a dusk veil and a night sky
  with fireflies. Cats blink and a tail flicks from `g.uptime`, a step at a
  time through one `binding` per widget. No state: the docs page feeds the
  reader's clock as a panel's firmware does.
- `system_monitor/` — the panel's own health, the way a task manager shows
  a computer's: free internal memory with its lowest point and largest
  free block, free PSRAM, the last half minute as a trend, the cores' load and the chip's
  temperature. Each figure is a `g.sys.*` global the panel's firmware
  feeds once a second while the screen declares one, read in text, a
  `bar` and a `poc-trend`; where a panel has no such figure the declared
  default shows.
- `energy-flow/` — three sources feeding a house: every link is a `line`
  with a `route` (UI-37), so the document names no coordinate and the same
  file draws at 320x240 and 480x320, and each link carries a `flow`
  (UI-36) whose speed is the wattage it is bound to. `route-gap` set once
  on the root, kept between painted edges of three different stroke
  weights.
- `sprinklers/` — a garden plan whose valves and sprinklers a finger turns on
  with no server: each valve and head is one panel-local key (`valve.*`,
  `switch.*`), a head runs only while its zone valve is open, flow dots run
  along an open valves pipe and a running heads throw, and lawn, beds and
  wet patches are one cached shapes group.
- `espresso/` — an espresso machine's screen, and the motion model's worked
  example (UI-35): a boiler arc and a pressure needle that sweep because
  they are bound values, a pill whose colour eases because of one
  `transition`, a pour that is a `route` and a `flow` at once, and a `trend`
  (UI-38) of the shot volume that the device itself keeps. Two motion words
  in the whole document and no duration anywhere. Also **the example to read
  for `when`** (TOUCH.md rule 15): the same file composes on 320x240, 480x320,
  800x480 and a 240x240 disc, because what can be relative is relative, what
  the renderer will not take relative is millimetres plus a size-class patch,
  and a smaller panel is told which parts to drop. Its `NOTES.md` has the
  three rules and what adapting costs in DRAM.
- `window-blinds/` — a motorised venetian blind, and the caller `repeat`
  (UI-51) and expr-bound `height` (UI-41) were both built for: nine slats from
  one `repeat` node, each computing its own edge on the device from
  `i` and two bound scalars, so the blind moves continuously (46/51 and
  46/46 distinct pictures over a full drop/tilt sweep; the stack stops
  squeezing in the last 10% of travel) instead of popping between held
  pictures. Graded clean by `uicheck` at 320x240, 480x320 and
  800x480 - no `round` class (NOTES.md says why a fixed-pixel window
  cannot fit one). The buttons emit (PLG-92); on the docs site
  the page owns the motor they start. `NOTES.md` has the expr formula and
  what it costs against the class-flip original it replaced (issue #787).
- `heatpump/` — a heat pump's screen, built from
  `research/screens/heatpump.md`'s mockups (#732): two branches in one tree,
  `dashboard` (card-based, rect) and `round_face` (concentric `arc`s plus a
  `line.needle` target notch, the mockup's own round composition), each
  `hidden` unless the device is or is not `round`. One mode key colours the
  headline, the round gauge's lit arc and which of flow/return reads warm,
  through a nested `class` condition. Confirms two gaps beyond H1-H4
  (heatpump.md's own survey): a `bar`'s fill has no per-node colour key, and
  a `line.points` sized by `grow` inside certain `when`-conditioned
  ancestors silently fails to draw (`lumilangcheck` warns; both documented in
  `NOTES.md` with the working, millimetre-stated fallback used here).
- `excavator/` — a crawler excavator's working screen: the machine from the
  side in a cut of earth, its boom, arm and bucket each one `path` placed by
  `at` and turned by `rotate` over three eased joint angles, turned by finger
  about its pin through a relative `angle` drag on a box centred there. The
  reach and depth of the teeth are measured on the drawing; the load in the
  bucket is held against the rated load at that reach, a dashed line marks
  where it runs out, and past it a red striped plate with a warning sign says
  so. A top view slews by finger. Wide and square, English and German; a
  state file per pose (digging, boom high, full reach, transport) and one
  with an overload and hot oil.
- `energy_house/` — a home's solar, battery and grid as a cut-away house:
  line pictograms, each one `shapes` widget in a millimetre box, placed by
  `at` on a stage; every link one `shapes` group whose dots read `g.uptime` and
  a signed power, so the sign of a Home Assistant reading turns the flow
  round on the panel. A state file per case (day, night, import, idle); the
  pictograms and links are `@lumilang/scenes`' house helpers (`generate.mjs`, a registry entry with bounded parameters), shared with `heatpump_house/`.
- `heatpump_house/` — the same plant as `heatpump/`, drawn rather than
  tabulated: where `heatpump/` is cards of readings branching by `when`,
  this is a schematic in `energy_house/`'s house. Two rooms with their
  radiators, the hot-water cylinder and the outdoor unit are line
  pictograms, one `shapes` widget each, every reading at the thing it
  belongs to. A flow and a return pipe under the floor carry `flow` dots to
  whichever consumer is served, warm out and cool back, the colours swapped
  while it defrosts. A relative drag in a room moves its target, a tap on
  the cylinder boosts the hot water, a key steps the mode; a round panel
  draws one room over the unit and cylinder. `test_boards.py` grades it on
  the five panels in every state case, `test_taps.mjs` its taps and drag.
- `living_room/` — a living room seen from the front, drawn as vector shapes
  in four `shapes` groups: a window with plants and a radiator, a door, a
  sofa on a zigzag rug, a coffee table and a big table in front. Three
  pendant lamps are conditions on `lamp1`..`lamp3` (class swap and a hidden
  glow) with 8 mm tap boxes that report `light.toggle`; two roller blinds
  are a polygon whose far edge is an expression of `blind_w`/`blind_d`, each
  with a relative drag box that reports `cover.set` and a percent chip.
  Generated by a pure ES2020 `living_room.gen.mjs` beside it. `test_boards.py`
  grades it on 480x320 and 800x480, `test_taps.mjs` its taps and drags.
- `gaudi_house/` — a home's energy and its heat pump as one house in Gaudí's
  Barcelona, two documents from one generator (`gaudi_house.lumi.json` and
  `gaudi_house-heatpump.lumi.json`, a header tab on each emitting
  `screen.energy` / `screen.heatpump`): a dragon-back roof whose right half is
  the solar array, a trencadís garage arch holding the inverter, battery,
  wallbox and a car in four states, a bone column for the grid and a gatehouse
  for the heat pump, all free-hex polygons in ten `shapes` widgets. Flows are
  vines whose width steps with power and whose arrowheads are hidden by sums of
  0/1 terms. Drawn for 480x320 and 800x480; `NOTES.md` has the state keys and
  what its polygons cost.
- `carousel/` — a wall panel's room picker: five real rooms, one full-width
  card per swipe. `"scroll-snap": "child"` (SPEC.md §3) had no real caller before
  this — only `lumilang/fixtures/each.lumi.json` and `each_paged.lumi.json`
  set it, both on an `each`-bound list scrolling *vertically*. This is its
  first worked example, and a different shape from either fixture: a small,
  literal, horizontally-scrolling `row` (`scroll: "x"`), each card `w:
  "100%"` of the container's own content box so exactly one shows at a
  time. Proved on a real QEMU drag, not a single frame: `NOTES.md` has the
  before/after `tree` dump showing the view settle on a card boundary
  rather than the arbitrary point the finger let go at.
- `procedural-fills/` — twelve tiles, each ONE `box` whose fill LumiLang's kernel paints from its place in the box
  (UI-134): a dithered ramp, a radial glow, a conic sweep, grain, and the marks `lines`, `grid`, `streaks` (brushed
  metal), `rings`, `spokes`, `dots` and a `dither` halftone, the last tile rounded and half transparent. No `repeat`.
- `aurora/` — northern lights over a ridge: a curtain of 48 soft lights, each a `box` in a `shapes` group whose
  class states `fill-glow` 100 and `fill-glow-at` 82 (UI-134), in one `repeat` with a conditional class, under a
  forecast. No image and no stacked copies.
- `shadows/` — nine tiles, each a node that casts its own soft shadow or glow from its shape (UI-137): a card, a disc, a
  pill, a lamp's glow (a shadow with no offset), a hard offset, a button, a two-point line, a needle and a polygon hand.
  No stacked copies; a one-bit render dithers the shadow between its two inks.
- `stone/` — five stone surfaces lit from one stated direction, each carrying an application cut into it or raised from it by that same light (a scene board on slate, timers on terrazzo, a bathroom control on marble, a house number and bell on granite, a sundial in a limestone floor driven by `sun_az`/`sun_el`): recesses with an inset shadow, raised keys with a close contact shadow that sink when pressed, engraved lettering, an e-paper twin and a measured cost each; recipes in `_stone.py`, controls in `_stone_ui.py`.
- `street_answers/` — a lamp over a table by the window: a finger pulls it up, its light reaches further in flat planes and shows what things are made of, and the
  windows across the street do as it does, each with its own delay; pulled too fast they drop their blinds, near to far; a tap switches it. Wide and square.
- `sunburst/` — a sun/flower disc: `N_PETALS` trapezoid petals, each a
  4-point `polygon` of polar points turned into place by `rotate`
  (UI-50), plus a plain `box` disc drawn after them so its z-order covers
  their inner ends (placed by `at`). A `repeat` node (UI-51) holds the
  petal, reading `value` - this instance's slot of `levels` through the
  repeat's `binding`, eased with `"ease": "follow"` (UI-49). The petal
  has a fill and no `stroke-color`, so nothing strokes it.
  `sunburst.sequence.json` is a synthetic per-petal envelope follower
  (fast attack, slower decay - `NOTES.md` says so plainly), not a decoded
  signal.
- `sunburst-tri/` — `sunburst/` with each petal ONE 3-point `polygon`,
  modelled on LVGL's music demo spectrum: a wedge whose tip is the box
  centre, hidden under the disc, out to two polar corners eased by the same
  `levels` state, turned by `rotate` from one `repeat`; otherwise
  `sunburst/`'s document, derived from its `generate.py`. Both draw each
  petal in one pass; `NOTES.md` has both animating costs, and what the hidden tips cost. The docs index shows it behind a switch on `sunburst`'s
  card, which opens on `sunburst`.
- `watch-launcher/` — a watch-style launcher, round by default: eight
  buttons from one `repeat` node on a `fill` box, each placed by `at` at a
  polar position whose angle is `i*360/total`, taking its icon and its tap
  verb from string arrays through `repeat.binding` (UI-51). The buttons sit
  under TOUCH.md's 6 mm floor with a stated `note` - eight fit about 4 mm
  each on either round panel. `test_launcher.py` grades it with `uicheck` at
  240x240/188 dpi and 466x466/461 dpi; `test_tap.mjs` taps every button
  through `render.wasm` and checks the verb it emits. A relative `angle`
  drag on the ring spins it (`spin` joins every angle, UI-57), settling one
  app per step, and a tap still opens the app it lands on.
- `margin/` — room outside one child: `margin` and its sides add to the
  parent's `gap` beside that node alone, with no node of their own.
- `bind/` — a slider and an arc `bind` one local key, in steps of 0.5: a bar and a
  label follow the finger in that frame, and nothing is reported (UI-57).
- `slider/` — a volume slider from three boxes: `drag.x` on the track
  writes `vol` on the panel as the finger moves (UI-57), a fill sized
  `vol * 1%` (UI-55) and a thumb placed with `at` follow, the thumb lights
  through a `{"state": "dragging"}` look, and `on.drag-end` reports the snapped value.
- `light_detail/` — a ceiling light whose controls show only while it is on:
  `drag.x` writes `lvl`, an "Off" badge and a detail panel each show by their
  own `hidden`, flipped mid-drag; the detail panel, once built, is kept
  hidden and shown again without a build (#1769).
- `hit_shapes/` — a star and a U that take a press where they are drawn:
  `hit` lists the convex pieces each outline was cut into (a pentagon and five
  tips, three rectangles), a tap anywhere in their union flips the shape's key
  and a tap in the U's notch does nothing (UI-88). The polygon inside each box
  is only the paint.
- `level/` — a vertical tank level: `drag.y` growing `to-top`, the water a
  percentage height stood on the floor with `at`.
- `coalesce/` — `||` and `&&` in an expression: a bar that shows half until a
  reading arrives (`level || 50`), and two pills lit by `door || window` and
  `door && window`.
- `touch_arbitration/` — tap over drag over scroll, live: a register of
  taps, drag values and `pressed` flags on local state beside a scroller
  holding a blind with a tap inside it, a slider, a tap tile and Home
  Assistant's cover tile; `panel/test/test_touch_arbitration.mjs` drives it.
- `stepper-hold/` — a setpoint stepped by two 16 mm keys: a tap steps half a
  degree, a hold runs (`on.repeat`, every 200 ms, at most 50 steps), clamped by
  the `set`'s expression; only the Set key reports.
- `button-events/` — what a finger's press delivers, one control each and each
  counted on the panel: a `tap` at the lift, a `hold` that ends the press, a
  held `repeat`, a `drag.pressed` key that is 1 only while the finger is
  down, and the list pulled down past its start (`on.pull`, UI-207); `host/test/test_lumilang_press.c` walks it (SPEC "A press, from
  touch-down to lift").
- `text-entry/` — three `input` fields the panel's own keyboard types into:
  a network name bound to state, a password drawn as bullets and refused a
  `value`, a door code from the number pad that keeps its leading zero;
  `min-length` holds enter back, `on.submit` reports the text.
- `text-list/` — a `text` that is a list of parts (UI-132): a start time dragged
  along a lane reads `07:45` from the minutes the finger writes, a count reads
  `2 of 4 home`, and `step` and `digits` fix the decimals and the zero-fill of a
  number in a line (`1.20 kWh`, `21.5 °C`), each one label.
- `choice-fields/` — a `select` (the mode: a list the field opens, two
  columns for six options) and a `segmented` row (the fan, picked in place);
  each reports the option's value, shows its label.
- `number-entry/` — three `kind: "number"` fields on the number pad: a bound
  setpoint with one place (a point key), a whole-minute timer, an offset below
  zero (a sign key); enter reports a number inside `min`..`max` or nothing.
- `xy-pad/` — a camera aim pad: `drag.x` and `drag.y` write `pan` and `tilt`
  from one finger over their own ranges, and the puck's `at` inverts them.
- `instrument_radar/` — a sweep radar scope in one `shapes` group: a beam
  and a twelve-wedge trail fading by `opacity` over the rings, whose `rotate` reads `g.uptime`, range rings and a
  field-of-view sector drawn in units of the box's shorter side
  (`min(vh,vw)`) so it is round on every panel, and eight targets from
  bearing and range arrays that flare by a class pick as the beam passes.
  Fed by a presence radar or, in its `flights` state, by aircraft around
  the house. Redraws every frame over a cached layer of what does not
  move (`NOTES.md`).
- `instrument_attitude/` — an attitude indicator for caravan levelling or a
  boat's heel: `pitch` slides and `roll` turns the ground, horizon and
  ladder, a mask in the page colour makes the circular window,
  and the levelling advice sits beside the dial as upright labels.
- `instrument_ais/` — a chart plotter: AIS targets from bearing, range,
  course, speed and kind arrays drawn as course-turned triangles with
  six-minute vectors, a coastline and rings that one `range` key rescales,
  and one `up` key turning the chart between head-up and north-up.
- `parking_apron/` — a garage parking aid as an airport marshaller at night,
  the first of six `parking_*` screens that read one key, `d` (cm to the stop
  line), in the same four zones, each with a state file per zone
  (`_parking.py`): his lit wands swing from a green V through amber to a red
  cross by expressions of `d`, ten bar lamps light from one `repeat`, the
  readout is drawn in seven polygons a digit, and the night behind him is
  one `cache`d box. Refused where the firmware has no patterns (`boards.json`).
- `parking_tennis/` — the same aid as the tennis ball on a string, seen from
  the side, for 800x480 only: a finger pushes the car or the server rolls it
  in, its body pitches by the gaps between eased copies of `d`, the ball swings
  from its hook when the glass hits it, the sign turns on its rod between five
  faces, and the bulb's light stays put as the car passes under it.
- `parking_chart/` — as a harbour pilot's chart: a launch eases along a
  leading line to her fender, mooring lines pull taut, a red stamp says STOP,
  and past the line a `while` loop on the root throbs the table under the
  sheet. Paper in hex, the same in both themes. Refused where the firmware
  has no shadows or patterns (`boards.json`).
- `sundial_house/` — a house whose turning is the day: one relative spring drag, `look`, sets the hour, and the
  camera's angle, a cast shadow that points at now, sixteen shade ramps with their levels in hours, a dithered air in steps,
  lit windows and their light on the ground follow from it. Its things are touched where they stand (roof, battery, car, chimney,
  windows, door): the world glides aside and the answer comes up beside them. A square composition of its own (`-square`), German (`-de`).
- `evening_lamp/` — a dark living room lit by pulling a pendant lamp: one key, `level`, places the lamp, picks every
  surface's colour from a 26-step class ramp and raises the shadow a still life throws on the wall; a second light that
  mixes with it, and a square composition of its own (`-square`).
- `parking_gauge/` — as one machined dashboard instrument cropped by the
  panel: a needle turned by `rotate` on an eased binding over a scale that
  opens up through the last metre, nickel from conic ramps under `fill-pattern`
  rings and spokes, a ruby lamp whose glow is a coloured shadow, odometer
  drums. Refused where the firmware has no shadows or patterns, and on a
  32 KB pool for its budget (`boards.json`).
- `parking_hud/` — as a phosphor docking scope: tunnel frames, chevrons and
  cross bars from `repeat`s whose points are expressions of eased bindings, in
  units of the glass's shorter side, a port that grows as the car closes and
  an alarm on `g.uptime` past the line. Draws on every board.
- `parking_diorama/` — as a 3D night diorama: three `shapes` groups sharing one
  `camera` hold the garage, the car and the lamp in metres; the car's group
  moves by its camera's `position`, each surface picks one of three light
  moods by `d`, and the sign's word lies on its case with `on-face`.
- `std-instrument/` — the round cookbook's thermostat I1 written on the
  `std` library (`"use": {"ui": "std@2"}`): bezel, shadowed batons and
  lance, and dome are one instance each, their colours passed as parameters;
  it draws the hand-copied face (`std-instrument-copy.lumi.json`) pixel for
  pixel on both round boards (`test_identical.py`).
- `backdrops/` — twenty-one documents from the shared `_surfaces.py`: materials
  the panel paints from each pixel's place (a lit face, a state wash, brushed,
  engraved, grille, halftone) on the wall, a confined plate or band, a
  button's platter, a level bar's column and the box behind an arc; plus the
  shapes-built hatch and machined bezel, a blank page, and two `g.uptime`-driven
  ambient accents (a drifting dot, a radar sweep) kept outside the backdrop's
  `cache`. Theme tokens only, the static part in one `cache` box, each recipe's
  cost in frames on an esp32c3 in `NOTES.md`; `lumilang/BACKDROPS.md` says which to
  use where.
- `rain/` — a precipitation now-cast: 121 candidate streaks over a cached
  sky, each shown only while its own hash, scaled to 8 mm/h, clears the
  live rate, so the field's own density is the reading; every streak leans
  by one bound wind expression, never per-streak noise. The rain-streak
  recipe (`lumilang/RECIPES.md`): density-gated visibility by rand().
- `apiary/` — a hive monitor: 180 hexagons, every one drawn, each hashed
  against the stores reading (weighted heavier near the top of the frame)
  to pick its fill, so the capped fraction across the whole comb IS the
  stores percentage. The capped-fraction recipe (`lumilang/RECIPES.md`):
  threshold-gated class by rand(), the honeycomb flagship.
- `stargazer/` — tonight's sky on a round panel: 121 candidate stars
  placed, sized and classed by three independent hashes so none correlate
  into a lattice, thinned as cloud cover rises - the mirror image of the
  rain-streak recipe (`lumilang/RECIPES.md`'s `hidden_above`).
- `composites/` — six scenes that layer two or three backdrop materials under a reading: an engraved thermostat dial under
  a heat or cool halo, a media controller's brushed faceplate and a speaker grille that lights while it plays, a lock's
  brushed backplate with a knurled thumb-turn and a state ring, a washing machine's chrome door ring around a glass
  whose mark follows the cycle, a battery ring beside hourly columns hatched where forecast, and a weather card whose
  sky, precipitation mark and icon follow one condition. Each draws on a round 240 and a 480x320, text
  only on the ground or a flat chip, and has a `-c3` twin without marks for the esp32c3; `NOTES.md` gives each layer's
  reason and cost.
- `metal/` — two metal finishes from `_metal.py`: a brushed steel faceplate (the highlight a band across the grain, a
  glint that fades out under the reading window, a bezelled window with a level bar) and a turned aluminium knob (a lobe of light, a rim that slopes into
  the face, a dished cap). Shown as a hi-fi amplifier front on one metal wall, in both themes, and as a two-up sheet. A ladder of theme
  tokens per theme, the static metal in one `cache` box, each finish's cost in frames in `NOTES.md`.
- `ball_and_ring/` — a thermostat for round glass that warms and cools: one
  `repeat` of dots whose size counts in the direction from ball to ring and
  whose `class` follows it, red or blue, a wave whose colour is the sign of an
  eased `binding`, and a key the server may leave out.
- `thermostat_glass/` — a thermostat as one surface of warmth, composed for
  round, square and wide glass: a `polygon` whose points read a few eased
  `binding` numbers, a relative drag that lifts it, a ripple and a drop when
  the room arrives, a night valley on wide that a finger sets, an off sign to
  tap, and figures rolled from `path`.
- `thermostat/` — a thermostat: `drag.angle` over a 270-degree gesture range
  onto 16-30 °C in 0.5 steps, the ring an `arc`, the dot's `at` the inverse
  mapping, a dead zone at the centre; + and - keys whose `set` computes
  `clamp(sp ± 0.5, 16, 30)` on the panel, an `emit` beside it reporting the
  value, and a `{"state": "pressed"}` look.
- `press_track/` — a finger held on the glass, from touch-down to lift
  (UI-91): a day of humidity scrubbed with `drag.start: press`, the hour's
  reading in the header through `drag.pressed` and put back by
  `release: restore`; a slider's value bubble; a colour strip answering
  where the finger lands; a card held to peek, `pressed` alone. A second page
  lets go on its own: a joystick and a fader with `release: spring`, a
  slide-to-unlock with `threshold` and `on.threshold`, a dial with
  `release: fling`. What a finger writes shows through `while` looks. The
  cockpit that was its third page is `flight_controls/`.
- `flight_controls/` — a cockpit flown by the finger (UI-91): the attitude
  indicator (`_instrument.py`'s dial, no ease, no hidden rungs) is an
  `x`+`y` stick from touch-down that springs back to level with
  `release: spring`, a small pad on the same keys lets go with `restore`
  instead, speed and altitude tapes whose trend bars read the stick, and a
  relative drag on the heading tape keeps its bug. Round hides the tapes.
- `mixer/` — a mixing desk's EQ knob and channel fader: `drag.angle` over
  300 degrees onto -12..+12 dB in 0.5 steps, read by an indicator `line`
  whose `rotate` binds the value, and `drag.y` placing a fader cap with
  `at`; both light through a `{"state": "dragging"}` look and emit on `on.drag-end`.
  The LED meter beside the fader is `_meter.py`'s `vu_meter` component,
  the one audio_mixer's strips show: one `shapes` group of ten cells whose
  level reads `g.uptime`, `rand` and the fader's own key, so it moves with no
  server at all.
- `audio_mixer/` — a four-channel mixing desk on the 7" 800x480 board,
  built from components (UI-58): `channel_strip` is defined once and used
  four times, and holds `knob`, `fader` and `vu_meter` components of its
  own, every state key and verb scoped by the instance's id (`ch1.fader.v`,
  `ch1.fader.v.set`). A master fader reached as the global `/master.v`, and
  a horizontal cross fader whose `xf` reaches each strip as its `xfade`
  parameter, an expression, so the A and B meters follow it.
- `sonos_mixer/` — a speaker mixer on all five boards: a `strip` component
  written out per slot (twelve, the pool's share), `hidden` by the speaker
  count `n` in state; strips with a `min-width` in an `x` scroller with
  `scroll-snap`, so how many sit side by side follows the glass; a `checked`
  select key per strip writing `/sel` with `set` and reporting it, and a
  detail row with the selected speaker's treble drag and play key. An
  unavailable speaker is `disabled`: greyed, and its fader takes no finger.
  `test_sonos_mixer.py` holds it clean on every board with 3, 6 and 12
  speakers.
- `physical_controls/` — hardware drawn on glass as thirteen components
  (UI-58): push dome, jewel lamp, bat toggle, rocker, flip-guarded toggle,
  key, chicken-head selector, knob, fader, gauge, compass, VU meter and
  seven-segment readout, every part a `shapes` child (UI-59). Materials
  (black plastic, aluminium, ivory faces, one amber accent) are fixed
  colours and only the faceplate follows the theme, lit from the upper left
  in both modes; a press swaps two drawings by a `while pressed` opacity
  look, no transform layer. `-amp` composes an amplifier front panel;
  `-instruments` the four instruments.
- `room_scene/` — a living room drawn in two `shapes` widgets whose
  fixtures are the controls: transparent targets over the pendant, lamp,
  TV and window, each reporting `_room.py`'s shared verbs from its
  entity's id (`light.toggle` from `ceiling`), the blind a relative drag
  as tall as its rail's travel with a hold to toggle, the pendant's
  brightness in halo rings, and fewer targets on compact and round panels.
  `test_room.mjs` operates it through render.wasm; `test_room.py` holds it
  on five boards in four states through `_roomcheck.py` (lumilangcheck, clip,
  grab, targets, budget), which the other room examples share.
- `ha_concepts/` — Home Assistant widgets as concepts native to Material
  (`enamel`) and Glass (`lumen`): 17 concept documents, each drawing its
  states side by side at its 3.5-inch cell size, and a home page per look
  at 480x320 and 800x480. Whole-tile relative drags with a clipped polygon
  fill, corner radius as a `while` look on the drag's `pressed` key, a tone
  layer lighting a Glass platter, a feathered `RGB565A8` art bleed. One
  state file for all 21 documents; a theme message per look and mode
  beside them. Several interactions cost more than the integration's own
  tiles, recorded in its NOTES; `docs/` draws the pairs on `?page=concepts`.
- `room_glass/` — `room_scene/`'s room and controls in the Glass look: a
  `cache`d wall holding a soft glow wallpaper (one A8 disc in a `glow`
  component, tinted) and every part that never changes, frosted
  translucent parts with an `outline` rim, and fixture glows whose `level`
  picks a snapped `while` look instead of a rebuild. One document for dark
  and light; renders.conf draws it in `lumen`, the theme message beside it.
  `test_room.py` holds it on five boards in four states through
  `_roomcheck.py`.
- `garden/` — a garden whose beds are its irrigation valves: soil coloured
  by moisture, plants that droop when dry, sprinklers stepped on `g.uptime`
  while a valve is open, a sky of flat bands with clouds by cover and rain
  from the rain sensor, and a lamp that lights the lawn. The outdoor pieces
  are `_scenery.py`'s; `test_garden.py` holds it on five boards through
  `_roomcheck.py`.
- `orchard/` — an orchard plan whose three blocks of trees are the switches of their frost fans:
  a transparent box over each block, a throw of warm air in a `shapes` group per fan that is hidden while its key is
  0 and turned one step a beat through a binding held at 0 while off, a rime layer over every block whose fan is off
  while `frost` is 1, and 72 trees as one nested `repeat`.
- `room_iso/` — a living room as its own control surface, drawn in 2:1
  isometric projection by its generator (world coordinates through one
  `iso()`), polygons in one `shapes` widget shaded by face. Transparent
  targets over the drawing tap the pendant, lamp and TV, drag its cord to
  dim it and drag the blind; the blind, the pool of light and
  the window's sky are bindings of `_room.py`'s shared keys, so a server's
  change moves the picture as a finger does. `test_room.py` holds it on
  five boards in four states through `_roomcheck.py`.
- `music-player/` — an unconstrained design, not the house style, paired
  with a gap list of what a card this ambitious cannot build today: no
  image node, no polar positioning when it was drawn (the rays are one
  sunburst polygon; `at` and `rotate` have since closed that gap),
  and icons the curated font subset lacks. `NOTES.md` has each.
- `room_pixel/` — a living room as an isometric pixel-art scene you control,
  on _room.py's contract: an art grid whose pixel is a whole, even number of
  device pixels on every board (a sizer per size class; the round panels'
  from millimetres), the 2:1 lines as `repeat` rows and columns in `shapes`
  groups, and 7 mm clear targets over the drawing. `test_room_pixel.py`
  holds it on the five boards: lumilangcheck, the tree's judgements, the
  targets each board keeps, and every art pixel one flat colour.

## Home Assistant widgets

On the docs site's own page, `?page=ha`, grouped by `docs/src/groups.js`'s
`HA_GROUPS`; every other example is on the index.

- `ha_widgets/` — a tile for each Home Assistant domain, built from
  components (UI-58): the `ha` library, `lumilang/lib/ha/` (FMT-5), defines each widget
  family once, and every `ha_widgets*` page imports it as `ha` and instances them per entity. This page holds the thirteen
  domains a tap acts on: `tile`'s tap flips `<id>.on` with `set` and reports
  `<id>.toggle` through the `emit` beside it; `tile_run` reports a one-shot
  `<id>.run`; the `screen` tile is a `nav` to the next page.
- `ha_controls/` — a living room in Home Assistant's own tile cards: two lights
  and the blinds with a slider, a fan and a television to switch, two scenes; by
  day and by night, in English and German, on a square and a wide panel; on a
  round one everything lies at an angle and a radius, the slider an arc along the rim.
- `ha_widgets_readings/` — the catalogue's other thirteen domains: `tile_info`
  draws each instance's own `state` text and lit `on`, a tap reporting
  `<id>.more`; `tile_picture` is the camera's and the image's picture, an
  `image` bound to `<id>.picture`. Two pages because 26 tiles overflow LVGL's pool.
- `ha_widgets_sliders/` — the catalogue's double-width cards, switches and
  sliders: `ctl_switch`'s knob eases to the `on` a tap sets, `ctl_slider`'s
  drag writes `<id>.v` and reports `<id>.set` once on release (UI-57).
- `ha_widgets_keys/` — steppers (`clamp(v + step, lo, hi)` over the
  instance's own parameters), a chooser stepping `sel` through a state array,
  and one key-row component per domain, each verb written in its body.
- `ha_widgets_media/` — volume with a mute that swaps its glyph, four
  written-out mode keys (a `set` may not read a repeat's `i`), and the run
  key of scenes, scripts and buttons.
- `ha_widgets_tall/` — the two-row cards: a cover's keys over its slat tilt,
  its position over its tilt (one `_slider` nested twice, each with its own
  key and range), a thermostat's setpoint over its modes, whose head row's
  `nav` opens `ha_widgets_climate/`.
- `ha_widgets_climate/` — the thermostat card as one component on a page of
  its own: a back key whose `nav` target is a parameter, power in the top
  bar, the setpoint, the modes, and fan and swing as segmented rows.
- `ha_widgets_light/` — a light card (a standing slider, `drag.y`
  `to-top`) beside a colour card whose hue track is one `shapes` widget of
  ten cells (UI-59) and whose white track is a two-stop gradient; stacked
  and scrolling on a compact panel.
- `ha_widgets_effects/` — a light's effects card and, over it, a layer
  (SPEC.md §11) holding a `picker` component: its rows set and report the
  choice, its check key and a tap outside set it closed.
- `ha_widgets_group/` — a light group's lamps, one `lamp` component each,
  whose ellipsis key reveals a hue row by a `set` the panel keeps.
- `weather-epaper/` — a full-screen weather panel for 1-bit e-paper: fourteen conditions drawn as whole-pixel shapes from one code, five days, the next 24 hours as a temperature line over rain bars, the place, and yellow on a glass that has it.
- `bin_day/` — which bins go out tonight, for 7.5-inch 1-bit e-paper, in English and German: a lamp-lit street at night with the bins at the kerb, the same street by day with the next ones by a fence, the bin's name and weekday drawn as outlines, the week from today as seven tiles, and one `Done` key.
- `hero-calendar/` — the next day with events of a calendar beside the weather, for 1-bit e-paper: one card for the next day with events (inverted when it is today or tomorrow), a picture for each event chosen by a keyword table given with the screen, fourteen days and the four days after it, from a `state_for` that takes a date, a list of events, a weather reading and that table. Kept over the examples' size and bound-property limits on purpose.
- `door-today/` — the day at the front door for 1-bit e-paper: the sky over the street drawn as an engraving in two inks from one weather code, the temperature in large figures drawn from baked outlines, what to take along, today's appointments and the next four days, in English and German.
- `epaper-departures/` — the next trams and buses at the front door for 7.5-inch 1-bit e-paper: when to leave in large drawn figures, the line as a map with the next tram on it, and four departures with their minutes.
- `epaper-energy/` — the house in section for 7.5-inch 1-bit e-paper: each room's temperature and humidity over its furniture, the solar roof, the cellar battery and the heat pump, and the day's energy as totals and an hourly chart of use under the roof's output.
- `epaper-calendar/` — the kitchen wall's month for 7.5-inch 1-bit e-paper: today as a large figure, tonight's bin drawn with its symbol, and a grid where each collection is a shape; one key says the bin is out.
- `epaper-workshop/` — a print job in the garage for 7.5-inch 1-bit e-paper: the printer drawn with the part growing layer by layer, the time left in large figures, and the door, batteries, freezer, air and tank as signed rows.
- `epaper-room/` — the study door's sign for 4.2-inch 1-bit e-paper: taken or free in one band, until when in close-set drawn figures, now and next, and a key that books the room.
- `epaper-shopping/` — the shopping list for 4.2-inch 1-bit e-paper: ten lines in two columns, each a stop the keys walk, crossed off with a stroke the length of the word.
- `ha_widgets_weather/` — the weather tile's day columns and the weather
  card's hours and day rows, `repeat`s over the server's arrays; each day's
  range is a bar placed by `at` and sized by expressions over two numeric
  arrays on one scale for the week.
- `ha_widgets_nowplaying/` — the media card: title, artist, a progress
  fill, the media key row and the volume row; the album art an `image`
  bound to the key the server fills with its link.
- `ha_widgets_camera/` — a camera full screen: one tappable frame asking
  for a new picture, an `image` bound to `cam` as a camera link binds.
- `ha_widgets_history/` — a sensor's day as sixteen bars in one `shapes`
  widget, a drag moving a cursor that picks the reading a label shows, and
  an on/off timeline of boxes sized from an array.
- `ha_widgets_lock/` — a lock card: a face green or red by a conditional
  class, lock and unlock keys that set the state they ask for and report it.
- `ha_widgets_alarm/` — an alarm keypad: the code built on the panel by an
  expression per digit, drawn as dots in one `shapes` widget, and reported
  once as `sent` while the panel clears it.
- `ha_widgets_header/` — the header bar over a page of tiles: chips from a
  `repeat` over two arrays in a sideways scroll, and a bell that raises the
  alert, a layer, by setting the global `/alert.up`.
- `ha_widgets_settings/` — the settings screen: a slider, a switch, a
  stepper, text rows and a restart that asks for a second tap, two keys in
  one place each hidden by the other's condition.
- `pages/` — four existing examples as the pages of one document (page 1 `ha`
  library controls under its header bar, 2 `mixer/`, 4 `living_room/`, 5
  `clock-face/`'s dial as a component; the request named no page 3), each read
  from its own committed document by `_pages.py`. This variant shows a page
  while a local `page` key names it (`hidden` per page builds nothing) and
  tappable dots set it. `measure.py` takes `NOTES.md`'s memory table (wasm32
  heap and pool, host Ir, the CAP-1 charge) for each page alone and every
  variant; `test_pages.mjs` switches pages and works one control a page in
  every variant. `pages_sonos/` puts `sonos_mixer/` on page 2; it was refused on every board (238 widgets, 117,165 B charged against 90,976 free) until the budget charged the dearest page rather than all four (#1445), and now opens at 154 widgets, 70,818 B. Mechanisms and limits: `research/page-navigation.md`.
- `pages_sonos/` — `pages/` with `sonos_mixer/` as page 2; refused on every board until the budget charged
  the page a key shows rather than all four (#1445).
- `pages_carousel/` — the four pages in a `scroll: x` + `scroll-snap: child`
  row: follows the finger, builds every page, dots inside each page because
  the scroll position is not state (#1446); a fast flick skips pages (#1460).
- `pages_scroll/` — the four pages in a `scroll: y` column, no snap.
- `pages_snap/` — the same column with `scroll-snap: child`.
- `pages_overview/` — page 0 a grid of keys setting `page`, each page a back key.
- `pages_drill/` — page 0 a list of rows setting `page`, each page a back key.
- `pages_sheet/` — `pages/` plus a `layers` sheet raised by a key, its list an
  `each` (only the rows in view built), closed by a key inside it because a
  layer's `on.dismiss` drops `set` (#1459).
- `torture_home/` — a stress document: six pages of existing examples in one 258 KB document (ha_widgets tiles
  and climate card, energy_house beside a 14-breaker fuse box built from one `breaker` component, the
  turntable house, audio_mixer, flight_controls, weather-epaper), every imported document a component used once so
  its ids, keys and classes are scoped by its instance; a header menu `set`s `/page` from inside a `menu_key`
  component. Its dearest page is charged 77.9 KB of the 84.8 KB pool. `torture_home_full/` puts every
  ha_widgets_* card on the overview (390 widgets, 213 KB). `measure.mjs` takes each
  page's figures on five board classes, a menu tap and a turntable drag from a pinned render.wasm bundle.
- `torture_home_full/` — `torture_home/` with every ha_widgets_* card on the overview, 390 widgets in a 213 KB document;
  lumilangcheck accepts it, and the boards with too little heap to build it hold the refusal in `boards.json` (#4259).

## Art

Documents drawn after a painter or a genre rather than to fit a board; the docs site
shows them on a page of their own. Each house draws the same energy and
heat-pump home against the same keys and five readings (`_art.py`), with a
local `view` key switching its two screens; each `generate.py` is its
painter's own builder.

- `mondrian_house/` — a De Stijl grid: devices as flat colour cells between
  black bars, readings in white cells, dashed flows along the bars.
- `picasso_house/` — cubist planes seen from several sides, each device
  drawn vivid over a quiet silhouette in its own view.
- `lichtenstein_house/` — a comic panel: black-outlined primaries, speech
  bubble readings, a sky of Ben-Day dots as hundreds of boxes in shapes groups.
- `hokusai_house/` — a woodblock print: the Great Wave, Fuji and banded
  clouds in Prussian blue on cream paper, readings in cartouches.
- `monet_house/` — an impression: haze, willow and water-lily pond as
  hundreds of seeded dabs, the house reflected in the water.
- `vangogh_house/` — the Starry Night over the Yellow House: swirls as lines,
  flows whose stroke thickens with their power.
- `hundertwasser_house/` — no straight lines: patchwork facade, onion domes,
  trees growing from the roof.
- `dali_house/` — a surreal plain: the array on stilts, the transformer on
  long legs, long shadows from a low sun.
- `klimt_house/` — Klimt: gold-leaf facade of ornaments, a tree of life for the grid.
- `kandinsky_house/` — Kandinsky: circles, triangles and dotted flow lines that thicken with power.
- `matisse_house/` — Matisse: paper cut-outs in flat colour, flows as thick black strokes.
- `escher_house/` — Escher: a tessellated grey print with an impossible-triangle inverter.
- `warhol_house/` — Warhol: a four-panel screen print in clashing colour.
- `magritte_house/` — Magritte: a night street under a day sky, floating bowler hats.
- `haring_house/` — Haring: dancing outlined figures on flat colour.
- `kusama_house/` — Kusama: polka dots over every surface.
- `hopper_house/` — Hopper: a late-afternoon street, a figure at a lit window.
- `mucha_house/` — Mucha: Art Nouveau halo, tendrils and mosaic border.
- `blackmetal_house/` — black metal: white line art on black with a spiky band logo.
- `thrash_house/` — thrash metal: a sunset, a skull mascot and flames.
- `doom_house/` — doom metal: a setting sun, a hooded figure and dripping slime.
- `neon_house/` — Japanese neon: a night street, every flow a neon tube.
- `illuminated_house/` — Medieval: a page of a book of hours, gold-leaf initials on the tabs, a vine border and banded readings.
- `tapestry_house/` — Medieval: a woven tapestry, flows as running stitches, millefleurs ground.
- `castle_house/` — Medieval: the house as a castle under siege, readings on banners.
- `diorama_house/` — 3D: a clay diorama, solids projected through a camera, shadows cast on the ground.
- `perspective_house/` — 3D: a two-point perspective drawing, cards on leader lines.
- `voxel_house/` — 3D: voxels, every block a lit cuboid.
- `lowpoly_house/` — 3D: flat-shaded low poly, flows as tubes routed in 3D.
- `turntable_house/` — 3D: every corner projected by an expression of a local `yaw` that a drag on the stage writes, so the panel turns the house itself.
- `turntable_house_v2/` — the same turntable written down to cost less: one shapes group per quarter of the turn holds only the faces that quarter sees, already back to front, so the panel decides almost nothing while it turns.
- `turntable_house_3d/` — the same turntable as a 3D scene (UI-104): one `shapes` group with a `camera` holds the house as solids, faces and polylines in world units, and the panel turns, culls, shades and sorts them itself; chips follow leads to points it projects.
- `slanted_chart/` — 3D: 24 hourly bars on a pitched floor, each a front, a side and a top face whose height reads a state key and that the panel shades by its light; a tap on a bar or its floor tile selects it. The same chart as a camera-less `repeat` document (`slanted_chart-repeat`) draws from one fixed view.
- `scene3d_text/` — 3D: a sign lying flat on a house wall, sheared into the wall's own plane as the camera turns (UI-135): a `label` with `on-face` and `lie` reads its quad from the solid's own face, no points written.
- `excavator_hokusai/` — an excavator's telemetry over a woodblock wave:
  boom, arm and bucket posed by expressions of three angle keys, each a
  relative drag on a handle at its joint.
- `watch_braid/` — one watch on three dials: hour, minute and second hands that each cast a soft shadow away from the lamp, a moon phase, a date window and a battery gauge, on braided wire, engraved guilloche or a satin sunray, each as a kernel document and an esp32c3 one, plus a plasma variant whose filaments are the battery level; `NOTES.md` prices every document in instructions and frames and measures the shadows.
- `aquarium/` — the panel as the front glass of a planted tank: five fish that turn as one towards a touch, from one
  point behind a chain of eases; light through its day, food, pump and heater are set on the things themselves (en, de).
- `camper_van/` — a camper van cut open by a lake: the lake is the spirit level, a wedge dragged under the tyre
  levels the van while tanks, coffee and lamp stay level, and its water, power and gas say how many nights are left.
- `kitchen_garden/` — four rows of vegetables on a summer morning, wide: the
  plants hang when their row is dry, and a finger pulls the water along the
  furrow and they stand up behind it. One dragged key moves the water at once,
  the soil a moment later and forty leaves last, all in one eased `binding`; a
  rain cloud, a greenhouse roof and the row's names are the other controls.
- `stove/` — a range from above as four kitchen timers: lids that are fans of one blade a minute over food that gets ready, a plate whose stripes end at one minute once they are tuned, and dishes that boil over with a face until one touch.
- `lever_espresso/` — a lever espresso machine cut open at tank, boiler, group and cup, all of it outlines in `shapes`
  widgets: a lever dragged along its arc with a `threshold`, cups that change places under the finger, a shot whose
  stream, colour and layers follow four numbers, steam as one `repeat`, and words and figures as outlines from
  `letters.json` (Hanken Grotesk, OFL-1.1). `plate.py` turns plate pixels into percent. One composition, 480x480, with a
  German twin.
- `washing_machine/` — a washing machine's own panel: twelve programmes that bring their limits, six setting tiles one level
  deep, time and Start always in one place, the running stages, a slide against children, and faults that say what to do;
  480x320, 480x480 and 800x480, in English and German.
- `printer/` — a 3D printer's own panel: a part that grows layer by layer as a cut solid, the head and its thread over the
  bed, first-layer height, temperatures, filament change and skipping one part of four; English and German.
