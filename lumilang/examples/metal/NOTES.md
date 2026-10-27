# metal

Six metal finishes from one library, `_metal.py`, each on the control it belongs on: a brushed steel faceplate, a
turned aluminium knob, a chrome bezel, a bead-blasted key, brass and copper pushbuttons, a polished level column.
Every document is drawn on the round 240 twice: from the dark ladder in the dark theme, from the light ladder in the
light theme (`metal-<finish>-r240.png`, `metal-<finish>-light.png`); `metal-gallery` puts the six dark ones on one page
(`metal-sheet.png`).

## What this demonstrates

- **Metal is read from a few cues, and each is a few boxes.** The kernel paints one ramp and one mark a node, so a
  finish is the smallest stack that carries its cue, not a picture of the metal.
- **Brushed steel: the highlight is stretched across the grain.** The grooves run along the plate and scatter light
  across it, so the light is a band (a three-stop ramp along the plate) and the grooves that catch it are rows of a
  hashed intensity (`streaks`). One node. Without the mark the band alone is satin steel, which every chip draws.
- **Turned aluminium: one lobe, seamless.** A conic ramp whose near and far stops are the same tone closes with no seam
  and gives one lobe of light, brightest at twelve o'clock; pitch-2 `rings` are the lathe's grooves. Two lobes would
  need a second period the kernel's ramp does not have (two conic nodes sum to one lobe), and `spokes` as lobes band
  because a mark is not dithered. The pointer turns; the reflection does not, as a real one does not.
- **Chrome: a hard horizon no ramp can draw.** The sky is a ramp from `cool` to the brightest tone; the ground is
  polygons, because a box's `clip` cuts its polygons to its own radius, so a disc gets a circular horizon. The ground
  is eight strips, each one blend over the glare: stacked translucent layers drift in hue on 5-6-5 pixels, so no pixel
  takes more than one. A thin dark line under the horizon and a bright rim at the floor are what make it a mirror.
- **A chamfer is two planes.** Mitred L-shaped polygons, the top and left faces lit and the bottom and right fallen
  away, on a bead-blasted face (a ramp and grain only: soft sheen, no hard edge, every chip). A press turns the
  chamfer over (a second pair, shown by an `opacity` look: a look cannot change a polygon's colour) and dims the face.
- **Warm metals take the metal's colour in the highlight.** Brass is `bg` to `warn` to `bg` under `light` streaks;
  copper is `heat`; the shadow is the theme's own dark, so the warm tint is a condition token, never a hex. A domed
  cap is one radial ramp; a lit cap swaps its class and shows a halo of `fill_glow`.
- **A polished column is shaded across its width.** The ramp runs across, so the column's height never changes it;
  a streak runs up it and a glint rides its top, where the meniscus catches light. Dragging the groove sets the value
  and lights the glint.
- **The light is a ladder of tones, one per theme.** `Tones` names deep, low, body, high, sheen and glint once. The
  neutral tokens reverse between themes, so a dark ladder in the light theme is the same metal in negative (a dark
  reflection on pale steel); the light ladder puts the bright side back where the light is, and `warn`, `heat` and
  `light` keep their metal while the shadow becomes the theme's `fg`.
- **Text never sits on the grain.** A band's bright centre and its dark ends are both under one line of text, and a
  line of white on brushed steel measured 1.6:1 at the band. The faceplate carries a reading window in the theme's own
  card colour; the other finishes keep their labels on the ground or on a flat dial.
- **The light moves in four ways, none of them the fill.** No fill key binds to state, so a moving reflection is a
  small box beside the cache: a glint that crosses the faceplate every seven seconds (`g.uptime`), a glint that rides
  the level's top, a chamfer that turns over under a finger, a lit cap with a halo.

## The finishes

| name | call | what it draws | fill level | for |
|---|---|---|---|---|
| `steel` | `steel_plate(width, height, tones, window)` + `shine()` | band-and-streaks plate, lit edge, rim, two screws, a reading window; a glint sweeping across | 2 (1 without the streaks) | a faceplate behind a reading |
| `spun` | `turned_knob(key, size, tones)` | shadow, conic rim, conic face with rings, cap, glint; a pointer turned by `key`, a drag turns it | 2 (1: vertical ramps) | a knob |
| `chrome` | `chrome_bezel(size, ring, tones)` | sky ramp, hard horizon, ground in strips, streaks, groove, dial | 1 (a ramp and polygons) | a bezel round a dial |
| `bevel` | `edged_key(id, width, height, label, tones, invert)` | bead-blasted face, two-plane chamfer, a turned chamfer while held | 1 | a key |
| `brass` | `pushbutton(...)` on `plate_of(brushed_steel(brass))` | brushed brass plate, a brass and a copper domed cap, a lit state with a halo | 2 for the plate, 1 for the caps | a pushbutton |
| `level` | `tube_level(key, id, width, height, tones)` | groove, polished column shaded across, streak, a glint that rides the top | 1 | a level |
| `gallery` | `gallery()` | the six finishes, each in a cell of its own, under one wall | 2 | seeing them together |

Fill level 1 is what an esp32c3 draws (ramps, grain, glow); level 2 adds the conic ramp and every mark. `tier` 1 is the
documents an esp32c3 is sent, with the marks and the conic ramp left out and the shine dropped; `tier` 0 is a 1-bit
panel's, with no glow either and the warm metals as steel. On two inks every finish reads as a shaded object: a
dithered plate, a hollow ring with a black floor, keys with a black lower edge.

## What it costs

On the 240 round, emulated: an esp32c3 (no PSRAM) and an esp32s3 (PSRAM, the wall cached), retired instructions in
millions, frames in brackets at 2.5 M a frame. First draw is the finish's own marginal cost over the bare lit face
(9.57 M on the esp32c3, 9.02 M on the esp32s3); it is paid once on a board with PSRAM and again at every full redraw
without. The figures are the document as sent: the esp32c3 columns draw it without its marks.

| finish | esp32c3 first draw | esp32c3 step | esp32s3 first draw | esp32s3 full redraw | esp32s3 step | heap | pool |
|---|---|---|---|---|---|---:|---:|
| `steel`, still | +2.31 (0.92) | label 0.44 (0.18) | +2.47 (0.99) | 0.51 (0.20) | label 0.14 (0.06) | 1.5 KB | 3.2 KB |
| `steel`, with the shine | +2.76 (1.1) | **idle 1.12 (0.45) a frame; a sweep 2.1 (0.85) a frame** | +2.70 (1.1) | 0.64 (0.26) | idle 0.15 (0.06); sweep 0.27 (0.11) | 2.6 KB | 3.9 KB |
| `spun` | +4.98 (2.0) | pointer 1.64 (0.66) | +5.51 (2.2) | 0.62 (0.25) | pointer 0.21 (0.08) | 1.7 KB | 3.0 KB |
| `chrome` | +9.86 (3.9) | none: the reading is a label | +7.57 (3.0) | 2.80 (1.1) | none | 3.1 KB | 5.6 KB |
| `bevel` (two keys) | +2.89 (1.2) | none | +2.62 (1.05) | 3.03 (1.2) | none | 3.3 KB | 3.7 KB |
| `brass` | +5.85 (2.3) | lit to unlit 4.14 (1.7) | +5.86 (2.3) | 4.19 (1.7) | lit to unlit 1.83 (0.73) | 2.4 KB | 4.5 KB |
| `level` | +1.67 (0.67) | drain 1.37 (0.55) | +1.53 (0.61) | 1.94 (0.78) | drain 0.88 (0.35) | 1.1 KB | 2.1 KB |

Heap and pool are the document's, after the build, on the esp32c3 (the esp32s3 agrees to 3 %); a wall cached on a
board with PSRAM is one 240 x 240 x 2 B copy, 115 KB, 460 KB at 480. The build, once: 0.6 to 1.5 frames.

**Which layers are cheap as separate boxes.** A kernel fill costs by pixel, about 160 to 220 host instructions a pixel
for a dithered ramp, 280 to 370 for a conic ramp with rings, about 270 for a glow: so a box under 30 mm square is 0.3 to 1
frame once, drawn into the cache. Ranked by what a layer adds to the first draw (host, millions):

| layer | adds | what that is |
|---|---:|---|
| a faceplate's ramp, 26 x 14 mm | 2.06 | the one big box |
| its streaks, its window, screws and rim | 0.60, 0.46 | a mark is about a quarter of its ramp |
| the knob's conic rim, its conic face with rings | 3.12, 2.97 | a conic is 1.5 to 2 times a ramp |
| its cap, glint and pointer | 0.59, 0.13 | small boxes: noise |
| the chrome's sky ramp, 28 mm disc | 4.13 | the dearest layer of the six |
| its ground: base, eight strips, line, rim, two streaks | 0.31, 0.77, 1.12 | polygons by area, 30 to 70 an area pixel |
| eight strips against four | 0 | the strips' count costs wire and heap, not pixels |
| a key's face, its chamfer, its turned chamfer | 1.22, 0.27, 0.09 | a key is a ramp |
| a brass plate, a cap, the lit halo, a second cap | 2.54, 1.42, 2.16, 1.40 | the halo is a 17 mm glow |
| a level's groove, fill, streak, glint | 0.98, 0.46, 0.04, 0.18 | a column is cheap |

Not cheap: a layer that is redrawn. A key, a pushbutton or a level cannot sit in the cache, so its ramp is drawn again
at every full redraw (the "full redraw" column), and on an esp32c3 a step under a moving thing repaints the kernel fill
under it: the knob's pointer costs 0.66 frame a turn there, so a dial turned every frame needs a PSRAM board. The shine
is the same case at its worst: on an esp32c3 it needs the plate's kernel fill redrawn under the band each frame, 0.85
frame, and it never idles below 0.45, so it is a PSRAM-board accent and the esp32c3 document leaves it out.

Text over each finish, measured behind the glyphs against the colour drawn (WCAG, worst pixel of the label's box):
7.2:1 or better in both themes, 14:1 on the flat dials and the lit ground. The two rows near the floor are the keys
(7.2:1 dark, 10.2:1 light, Lc 84 and 75) and the faceplate window (8.3:1 dark).

## Look at

A dark faceplate of brushed steel with a bright band stretched up its left third, two slotted screws and a dark reading
window; a hi-fi knob with a lit top and a darker lower rim and a blue pointer; a ring of chrome, blue sky over a hard
horizon and a grey floor, round a dark dial; two graphite keys with a bright upper-left edge; a gold plate with a lit
and an unlit domed button, copper beside brass; a steel tube in a groove with a bright glint on the column's top. In
the light theme the same six are pale: a silver plate, a silver knob, a chrome ring with a darker sky, pale keys with a
dark lower edge, a dark brass plate, a bright tube in a dark groove.
