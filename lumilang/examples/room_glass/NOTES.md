# room_glass

The living room of `room_scene`, with the same fixtures, controls and state,
drawn in the Glass look: frosted, translucent parts with a soft highlight
edge over a soft glow wallpaper, and light that follows state. Tap the
pendant, the lamp or the TV to switch it. Drag the blind's edge on the
glass, or hold the glass to open or close the blind fully. Drag up or down
in the light under the pendant to dim it.

## What this demonstrates

- **A wall drawn once.** The wallpaper, the floor slab and every part of
  the room that never changes (sofa, table, plant shadow, TV body and
  console, the pendant's cord) sit in one opaque box marked `cache`. The
  panel draws that box once into a copy in PSRAM and blits the copy from
  then on, so a toggle repaints only what changed over it. A board without
  the PSRAM to spare draws the box directly: the pixels are the same, it
  just costs more.
- **One picture, six glows.** The soft light is one 64x64 `A8` disc inside
  a `glow` component. Each instance tints it with a theme token and places
  and sizes it, and the document carries the bytes once: three instances
  are the wallpaper, three are the light the pendant, the lamp and the TV
  throw.
- **Light switches by a look, not a rebuild.** A glow's `level` parameter
  (the pendant's is `ceiling.on * ceiling.level`) picks one of four
  `while` looks, from no glow to full strength. Switching a lamp changes
  one look and builds nothing. The looks snap rather than fade, because a
  fading glow repaints the whole scaled picture on every frame of the fade.
- **The window's light is shapes.** Three faint nested ellipses around the
  frame show while the blind is a third, two thirds or fully open, tinted
  `cool` by day and `shade` by night. They are shapes rather than a glow
  image because the blind moves in front of them, and a scaled picture
  would repaint in full under every frame of that glide. No window light
  falls on the floor.
- **Frosted parts.** `surface-1` over `bg`, about half opaque, is lighter at
  its top edge in both dark and light, and a 1 px `outline` rim gives it an
  edge. The sofa is tinted `accent-container` instead. The same document
  draws dark and light; the theme decides.
- **Back to front.** Light is painted after the wall it falls on and before
  what stands in it. The plant and the floor lamp's pole and base are drawn
  after the light behind them, and the lamp's pool and its reflection lie
  where nothing stands in front of them.
- **The same controls as `room_scene`.** The targets, their sizes and the
  targets each board drops are the same: at least 7 mm and 2 mm apart on
  every panel, fewer on compact and round ones. A press shows as a soft
  highlight.

## The theme

The Glass look is drawn in the `lumen` theme direction. A panel derives its
colours in its own direction, so send the theme message beside the document
first, `room_glass-lumen-dark.theme.json` or
`room_glass-lumen-light.theme.json`: the seed, the mode and every settable
colour of that direction. Without it the room is drawn in the panel's own
colours: the layout and the light are the same, but the colours are not
Glass's.

## What it costs

At 480x320, the lit evening state, beside `room_scene`. Heap and pool are
measured at the target's 32-bit sizes. Instructions are counted on a 64-bit
host and on an emulated esp32s3; neither is a board's frame time. A toggle
is the lamp switched off and the 30 frames after it; a glide is the blind
sent from shut to half open and its frames. The emulated esp32s3 has no
PSRAM, so it draws the wall directly every time, as a board without PSRAM
to spare does: its rows are the uncached worst case. On the host the cache
cuts a toggle from 17.5 M drawn directly to 6.9 M; the glide, over a part of
the wall with no glow under it, barely changes (34.6 M to 33.0 M).
Without PSRAM the document also holds 35,576 B more internal RAM than
`room_scene`.

| | room_scene | room_glass |
|---|---|---|
| widgets | 11 | 18 |
| document heap, live (peak) | 8,570 B (10,326 B) | 43,588 B (45,516 B) |
| copy of the wall, PSRAM | none | 307,200 B (768,000 B at 800x480) |
| LVGL pool, used (high-water) | 8,632 B (11,060 B) | 10,528 B (14,848 B) |
| open, host | 11.1 M | 38.8 M |
| toggle, host | 1.15 M | 6.88 M |
| glide, host | 11.6 M | 33.0 M |
| a frame at rest, host | 6,659 | 6,659 |
| toggle, esp32s3, wall drawn directly | 9.5 M | 34.3 M |
| busiest frame of that toggle | 3.4 M | 23.1 M |
| glide, esp32s3, wall drawn directly | 18.0 M | 49.0 M |

At 800x480 a toggle costs 18.9 M on the host against `room_scene`'s 1.6 M.
Nothing redraws at rest: no part of the room reads the clock.

## Look at

An evening room in dark blue glass: the pendant and the floor lamp lit with
warm glows, a pool of light on the table and at the lamp's foot, the blind
shut with no light around the window, and the TV playing with a faint glow
of its own. By day the blind is mostly up, the sun is in the pane and
three faint rings of daylight surround the frame. In light mode the same
room is frosted white.
