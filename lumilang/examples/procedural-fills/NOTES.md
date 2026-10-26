# procedural-fills

Twelve tiles, each one `box`. The tile's fill is painted from the position of every pixel in its box, so a
glow, a sweep, grain, brushed metal or a ring pattern is a few class keys on one node and no `repeat` of
shapes.

## What this demonstrates

- **A fill is a function of place.** Ramps (`gradient_shape` linear, radial or conic, with an optional middle
  stop `gradient_via`), a 4x4 dither (`fill_dither`) and grain (`fill_grain`, `fill_seed`) shade the box.
  Marks (`fill_pattern`: `lines`, `grid`, `streaks`, `rings`, `spokes`, `dots`, `dither`) lay ink over it.
  Every pixel depends on the key values and its position in the box only, so the draw is the same whole or in
  strips, and the same on round and rectangular panels.
- **Brushed metal is one node.** The `metal` tile is a ramp, `streaks` (one hashed intensity per row, so its
  cost grows with rows, not pixels) and a little grain. Built from shapes it takes about 60 KB of memory.
- **It composes with the box.** `border_radius`, `border_width` and `background_opacity` apply to a procedural
  fill as to a flat one; the `rounded` tile is translucent and shows the page behind it.
- **A label over a fill repaints only its own pixels.** A caption that changes over a tile redraws the caption, not the tile's fill.
- **Fewer inks on an e-paper panel.** A two-ink display draws ramps, dither and grain as a dithered mix of its
  two inks, and marks as ink; the middle stop is dropped.

## What it costs

Measured on a 32-bit build of this document (25 nodes on a 240 px round panel): 1,948 B of live memory,
6,684 B of LVGL's pool. Each node that states a fill adds 32 to 40 B of pool. A full first draw covering the
panel costs 9.5 M instructions on esp32c3 and 8.2 M on esp32s3, about 3.8 and 3.3 frames at 2.5 M
instructions a frame; a flat page costs 0.4 M and 0.3 M. Inside a `cache` surface a fill that covers its box
is drawn once and blitted after, at the flat page's cost.

## Look at

A grid of three columns and four rows. The ramp and glow show no steps; the sweep turns through red, yellow
and blue; the grain tile is flat grey with fine noise; the `metal` tile has horizontal brushing; the `rounded`
tile has a white border and the page colour showing through its fill.
