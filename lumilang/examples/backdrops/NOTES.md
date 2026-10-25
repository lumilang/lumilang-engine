# backdrops

Eleven backdrops for a scene to sit on, each one document. Every document puts
the same reading card (a caption and a bound value on a translucent
`surface_1` card) over a different surface, so the renders differ in the
backdrop alone. The glass wall is the page's main document; the other ten are
`backdrops-<name>`. Each recipe is a function of the shared generator
`_surfaces.py`, so a scene calls `glass_wall()` or `guilloche()` instead of
copying shapes.

## What this demonstrates

- **A backdrop is drawn once.** Every backdrop is one opaque `box` marked
  `cache`, holding only what never changes; the card sits above it, outside
  it. A board with PSRAM draws the box once into a copy and blits the copy
  while nothing inside it changes, so a label changing over a cached backdrop
  costs what it costs over a plain page. A board without PSRAM draws the
  same pixels but repaints the backdrop under every change.
- **Blur happens offline.** The glass wall is three soft discs on a ramp.
  Each disc is a 64x64 `A8` mask blurred when the document is generated and
  stretched by the panel; the document holds the bytes once in a `glow`
  component, and three instances tint them with `accent`, `shade` and
  `water` and place them. Nothing blurs on the panel.
- **Tokens only.** No document names a hex colour: ramps, hairlines and
  card are theme tokens, so one document draws dark, light and every theme
  direction. The renders are `lumen-dark`, and the round 240 again in
  `lumen-light`.
- **A grid is one stored box.** `perforation`, `checker` and `halftone` are a
  16x16 nested repeat of one box whose position and size are expressions of
  the two indexes. The panel stores the box once, about 8 bytes a cell.
- **A line or wedge that reads the index costs far more.** `hatch` (32
  lines) and `sunray` (120 wedges) take their points from the index, so the
  panel stores each one, about 300 and 220 bytes. That is where their
  memory goes.
- **Text stays readable.** The card is `surface_1` at 85 % (75 % over the
  glass wall's bright glows, 95 % over full-strength ink) and the textures
  are translucent or thin. Behind the card's text, `fg` stays above 12:1 and
  `muted` above 4.6:1 in `lumen-dark` and `lumen-light`, on every recipe but
  the glass wall (7.6:1 and 3.7:1 at 75 %); at the 16 % a bare frosted card
  has, over a bright glow, `fg` falls to 2.4:1.
- **Rings and dots follow the box.** Geometry is percent of the box, so one
  document serves every board, but a ring, a hole or a dot is an ellipse on
  a wide panel. Lay `guilloche`, `cotes`, `bezel` and `sunray` under a round
  or square panel; `hatch`, `checker` and `vignette` follow the box.
- **Ink survives a one-bit panel.** On an e-paper theme `hatch` and
  `halftone` keep their pattern, `perforation` and `checker` become outlines,
  and `bezel` stays a ring; `guilloche`, `cotes`, `sunray` and `glass` come
  out as dither, and `vignette` disappears.
- **Blank is a choice.** `blank` is the page colour and nothing else: no
  node, no cache. It is the cheapest backdrop and costs 0.35 of a frame to
  draw on an esp32c3.

## The recipes

| name | what it draws |
|---|---|
| `glass` | three tinted, pre-blurred discs on an `accent_container` to `bg` ramp |
| `guilloche` | 48 hairline circles whose centres orbit the middle |
| `cotes` | 32 concentric rings alternating light and dark at 7 to 9 % |
| `perforation` | a staggered grid of 256 round holes with a rim |
| `checker` | a 16x16 checkerboard, half the cells hidden |
| `halftone` | a 16x16 dot grid whose dots shrink down the rows |
| `vignette` | ten rings of growing border width fading the rim to the page |
| `bezel` | two opposed steel ramps, a groove and a 121-tick knurl |
| `sunray` | twelve translucent discs under 120 hairline wedges |
| `hatch` | 32 diagonal lines in ink |
| `blank` | the page colour |

## What it costs

On the 240 round panel, measured on an emulated esp32c3 (no PSRAM, so every
change repaints the backdrop) and on a 64-bit host. A frame is taken as 2.5 M
instructions, an assumption: the host's frames rank the recipes, only the
esp32c3 rows are a budget. Heap is the document's live memory at the
target's 32-bit sizes. Build is a one-off; first draw happens once on a board
with PSRAM and again at every full redraw without; a label step is one label
changing over the backdrop. Instruction columns are millions, frames in brackets.

| name | wire B | heap KB | esp32c3 build, M (frames) | esp32c3 first draw | esp32c3 label step | host first draw, 240 / 480 / 320x240 | host label step, cached / uncached |
|---|---:|---:|---|---|---|---|---|
| `glass` | 7,668 | 20.9 | 3.45 (1.4) | 15.85 (6.3) | 0.58 (0.23) | 14.6 (5.8) / 55.2 (22) / 19.1 (7.6) | 0.24 (0.10) / 0.34 (0.14) |
| `guilloche` | 1,753 | 1.8 | 1.94 (0.78) | 15.95 (6.4) | 1.41 (0.56) | 7.2 (2.9) / 17.7 (7.1) / 7.9 (3.2) | 0.19 (0.08) / 1.36 (0.54) |
| `cotes` | 1,258 | 2.0 | 2.39 (0.96) | 16.55 (6.6) | 1.38 (0.55) | 7.0 (2.8) / 17.4 (6.9) / 10.7 (4.3) | 0.20 (0.08) / 1.36 (0.54) |
| `perforation` | 1,179 | 2.1 | 5.20 (2.1) | 7.03 (2.8) | 0.43 (0.17) | 5.3 (2.1) / 10.1 (4.0) / 5.5 (2.2) | 0.19 (0.08) / 0.43 (0.17) |
| `checker` | 1,076 | 2.2 | 5.54 (2.2) | 1.85 (0.74) | 0.28 (0.11) | 1.3 (0.54) / 2.6 (1.0) / 1.4 (0.56) | 0.19 (0.08) / 0.30 (0.12) |
| `halftone` | 1,106 | 3.2 | 6.16 (2.5) | 3.75 (1.5) | 0.33 (0.13) | 2.9 (1.2) / 5.6 (2.3) / 3.0 (1.2) | 0.19 (0.08) / 0.34 (0.14) |
| `vignette` | 2,528 | 1.4 | 1.57 (0.63) | 12.88 (5.2) | 0.48 (0.19) | 8.1 (3.3) / 20.0 (8.0) / 11.6 (4.6) | 0.19 (0.08) / 0.48 (0.19) |
| `bezel` | 1,652 | 1.1 | 1.47 (0.59) | 7.32 (2.9) | 0.48 (0.19) | 3.7 (1.5) / 8.3 (3.3) / 4.1 (1.6) | 0.19 (0.08) / 0.51 (0.20) |
| `sunray` | 2,931 | 26.9 | 6.66 (2.7) | 16.95 (6.8) | 1.40 (0.56) | 14.9 (6.0) / 43.6 (17) / 18.4 (7.4) | 0.20 (0.08) / 1.48 (0.59) |
| `hatch` | 1,382 | 10.0 | 2.49 (1.00) | 3.66 (1.5) | 0.33 (0.13) | 3.4 (1.3) / 7.0 (2.8) / 3.8 (1.5) | 0.19 (0.08) / 0.37 (0.15) |
| `blank` | 536 | 0.3 | 0.75 (0.30) | 0.87 (0.35) | 0.17 (0.07) | 0.67 (0.27) / 1.4 (0.56) / 0.74 (0.30) | 0.19 (0.08) / 0.19 (0.08) |

The cached copy of a 240x240 backdrop is 115 KB of PSRAM, 460 KB at 480x480.
The LVGL pool the document uses is 0.8 to 3.3 KB on the esp32c3. About 12 KB
of the glass wall's 21 KB of heap is the three decoded copies of its disc, 4 KB
each.

Brushed aluminium, linen, carbon fibre, wood and a hex mosaic are not here:
drawn as repeats of lines, polygons and class picks that read the index, they
cost 20 to 78 KB of heap on the 240 round, more than an esp32c3 has to give,
and wait for the panel to store such a repeat once.

## Look at

The glass wall: a deep blue ramp with a pale blue glow top left, a violet one
right and a teal one below, and two frosted cards each holding a room name
and a temperature. Every other document is the one card over its own surface:
rosette of fine circles, ripples, a grille of rimmed holes, a checkerboard,
halftone dots that grow toward the top, a darkened rim, a ringed steel bezel
with a knurled edge, rays from the centre, diagonal hatching, and the plain
page. In light mode the same documents draw on a pale ground with dark ink.
