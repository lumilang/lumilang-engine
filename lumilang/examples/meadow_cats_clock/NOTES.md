# meadow_cats_clock

An idle clock as a painted scene: the time in big coral digits with a pale
outline over a spring meadow, three kittens sitting in the grass below it.

## What this demonstrates

- **The panel's own clock, no server.** The document declares the globals
  `g.time.hour`, `g.time.minute` and `g.time.valid`; the panel feeds them
  and the docs page feeds the reader's clock. Before the clock is set the
  digits hide rather than show a wrong time.
- **Digits as strokes, picked by `hidden`.** Each glyph is a round-capped
  `line` through its own points, written once and repeated over the four
  positions. A named value per position (`floor(g.time.hour / 10)` and so
  on) hides every copy but the one the time names, so a new minute repaints
  only the glyphs that changed. Every outline stroke is drawn before any
  fill, so a glyph's own crossings show no seam. The outline is the theme's
  `fg`: near-white on a dark theme, ink on a light one and on e-paper, where
  the coral alone would vanish.
- **The hour sets the light.** A full-bleed veil is warm at dusk and deep
  blue at night, its class picked by the hour; at night a second layer adds
  a sky band with stars, a crescent moon and fireflies. By day both are
  hidden and cost nothing to draw.
- **A kitten is proportions.** The head is about half the sitting height
  and as wide as the body; the eyes are large and set low, the ears wide
  apart with round tips, and the body is a chest, round haunches, short legs
  and paws with no neck, each a round shape under the head. The same cat
  drawn as an adult takes a smaller head on a longer body.
- **Life a step at a time.** Each cat is one `shapes` widget whose only
  reader of `g.uptime` is a named flag: the lids show for one 150 ms step
  every six to eight seconds, each cat at its own phase, and the grey cat's
  tail tip lifts for two 300 ms steps in twenty. Everything else in the
  widget is written out, so a frame between steps reads one expression. The
  fireflies light and fade every 600 ms.
- **Proportions on any panel.** Cats, flowers and digits are sized in
  millimetres per size class, so a face stays round on a square, a 3:2 and
  a 5:3 panel; the meadow and the veil stretch. On a panel too short for
  the whole cats they sit lower and the front grass hides the cut. The light
  patch behind them is four opaque ellipses stepping towards its centre. A round
  panel keeps the time and the orange cat's head.

## What it costs

At 720x720 (4", 254 dpi), by day, at the target's 32-bit sizes: 36,257 B of
heap is this document's own (40,137 B at its peak while building), and
11,980 B of LVGL's shared pool is used (12,504 B high-water), for 18
widgets; at night 37,489 B (41,489 B) and 12,456 B (13,252 B), for 20. The
document is 48 KB on the wire, 313 nodes.

Instructions counted on a 64-bit desktop build, not a board's cycles:

| | 720x720 | 480x320 |
|---|---|---|
| open (parse, build, first draw) | 52.2 M | 37.5 M |
| a frame, nothing moving | 5,551 | 5,551 |
| a frame between steps, life on | 28,686 | 28,686 |
| one blink step (a cat's lids) | 0.85 M | 0.56 M |
| one tail-flick step | 1.28 M | 0.01 M |
| a new minute, 10:48 to 10:49 | 3.68 M | 2.92 M |
| a new hour, 10:59 to 11:00 | 5.50 M | 3.88 M |
| mean frame over three seconds, night | 104,782 | 104,741 |

By day that is about 2.0 M a second at 720x720, 1.3% of a 160 MHz core at
one instruction a cycle; at night about 3.1 M, 2.0%. On a 3:2 panel the
flicking tail is under the front grass, so its step redraws almost nothing.

## Look at

10:48 in coral digits with a pale rim across the top, pink and red flowers
in both upper corners, and a black, an orange tabby and a grey-and-white
kitten side by side, big-headed and round, their eyes yellow, green and
teal. After nine in the
evening the meadow is dark blue, the moon and stars sit behind the time and
fireflies glow above the cats.
