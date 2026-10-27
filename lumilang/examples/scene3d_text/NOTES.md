# scene3d_text

A house wall carrying a sign, sheared into the wall's own plane as the camera turns (UI-135).

## What this demonstrates

- **A label lies on its solid's own face.** The house is one `cuboid`; its sign is a `label` child with `on_face` and `lie: true`. The engine reads the solid's own geometry for that face's 4 corners - no `points` are written for the sign; the quad is already there, the same one the wall itself draws with.
- **An exact affine map, no perspective divide.** The camera is orthographic, so a face's own plane maps to its text's glyph table by one 2x2 matrix a frame: the text keeps its aspect and doesn't bow, however steep the angle.
- **Always the title table.** A face's size is usually nothing like a font's own: a small bitmap magnified to fill a wall blurs. The panel reads the largest table already in every image that holds letters (the title role, 22 px; the display and numeral roles carry digits only, so letters there would fall to a 14 px fallback) and shrinks it to the quad, not whatever `font` a class names.
- **Laid out by its ink.** The text is centred and sized by where its letters' ink really lies, not by a font's line height: a letter from a fallback font has another line, and a line-height layout sat the text low. A margin of 1/16 of the face's shorter side is kept clear all round, so no letter touches the face's edge.
- **The camera is turned both ways on purpose.** `angle` 35, `pitch` 25: the wall is never face-on, so the shear is visible. A face-on render would look identical to flat text and prove nothing.
- **Which face reads which way.** The solid's own corner table winds a face CCW seen from outside - opposite senses on opposite faces, needed for its own back-face culling. The panel reads the sign's "across" direction from the screen-space turn of the face's own first three corners each update, so it comes out right-reading on whichever face shows, not a fixed index.
- **A level face is refused by lumilangcheck.** A cuboid's top has every corner at one height: no "up" of its own to lay a line of text up. The panel does not check again: a document that gets past lumilangcheck reads along the face's first edge, as its corner order gives it. A face with other than 4 corners is still refused by the panel (F169).
- **A very large face is not drawn.** The map is 32-bit: a face edge past 8192 px, or a corner past 32768 px, shows no text (the panel's own fill still shows).

## What it costs

Against the same composed image on main (benchmarks/lumilang-usage.json, image-budget.json), CI-measured: lumilang_scene3d.inc +3.6 to +4.5 KB per chip (esp32-4mb +3576 B, esp32c3-4mb +3766 B, esp32s3 +4021-4025 B, esp32p4 +4534 B); flash_code +3.8 KB (esp32 +3778 B, c3 +3798 B), +4.1 KB (s3), +4.5 KB (p4); static RAM +0. The first cut cost +5.2 to +6.6 KB; this is 28 to 38% less. Run time [meas, QEMU -icount, one frame = 2.5 M instructions]: esp32c3 first draw 2.87 M (1.15 frames), a turn step 1.18 M, 61 K (0.02 frame) over the same scene without the label; esp32s3 first draw 2.50 M (1.0 frame), a turn step 0.87 M. A scene with no label costs what it did on main (esp32c3 +0.01%, esp32s3 +0.01%). Still real, compiled unconditionally like scene3d itself; whether every board pays it or it is gated off by default is an open decision for the owner (UI-135 note, #3597).
