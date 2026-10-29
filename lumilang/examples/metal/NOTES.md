# metal

Two metal finishes from one library, `_metal.py`: a brushed steel faceplate and a turned aluminium knob. They are shown
as a hi-fi amplifier front on one metal wall, in both themes (the picture, `metal-amp.png`, is the dark one), and side by side on
a two-up sheet (`metal-sheet.png`). Every edge on either finish is a slope, not a cut.

## What this demonstrates

- **Metal is read from a few cues, and each is a few boxes.** The kernel paints one ramp and one mark a node, so a finish
  is the smallest stack that carries its cue, not a picture of the metal.
- **Brushed steel: the highlight is stretched across the grain.** The grooves run along the plate and scatter light
  across it, so the light is a band (a three-stop ramp along the plate) and the grooves that catch it are rows of a
  hashed intensity (`streaks`). The rows are finer than they were (depth 6, with 4 of grain, from 11 and 3), so they read
  as one grain and not as stripes of different greys. Without the mark the band alone is satin steel, which every chip
  draws.
- **The glint is a lobe, and it stops at the glass.** It crosses the plate every seven seconds as seven strips side by
  side, brightest in the middle and none more than 40 % of the peak above its neighbour, each strip one blend a pixel
  (stacked translucent layers drift in hue on 5-6-5 pixels). The reading window is above it, so the glint passes under
  the window and never through the reading. A single polygon, which it was, has two straight edges and no way to fade.
- **A screw is a dome with a cut in it.** A lit spot toward the light, a dark slot and, under it, the lit wall of the
  cut that faces the light.
- **Turned aluminium: one lobe, seamless, no crease.** A conic ramp whose near and far stops are the same tone closes
  with no seam and gives one lobe of light, brightest at twelve o'clock; pitch-2 `rings` are the lathe's grooves. The
  lobe's dark point is the face's own `body` tone, not its darkest, so the crease the ramp makes at six o'clock is a
  step of a few levels, and a soft glint at the lit rim covers the crest at twelve. The pointer turns; the reflection
  does not, as a real one does not.
- **The knob steps down through a slope, not a ring.** The rim is the lobe at full contrast, the face at about half, and
  between them a ring of the lobe at half strength over the rim. The edge between rim and face is two steps of a few
  levels, a bevel, where it was one. The cap is a dish and not a ball: a wall ramped from dark at its
  top to light at its foot, the way a hollow cut in a lit face shades, under a 1 px lip, and a flat floor a step in. No halo,
  no hot spot; a bright ball in a dark glow reads as a bearing in a pit.
- **A reading window is a cut with glass in it.** The bezel is a frame a step off the plate with a dark lip along its top and
  left and a lit one along its lower and right edges, the way a cut in a plate faces the light; it is static, so it goes in
  the wall's cache. The glass is a flat pane with a sheen over its upper half that is lighter at the top and falls to the
  pane's own tone (a light ramp, not a step) and one soft glare strip leaning across its left third, clear of the reading.
  The sheen and the glare are siblings of the text, so the ground the text is read against is the flat pane. A level bar
  of ten cells under the reading is lit up to the volume, one `repeat` of a single cell bound to `vol`, so the window shows
  the value twice, as a number and as a length.
- **Print, not text laid on grain.** Text never sits on the grain: a band's bright centre and its dark ends are both
  under a line of it, and a line of white on brushed steel measured 1.6:1 at the band. Readings sit in a window in the
  glass's own ink (a dark pane, in either theme), and the legends are printed on the graphite plate (dark theme) or the
  silver one (light theme), whose ladder keeps the whole panel a step or two from the ink. A second, lit copy of each
  legend under it, for an engraved look, was tried and dropped: a label that is the colour of its ground cannot be
  read, and nothing that grades text can tell it from a mistake.
- **The light is a ladder of tones, one per theme.** `Tones` names deep, low, body, high, sheen, glint and scratch once. The
  neutral tokens reverse between themes, so a dark ladder in the light theme is the same metal in negative; each theme
  draws the ladder made for it. The plate behind the amplifier is `graphite`: dark with a band of `surface_3` in the dark
  theme, pale silver in the light one.
- **One light, from the upper left.** The band is at a quarter of the plate, the knob's lobe and glint are at twelve
  o'clock, the screws' lit spots are upper left, the knob's shadow falls lower right.

## The documents

| name | call | what it draws | fill level | for |
|---|---|---|---|---|
| `steel` | `steel_plate(width, height, tones)` + `shine()` + `reading_window()` | band-and-streaks plate, lit edge, rim, two screws; a window the reading sits in; a feathered glint under it | 2 (1 without the streaks and the glint) | a faceplate behind a reading |
| `spun` | `turned_knob(key, size, tones)` | shadow, conic rim, a slope ring, conic face with rings, a dished cap, a glint; a pointer turned by `key`, a drag turns it | 2 (1: vertical ramps) | a knob |
| `amp` | `amplifier()` in `generate.py` | a graphite wall, four screws, a window (Master 62 %, a ten-cell level bar), the knob inside a printed scale of eleven ticks, four legends on a grid | 2 (1: the wall without streaks, the knob without conics) | the two finishes as one product |
| `gallery` | `gallery()` | the faceplate and the knob side by side, each in a cell of its own, on the lit face | 2 | seeing them together |

Fill level 1 is what an esp32c3 draws (ramps, grain, glow); level 2 adds the conic ramp and every mark. `tier` 1 is the
document an esp32c3 is sent, with the marks, the conic ramp and the glint left out; `tier` 0 is a 1-bit panel's, with no
glow either. The 1-bit tier was held to its rule (no glow) and not drawn again for this change.

## What it costs

On the 240 round, emulated: an esp32c3 (no PSRAM) and an esp32s3 (PSRAM, the wall cached), retired instructions in
millions, frames in brackets at 2.5 M a frame. First draw is the finish's own marginal cost over the bare lit face
(9.57 M on the esp32c3, 9.02 M on the esp32s3); it is paid once on a board with PSRAM and again at every full redraw
without. The esp32c3 columns are the document as sent (no marks, no conic, no glint). Each cell is before the softening,
then after.

| finish | esp32c3 first draw | esp32c3 step | esp32s3 first draw | esp32s3 step | wire | heap | pool |
|---|---|---|---|---|---:|---:|---:|
| `steel`, still | +2.57 (1.03), +2.70 (1.08) | label 0.48 (0.19), 0.48 (0.19) | +2.54 (1.02), +2.67 (1.07) | label 0.13 (0.05), 0.15 (0.06) | 2.3 KB, 3.1 KB | 1.5 KB, 2.0 KB | 3.9 KB, 5.0 KB |
| `steel`, with the glint | not drawn | not drawn | +2.69 (1.08), +3.16 (1.26) | **idle 0.14 (0.06), 0.46 (0.18); sweep 0.44 (0.18), 0.92 (0.37) a frame** | 2.7 KB, 4.7 KB | 2.5 KB, 5.1 KB | 4.3 KB, 5.4 KB |
| `spun` | +4.89 (1.96), +7.21 (2.88) | pointer 1.61 (0.64), 2.06 (0.82) | +5.51 (2.20), +7.88 (3.15) | pointer 0.19 (0.08), 0.20 (0.08) | 2.1 KB, 2.5 KB | 1.7 KB, 1.8 KB | 3.4 KB, 4.0 KB |

Each document's own cost, on the glass it is for, after the change: the wall is a full-page brushed fill, so it is most of
the cost, and the marginal figure is over that bare wall.

| document | glass | first draw, esp32s3 | first draw, esp32c3 (as sent) | step | wire | heap | pool |
|---|---|---:|---:|---|---:|---:|---:|
| `amp` | 480 x 320 | 38.4 M (15.4), host first draw +3.0 M, not re-measured on the emulated chip | 34.4 M (13.8), +13.5 over the wall | pointer 0.23 (0.09) on the esp32s3, 2.26 (0.90) on the esp32c3; no idle cost | 9.9 KB | 7.5 KB | 13.6 KB |
| `gallery` | 640 x 320 | 52.4 M (20.9), +21.2 | 51.4 M (20.6), +18.4 (the esp32s3 without the glint: 47.1 M) | idle 0.75 (0.30), the glint crossing 1.3 (0.5) a frame | 7.3 KB | 6.7 KB | 9.9 KB |

**What the softening costs.** The knob is the one that grows at the first draw: the slope ring is a second conic ramp of
nearly the rim's size, 2.55 M at 20 mm, and the cap's seat a 0.53 M glow, so the knob costs 2.4 M more (0.95 frame) at
the first draw on either chip and 0.4 M more (0.18 frame) a turn on the esp32c3, which redraws the kernel fill under the
pointer; on the esp32s3 a turn is the same. The faceplate costs 0.13 M more at the first draw (the finer rows and the
window above the glint). The glint is the expensive part and the only one that is paid again every frame: seven
strips with four expressions each are 28 expressions read every frame, against 4, so a board with PSRAM pays 0.18 frame
a frame while it idles (0.06 before) and 0.37 while the glint crosses (0.18 before), and 2.6 KB of heap more. It is the
same kind of cost as before and scales with the strips: it belongs on a plate, which is why the amplifier does not carry
one and the gallery's faceplate does, and why the esp32c3 document leaves it out. The wire grows by 2 KB with the strips'
expressions.

**What the window and the cap cost.** On the esp32c3 as sent the amplifier's first draw grows from 31.3 M to 34.4 M (12.5 to
13.8 frames, +1.24) and a turn of the knob with its reading stays 2.7 M (1.07 frame); an idle frame is still 188
instructions. The window adds a bezel of three boxes, a sheen ramp over half the pane, five glare strips, ten cells and a
caption (nine nodes more than before, 1.8 KB of wire, 1.9 KB of heap, 2.6 KB of pool); the cap's two ramps cover
about half the pixels of the seat's glow and the ball they replace. The cells are one `repeat`: ten separate boxes did not fit the 36 KB pool of the
two small round boards.

**Which layers are cheap as separate boxes.** A kernel fill costs by pixel, about 160 to 220 host instructions a pixel
for a dithered ramp, 280 to 370 for a conic ramp with rings, about 270 for a glow. Ranked by what a layer adds to the
first draw (host, millions), before the softening where there is a figure and after:

| layer | adds | what that is |
|---|---:|---|
| a faceplate's ramp, 26 x 14 mm | 2.06 | the one big box |
| its streaks | 0.59 (0.60) | a mark is about a quarter of its ramp, and the finer rows cost no more |
| its screws and rim | 0.32 | small boxes |
| its window | 0.29 (0.46 with screws and rim) | a card and two hairlines |
| its glint, seven strips | 0.28 | one blend a pixel; the cost is the frames, not the first draw |
| the knob's conic rim, 20 mm | 2.71 (3.12) | a conic is 1.5 to 2 times a ramp |
| the slope ring | 2.55 (none) | the price of a bevel that is a slope |
| its conic face with rings | 2.87 (2.97) | |
| its dished cap, glint and pointer | the cap: about half the pixels of the seat and ball it replaces; 0.28, 0.13 | small boxes |

Not cheap: a layer that is redrawn. On an esp32c3 a step under a moving thing repaints the kernel fill under it: the
knob's pointer costs 0.82 frame a turn there, so a dial turned every frame needs a PSRAM board.

Text over each document, measured behind the glyphs against the colour drawn (worst pixel of the label's box):
8.2:1 or better in both themes, 87 and above in APCA Lc in the dark theme and 75.6 and above in the light one. The
tightest are the legends on the graphite plate (8.2:1, Lc 87) and the scale's "10" on the silver one (10.2:1, Lc 75.6).
The readings sit on the glass at 13.5:1 in the dark theme and 10:1 in the light one.

## Look at

A dark plate of brushed graphite, finely grained, with a display window at the upper left, set in a bezel that is lit along its
lower edge, a glassy dark pane in it (Master, 62 % large, a ten-cell level bar lit to six cells, a faint glare at its left),
a turned-aluminium knob at the right whose lobe of light fades at twelve o'clock and whose rim slopes into its face to a dished cap at its centre, a
blue pointer, a printed scale of eleven ticks round it with 0 and 10 at its ends, and legends beneath; four screws in the
corners. The light theme is the same on pale silver with a dark display. On the sheet, a steel faceplate with a soft glare
at its upper right that fades out under the window, and the knob beside it.
