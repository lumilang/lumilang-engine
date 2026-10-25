# Backdrops and surfaces: what exists, which to use

A backdrop is what a scene's controls sit on: a ramp, a glow, a metal, a grille. LumiLang has no blur, tile or
texture primitive, so each look is built from boxes, polygons, lines, `scale` and a few inline images, and its price is
heap and redraw work, not pixels. `lumilang/examples/_surfaces.py` is the shared generator (one function per recipe),
`lumilang/examples/backdrops/` one rendered document per recipe, with `NOTES.md` carrying each one's cost (UI-131).
Research and gap list: #3546.

**Tiers.** Host = x86-64 callgrind instructions through `tools/lumilangcompare.py` (the real renderer); memory = wasm32
at target pointer sizes; esp32c3 = QEMU `-icount` retired instructions on the real image. **1 frame = 2.5 M
instructions** is an assumption, not a measurement, and a host instruction is not a target one: host frames rank
recipes, only esp32c3 rows are a budget. No recipe was measured on an esp32s3 (`lumilangcompare` boots the esp32c3
image only); the s3 figures below are older measurements of whole screens. Nothing ran on glass.

## 1. How today's looks are built

| look | built from | document | cost (frames, 1 = 2.5 M) | RAM | mono / e-paper |
|---|---|---|---|---|---|
| **glass wall** (`glass_wall`, HA Glass, `room_glass`) | a `box` with a 2-stop ramp (`accent_container` to `bg`) marked `cache`, holding 3 `image` instances of one 64x64 A8 disc blurred offline (erfc), tinted by tokens, `fit: fill`; cards are translucent ramps with a 1 px rim | 7.7 KB wire | esp32c3 first draw 15.9 M (6.3), label step 0.58 M (0.23); host cached step 0.24 M; s3 with PSRAM, ha_concepts Glass toggle 10.9 M (4.4), 99.6 M (40) without | heap 20.9 KB (4.1 KB per decoded disc copy); PSRAM copy 115 KB at 240x240, 307 KB at 480x320 | dithered blobs, text collides with them |
| **I1 brushed-metal watchface** (research trial; in the repo as `examples/std-instrument/`) | 4 concentric ring boxes with opposed ramps (steel), 32 low-opacity wedge polygons (2x16 nested repeat; the sunray), a `scale` of 121 ticks (the knurl), 8 border rings at 5 % (cotes), one 7 % highlight polygon | 5.6 KB wire | host first draw 14.0 M (5.6); one setpoint step 27.7 M (11.1): the arc and lance invalidate all 57,600 px for 698 changed | heap 5.2 KB, pool 6.5 KB | no: translucency is lost |
| **enamel / lumen themes** | no shapes: the theme's `bg` and surface ladder; enamel tints the neutrals, lumen is the glass look | 0 | a plain page: `blank`, esp32c3 first draw 0.87 M (0.35) with the card | 0.3 KB | surfaces become outlines |
| **bezels** (std `bezel`, `dome`, `soft_shadow`; `machined_bezel`) | stacked ring boxes with 2-stop ramps; soft shadow = 4 discs at 6 to 20 %; knurl = a `scale` | 0.7 to 2 KB each | `bezel` esp32c3 first draw 7.3 M (2.9), label step 0.48 M (0.19) | 1.1 KB | a ring survives |
| **glow and outline keys** (#3236, #3237) | not built: today a glow or shadow outside a box is the stacked discs above, or LVGL's box shadow for one node | 4 shapes | steps show on a 466 panel | 0 | no |
| **hatch** (`hatch`; the fill is #3123) | 32 parallel `line`s at 45 degrees clipped by min/max in their points | 1.4 KB wire | esp32c3 first draw 3.7 M (1.5), step 0.33 M (0.13) | heap 10 KB (312 B a line) | yes, in ink |

## 2. The library

`lumilang/examples/_surfaces.py`. Each recipe returns a `Recipe(wall, classes, components)`; `document(name, recipe,
*foreground)` puts the wall under a foreground; `reading_card()` is the legible text over any of them. Theme tokens
only, one `cache` box for the static part (`backdrops/generate.py --check` holds both, and a row here and in `NOTES.md`).
Measured on the 240 round, esp32c3: first draw and label step in M instructions (frames).

| recipe | call | node types | heap | first draw | label step | on mono | for |
|---|---|---|---:|---|---|---|---|
| `blank` | `blank()` | none (the page `bg`) | 0.3 KB | 0.87 (0.35) | 0.17 (0.07) | yes | any text screen |
| `glass` | `glass_wall()` | box ramp, `image` x3 via a component, translucent cards | 20.9 KB | 15.85 (6.3) | 0.58 (0.23) | blobs, text collides | a soft coloured room, PSRAM boards |
| `guilloche` | `guilloche()` | 3 repeats of 16 ring boxes in a shapes group | 1.8 KB | 15.95 (6.4) | 1.41 (0.56) | faint dither | dials, rounds |
| `cotes` | `cotes()` | 2x16 nested repeat of ring boxes | 2.0 KB | 16.55 (6.6) | 1.38 (0.55) | faint dither | dials, rounds |
| `perforation` | `dot_grid("perforation")` | 16x16 nested repeat of one box | 2.1 KB | 7.03 (2.8) | 0.43 (0.17) | rings | a grille |
| `checker` | `dot_grid("checker")` | 16x16 repeat, alternate cells `hidden` | 2.2 KB | 1.85 (0.74) | 0.28 (0.11) | grid outline | tiles, cheap texture |
| `halftone` | `dot_grid("halftone")` | 16x16 repeat, dot size by row | 3.2 KB | 3.75 (1.5) | 0.33 (0.13) | yes, ink | a grey made of ink |
| `vignette` | `vignette()` | 10 ring boxes of growing border | 1.4 KB | 12.88 (5.2) | 0.48 (0.19) | gone | lifts a flat ground |
| `bezel` | `machined_bezel()` | 4 ring boxes, a `scale` of 121 ticks | 1.1 KB | 7.32 (2.9) | 0.48 (0.19) | a ring | a watch rim |
| `sunray` | `sunray()` | 12 discs, 120 index-driven wedge polygons | 26.9 KB | 16.95 (6.8) | 1.40 (0.56) | dither | a brushed dial, PSRAM boards |
| `hatch` | `hatch()` | 32 index-driven `line`s | 10 KB | 3.66 (1.5) | 0.33 (0.13) | yes, ink | e-paper, categories |

Host figures for 480x480 and 320x240, the uncached step and the wire sizes are in `backdrops/NOTES.md`.
The label step is paid in full on a board with no PSRAM; with PSRAM and `cache` it is the plain page's 0.19 M host.

**Waiting on the engine, deliberately not built:** brushed aluminium (63 KB heap), linen (59 KB), carbon fibre
(78 KB, build 34.5 M host), wood (20 KB) and a hex mosaic (54 KB) render well today, but their lines, polygons and
class picks read the repeat index, so each instance is stored at ~220-300 B where a templated box costs 8 B. They wait
for #3478 (templates for index-driven shapes; #3300, #3315). Also waiting: smooth radial and conic ramps, dither, grain
and a hatch fill as one rasteriser paint (#3542; #3108, #3146, #3123, #48); a cache without PSRAM (#3543);
one decoded copy per inline image (#3544); `fit: tile` (#3545).

**Pitfalls of what exists.** The glass wall holds one decoded copy of its disc per instance (4.1 KB each), and a
scaled glow that moves is re-transformed every frame it moves; its translucent layers cost ~30 instructions a pixel
over 4 to 5 of them. The I1 face stores each wedge at ~220 B and repaints whole under its arc. Stacked-disc shadows and
bezels show 4 to 5 px steps on a 466 panel. A `line` whose points read the index is stored per instance (`hatch`: 312 B).

## 3. I want X: which recipe, on which board

Board classes: **C** = no PSRAM, 240 round (esp32c3, M5Dial): internal RAM 36-47 KB free, no cache. **P** = PSRAM
(esp32s3 with PSRAM, esp32p4): the cache holds. **E** = e-paper, 1-bit or grey.

| I want | use | C | P | E |
|---|---|---|---|---|
| no backdrop | `blank` | 0.35 frame | same | same |
| soft glowing glass | `glass_wall` | static screens only: 6.3 frames to draw, 21 KB heap, 0.23 per label change | yes: drawn once, 115 KB PSRAM at 240 | no: use cards as outlines and a hatch |
| an engraved dial | `guilloche`, `cotes` | each label change under it 0.55 frame: only where nothing changes | yes | no: dither |
| a speaker grille or tiles | `dot_grid` perforation or checker | yes: 0.11-0.17 frame a change, 2 KB | yes | outlines |
| a grey made of ink | `dot_grid` halftone | yes: 0.13 | yes | yes |
| a darkened edge | `vignette` | yes: 0.19, 5.2 frames once | yes | no: flat |
| a watch bezel | `machined_bezel` | yes: 0.19 | yes | a ring |
| a brushed dial | `sunray` | no: 27 KB of 36-47 | yes | no |
| hatching, categories | `hatch` | with `lines=16` (6 KB, 0.10 frame a change) | yes | yes: the one that is ink by nature |
| brushed metal, linen, carbon, wood, hex | none yet | no | after #3478 | no |
| a soft shadow or glow of a node | std `soft_shadow` (4 discs) | yes | yes | no |
| frosted glass over live content | not possible (#1695: +67 % instructions, a seam at every 40-line band) | no | no | no |
| a photo or a tiled bitmap | an `image` (RGB565 115 KB at 240); no tiling (#3545); JPEG on the P4 is not wired to the image node (#3449) | no | yes | no |

## 4. Rules

1. **Draw a static backdrop once.** One opaque `box` marked `cache` holds the whole static backdrop; what moves
   sits above it, never inside, since a change inside stales the copy. Host, one label over `guilloche`:
   0.19 M cached against 1.36 M uncached (7x); over a plain page 0.19 M. A sibling group left outside the cache is
   redrawn under every change. A copy is taken only over an opaque surface or one plain colour.
2. **On a board without PSRAM every change repaints the backdrop under it.** Keep to the recipes with a label step
   of 0.2 frame or less and a heap of 8 KB or less (`dot_grid`, `vignette`, `machined_bezel`, `hatch` at 16 lines). A
   full redraw costs the first draw again, 2.8 to 6.8 frames for a rich one: a page change or an arc step is a stall.
3. **Never animate per frame what costs more than a fraction of a frame.** A moving node repaints what lies under it
   each frame: the research's shimmer band over brushed metal cost 3.2 M host (1.3 frames) a frame. Keep the moving area small
   and the backdrop under it cached; what invalidates the screen decides how often a backdrop is paid
   (I1's setpoint step: 698 changed pixels, 57,600 invalidated, 11 frames).
4. **Colours are tokens and classes, never hex,** so one document is dark, light, and every direction. The
   recipes render in `lumen-dark` and `lumen-light`.
5. **Text and targets stay readable over any backdrop.** Put them on a `surface_1` card, at least 85 % opaque (75 %
   over a strong glow, 95 % over ink): measured behind the text, `fg` stays above 12:1 and `muted` above 4.6:1 on
   every recipe in both themes; a bare frosted card at 16 % over a bright glow gives `fg` 2.4:1. Textures stay
   translucent or thin (`TOUCH.md` sizes the targets); a check that reads the render under each label is #3548.
6. **Blank is a legitimate backdrop.** `blank` is the page `bg` with no node and no cache: 0.35 frame to draw
   on an esp32c3, readable at every contrast the theme guarantees. Choose texture for a reason, not by default.
7. **Hairlines in millimetres on a dense panel.** 1 px is 0.096 mm on the 240 round and 0.055 mm on a 466: brushing
   that reads on the first nearly vanishes on the second. `stroke_width` takes mm.
8. **Rings and dots are ellipses on a wide panel** (percent geometry); lay them under a round or square one.
9. **A 1-bit panel needs ink, not opacity.** Under the mono theme `hatch` and `halftone` keep their pattern,
   `perforation` and `checker` become outlines, `bezel` a ring; `guilloche`, `cotes`, `sunray` and the glass wall come out
   as dither and `vignette` disappears. E-paper boots light: author the ink dark on paper.

## 5. Evidence

Re-run for this page, esp32c3 QEMU and host, against the research (`~/research/backdrops-and-surfaces-2026-10/`):
`guilloche` first draw 15.22 M and label step 1.24 M (research: 15.31, 1.24); `vignette` 12.48 M and 0.35 M (12.48,
0.36); the I1 trial on host 14.02 M first draw and 27.66 M for the step (14.02, 27.66). The shipped recipes are these
re-written in tokens and measured again with `lumilangcompare` (state `living`, step 21.5 to 22.0, 240 round); the mono
and contrast statements come from `render_harness --theme-display mono` and a pixel read behind the text, not from a
board. Rules and ratios beyond these are inferred from the esp32c3 and host rows, not seen on glass.
