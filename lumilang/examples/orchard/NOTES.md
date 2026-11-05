# orchard

An orchard seen from above as the control for its frost fans: a farmhouse, a shed, a windbreak and three blocks of
trees, each with a fan on a pad at its centre. Tap a block to start or stop its fan.

## What this demonstrates

- **Areas are the switches.** Each block is a transparent box over its trees, listed after the drawing, with the
  block's id (`fan1` to `fan3`), `fan.toggle` on tap and a faint tint while pressed. It asks for the opposite of what
  the state says, and the drawing under it is its look. A round panel gives the three a narrower box so they stay
  apart, and drops the Frost chip.
- **Drawn only while a part runs.** Each fan has one `shapes` group around its pad, `hidden` while its key is 0: a
  translucent wedge of warm air and two arcs, written as polygon and line points in polar form (`radius`, `angle`).
  The group's own `binding` is `floor(g.uptime / 500)` while its fan runs and 0 while it is off, and every child turns
  by 30 degrees of it, plus a third or two thirds of a turn for the other fans so three running fans point three ways.
  A value that stays 0 changes nothing, so an orchard with every fan off has nothing to redraw.
- **Scenery that follows the key.** The fan icon's picture and tint are picked by its key (`mdi:fan` in `heat`,
  `mdi:fan-off` in `muted`), the block's chip gains a `heat` border from a class chosen by the key, and while `frost`
  is 1 a rime layer covers every block whose fan is off, so the running block is the only green one. Each chip names
  its block, and while its fan runs a second label shows `run_left`, one text key every running block's chip reads.
- **Regular parts are repeats.** The 72 trees are one `repeat` of 3 (named `blk`) holding one of 24, each a shadow, a
  crown and a highlight, placed by expressions of `blk` and `i` with a small jitter from the index so the rows look
  planted; the windbreak, the blocks' ground and the pads are repeats of 9, 3 and 3. The farmhouse roof is a group in
  its own box, so its points are 0 to 100 of the house.

## What it costs

Measured on a 32-bit build of the renderer at 480x320 with the second fan running and frost on: 21 widgets, 15.4 KB of
the document's own live heap (15.8 KB at its peak while building) and 9.1 KB of LVGL's pool used (9.7 KB at its
high-water mark). With all three fans running: 25 widgets, 17.4 KB live (17.9 KB peak), pool 10.2 KB (10.7 KB). With
none running: 16 to 19 widgets, 14.2 KB live (14.6 KB peak), pool 7.9 to 8.5 KB (8.5 to 9.0 KB). About 250 shapes are
drawn, 216 of them trees.

## Look at

The Pears block is the one green block: a warm wedge and two arcs fan out from its fan, whose icon is lit, and its chip
shows `40 min` inside a warm border. Apples and Plums lie under a cool rime with the fan-off icon, and the Frost chip
sits at the top. A beat later the wedge has turned 30 degrees; with frost off the rime lifts, and with all three fans
running the three wedges point in three directions.
