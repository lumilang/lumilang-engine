# Shadow boundaries

Where a soft shadow (UI-137) works, where it degrades and where it breaks, found by `lumilang/test_shadow_torture.py` on 2026-10-29
against main at d36079ee (the shadow merge). Costs are esp32c3 under QEMU `-icount` (a frame is 2.5 M instructions, an assumption:
MEASURING.md); sizes are host unless a row says c3.

## In words

No crash, hang, memory error or wrong pixel was found. A shadow is the same bytes in every draw buffer size, after a patch, a finger
or a clock tick, inside a `cache` surface, on every board class; it paints nothing past its declared reach and nothing under its
node. What the sweep found is at the edges: one kind of undefined behaviour, a density bug in the web preview, four places where
lumilangcheck and the engine disagree, a heap bill nothing charges, and the cost. One shadow stays under a frame until it paints
about 22,000 pixels; a group of a few hundred shadowed shapes does not.

Overlap holds. Shadows that fall on each other, on a sibling's body, inside a cache surface and across a node that moves or is removed
come out as the picture composited in Python from the kernel's own alpha planes in draw order: the largest difference in any colour
channel is 0, over 43 chosen scenes, 150 seeded random ones and 1,000 more (2 to 20 cards, glows, translucent bodies, shapes groups). Nothing is left behind by a move or a removal (0
stale pixels in 884 measured events on two chips). What overlap costs is repaint: the first draw is linear in the number of cards (0.107
frame a card on the c3, 0.070 on the s3), and a move costs by what its dirty box meets, which tops out below one frame on both chips
(0.77 and 0.57 frame at 20 cards); the same picture built from stacked boxes goes past one frame (1.74 and 1.41). A refresh flushes
2.8 to 8.2 times the pixels that changed, and more the larger the shadow's offset (#3699).

| what breaks | where | how it ends |
|---|---|---|
| a polygon with points several box sizes outside its box | `shadow_polygon_outside` multiplies past 2^31 | wraps; UBSan reports (#3860) |
| density 2 (the web preview) | blur or offset past 32 document px | held to 32 with a log; the panel draws the full shadow (#3681) |
| a shapes group of 896 or more shadowed shapes | esp32c3, 70 B of heap a shape that nothing charges | `lumilang_load` returns `ESP_ERR_NO_MEM`, the screen stays (#3690) |

## Parameters

| key | works | degrades | breaks |
|---|---|---|---|
| `shadow_blur` | 0 (a one pixel step, no anti-aliasing) to 64; 1 mm to 9.7 mm at 167 dpi | steps show: with 40 % opacity the widest equal run is 2 px at blur 10, 6 at 32, 12 at 64, and 18 at 64 with 20 % (RGB565); a blur past half the shape's smaller side lightens the middle: on a 40 px box the peak is 100 % to blur 20, 94 % at 30, 84 % at 40, 74 % at 64, with a crease along the diagonals | 65 and over, negative, fractional: lumilangcheck refuses; the engine holds to 64 or 0 and says so. A millimetre value past 64 px: lumilangcheck accepts, the engine holds (#3682) |
| `shadow_spread` | -32 to 32 | a sharp box grows a round corner of the spread's radius (spread 20: the corner's first black pixel is 6 px in), not CSS's sharp one | past ±32: refused, held, said. At or past minus (half the smaller side + the blur) the shadow is gone: -30, -31, -32 on a 60 px box paint nothing at blur 0, 1, 2; at blur 10 144 px remain at -32 |
| `shadow_x`, `shadow_y` | -64 to 64 | none | past ±64: refused, held, said. Fractional: read as 0, said |
| `shadow_opacity` | 0 (not drawn, no cost) to 100 | 1 to 3 % paints no pixel and costs the full draw; 4 % paints 256 px of the 2,520 a blur-12 shadow covers. On a 1-bit panel 6 % or less inks nothing, 8 % four pixels, 100 % about a fifth of the ring | past 100 or below 0: clamped without a word (#3683) |
| `shadow_color` | `#rrggbb`, a token; the page's own colour paints nothing | none | a name no token has (`transparent`, `red`), an empty or numeric value draws as `fg` without a word (#3687); a bound colour or opacity falls to its default without a word (#3683) |

## Shapes

| shape | works | degrades | breaks |
|---|---|---|---|
| box, button, row, col, bar, slider, toggle, scale, arc, image | radius 0 to half the side (more is held to half); any size up to 4096 x 4096; a node bigger than the board | a node of no size casts a disc of its blur (168 px for a 1 x 1, 140 for 0 x 0, blur 8): CSS casts nothing | none |
| label | the label's box | none | a label inside a `shapes` group casts none, silently |
| disc, pill | radius = half the shorter side | none | none |
| `line` of two points, needle | the capsule of its stroke, any angle | none | three points or `ticks`: refused, none drawn, said once |
| polygon | convex of 3 to 16 points; a concave one casts its hull; a bow-tie casts the square | none | a line or three collinear points, repeated points, one or two points: no shadow, silently. Past 16 points: refused; the engine draws the first 16 without a word (#3687) |
| shapes in a group | a shadow per shape, six different ones, 1,024 shapes (host: 22,624 px of shadow) | on c3 a shadowed shape adds 8.2 K instructions to build and 21 K to draw at 4 px and blur 4, 9.8 K and 11 K at 6 px and blur 2: 100 of the first cost 0.33 and 0.84 frame, 768 of the second 3.0 and 3.4 | a seventh different shadow is dropped and lumilangcheck is silent (#3684); 1,025 shapes: nothing in the group draws; c3 refuses from 896 (#3690) |
| rotated | polygons and lines at every angle tried, 0 to 720 and negative | none | none |
| hidden, opacity 0 | no shadow | none | none |

## Contexts

| context | result |
|---|---|
| a smaller parent, a scroll container, the board's edge | the shadow is cut at the parent's box and nothing paints outside it; a node larger than its parent casts nothing visible |
| a panel's round corner | the harness draws a square frame: the glass hides what lies past the circle, and nothing here proves that |
| a `cache` surface | the same pixels as a direct draw, still, patched, moving, 34 cases; a surface that casts one itself is drawn directly and says so once |
| under and over siblings, 3 to 40 overlapping cards | each shadow over the earlier siblings and under its own node |
| a translucent node | the page shows through its box, no shadow under it |
| draw buffers of 1, 7, 24, 51 and 80 lines | byte-identical to the whole draw in every case; the 1-bit board draws whole |
| boards 240 round, 466 round, 320 x 240, 480 x 320, 1-bit, 128 x 64 | the same shadow; a 1-bit render holds two inks in every case |
| the 2x-density renderer | held to 32 document px (#3681) |
| an image built without shadows | refuses a document that states one, whole, with a word; draws one that states none as the full image does; lumilangcheck refuses a shadow for a panel whose features lack it |

## Overlapping shadows

Each scene is drawn by the renderer and by a reference that never sees the renderer: every node in tree order, its shadow's alpha
plane (`kernel_planes.c`, the kernel's own rows) blended in RGB565 as LVGL blends it, never under its own box, then its body.
The pixels within a pixel and a half of a rounded body's outline (its anti-aliasing) are set aside: 3.5 % of the pixels of a random scene, 14 % at most (twenty rounded cards).

| scene | result |
|---|---|
| two cards, shadows touching, a shadow on the sibling's body, bodies overlapping; each in both draw orders | identical to the reference (largest channel difference 0); the later card's shadow lies over the earlier card and its shadow, the earlier card's shadow under the later body |
| a pile of 2, 3, 5, 10, 20 cards, each over the last, both orders; a stack of three | 0; the reference drawn in the reverse order differs from the picture by up to 173 levels, so the check can tell the order |
| two and three glows (blur 24, spread 6, 80 %) | 0; they compose as one over the other: where two alphas of 122 and 128 of 255 meet, the picture shows 74 %, not the 98 % that adding would give |
| translucent bodies (50 %, 40 %), square and rounded | 0; a body shows the page and the shadows under it, and never its own shadow (the box less a pixel all round is left out) |
| shadow opacity 100, 2, and 0 on the node between two others | 0; 100 % draws an alpha of 254, which a pixel takes as solid; 0 draws nothing and the neighbours are as without it |
| a card's shadow over a shapes group's shadows and under them | 0; the group's shapes composite in the group's order, the card in its place before or after the group |
| a group of eight overlapping shapes with six different shadows, and with seven | 0 for six; with seven the one shape of the seventh shadow loses its shadow and the other seven keep theirs, with a log (#3684 is about the checker staying quiet) |
| a shadowed node in a cache surface, a card outside it drawn after it and before it | 0 in both orders; the surface's pixels are the direct draw's |
| a node moved across two static shadowed ones, and one grown across them; a mover from outside and from inside a cache surface; there and back | each step equals the frame built fresh, and the last the reference |
| the middle of three overlapping nodes given and taken away its shadow, or hidden and shown | each step equals the frame built fresh; no pixel of the removed shadow is left |
| overlapping cards in a 60 % parent | whole and banded the same bytes (no reference: the parent is a layer) |
| a pile on the 1-bit board | two inks |
| 150 seeded random scenes of 2 to 8 nodes (size 8 to 140 px, radius to the maximum, translucency, blur to 64, spread -20 to 32, offset +-40, opacity 1 to 100) | 0 in every one |

The order rule, as measured: a node's shadow is drawn immediately before its own body, so it is under its own node, over everything
that came before it in the tree, and under everything after it. A later sibling's body hides it; an earlier sibling's body and shadow are
darkened by it. A parent or a cache surface cuts it at its box. Nothing in a shapes group is special: the group's order inside, and
the group as one node in its place.

## Dynamics

A patch that moves, resizes or swaps the class of a shadowed node, a hand turning over a dial, a clock moving a node or a hand (ticks of 33, 100 and 1000 ms) and a finger
scrolling a list of cards or dragging a thumb all equal the frame built fresh, in every draw buffer. A shadow removed by a state
leaves no pixel of it. A shadow key bound to state is refused and the engine takes its default, without a word for opacity and
colour (#3683). A shadow of no visible pixel still costs: a spread of -16 on an 80 px box paints none and costs 70 K instructions.

## Cost on the esp32c3

The shadow's own instructions, less the same document with none. The cost is the painted pixels: first draw 54 K + 110 per
pixel, a drag step 102 K + 119 per pixel (R² 0.98 over the cards). One frame is about 22,000 painted pixels at the first draw and 20,000
at a drag step, which a 118 px card reaches at a blur of about 50 and 46.

| card 118 px, offset 6 | blur 0 | 8 | 16 | 32 | 48 | 64 |
|---|---|---|---|---|---|---|
| first draw, M instructions | 0.17 | 0.40 | 0.69 | 1.43 | 2.34 | 3.28 |
| frames | 0.07 | 0.16 | 0.27 | 0.57 | 0.94 | 1.31 |
| drag step, frames | 0.10 | 0.19 | 0.32 | 0.66 | 1.06 | 1.40 |

| blur 10 | 20 px | 40 | 80 | 118 | 160 | 200 |
|---|---|---|---|---|---|---|
| first draw, frames | 0.07 | 0.11 | 0.15 | 0.19 | 0.23 | 0.27 |
| drag step, frames | 0.05 | 0.11 | 0.15 | 0.22 | 0.31 | 0.38 |

Spread 0 to 32 on an 80 px box: 0.13 to 0.64 frame at the first draw. An offset of 64 on it: 0.24 first, 0.35 per drag step. Building a
shadowed node adds 13 K to 14 K instructions (0.005 frame); the first one 28 K. 

## Repaint cost with overlap

A pile of N cards, each 56 px with a shadow of blur 10, offset 5, 40 % (the card of benchmarks/shadow.yml), the same on the 240 round board (24-line draw buffer), in three constructions: native
(`shadow_*` keys), none (the keys left out) and stacked (three boxes of falling opacity under each card). One card, the top one, is driven by thirteen events:
a move by 1 and by 8 px across (`mvh1`, `mvh8`) and by the same down and across (`mvd1`, `mvd8`), a grow by 8 px, and a blur, an opacity and a colour change
through a state-picked class (each undone after), and a clock tick elsewhere. QEMU `-icount` retired instructions on the esp32c3 and esp32s3, the patch and every 33 ms frame until nothing is owed,
in frames of 2.5 M (an assumption), less the same scene with no shadow. The cards step 7 px, so every one overlaps the next ones; 9 to 11 of them lie within a move's dirty box.

| c3, frames over none | 1 card | 2 | 3 | 5 | 10 | 20 |
|---|---:|---:|---:|---:|---:|---:|
| first draw, native | 0.11 | 0.21 | 0.32 | 0.53 | 1.07 | 2.13 |
| first draw, stacked | 0.19 | 0.38 | 0.57 | 0.95 | 1.92 | 3.85 |
| move 1 px across, native | 0.09 | 0.19 | 0.27 | 0.38 | 0.55 | 0.57 |
| move 1 px across, stacked | 0.23 | 0.36 | 0.48 | 0.62 | 0.84 | 0.89 |
| move 8 px across, native | 0.10 | 0.19 | 0.27 | 0.37 | 0.54 | 0.56 |
| move 8 px down and across, native | 0.05 | 0.11 | 0.17 | 0.25 | 0.38 | 0.34 |
| move 8 px down and across, stacked | 0.35 | 0.60 | 0.78 | 1.04 | 1.46 | 1.47 |
| grow 8 px, native | 0.10 | 0.18 | 0.24 | 0.33 | 0.45 | 0.36 |
| blur 10 to 20, native | 0.25 | 0.34 | 0.42 | 0.53 | 0.70 | 0.58 |
| opacity 40 to 90 %, native | 0.12 | 0.19 | 0.23 | 0.31 | 0.42 | 0.36 |
| colour change, native | 0.12 | 0.19 | 0.23 | 0.31 | 0.42 | 0.36 |
| clock tick, native | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 | 0.00 |

| s3, frames over none | 1 card | 2 | 3 | 5 | 10 | 20 |
|---|---:|---:|---:|---:|---:|---:|
| first draw, native | 0.07 | 0.14 | 0.21 | 0.35 | 0.69 | 1.39 |
| first draw, stacked | 0.14 | 0.27 | 0.40 | 0.66 | 1.34 | 2.66 |
| move 1 px across, native | 0.06 | 0.12 | 0.17 | 0.25 | 0.37 | 0.39 |
| move 1 px across, stacked | 0.20 | 0.32 | 0.43 | 0.55 | 0.74 | 0.78 |
| move 8 px down and across, native | 0.01 | 0.06 | 0.10 | 0.15 | 0.24 | 0.21 |
| move 8 px down and across, stacked | 0.28 | 0.47 | 0.62 | 0.81 | 1.16 | 1.17 |
| blur 10 to 20, native | 0.16 | 0.22 | 0.28 | 0.36 | 0.49 | 0.41 |

How the cost grows. The first draw is linear in the cards, exactly (R2 1.000; a quadratic term is 0): 0.107 frame a card on the c3, 0.070 on the
s3, native; 0.19 and 0.12 stacked. A move is not linear in the cards and not quadratic: it follows what its dirty box meets, so it rises with
each card that comes within reach and stops when the next ones are out of it (the first card of a 20-pile is 133 px from the mover). Against the
pixels of the other cards' shadow rooms that the dirty box overlaps, a move costs on the c3 a fixed 0.03 to 0.07 frame (70 K to 190 K instructions)
and 50 to 60 instructions a pixel (R2 0.970 to 0.978 over the six piles, four moves); on the s3 35 to 42 a pixel (R2 0.967 to 0.974). Against the count of cards met the fit is worse (R2 0.94 to 0.97) and the cost is
80 K to 108 K a card on the c3. Sliding a second card away shows the other part: the first pixel of overlap costs 0.057 frame on the c3 whatever its area (0.093 with no overlap, 0.150 with 896 px of it),
then about 22 instructions a pixel (0.150 frame at 896 px, 0.186 at 4,992 px), so a node a dirty box touches is repainted whole before its area counts. A property change (blur, opacity, colour) of a card costs more than a move of it,
because its dirty box is the larger room: 0.25 frame for the blur of one card and 0.70 for ten.

Where a frame is passed (in whole frames, the none control included; the tables above are over none). No native move or property change does it in these piles: the dearest is a blur change at ten cards, 0.88 frame on the c3 (0.64 on the s3), and a move at 20 cards, 0.77 (0.57). One card with a blur of 32 going to 64 takes 1.11 frames on the c3 (0.71 on the s3). The stacked boxes pass a frame from 10 cards across (1.03 on the c3) and from 5 down and across (1.19), to 1.74 at 20 on the c3 and 1.41 on the s3. A first draw of ten cards takes 1.51 frames native and 2.37 stacked on the c3 (0.45 with no shadow).

| c3 and s3, one card (flushed / changed px, the wasted flush; draw-buffer flushes) | none | native | stacked |
|---|---:|---:|---:|
| move 1 px across | 1,904 / 188 (10.1x), 2 | 7,832 / 952 (8.2x), 2 | 4,368 / 780 (5.6x), 2 |
| move 8 px across | 2,688 / 972 (2.8x), 2 | 8,448 / 2,272 (3.7x), 2 | 5,460 / 2,934 (1.9x), 2 |
| move 1 px down and across | 3,876 / 264 (14.7x), 4 | 7,921 / 1,480 (5.4x), 2 | 9,243 / 1,087 (8.5x), 4 |
| move 8 px down and across | 6,144 / 1,578 (3.9x), 4 | 9,216 / 3,294 (2.8x), 2 | 12,470 / 4,268 (2.9x), 4 |
| grow 8 px | 3,072 / 1,017 (3.0x), 2 | 9,216 / 2,399 (3.8x), 2 | 6,450 / 3,083 (2.1x), 2 |
| blur, opacity, colour change | - | 12,340 / 3,506 (3.5x), 4; 8,000 / 1,856 (4.3x), 3; 8,000 / 1,280 (6.2x), 3 | - |
| clock tick | 440 / 79 (5.6x), 1 | 440 / 79 (5.6x), 1 | 440 / 79 (5.6x), 1 |

The flush is the node's dirty box, whatever lies under it: native flushes 2.5 to 2.9 times the card's own 3,136 px and 1.25 to 1.27 times the
bounding box of the old and the new shadow room, which is the box of the card grown by its offset, spread and blur on all four sides. It does not grow with overlap: at
20 cards a 1 px move flushes the same 7,832 px that it does at one, and the pixels that changed are the same 952; the instructions are what grow. The pixels flushed are the same on both chips (the draw
buffer is 11,520 B, so an area 89 px wide takes 64 rows a pass and two passes). A native shadow flushes more than stacked boxes for the same move across (7,832 against 4,368 px), and costs fewer instructions.
The room is widened by the offset on all four sides, so an offset that moves the shadow away from a side still pays for that side: one card moved 1 px across flushes 6,162 px with no offset, 7,832 at 5, 14,042 at 20 and 20,022 at 40 (the box of the card and its shadow room is 6,162, 6,162, 6,873 and 8,453), and costs 0.17, 0.20, 0.23 and 0.24 frame (#3699).

Memory. Per card at 20 cards native adds 25 B of pool and 54 B of heap (79 B), stacked 801 B and 499 B (four nodes); the build takes 0.07 frame more native
(5.26 M instructions against 5.08 M for none) and 5.5 frames more stacked (18.9 M). The tick, which repaints a label elsewhere, costs the same with and without a shadow on the c3 and s3 (0.00 frame). No pixel was left stale
after any of the 884 events measured (34 scenes x 13 events x 2 chips), by the host renderer's check of the panel after each event against a full redraw.

## Memory

| per shadowed node | pool | heap | charged |
|---|---|---|---|
| host, 64-bit | 48 to 69 B | 0 | 96 B by lumilangcheck and by the engine |
| esp32c3, 100 nodes | 35 B | 17 B | 56 B by lumilangcheck |
| a shape in a group, host | 0 | 0 | 0 |
| a shape in a group, esp32c3 | 0 | 70 B | 0 (#3690) |

A pool too small for a document is refused whole, never halted, from 16 KB to 64 KB at every count tried, and lumilangcheck agrees except by
the one widget it already differs by on a document with no shadow (#2085). A shadow on every node costs 11 of 56 nodes at a 24 KB pool
and 25 of 129 at 48 KB. Forty loads of a shadowed and a plain document leave the pool where it was (the load order moves it by 64 B).

## Checker and engine

645 documents were judged by both: the curated cases and 300 seeded random ones, with keys in range, past it and of the wrong type, on
every node kind. 341 were accepted and drew whole, 240 refused and the engine held or dropped part of them with a log, 55 refused and
the engine drew them (polylines and ticks with one log; the forms in #3683 and #3687 without a word), and 9 were accepted and the engine held part of
them. Every disagreement is one of these classes, each filed:

| lumilangcheck | the engine | where |
|---|---|---|
| accepts | holds, with a log | a millimetre blur past 64 px at the panel's dpi (#3682); a seventh different shadow in a group (#3684) |
| accepts | draws smaller | blur or offset past 32 document px at density 2 (#3681) |
| accepts | refuses, esp32c3 | 896 or more shadowed shapes in a group (#3690) |
| accepts | refuses, one node early | at a pool's edge, with or without a shadow (#2085) |
| refuses | draws, no word | an opacity past 100, a bound opacity or colour, an unknown colour name, a polygon past 16 points (#3683, #3687) |

## Robustness

- The kernel (`lumilang_shadow_math.h`), host-compiled under ASan and UBSan: 40,000 seeded boxes (sides 0 to 4096, radius to 4096, blur, spread,
  offset and opacity at their edges), 6,000 polygons and 2,000 rectangles. Alpha never passes the opacity; the span holds every painted
  pixel; a row cut at another column and the level path equal the general one; a centred shape mirrors and a square transposes; alpha never
  rises outward; the vertex order and an added collinear or repeated point change nothing; 424 million pixels sit within the allowed error of
  the exact shape (the worst used 77 % of it); no violation and no sanitizer report. The quick root is within 1/8 px up to 62 px from a corner's centre, 0.65 px at
  500 px, 2.6 px at 2000. Seven broken kernels (the root, a span, the smoothstep, the level path, a polygon's span, the centre, the hull) are each caught.
- The repo's fuzz corpus (131 documents) and its examples (131) each drawn three ways, with shadow keys on every class and node: at opacity 0
  (the bytes of the original in every document that states no shadow itself), as a shadow and at the maximum (blur 64, spread 32, offset 64). No crash, no new
  undefined behaviour, the same bytes in bands.
- 5,000 seeded random documents (2,500 mutated, 2,500 with random keys): none crashes, hangs or differs by band. A 1-bit render holds two inks in every case.
- 1,000 more seeded random overlap scenes (3,258 renders, 8 min): each equal to its reference, none crashes or reports to a sanitizer.
- The whole run is on `render_harness-san` (ASan, UBSan): it reports nothing for a line or polygon within a 4096 x 4096 box; points several box sizes outside it still do (#3860).

## One look

`generate.py --sheet` writes the page below; `render_harness --doc sheet.lumi.json --size 466x700 --dpi 300 --shape round` draws it.
Six tiles, each measured: the steps of the second are 12 px wide, the corner of the third has the spread's radius, nothing paints past
the fourth's parent, the fifth is twenty cards each over the last, the sixth three glows, and none touches its tile's edge (5 px is the least room). A reviewer with no other
context found all six captions true or not checkable by eye, and no clipped or overlapping content.

![the four worst-looking shadows, twenty overlapping cards and three overlapping glows](BOUNDARIES.png)

## Running it

```
python3 lumilang/render_harness/build.py && python3 lumilang/render_harness/build.py --sanitize
python3 lumilang/test_shadow_torture.py              # 196 cases, 51 s: CI's set
python3 lumilang/test_shadow_torture.py --full       # 1,828 cases and 8,224 renders, 12 min on a loaded node
python3 lumilang/test_shadow_torture.py --soak 2500 --only soak_    # 5,000 more seeded random documents, 6 min
python3 lumilang/shadow_torture/generate.py --full --out DIR        # the documents, one file each
python3 lumilang/shadow_torture/shadow_measure.py pool|exhaust|threshold|leak      # memory against the charges
python3 lumilang/shadow_torture/qemu_cost.py qemu|qemu-pool [--full]  # the esp32c3 costs, in a full lab
python3 lumilang/shadow_torture/repaint_cost.py --json OUT.json       # the overlap repaint costs on the c3 and s3, 25 min, a full lab
python3 lumilang/shadow_torture/repaint_cost.py --tables OUT.json     # their tables and fits
```
`KNOWN` and `STRICT` in the test list each filed finding; a case that stops failing is an error. The full run also builds the 2x tier-2
render (80 s) and an image without shadows (3 min) once.
