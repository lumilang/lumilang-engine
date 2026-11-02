# Backdrops and surfaces: one material system, five places to put it

A backdrop is what a scene's controls sit on. LumiLang paints a node's fill from each pixel's place in its box (UI-134:
ramps, dither, grain, marks), so a surface is a **material** (a class body of fill keys) placed on a **surface** (the
wall, a plate, a button's platter, a level bar's column, the box behind an arc). `lumilang/examples/_surfaces.py` is the
library: one function per material, one per surface, one per gallery recipe; `lumilang/examples/backdrops/` renders each
recipe on four geometries, `NOTES.md` carries the costs. The first round of this library (#3554) was built from stacked
shapes before the kernel existed; this one replaces it. Past the five surfaces, an **ambient accent** (section 2a) is
a sixth, different thing: not a material, a tiny sibling that moves to look alive.

**Tiers.** Host = x86-64 callgrind instructions through `tools/lumilangcompare.py` (the real renderer); memory = wasm32 at
target pointer sizes; esp32c3 = QEMU `-icount` retired instructions on the real image, `PANEL_FILL` 1 (ramps, no
mark). **1 frame = 2.5 M instructions** is an assumption; host frames rank, esp32c3 rows budget. Nothing ran on glass.

## 1. What the library is drawn from

| reference | what it taught the library |
|---|---|
| watch dials: sunray and guilloché faces, côtes de Genève | texture lives on the dial, inside a rehaut, read as light on metal: thin marks at low alpha, never under the numerals |
| automotive clusters, the Nest thermostat | a dark neutral ground lit from the centre; colour appears only as a wash behind the hero reading, in the state's own colour |
| marine and aviation instruments (chartplotters, EFIS) | a flat matte ground with nothing under data; the bezel is the only frame, and it is around the glass, not on it |
| hi-fi and lab faceplates | brushing runs along the plate and stops at its edge; a grille sits where the speaker is |
| print | a halftone screen is a tone, not a motif; paper grain is barely there |
| Material 3 tonal surfaces | depth is one tonal step per level; no texture carries hierarchy |
| stationery (dotted and ruled notebooks, graph paper) | the one pattern drawn to sit under writing: a 5 mm pitch, a dot a tenth of it, 15-30 % grey, so the writing wins |
| instrument graticules (an oscilloscope's ten by eight divisions, polar graph paper, a radar scope's range rings) | a reference frame under live data: thin rules at one quiet tone, the centre lines heavier, a hub where bearings would meet |
| laboratory glassware (a burette's graduations) | a scale on the glass itself: a short tick every tenth, a longer one every fifth, read on the empty part |
| lathe-spun metal (hi-fi knobs and dial faces) | circular brushing so fine it is a tone, under one highlight lobe; the part is lit, the ground is not |
| heraldic hatching (Petra Sancta, 1638) and the rule that colour is never the only cue | a pattern per state where there is no colour: vertical lines, dots, plain; the pattern is a code, so it never varies |

From which the rules in section 5: the ground is one tonal step; texture lives on a part, unless the part is a page
made to carry writing; marks stay under 25 % alpha; colour is state, and on two inks a pattern is; one material per
screen; a dozen rules are shapes, a texture is the kernel.

## 2. Materials and surfaces

Materials (each returns a class body; a ramp alone is fill level 1, every chip; a `fill-pattern` is level 2, every chip
but the esp32c3):

| material | call | what it paints | fill level |
|---|---|---|---|
| lit face | `lift(top, bottom, shape, grain)` | one tonal step from the centre (`radial`) or the top edge, dithered, grain 0-3 | 1 |
| wash | `wash(tint, level, shape, to, hold)` | state colour: a dome (`radial`), a band from an edge, or a column solid to `hold` % then shading to `to` | 1 |
| brushed | `brushed(along, light, depth, grain)` | streaks of a hashed intensity per row over a one-step ramp | 2 |
| engraved | `engraved(marks, ink, alpha, level, pitch, count)` | `rings`, `spokes` or `lines` in thin ink at low alpha over a radial lift | 2 |
| grille | `grille(ink, pitch, level, alpha)` | round holes on a pitch, darker than the plate | 2 |
| screen | `screen(ink, level, alpha)` | a halftone: tone made of ink | 2 |
| hatched | `hatched(ink, alpha, level, pitch, angle)` | diagonal lines | 2 |
| dotted | `dotted(ink, alpha, pitch, level, base)` | a stationery dot grid over the lit face (or `base`): a dot a tenth of the pitch, `muted` at 30 % | 2 |
| spun | `spun(base, light, ink, alpha, pitch, jitter)` | lathe-spun metal: a seamless conic lobe (near and far stop the same `light`, `base` at six o'clock) under rings a pixel wide at a hashed stray | 2 |
| tinctured | `tinctured(material, band, ink, alpha, pitch)` | a state band's mark over its wash: `danger` vertical lines, `warn` dots, `ok` plain; 22 % on colour, 100 for ink | 2 |

Surfaces (where a material goes), and what the engine lets each do today:

| surface | call | how | reach today |
|---|---|---|---|
| wall | `wall(children, style=material)` | one 100 % box marked `cache`; the material is its style | any material. A box past 100 % of its parent draws nothing, so the lift's centre is the screen's |
| plate, band | `plate(material, at, size)`, `band(material, side, mm)` | a confined box in millimetres (a disc on any panel), a strip centred on an edge | any material; the plate's children (a rehaut hairline) draw over it |
| platter | `platter(material, lit)` | two classes, `platter_off`/`platter_on`, swapped by a class condition; the press is `opacity` 60 + an `fg` rim | any material, but a `while` look's `background-color` is invisible on a painted fill and a look cannot name a fill key, so the lit state is a class, never a look |
| level | `level(key, id, fill_class)` | a `col` trough packing one box at its base, height `key %`, its class a band | `wash(tint, 100, "to-bottom", to="outline", hold=70)`; a native `bar`'s indicator takes LVGL's two-stop ramp only, and a fill key on a `bar` paints its trough |
| ring face | `ring_face(material, ring)` | the arc's own box carries the material, `border-radius` a circle | `wash(tint, level, "radial", to=<the ground under it>)`; the arc's stroke is a flat `arc-color` |
| graduated level | `graduated_level(key, id, fill_class, ticks)` | `level()` in a trough whose glass carries nine hairline ticks, a longer one every fifth, placed by one repeat | any band class on the liquid; the ticks are shapes, so they draw on every chip and in ink |
| graticule | `chart_graticule(divisions, division, at, data)`, `polar_graticule(rings, bearings, reach, hub)` | rules as one-pixel boxes and lines placed by a repeat, on a plate or as an arc's children | shapes, not the kernel: eighteen rules are sparse (section 5, rule 10), the divisions land on the rim exactly, and they draw on every chip |

`bands(key, worst_first)` turns one severity ladder into the class condition every surface shares, so a reading colours
its dome, its ring, its level and its platter from one rule.

**Where it does not translate.** The arc's stroke cannot carry a ramp or a mark: `lv_draw_arc` takes one colour and
the kernel paints boxes (a gap: a ring-masked conic in the kernel, not filed). A `bar`'s indicator cannot carry the
kernel (SPEC.md says so); use `level()`. A `while` look cannot change a fill (motion.json's look props have no fill
key), so a pressed platter dims. A 1-bit panel draws a ramped platter as dither under its label; keep lit platters
flat. The esp32c3 draws no mark: on it the library is `lift`, `wash`, `blank`, `bezel`, `hatch`, and this round's
`graticule`, `polar` and `graduated`, whose rules are shapes.

**Found drawing this round, in the kernel as it is.** One ramp and one mark per node: a second mark is a second node,
which is lossless only over a flat ground (its own base at `background-opacity` tints a ramp under it). A linear ramp
runs `to-right` or `to-bottom` only; the other two directions are the stops swapped. A radial ramp reaches the shorter
side, so on a wide box it is a disc with the far stop around it. A conic ramp starts at twelve o'clock and closes with
a seam unless its near and far stops are one colour; with `gradient-via` that gives one lobe, at `gradient-via-at`,
never two. A `spokes` mark is at least a hundredth of a turn wide (`fill-level` 1 of 1024 units), a wedge on a bearing
line, so a polar graticule's bearings are lines. A `fill-pitch` in millimetres rounds to whole pixels, so a `grid` of
ten divisions on a 25 mm plate lands its last line 4 px short of the rim; a repeat of hairline boxes at percent
positions does not. `dots` take no `fill-jitter`, so a stipple, a speckled glaze or a terrazzo is not drawable; a
mark whose width or density follows the ramp (an engraving's tone, a gradient halftone) is not either, except that a
two-ink panel's ordered dither is exactly that. An arc's own `text` draws under its children, so a reading over a
face is a `label` child after it. None of these is filed; the first two (a `fill-jitter` for dots, a mark level that
follows the ramp) are the ones a next material would want.

## 2a. Ambient accents: a sixth place, past the five surfaces

A still backdrop reads as dead glass once the eye notices nothing in it ever changes. An **ambient accent** is a tiny
sibling that moves on its own, not bound to any state key, so the screen reads as alive without a reading to make it
so (DEC-244). It is not a material: no fill key binds to state (DEC-234), so "alive" is `at`, `rotate`, `hidden` or
`class` on a small shape, never a wash whose opacity drifts.

| recipe | call | what it draws | fill level |
|---|---|---|---|
| `ambient_dot` | `drift_dot(radius, period_ms, size, color, phase_ms)` | a small dot orbiting a point, `period_ms` a lap | none - a flat `background-color`, no kernel key |
| `ambient_sweep` | `radar_sweep(reach, period_ms, stroke, color, alpha, phase_ms)` | a thin highlight line turning like a radar beam | none - `line` stroke keys, no kernel key |

**Why a `shapes` group, and why outside the wall's `cache`.** `g.uptime` (the panel's own uptime, no document declares
it) is readable from any bound key, but a plain sibling node's `at`/`rotate` only re-reads a bound value when a state
patch arrives - a `shapes` group reading `g.uptime` is the one place in the engine that re-reads it every frame
(confirmed against `instrument_radar`'s beam, the same construction, section 6). So both accents return one `shapes`
group of a single moving child, called as `document()`'s extra foreground, beside the reading card: `document(name,
recipe, card, _surfaces.drift_dot())`. Never pass it to `wall()`'s own `children`: measured on esp32s3 QEMU (PSRAM,
section 6), a forced redraw of the backdrop's own area costs 0.82 M with the accent correctly outside the cache (the
cache still blits; only the tiny accent group draws fresh) against 9.41 M with it nested inside - indistinguishable
from the 9.36-9.39 M first draw. Nested, the cache draws once and then never again: every later redraw of that area
is paid in full, which is not a percentage tax, it is the entire benefit of `cache` gone. Section 6 has the table.

**What it costs**, `lift` plus one reading card as the ground, so the figure is the accent's own marginal cost (`lumilang/examples/backdrops/backdrops-ambient_dot.lumi.json` and `-ambient_sweep.lumi.json`):

| accent | heap (marginal) | esp32c3 idle frame (one tick) | esp32c3 first draw (marginal) | host steady frame (one tick) |
|---|---:|---|---|---|
| `drift_dot` | +464 B [meas, QEMU] | 0.14 M (0.06 frame) | +0.09 M (0.04 frame) | 72.9 k (0.03 frame) |
| `radar_sweep` | +604 B [meas, QEMU] | 0.25 M (0.10 frame) | +0.12 M (0.05 frame) | 0.12 M (0.05 frame) |

Both are `PANEL_FILL` level 0: neither uses a kernel key (`drift_dot`'s box is a flat `background-color`, `radar_sweep`
is a `line`'s native stroke), so unlike `dial`/`sunray`/`brushed`/`grille`/`screen` an esp32c3 manifest never refuses
either. A board with no PSRAM pays the idle frame every tick (no cache to blit); a board with PSRAM pays it too, since
the accent's own `shapes` group is never cached - the point of keeping it outside `wall()`. **Use when** a screen
would otherwise sit dead for minutes (a scene with no live reading, a kiosk idle page); pick `drift_dot` for the
cheaper of the two, `radar_sweep` where "scanning" reads better than "orbiting". **Do not use** over e-paper (G2/G3 in
`~/research/backdrops-and-surfaces-2026-10.md`'s catalogue: dynamic, never static, and a 1-bit panel's refresh is the
one budget an ambient accent is not worth spending) or layered with more than one accent on a small board (each is its
own `shapes` group and its own per-frame cost; two is twice the idle-frame tax for one "alive" impression).

## 3. The recipes

Measured on the 240 round, esp32c3: first draw and label step in M instructions (frames); heap wasm32.

| recipe | call | nodes | heap | first draw | label step | on mono | for |
|---|---|---|---:|---|---|---|---|
| `blank` | `blank()` | none | 0.5 KB | 0.87 (0.35) | 0.18 (0.07) | yes | any text screen |
| `lift` | `lift_wall()` | 1 fill box | 0.6 KB | 10.10 (4.0) | 0.34 (0.14) | flat | the default ground: a lit face, no band, no step |
| `glass` | `glass_wall()` | wall + 1 radial disc | 1.5 KB | 12.69 (5.1) | 0.43 (0.17) | flat | a mood: one cool light, frosted cards |
| `dial` | `dial_face()` | wall + 30 mm disc + rehaut | 0.8 KB | 15.83 (6.3) * | 0.56 (0.22) * | dots | an engraved dial under a reading |
| `sunray` | `dial_face("spokes", count=96)` | the same | 0.8 KB | 15.84 (6.3) * | 0.56 (0.22) * | dots | a sunray dial |
| `brushed` | `brushed_plate()` | wall + 44 x 26 mm plate + rim | 0.8 KB | 15.43 (6.2) * | 0.49 (0.20) * | flat | a faceplate behind a control group |
| `grille` | `grille_bezel(margin_mm)` | wall + 4 strips | 1.0 KB | 11.05 (4.4) * | 0.32 (0.13) * | outlines | a frame around flush glass, an enclosure |
| `screen` | `screen_band()` | wall + 1 strip | 0.7 KB | 10.79 (4.3) * | 0.32 (0.13) * | yes, ink | a tinted header; grey on e-paper |
| `hatch` | `hatch()` | 32 index-driven `line`s | 9.8 KB | 3.66 (1.5) | 0.34 (0.14) | yes, ink | e-paper, category areas; never under text in colour |
| `bezel` | `machined_bezel()` | 4 ring boxes, a 121-tick `scale` | 1.3 KB | 7.29 (2.9) | 0.49 (0.20) | a ring | a watch rim; round panels only |
| `state_dome` | `state_dome(key, bands, at, size)` | wall + 1 disc per band | 1.1 KB | 17.12 (6.8) | band flip 13.99 (5.6) | flat | one hero reading that needs eyes on it |
| `surfaces` | `platter()`, `level()`, `ring_face()` | see section 2 | 2.4 KB | 12.78 (5.1) | band flip 7.70 (3.1) | ring and bar; flat platters | the same wash on a button, a bar, an arc |
| `dotgrid` | `dot_grid_wall()` | 1 fill box | 0.6 KB | 8.96 (3.6) * | 0.32 (0.13) * | ink dots at `alpha` 100 | a page of cards and text; the layout's grid |
| `graticule` | `chart_graticule(data=...)` | wall + 25 x 20 mm plate + 18 hairlines + a line | 1.7 KB | 10.70 (4.3) | 0.36 (0.14) | yes, ink | the ground under a plot |
| `polar` | `polar_graticule()` as an arc's children | wall + arc + 4 rings, 8 bearings, a hub | 1.9 KB | 11.88 (4.8) | band flip 6.65 (2.7) | rings and cardinals ink | a scale inside an arc |
| `spun` | `spun_dial()`, `platter(spun(), ...)` | wall + 28 mm disc + rehaut + 2 knobs | 1.7 KB | 15.72 (6.3) * | 0.54 (0.22) * | dots; flat lit knob | a knob, a dial face |
| `tincture` | `tinctured(wash, band)` by `bands()` | wall + arc + level | 1.5 KB | 11.17 (4.5) * | band flip 7.34 (2.9) * | `tincture_ink`: marks ink, no wash | a state a two-ink panel reads |
| `graduated` | `graduated_level(key, id, bands)` | wall + tube of 9 ticks + level | 1.8 KB | 10.94 (4.4) | band flip 1.48 (0.6) | ticks and liquid ink | a level with a scale |

\* the esp32c3 row is the ramp with the mark left out; its manifest refuses the document first. Wire sizes, host
figures and the esp32c3 build cost are in `backdrops/NOTES.md`. With PSRAM and `cache`, a label step over any of
them is the plain page's.

The six of this round on the esp32s3 (QEMU, quad PSRAM: `cache` holds and every mark draws), first draw and the
step that applies, M instructions (frames); the alternative each sparse recipe was measured against beside it:

| recipe | esp32s3 first draw | esp32s3 step | as the kernel instead | heap, kernel |
|---|---|---|---|---|
| `lift` (reference) | 9.38 (3.8) | label 0.16 (0.06) | - | - |
| `dotgrid` | 8.72 (3.5) | label 0.16 (0.06) | is the kernel: 64 dots on this panel, 256 on a 480 | - |
| `graticule` | 9.65 (3.9) | label 0.19 (0.08) | `grid` on the plate: 12.00 (4.8) first, 12.34 on the esp32c3 with the grid dropped, and the last division 4 px short | 1.3 KB |
| `polar` | 11.29 (4.5) | band 2.41 (1.0) | `rings` on the arc's box: 14.72 (5.9) first, band 5.76 (2.3); refused on the esp32c3 | 1.8 KB |
| `spun` | 17.05 (6.8) | label 0.19 (0.08) | is the kernel: a conic and a ring every other pixel; the dearest face in the library, on a 28 mm disc | - |
| `tincture` | 10.59 (4.2) | band 3.84 (1.5) | is the kernel: a class body is what a `bands()` condition swaps | - |
| `graduated` | 10.19 (4.1) | band 0.59 (0.2) | `lines` on the trough would round a 2.5 mm pitch to 15 px and lose the long tick | - |

**Retired from #3554, and why.** `vignette` (ten stacked rings: a visible hard disc edge, a stadium on a rectangle)
is `lift`. `glass` with three saturated discs (busy, competed with the cards, 21 KB of decoded masks) is one disc of
the kernel. `guilloche` and `cotes` (48 hairline circles over the whole screen, 1.4 M a label step) are `dial`.
`sunray` as 120 polygons (27 KB, a starburst) is the `spokes` mark on a disc. `perforation` full-bleed is `grille`
in strips. `checker` (a transparency checkerboard; no reference domain uses one as a ground) and `halftone` as 16
rows of growing dots (a motif) are gone; `screen` is the tone they were for. `hatch` and `bezel` stay.

## 4. I want X: which recipe, on which board

Board classes: **C** = no PSRAM, 240 round, esp32c3 (fill level 1: no mark): internal RAM 36-47 KB free, no cache.
**P** = PSRAM (esp32s3, esp32p4): the cache holds, every mark draws. **E** = e-paper, 1-bit or grey.

| I want | use | C | P | E |
|---|---|---|---|---|
| no backdrop | `blank` | 0.35 frame | same | same |
| a ground that is not a hole | `lift` | yes: 4.0 frames once, 0.14 a label change | yes, drawn once | no: flat |
| attention on one reading | `state_dome`, or `ring_face` inside its arc | yes: a band flip is 5.6 frames, once per alarm | yes | no: flat; colour the ring |
| the same colour on a button, a bar, an arc | `bands()` + `platter`/`level`/`ring_face` | yes (ramps) | yes | flat platters, ink bar |
| an engraved or sunray dial | `dial_face` | no mark: `lift` | yes, under a round reading | dots: use `screen` |
| brushed metal | `brushed_plate` | no mark: `lift` | yes, on a plate | no |
| a frame, an enclosure | `grille_bezel` | no mark: `lift` | yes, on a rectangle | outlines |
| a tinted band, grey on e-paper | `screen_band` | no mark: `lift` | yes | yes: the one grey a 1-bit panel has |
| hatching, categories | `hatch` | yes: 10 KB heap | yes | yes, ink |
| a watch rim | `machined_bezel` | yes | yes | a ring |
| a mood, a soft coloured room | `glass_wall` | yes: 5.1 frames once | yes | no |
| a page of cards and text on a grid | `dot_grid_wall` | no mark: `lift` | yes: 3.6 frames once | yes, ink dots at `alpha` 100 |
| a ground under a plot | `chart_graticule` | yes: rules are shapes | yes | yes, ink |
| a scale inside an arc | `polar_graticule` as the arc's children | yes: shapes | yes | rings and cardinals ink, the other bearings dot |
| a knob, a spun dial | `spun` on a platter or a plate | no conic, no mark: `lift` | yes | dots: keep the lit platter flat |
| a state a two-ink panel can read | `tinctured` over `wash`, by `bands()` | marks dropped: the wash alone | yes, 22 % | the `ink=True` document: marks at 100, no wash |
| a level with a scale on its glass | `graduated_level` | yes: shapes | yes | ticks ink, the liquid ink |
| a sign the screen is alive, nothing to read | `drift_dot` | yes: 0.06 frame a tick | yes, same (never cached) | no: animation is a refresh budget E has none of |
| the same, read as "scanning" rather than "orbiting" | `radar_sweep` | yes: 0.10 frame a tick | yes, same | no |
| a ramp along an arc's stroke, a mark on a bar's indicator | not drawable (section 2) | - | - | - |
| frosted glass over live content | not possible (#1695) | no | no | no |
| a photo or a tiled bitmap | an `image` (RGB565 115 KB at 240); no tiling (#3545) | no | yes | no |

## 5. Rules

1. **The ground is one tonal step.** `lift`: `surface-1` to `bg`, dithered, grain at most 3. Depth is that step; a
   hue on a ground is a wash, and a wash is a state.
2. **Texture lives on a part.** A dial, a plate, a band, a platter: millimetres, so it is a disc on any panel; never
   full-bleed under text, with one exception: a stationery grid (`dotted`) is drawn to carry writing, a dot a tenth
   of a 5 mm pitch at 30 %. Marks at most 25 % alpha and 25 % level on a colour panel; ink at 100 % only for e-paper.
3. **Colour is state, from one rule.** `bands()` once; `wash` in a condition token (`danger`, `warn`, `ok`) or
   `accent`; a whisper is 8-12 %, a wash the eye catches from across a room 35-45 %. One material per screen.
4. **A glow is a ramp.** A dithered radial disc whose far stop is the ground's own colour tapers in with no rim; a
   stretched A8 mask shows rings on a 16-bit panel and costs 4 KB a copy. Keep a dome within a third of the lift's
   centre, where the ground is still `surface-1`.
5. **Draw a static backdrop once.** One opaque `box` marked `cache` holds the wall and its parts; what moves sits
   above it. A band's `hidden` flip inside the cache repaints it once per flip (5.6 frames on a C board).
6. **Without PSRAM every change repaints the backdrop under it.** The kernel repaints the pixels under the change,
   not the node: 0.13-0.22 frame a label step here. A full redraw is the first draw again, 4-7 frames: a page change
   is a stall. Keep a C board to `lift`, `wash`, `blank`, `bezel`, `hatch`.
7. **Colours are tokens and classes, never hex.** The recipes render in `lumen-dark` and `lumen-light`.
8. **Text stays readable over any backdrop.** On a `surface-1` card at 85 % (75 % frosted): measured behind the text
   as drawn, `fg` stays at 7.0:1 or better in dark and 4.9:1 in light, every recipe. `uicheck` grades `muted` on
   `surface-1` (Lc 63) and `on-accent` on `accent` (Lc 73) below its 75 body floor though both are theme pairs at
   floor 60: a caption in `muted` is a secondary role, not body.
9. **A 1-bit panel needs ink, not opacity.** `hatch` and `screen` keep their pattern, the dial's rings dither,
   `grille` becomes a frame, `bezel` a ring; `lift`, every wash and a ramped platter collapse, so keep lit platters
   flat. E-paper boots light: author the ink dark on paper. A box's `opacity` holds as a tone on two inks; a line's
   stroke at an angle dithers to dots, so a rule that must be ink is a box or a cardinal 2 px wide.
10. **A dozen rules are shapes; a texture is the kernel.** The kernel pays for every pixel of its box on every draw,
    a repeat for the pixels its rules touch, so under about sixty rules on a 240 px panel the repeat draws for less
    (measured on this round: the graticule as eighteen hairline boxes 10.70 M on the esp32c3 against 12.34 M as a
    `grid`, the polar face as shapes 11.91 M against 14.46 M as `rings`, for 144-424 B more heap), lands its rules on
    the rim exactly, and draws on a chip and a panel that have no mark. Brushing, a halftone, a dot grid of sixty
    or more are the kernel's.
11. **On two inks a pattern is state.** `tinctured` gives each band of a `bands()` ladder a mark as well as its wash,
    one code for the whole library: danger vertical lines, warn dots, ok plain. A colour panel shows it at 22 % as a
    second cue; a two-ink panel is sent the `ink` document, marks at 100 and no wash.
12. **An ambient accent is a `shapes` group, called beside the card, never inside `wall()`'s `children`.** Nesting it
    in the cache stales the whole backdrop every tick it moves (rule 5's opposite); it never binds a fill/gradient/
    opacity key either way (DEC-234). One accent per screen: each is its own per-tick cost (section 2a).

## 6. Evidence

`tools/lumilangcompare.py run` over the twelve documents, `--board 240-round --tiers host,c3`, state `living` 21.5°
and `signal` 72, events `living` 22.0° (the label step) then `signal` 9 (the band flip), image `f61f4c67b57f` of
the tree; `NOTES.md` holds the table. Mono statements from `render_harness --theme-display mono --color i1`; the
contrast figures from a pixel read of each label's box against its drawn ground; `uicheck` on the host dumps. Before
this round the same card over the shipped `vignette` cost 12.88 M (5.2 frames) to draw and 0.48 M a label step, the
glass wall 15.85 M and 20.9 KB of heap; the reworked ground costs 10.10 M and the glass 12.69 M at 1.5 KB.
Nothing ran on glass; the emulator shows no contrast, flicker or colour order.

This round's six (`dotgrid`, `graticule`, `polar`, `spun`, `tincture`, `graduated`) were measured the same way, with
the esp32s3 tier added (QEMU, quad PSRAM, so `cache` holds and every mark draws: the only board figure for a level-2
mark), each against its kernel alternative where one exists (`graticule` as `grid`, `polar` as `rings`). Contrast
read from the laid-out tree's label boxes against the ground as drawn, the anti-aliased edge left out: `fg` 12.7:1 or
better over every card and face, `muted` 7.5:1 dark and 4.9:1 light, `on-accent` on the lit knob 10.8:1 dark and
4.5:1 light (the theme pair's own floor). Banding on every lit face at most 2 of 32 levels between neighbours (the
grain), the spun conic at most 3 levels under its rings, 26 of 359 pixels around a 70 px circle. A concrete wall
(grain, formwork joints, tie-holes as shapes) was built and dropped: at 40 mm its marks read as rivets and a seam.

**The ambient accents (section 2a)** are measured the same way, `tools/lumilangcompare.py run base=backdrops-lift.lumi.json
dot=backdrops-ambient_dot.lumi.json sweep=backdrops-ambient_sweep.lumi.json dot_in_cache=<held, not shipped> --board
240-round --tiers host,c3`, and separately `--tiers s3` (esp32s3, quad PSRAM, cache on), state `{}` (nothing bound,
`g.uptime` alone), no event: build `2904a1445+dirty`, c3 image `00500293c349`, s3 image `bf1e742773b5`. `dot_in_cache`
is `drift_dot()`'s own `shapes` group passed to `wall()`'s `children` instead of beside the card - the misuse rule 12
refuses, held only for this measurement, never shipped. Closes DEC-244's own gap (its esp32c3 figures were
`[inferred]` from this guide's host-to-c3 ratio; these are `[meas, QEMU]`, real `-icount`, DEC-245): on the esp32c3
`dot`'s idle frame is 0.14 M against `dot_in_cache`'s 0.11 M - no tax at all on this tier, since a no-PSRAM board
never allocates the cache either placement would pay (`lumilang_cache.inc`); DEC-244's 35-55 % host-tier figure is real
(confirmed here: host steady frame 72.9 k `dot` against 110 k `dot_in_cache`, +51 %) but is a host-harness artifact,
not something a no-PSRAM board pays. The esp32s3 row is where nesting genuinely costs: `dot`'s box redraw is 0.82 M,
`dot_in_cache`'s is 9.41 M (11.5x) - indistinguishable from a full first draw (9.36-9.39 M), the cache gone past its
first paint. Full tables: `lumilangcompare`'s own JSON kept with this PR's measurement, not committed (one-off, over a
held control document).
