# room_pixel

A living room drawn as a cosy isometric pixel-art game room, and its
controls: tap the pendant, the floor lamp or the TV to toggle it, drag the
blind up or down the window and hold it to open or close it all the way. The picture reads the same keys a
server sets, so a blind moved from elsewhere rolls to its new row.

## What this demonstrates

- **Chunky pixels that stay crisp.** The room is an art grid 50 x 36 art
  pixels, and one art pixel is a whole, even number of device pixels: 6 on a
  320x240 panel, 8 on 480x320, 12 on 800x480, and on a round panel twice
  0.18 mm rounded up to whole pixels, 4 at 188 dpi and 8 at 461. Every part
  is placed as a fraction of the grid, so each art pixel lands on whole
  pixels and nothing is scaled. The room box hugs one of two invisible
  sizers: a pixel size per size class, or the round panels' millimetre
  expression.
- **Isometric lines are repeats.** A wall is ten 2-pixel columns, each a row
  lower than the last: one `repeat` of a rectangle whose position reads `i`.
  The floor is a rectangle per row, the blind a rectangle per column, the
  light pool a rectangle per row whose width reads a binding. All of them
  sit in `shapes` groups, so a group of up to sixty-four rectangles is one
  widget.
- **Whole percents, not expressions.** A sprite is drawn in its own grid 5,
  10 or 25 pixels a side: those divide 100, so every pixel in it is a whole
  percent of its box and needs no expression.
- **Dithered, not blended.** The light pool is a diamond, one size a quarter
  of the ceiling's level, fringed by single pixels one step out; the walls
  have a dotted shadow along the skirting. After dark with no light on, one
  translucent rectangle dims the whole room: each pixel keeps its edge.
- **A pixel animation.** While the TV plays, three screen pixels blink with
  `step_end` timing over different periods: `while` looks that run only
  while `tv.playing` is 1 and cost nothing otherwise.
- **Theme colours.** Every pixel is a theme token, so a seed or a light or
  dark mode repaints the room; only the sky through the window is two fixed
  colours, light by day and dark at night on every display.
- **Targets over the drawing.** Each control is a clear box at least 7 mm
  a side and 2 mm from the next. A round face keeps the pendant alone and
  draws the rest from state.

## What it costs

Measured on a 64-bit host with every part drawn (the all_on scene): 38,264 B
of heap is this document's own (38,744 B at peak), and 20,880 B of LVGL's
shared pool is used (21,344 B at its high-water mark), for 22 to 27 widgets
on a rectangular panel and 19 to 24 on a round one. On an esp32c3 with the
document loaded 58.7 KB of heap stays free, and sending it again over itself
builds with 32.2 KB free at the lowest. At rest it draws nothing: 0.16% of a
160 MHz core; with the TV playing 0.53%; a finger dragging the blind 4.6%.

## Look at

Night: the blind drawn, the pendant lit with its pool on the floor, the lamp
glowing and the TV playing. Day: a blue sky through the window, the blind a
fifth down, the lights off. On grey e-paper the same room in greys: the sky,
the blind and the lit parts light, the edges dark.
