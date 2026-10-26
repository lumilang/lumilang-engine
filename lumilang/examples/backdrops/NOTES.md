# backdrops

Fourteen documents from one library. Eleven put the same reading card (a caption
and a bound value on a translucent `surface_1` card) over a different
backdrop, so the renders differ in the backdrop alone; `ambient_dot` and
`ambient_sweep` put the same card over `lift`, so the renders differ in the
accent alone; `surfaces` puts the same materials on a button, a level bar and
the box behind an arc. The glass wall is the page's main document; the others
are `backdrops-<name>`. Each is a function of the shared generator
`_surfaces.py`, so a scene calls `lift()` or `dial_face()` instead of copying
shapes.

## What this demonstrates

- **A material is one node.** Every backdrop but `hatch` and `bezel` is a
  class of fill keys painted by the panel from each pixel's place in its box:
  a dithered ramp, a wash of state colour, brushing, engraved rings or
  spokes, a grille, a halftone screen. One box, however many marks, so a
  brushed plate costs 236 B where the same plate as shapes cost 60 KB.
- **The ground is one tonal step.** `lift` is `surface_1` at the centre to
  `bg` at the rim, dithered, with two percent of grain: the panel reads as a
  lit instrument face rather than a hole, and a 16-bit panel shows no band.
  Every other document sits on it.
- **Texture lives on a part.** The dial's rings and the sunray's spokes stop
  at a hairline rehaut on a 30 mm disc; the brushing stops at the plate's
  edge; the grille runs in 3 mm strips along the edges where a bezel would
  be; the halftone is a band along the top. Text outside the part sits on
  plain ground, and marks are at most 25 % alpha on a colour panel.
- **Colour is state.** The only hue on a ground is a wash in a condition
  token: `state_dome`'s disc steps from a whisper of `accent` (10 %) through
  `warn` (28 %) to `danger` (42 %) as `signal` crosses 30 and 15, and
  `surfaces` colours a ring's face, a level's column and nothing else from the
  same rule. The glass wall's one light is the stated exception, a mood.
- **One mechanism, five surfaces.** The same class body goes on the wall, a
  plate, a button's platter, a level bar's column and an arc's own box. A
  button's lit and unlit looks are two classes swapped by a condition, and
  the press dims the whole platter: a look's `background_color` is invisible
  on a painted fill. A level is a column packed to the base of a trough,
  because a native bar's indicator keeps its flat colour. An arc's stroke
  takes a flat colour only, so the dome sits behind it, never along it.
- **A backdrop is drawn once.** Every backdrop is one opaque `box` marked
  `cache`, holding only what never changes; the card sits above it, outside
  it. A board with PSRAM draws the box once into a copy and blits the copy
  while nothing inside it changes. A board without PSRAM repaints, under any
  change, the pixels of the backdrop that lie under it, not the node.
- **A glow is a ramp, not a picture.** Each dome and the glass wall's light
  is a dithered radial disc whose far stop is the ground's own colour, so it
  tapers in with no rim. A stretched 64 px mask was tried and shows rings on
  a 16-bit panel: an image is not dithered, a fill is.
- **Tokens only.** No document names a hex colour, so one document draws
  dark, light and every theme direction. The renders are `lumen-dark`, and
  the round 240 again in `lumen-light`.
- **Ink survives a one-bit panel.** `hatch` is ink lines and stays so;
  `screen` stays a dotted tone; the dial's rings dither to dots; `grille`
  becomes a frame of outlines; `lift` and every wash disappear, and a ramped
  platter dithers under its label, which is why the lit platter is flat.
- **Blank is a choice.** `blank` is the page colour and nothing else: no
  node, no cache. It is the cheapest backdrop.
- **An ambient accent is a sixth thing, not a material.** `ambient_dot` and `ambient_sweep` add one `shapes` group
  that reads `g.uptime` beside the card, outside `lift`'s own `cache` box: a drifting dot and a turning highlight
  line, the same construction as `instrument_radar`'s beam. Neither binds a fill, gradient or opacity key (DEC-234);
  neither touches the fill kernel at all (`PANEL_FILL` level 0), so neither is ever refused on the esp32c3 the way
  `dial`, `sunray`, `brushed`, `grille` and `screen` are.

## The recipes

| name | what it draws |
|---|---|
| `glass` | a cool `accent_container` ground lit by one soft `accent` disc high on the left, frosted cards over it |
| `lift` | the lit face: `surface_1` to `bg` from the centre, dithered, grain 2 |
| `dial` | engraved rings (côtes) in `fg` at 10 % on a 30 mm disc with a rehaut, on the lit face |
| `sunray` | 96 spokes in `fg` at 10 % on the same disc |
| `brushed` | a 44 x 26 mm plate of horizontal streaks over a one-step ramp, grain 4, a hairline rim |
| `grille` | four 3 mm strips of 2.2 mm-pitch holes along the edges |
| `screen` | a 12 mm halftone band along the top at 22 % |
| `hatch` | 32 diagonal lines in ink, full strength |
| `bezel` | two opposed steel ramps, a groove and a 121-tick knurl |
| `state_dome` | a 34 mm dithered radial disc behind the reading, tint and strength stepping with `signal` |
| `surfaces` | a platter (button), a level (bar) and a ring face (arc) under one band rule |
| `blank` | the page colour |
| `ambient_dot` | `lift`, plus a small `accent` dot drifting on a 32 %-radius circle, one lap every 6 s |
| `ambient_sweep` | `lift`, plus a thin `accent` highlight line turning like a radar beam, one turn every 3 s |

## What it costs

On the 240 round panel, measured on an emulated esp32c3 (no PSRAM, so every
change repaints the backdrop under it) and on a 64-bit host. A frame is taken
as 2.5 M instructions, an assumption: the host's frames rank the recipes, only
the esp32c3 rows are a budget. Heap is the document's live memory at the
target's 32-bit sizes. Build is a one-off; first draw happens once on a board
with PSRAM and again at every full redraw without; a label step is one label
changing over the backdrop, a band step the state-reactive documents' colour
flip (the others see the same patch and change nothing). Instruction columns
are millions, frames in brackets.

| name | wire B | heap KB | esp32c3 build, M (frames) | esp32c3 first draw | esp32c3 label step | esp32c3 band step | host first draw | host label step |
|---|---:|---:|---|---|---|---|---|---|
| `blank` | 536 | 0.5 | 0.77 (0.31) | 0.87 (0.35) | 0.18 (0.07) | - | 0.67 (0.27) | 0.20 (0.08) |
| `lift` | 767 | 0.6 | 0.96 (0.38) | 10.10 (4.0) | 0.34 (0.14) | - | 11.3 (4.5) | 0.22 (0.09) |
| `glass` | 1,877 | 1.5 | 2.12 (0.85) | 12.69 (5.1) | 0.43 (0.17) | - | 13.3 (5.3) | 0.26 (0.10) |
| `dial` | 1,261 | 0.8 | 1.34 (0.54) | 15.83 (6.3) * | 0.56 (0.22) * | - | 19.5 (7.8) | 0.25 (0.10) |
| `sunray` | 1,280 | 0.8 | 1.35 (0.54) | 15.84 (6.3) * | 0.56 (0.22) * | - | 19.8 (7.9) | 0.25 (0.10) |
| `brushed` | 1,259 | 0.8 | 1.34 (0.54) | 15.43 (6.2) * | 0.49 (0.20) * | - | 18.8 (7.5) | 0.23 (0.09) |
| `grille` | 1,583 | 1.0 | 1.80 (0.72) | 11.05 (4.4) * | 0.32 (0.13) * | - | 12.2 (4.9) | 0.22 (0.09) |
| `screen` | 917 | 0.7 | 1.15 (0.46) | 10.79 (4.3) * | 0.32 (0.13) * | - | 12.1 (4.9) | 0.22 (0.09) |
| `hatch` | 1,382 | 9.8 | 2.53 (1.0) | 3.66 (1.5) | 0.34 (0.14) | - | 3.4 (1.3) | 0.20 (0.08) |
| `bezel` | 1,652 | 1.3 | 1.51 (0.60) | 7.29 (2.9) | 0.49 (0.20) | - | 3.7 (1.5) | 0.20 (0.08) |
| `state_dome` | 1,652 | 1.1 | 1.39 (0.56) | 17.12 (6.8) | - | 13.99 (5.6) | 18.8 (7.5) | - |
| `surfaces` | 3,626 | 2.4 | 3.15 (1.3) | 12.78 (5.1) | - | 7.70 (3.1) | 14.0 (5.6) | - |

\* the emulated esp32c3 draws ramps and no mark: these rows are the lift and the plate's own ramp with the
pattern left out, which is what a device of that class would draw if it were sent one; its manifest refuses it
first. A band step repaints the whole disc and the ground under it, once per state flip.

The cached copy of a 240x240 backdrop is 115 KB of PSRAM, 460 KB at 480x480.
A box that states a fill costs two event records and 28 B more than a plain
box; the esp32c3 draws ramps and grain but no mark, so `dial`, `sunray`,
`brushed`, `grille` and `screen` are refused there and `lift`, `glass`,
`state_dome` and `surfaces` draw.

## What the ambient accents cost

`ambient_dot` and `ambient_sweep` are `lift` plus one accent, so the figure below is the accent's own marginal cost
over `lift` (`base` in `tools/lumilangcompare.py run`'s own table), one document per tier/MEA-1, positive and restore
controls both run: `dot`/`sweep` (the accent as a sibling of `wall()`, the shipped placement) and `dot_in_cache`
(the same `drift_dot()` group passed to `wall()`'s own `children` instead - a misuse, not shipped, held only to
measure the cache-placement finding). 240 round, `--board 240-round --frames 30`, state `{}` (no bound reading: the
accents read `g.uptime` alone), no `--event` (there is nothing to patch).

| | heap (marginal) | esp32c3 build (marginal) | esp32c3 first draw (marginal) | esp32c3 idle frame (one tick) | host steady frame (one tick) |
|---|---:|---|---|---|---|
| `drift_dot` | +464 B [meas, QEMU] | +0.22 M | +0.09 M (0.04 frame) | 0.14 M (0.06 frame) [meas, QEMU] | 72.9 k (0.03 frame) [meas, host] |
| `radar_sweep` | +604 B [meas, QEMU] | +0.22 M | +0.12 M (0.05 frame) | 0.25 M (0.10 frame) [meas, QEMU] | 0.12 M (0.05 frame) [meas, host] |
| `drift_dot`, misplaced inside `wall()`'s `cache` (not shipped) | +492 B [meas, QEMU] | +0.24 M | +0.09 M | 0.11 M (0.04 frame) [meas, QEMU] | 0.11 M (0.04 frame) [meas, host] |

Both accents are `PANEL_FILL` level 0 (no gradient/fill_pattern key at all: the dot is a flat `background_color`, the
sweep a `line`'s native stroke), so the esp32c3's manifest never refuses either, unlike five of the twelve recipes
above. `base`'s own idle frame is 188 c3 instructions - the backdrop underneath costs nothing per tick on its own;
every figure above is close to the whole per-tick cost of having an accent at all.

**The cache-placement finding (DEC-244), measured for real (DEC-245), is tier-dependent - the real cost is on a PSRAM
board, not the one DEC-244 measured.** The same four documents, `--tiers s3` (esp32s3, quad PSRAM, cache on), `--box`
the whole screen (the default):

| | esp32s3 idle frame (one tick) | esp32s3 box redraw |
|---|---|---|
| `base` (no accent) | 203 [meas, QEMU] | 0.75 M (0.30 frame) [meas, QEMU] |
| `drift_dot` | 76.6 k (0.03 frame) [meas, QEMU] | 0.82 M (0.33 frame) [meas, QEMU] |
| `drift_dot`, misplaced inside `wall()`'s `cache` | 97.9 k (0.04 frame) [meas, QEMU] | **9.41 M (3.76 frame)** [meas, QEMU] |

On host Ir the misplaced control's *steady* per-tick cost is 51 % more than the shipped placement (110 k against
72.9 k) - the same direction DEC-244's spike reported (35-55 % on its own host measurement) and still the reason
rule 10 exists. On the real esp32c3 QEMU image that per-tick tax is not there at all: the control's idle frame
measures *cheaper* (0.11 M against 0.14 M), because a no-PSRAM board never allocates the cache either placement
would pay (`lumilang_cache.inc`, rule 6) - the host tier's extra cost is its own cache bookkeeping, not something a
no-PSRAM board pays, and DEC-244's esp32c3 number (inferred from this guide's host-to-c3 ratio) does not hold as
measured. **What is real, on the board where the cache is real:** the esp32s3 table above shows the misplaced
accent's own per-tick cost stays the same order (0.10 M either way - the moving group draws itself fresh regardless
of nesting), but a full redraw of the backdrop's area afterwards costs 9.41 M misplaced against 0.82 M correct
(11.5x) - indistinguishable from `base`'s own first draw (9.36-9.39 M, BACKDROPS.md section 6). The cache drew once,
then never again: on a PSRAM board rule 10 is not a percentage, it is the entire benefit of `cache` traded away for
every later redraw of that area, triggered by anything that invalidates it (a page shown again, a sibling resize)
for as long as the misplaced accent keeps moving.

## Look at

The glass wall: a deep blue ground with one soft pale light high on the left
and two frosted cards each holding a room name and a temperature. Every other
document is the one card over its own surface: a dark face barely lighter at
the centre; a disc of fine concentric rings, or of fine rays, inside a
hairline ring; a dark brushed plate; a frame of small holes; a dotted band
along the top; diagonal hatching; a ringed steel bezel with a knurled edge;
and, behind a signal reading, a faint blue disc that turns a soft red in the
danger state. `surfaces`: a white ring with a grey column and a blue "Pump"
platter beside a dark "Heater" one; in the danger state the ring is red with
a red dome inside it and the column's sliver red. In light mode the same
documents draw on a pale ground with dark ink.
