# composites

Six scenes that layer two or three of the backdrop materials under one reading, each drawn from a kind of product
that really layers them: a thermostat, a media controller, a door lock, a washing machine, a home battery with solar
production and a weather card. A single material on a single surface is the backdrop library's default; a composite
is the exception, and each one below says what every layer is for and what it costs. The scenes are functions of
`_composites.py`, which builds on `_surfaces.py` and changes nothing in it.

## What this demonstrates

- **A composite is three layers with three jobs.** The *ground* is the lit face (`lift`), one tonal step, the only
  node marked `cache`; the weather card's ground is the one exception, a wash whose hue is the condition. The *part*
  is a plate, band, key, column or ring face that carries a mark (the engraving, the brushing, the grille, the
  hatching) and is a node of the layout, so it sits where the layout puts it on any panel. The *state* is a class
  picked by one band rule from a reading, on the part and outside the cache: a flip repaints the part and what lies
  under it, never the wall.
- **State can colour the mark, not only the ramp.** The speaker grille lights its holes while the music plays, the
  washer's glass swaps bubbles for spokes when the cycle spins, the weather band draws rain as lines, snow as dots
  and fog as a halftone. One node still has one ramp and one mark.
- **Text never lies on a mark or on a ramp that is not the ground's own.** Every reading sits on the ground, on a
  flat chip (`surface_1` with a hairline) or on a key. That is also what lets a one-bit panel keep every reading: it
  has paper and ink, no ramp, so a wash behind digits would be a dither under them.
- **A halo is a ramp with three stops.** The lit ring around a reading is the ground at its centre and rim and the
  state's colour in between, so the colour sits around the chip; a one-bit panel drops the middle stop and draws the
  ground, so the state is carried there by the stroke and the icon alone.
- **One layout serves a round 240 and a 480x320.** Sizes patch with `when.round`; a node that has to sit somewhere
  else on a round is a second node, hidden on the other shape, because a patch cannot move a node. The layouts are
  for the landscape rectangle and the 240 round; a portrait panel needs its own patch.
- **Every composite has a twin for the esp32c3.** The chip draws ramps and no mark, so `composites-<name>-c3` is the
  same scene without the marks, with the lit face and the parts' tonal ramps flat (the dearest pixel and the one
  least seen); a ramp that carries a state colour stays. The part keeps its tone, rim and colour and loses only the
  mark. The generator refuses to write a twin that names a mark, and the chip's own manifest refuses the document
  and accepts the twin.
- **Motion is not in the fill.** No ramp-modulated mark, no jitter on dots, no conic, no bound fill key: a composite
  cannot animate its fill, so nothing here moves on its own; the state changes by swapping a class, and the only
  live inputs are the readings and the thermostat's drag.

## The six

Each row is a document (`composites.lumi.json` is the thermostat, the rest `composites-<name>.lumi.json`) and its
twin (`composites-<name>-c3.lumi.json`). One state file reads for all six; `composites-b.state.json` is each one's
second reading (the call flips, the music stops, the door unlocks, the cycle spins, the battery runs down, the sky
clears).

| name | drawn from | ground | part, and its mark | state: one band rule | fits |
|---|---|---|---|---|---|
| `thermostat` | a wall thermostat: a steel ring round dark glass | lift | the dial: an engraved disc (côtes) with a rehaut | the call (heat, cool, none): a lit ring inside the setpoint arc, and the arc's stroke | round 240; 480x320 beside two step keys |
| `media` | an amplifier's brushed control strip over a speaker cloth | lift | the faceplate: brushed; the speaker: a perforated band | playing: the grille's holes and the play key light | 480x320, speaker at the left; round 240, speaker at the foot |
| `lock` | a lock body of brushed steel with one lit window | lift | the backplate: brushed, a pill on a rectangle, a disc on a round; the thumb-turn: a knurl of spokes | the lock (locked, unlocked, jammed): a ring round the thumb-turn and its rim | round 240; 480x320 beside a status chip |
| `washer` | a front-loader's door: a ring round a dark drum | lift | the door ring: engraved; the glass: a wash with bubbles, or spokes while spinning | the cycle (wash, rinse, spin, done): the glass's tint and mark and the progress stroke | round 240; 480x320 beside the programme |
| `power` | an energy chart: measured solid, forecast hatched | lift | the day's hourly columns: a solid wash, or hatching where forecast | the charge (danger, warn, ok): the ring's lit face and stroke | round 240 with four columns; 480x320 with six |
| `weather` | a weather card whose sky, rain and icon are one condition | the sky: a wash in the condition's hue | the precipitation band: lines, dots or a halftone on a cloud deck | the condition: sky, band mark and icon | round 240; 480x320 beside three hours |

Looked at while choosing: photographs of a Nest Learning Thermostat (a steel ring round dark glass, a lit disc
inside), a front-loading washer (a grey gasket ring round a dark drum, a control strip with a segment display), a
Sonos One (a perforated grille over the whole body, a plain cap with the controls), a fingerprint cylinder lock (a
brushed steel body with one lit window) and a Marshall JTM45 (a plain ground, one small brushed strip with the knobs
and a red lamp, a grille cloth below). The energy chart's hatched forecast and the weather card's condition-coloured
sky are recalled from product screens, not looked at.

## Why each layer is there, and what it costs

Costs are retired instructions in millions (frames in brackets: one frame is 2.5 M, the budget of a 30 fps panel on
the weak chip). The weak board is the esp32c3 on the 240 round, which has no PSRAM, no cache and no marks, so it is
measured on each `-c3` twin. The strong board is the esp32s3 with PSRAM and the cache on, measured on the document.
The host ranking is a count on the development machine, there to order the six, not to price them.

- **`thermostat`.** *Ground:* the lit face, so the dark glass does not read as a hole. *Part:* the dial, a 30 mm disc
  of engraved rings (22 % alpha, 30 to 32 mm across), the machined look of a real dial, inside a hairline rehaut that
  stops the engraving; the setpoint arc runs round it and the reading chip sits on it, so no digit is on a ring.
  *State:* a heat or cool halo inside the arc and the arc's own stroke, one band rule over the call. The reading
  chip sits flat in the middle of the halo. On the esp32c3 the dial is flat and the halo stays: the halo is the
  state, and costs 4.3 M of the twin's 8.1 M, so the dearest layer on the weak chip is the one that cannot go.
- **`media`.** *Ground:* the lit face. *Part:* a brushed faceplate under the transport and a perforated speaker band
  (the left 40 mm of a rectangle, the foot of a round): the two places a hi-fi has a texture, kept off the title
  and the keys. *State:* playing lights the grille's holes in `accent` and the play key; stopped, the holes go back
  to `outline`. The grille is the cheapest layer of the six, and the twin is the cheapest document: 1.6 M, 0.7
  frame, because a twin has no grille and no brushing to lose and the faceplate is a flat chip.
- **`lock`.** *Ground:* the lit face. *Part:* the brushed backplate (a pill on a rectangle, a disc on a round) and
  the thumb-turn's knurl, 24 spokes at 25 %: the knurl is a disc of spokes because that is what a thumb-turn is, and
  the backplate's brushing runs along the plate as it does on steel. *State:* locked, unlocked or jammed
  (`ok`, `warn`, `danger`) lights a ring behind the thumb-turn and borders the thumb-turn itself, so the state reads
  from across a room before any word. The state word sits on a flat chip under it.
- **`washer`.** *Ground:* the lit face. *Part:* the chrome door ring, engraved rings at 22 % round a glass. *State:*
  the cycle (wash, rinse, spin, done) tints the glass: water-blue with bubbles, cool-blue with bubbles, grey with
  spokes while the drum spins, `ok` when done, and the progress arc runs round the glass; the arc's own box is the
  glass, so the progress and the glass are one object. The time sits on a pill over the glass, never on the bubbles.
- **`power`.** *Ground:* the lit face. *Part:* the day's columns, six hourly bars (four on a round), a solid wash
  where the hour is measured and a hatch where it is forecast: here the part *is* the state, picked per column from
  the hour. *State, too:* the battery ring's halo and stroke step from `ok` through `warn` to `danger` below 30 and 15
  percent. The hatch is a data mark, so it is a stated exception to the 25 % rule (see below); no number sits on it.
- **`weather`.** *Ground:* the sky, a wash in the condition's hue from the top of the card to the page colour, so the
  ground itself is the state (clear is cool, rain water, cloud and fog muted, snow a pale 30 %). *Part:* the
  precipitation band at the top, lines for rain, dots for snow, a halftone for fog, on a flat deck. *State:* one
  condition code picks the sky, the band and the icon. The hero reads on a flat chip: a wash behind digits would
  dither under them on a one-bit panel. The sky is the dearest ground of the six on the weak chip.

### Layer by layer on the esp32s3 (240 round, PSRAM, cache on)

First draw is the one-time cost of building the cache and everything above it; the flip is the repaint when the
state changes. "Ground" is the document with every fill but the wall flattened, "part" is what the part's own
marks add, "state" what the state classes add. In `power` the columns are state classes, so its part column is 0;
in `weather` the sky is both ground and state, so it is counted in the part column and the state column is the
precipitation band's mark.

| composite | ground first draw | + part | + state | ground flip | + part | + state |
|---|---|---|---|---|---|---|
| `thermostat` | 12.06 M (4.8) | 4.85 M (1.9) | 3.94 M (1.6) | 3.50 M (1.4) | 4.36 M (1.7) | 4.02 M (1.6) |
| `media` | 10.15 M (4.1) | 2.24 M (0.9) | 1.50 M (0.6) | 1.53 M (0.6) | 1.43 M (0.6) | 1.17 M (0.5) |
| `lock` | 10.96 M (4.4) | 5.37 M (2.1) | 2.87 M (1.1) | 2.13 M (0.9) | 3.18 M (1.3) | 2.91 M (1.2) |
| `washer` | 11.56 M (4.6) | 4.89 M (2.0) | 3.34 M (1.3) | 2.47 M (1.0) | 3.53 M (1.4) | 4.25 M (1.7) |
| `power` | 10.75 M (4.3) | 0 | 2.13 M (0.9) | 2.16 M (0.9) | 0 | 2.17 M (0.9) |
| `weather` | 1.58 M (0.6) | 7.48 M (3.0) | 1.23 M (0.5) | 2.05 M (0.8) | 7.49 M (3.0) | 0 |

### Layer by layer on the esp32c3 (240 round, no cache, the `-c3` twin)

The twin has no marks and flat tonal ramps, so its part column is 0 wherever the part is a mark or a tonal ramp (the
weather's column is its sky again). The ground here is flat; what is left is the page, the text, the shapes and the
state's ramps.

| composite | ground first draw | + part | + state | total |
|---|---|---|---|---|
| `thermostat` | 3.77 M (1.5) | 0 | 4.30 M (1.7) | 8.07 M (3.2) |
| `media` | 1.63 M (0.7) | 0 | 0 | 1.63 M (0.7) |
| `lock` | 2.61 M (1.0) | 0 | 2.28 M (0.9) | 4.89 M (2.0) |
| `washer` | 3.19 M (1.3) | 0 | 3.36 M (1.3) | 6.55 M (2.6) |
| `power` | 2.31 M (0.9) | 0 | 2.31 M (0.9) | 4.62 M (1.8) |
| `weather` | 1.75 M (0.7) | 8.87 M (3.5) | 0 | 10.62 M (4.2) |

### Ranking

The host count, the esp32s3's and the esp32c3's twin order the six differently, which is why all three are kept:
the host and the esp32s3 agree (the marks dominate), while the esp32c3 is ruled
by the full-screen blend of a state ramp, so the weather twin is its dearest.

| rank on the host | composite | host first draw | esp32s3 first draw | esp32c3 twin first draw |
|---:|---|---:|---:|---:|
| 1 | `thermostat` | 24.96 M | 20.85 M | 8.07 M |
| 2 | `washer` | 23.79 M | 19.79 M | 6.55 M |
| 3 | `lock` | 23.29 M | 19.20 M | 4.89 M |
| 4 | `media` | 16.41 M | 13.90 M | 1.63 M |
| 5 | `power` | 15.08 M | 12.88 M | 4.62 M |
| 6 | `weather` | 12.30 M | 10.29 M | 10.62 M |

## Measured cost

### esp32c3 (no PSRAM), the -c3 twin on the 240 round: M instructions (frames at 2.5 M)

| composite | document B | heap KB | first draw | state flip | label step | idle frame |
|---|---:|---:|---|---|---|---:|
| `thermostat` | 3,720 | 2.4 | 8.07 (3.2) | 8.23 (3.3) | 0.39 (0.2) | 188 |
| `media` | 4,168 | 3.5 | 1.63 (0.7) | 1.74 (0.7) | 0.28 (0.1) | 243 |
| `lock` | 3,548 | 2.6 | 4.89 (2.0) | 4.81 (1.9) | 0.20 (0.1) | 243 |
| `washer` | 3,620 | 2.3 | 6.55 (2.6) | 6.15 (2.5) | 0.35 (0.1) | 221 |
| `power` | 6,585 | 3.7 | 4.62 (1.8) | 4.93 (2.0) | 0.41 (0.2) | 217 |
| `weather` | 4,204 | 2.7 | 10.62 (4.2) | 11.15 (4.5) | 1.84 (0.7) | 188 |

### esp32s3 with PSRAM, 240 round: M instructions (frames); the wall's cache is 115,200 B of PSRAM

| composite | heap KB | first draw | whole-screen redraw | state flip | label step |
|---|---:|---|---|---|---|
| `thermostat` | 2.5 | 20.8 (8.3) | 12.24 (4.9) | 11.87 (4.7) | 0.34 (0.1) |
| `media` | 3.7 | 13.9 (5.6) | 5.29 (2.1) | 4.13 (1.7) | 0.25 (0.1) |
| `lock` | 2.8 | 19.2 (7.7) | 10.60 (4.2) | 8.23 (3.3) | 0.17 (0.1) |
| `washer` | 2.4 | 19.8 (7.9) | 11.18 (4.5) | 10.24 (4.1) | 0.30 (0.1) |
| `power` | 3.8 | 12.9 (5.2) | 4.27 (1.7) | 4.33 (1.7) | 0.37 (0.1) |
| `weather` | 2.7 | 10.3 (4.1) | 2.49 (1.0) | 9.54 (3.8) | 0.53 (0.2) |

### esp32s3 with PSRAM, 480x320: M instructions (frames); the wall's cache is 307,200 B of PSRAM

| composite | heap KB | first draw | whole-screen redraw | state flip | label step |
|---|---:|---|---|---|---|
| `thermostat` | 3.1 | 36.4 (14.6) | 13.42 (5.4) | 12.69 (5.1) | 0.34 (0.1) |
| `media` | 3.7 | 37.1 (14.8) | 14.11 (5.6) | 8.27 (3.3) | 0.25 (0.1) |
| `lock` | 2.8 | 32.9 (13.1) | 9.90 (4.0) | 7.39 (3.0) | 0.27 (0.1) |
| `washer` | 2.7 | 36.7 (14.7) | 13.71 (5.5) | 12.38 (5.0) | 0.31 (0.1) |
| `power` | 4.0 | 31.1 (12.4) | 8.10 (3.2) | 7.49 (3.0) | 0.40 (0.2) |
| `weather` | 2.8 | 25.2 (10.1) | 4.50 (1.8) | 23.01 (9.2) | 0.32 (0.1) |


The figures are one run each of a deterministic emulation: the same document and the same events give the same count
to the instruction, so there is no spread to report, and what is not measured is the real chip's cache and flash
timing, which the count leaves out. The events are the ones in the table heading: a label step changes one reading
(a number or a title), the state flip is the second reading in `composites-b.state.json`. The thermostat's drag
rewrites the same label per step, so the drag costs a label step plus the arc, which is not measured separately.
The idle frame is the cost of a frame in which nothing changed (a count in instructions, not millions): it is a few
hundred on every board and composite.

What the numbers say about the 30 fps goal: no composite animates, so the figures that bind are the one-time first
draw and the state flip, both once a second at most. The weak chip's dearest flip is the weather's, 11.1 M (4.5
frames); the dearest reading step is the weather's temperature, 1.8 M (0.7 frame), because the numeral's reserved
width is repainted over the sky with no cache under it; the other five cost 0.2 to 0.4 M (0.2 frame or less). The strong chip's dearest flip is the thermostat's on a
round, 11.9 M (4.7 frames), and the weather card's on a 480x320, 23.0 M (9.2 frames), because the sky is the cache
and changing it repaints all 307,200 B of it: a sky changes with the weather, not with a tick.

### Experiments behind the choices

- **The lit face is the dearest pixel on the esp32c3.** The thermostat
  twin with the lit face restored costs 17.2 M on first draw against 8.1 M flat (+9.1 M, 3.7 frames; the flip goes
  from 8.2 M to 11.8 M), so the twin's ground is flat. The esp32s3 pays for the lit face once, in the cache.
- **A tonal ramp on a part is dear on the weak chip and cheap on the strong.** The dial's ramp (a one-step radial)
  costs +4.6 M on the esp32c3 (12.7 M against 8.1 M) and +0.9 M on the esp32s3 (21.7 M against 20.9 M), and the
  step it adds to a 30 mm disc is hardly seen, so every part's tonal ramp is flat on both: one document, no per-board tone.
- **A static part in the cache halves the flip.** The thermostat's flip is 6.7 M with the dial inside the cache
  against 11.9 M outside it (-5.2 M, 2.1 frames), for the same first draw. It is a trade: a part inside the cache is
  placed by percent of the wall, not by the layout that makes room for the keys on a rectangle, so only the round
  would take it, and the drag's arc must stay outside. It is not shipped; it is the first thing to try if the
  thermostat's flip matters on a round.
- **The blend, not the dither, is what a wash costs.** The weather twin's 10.6 M is about 185 instructions for each of the
  57,600 pixels of the glass, on the weak chip, because the sky is drawn at partial opacity over the page; the same ramp at full opacity was drawn
  and is far brighter than the card wants, so the weather twin keeps the blend and pays 10.6 M.

### Memory

Every document builds in 2.3 to 4.0 KB of LumiLang heap and 1.8 to 4.6 KB of pool (the wasm32 figures, which carry the
target's pointer size); the two larger documents are `media` and `power`, which have the most nodes. The wire sizes
are 3.5 to 6.6 KB. The only cache is the wall's, w x h x 2 bytes of PSRAM: 115,200 B on the 240 round and 307,200 B
on the 480x320. The esp32c3 has no PSRAM and never allocates it.

## Boards

The documents are drawn in millimetres and read the panel's size class, so one file serves every landscape board in
`boards/`; what differs is what the chip can draw.

- **The esp32c3 round (esp32-2424s012, 240, no PSRAM):** the `-c3` twin only. The chip's own manifest refuses every
  document for its marks, and the board list holds those six refusals; the twins are accepted.
- **Round 240 with an esp32s3 and no PSRAM (m5dial):** both are accepted. The documents' marks draw there, but with
  no PSRAM there is no cache, so the lit face is drawn again under every repaint. That is not measured here (the
  strong-board figures are with a cache); until it is, the twin is the safe file on that board.
- **480x320 with PSRAM (dlc35010r), 480x480 (esp32-4848s040c, the 86 Box), 800x480 (dis08070h):** the documents,
  looked at on the first three of these; the layouts keep their size in millimetres, so a larger panel shows
  the scene smaller and centred. The 1024x600 and 1280x720 panels accept them too and were not looked at.
- **One-bit paper (nm-epd-420 at 400x300, trmnl-og-75 at 800x480):** the documents; looked at closely on the
  400x300 only, and the 800x480 was not examined beyond a glance.
- **Not fitted: the portrait 240x320 (dis03024h).** The rectangle layouts are landscape; on a portrait panel the
  scene is cut at the edge, the board's check still accepts it (the check asks whether a panel can draw a file, not
  whether the scene fits), and a portrait patch (a column of the parts) is the work to do before it ships there.

## Contrast

Measured, not assumed: every label is drawn again with its text at zero opacity, the pixels behind its box are read,
and the text token's colour (from a render of the theme's own tokens) is compared with the worst pixel behind it, by
the usual luminance ratio. The worst label of each class, over both readings, on the round 240 and the 480x320, in
`lumen-dark` and `lumen-light`, for the document and its twin:

| | foreground text | muted text |
|---|---:|---:|
| `lumen-dark`, lowest of all six | 12.06 : 1 (the `-` key's sign, `thermostat` 480x320) | 8.06 : 1 (`Heating to`) |
| `lumen-light`, lowest of all six | 13.09 : 1 | 5.10 : 1 (`Living room`, `Cottons 40°`) |

Every reading clears 4.5 : 1 by a wide margin, because every reading sits on the ground or a flat chip. The text
that is nearest a mark (the media title, the lock's word, the washer's time, the weather hero) has a flat chip
between it and the mark, and the generator's check refuses a label whose holder carries a mark, a ramp or a wash.

## What the renders prove

- **Layout and inside-the-glass:** no label, key or chip crosses the round 240's circle in either reading, and every
  key stays at its stated size and gap. (The emulator's render is the board's own paint, so this is geometry.)
- **One-bit:** on a 1-bit paper panel every label has nothing but paper behind it, in both readings; the washer's
  glass and the weather's sky dither as ink dots, the lit face and the halo vanish, and the state is carried by the
  stroke, the icon and the words.
- **A flip repaints only the part:** on the round 240 and the 480x320 alike, every pixel that changes between the two
  readings lies inside a part, a chip or a label box; the wall is unchanged, except the weather card, whose sky is the
  state and changes over half the glass.
- **The twin has the document's nodes and text:** both are built by one function, so only the fill keys differ.
- **What the renders do not prove:** contrast on a real glass (a panel's gamma and a lit-from-behind display move the
  grey steps), flicker, tearing, the colour order, and how a dither pattern reads at arm's length on a physical
  1-bit panel. The marks are 0.6 to 2 mm in pitch; whether they look like steel or like noise at a metre is a
  look at the glass, not a count.

## Where a mark carries data

The 25 % alpha ceiling is for texture. Four marks carry data and are stated exceptions: the power forecast's hatch
(100 % alpha at level 30, in `light`, because it says "forecast"), the weather band's rain (80 %), snow (80 %) and fog
(40 %). None has text on it; each sits on an opaque contrasting base, because a mark's colour must differ from the
base it draws on or it cannot be seen.

## Look at

Open `composites-<name>.lumi.json` beside its `-c3` twin: the diff is the marks, the lit face and the tonal ramps.
Flip `composites.state.json` to `composites-b.state.json` and watch only the part change. The contact sheet,
`research/composite-backdrops/contact-sheet.png`, shows the six on a round 240 in both readings, a 480x320, the one-bit
paper panel and the esp32c3's twin.
