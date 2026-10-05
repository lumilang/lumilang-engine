# living_room

A living room seen from the front, drawn as vector shapes: a window with
plants on the sill and a radiator under it, a clock and a mirror, a glazed
door, a sofa with a blanket on a zigzag rug, a coffee table, two chairs, a
stack of foam tiles, and in front a big table and a jacket over a high
chair. Three pendant lamps hang in the middle and two roller blinds cover
the window and the door. The room follows the panel's own clock: by day the
sun falls through the window and the door onto the floor, as far as each
blind is open, the sky behind the glass changes, the floor lamp comes on in
the evening, and a cup on the table in the morning is a book in the evening.

## What this demonstrates

- **A whole scene is one `shapes` group.** Every piece of
  furniture is a polygon, line or ellipse in the stage's 0-100 units, styled
  by a class that names a theme colour, so the room scales to any panel and
  follows the theme. The shapes are drawn back to front in the one group, a later
  shape over an earlier one: walls, floor and rugs, the sun on the floor,
  the furniture standing on it, the foreground; the controls come after it.
- **A blind is a polygon whose far edge is an expression.** The cloth runs
  from the roller down to a y that is an expression over `blind_w` or
  `blind_d` (percent closed, 0 open, 100 shut); the rail rides the same
  expression. Nothing else moves, so only the cloth repaints.
- **A lamp is a condition, not a second picture.** `lamp1`..`lamp3` pick the
  cage, wire and bulb classes with `then`/`else` on the lamp's key, and two
  glow ellipses are `hidden` while it is off. A tap on the 8 mm box over it
  reports `light.toggle` from that lamp; the picture changes when the state
  that comes back says so.
- **Time of day is a few small changes, not a second room.** The document
  declares the one clock value it reads, `"globals": {"g.time.hour": 13}`:
  the panel feeds the hour, and 13 is what it shows before its clock has
  synced. The room's single `shapes` group computes a `slot` from it once
  (`binding`), 0 morning to 3 night. Everything else is an existing node
  changing: the sky is a class picked by the slot, the floor lamp's shade is
  lit by a class from the evening with one glow beside it, and the thing on
  the table is one box whose class makes it a cup or a book. Each step of the
  hour redraws those nodes in place; nothing is rebuilt.
- **The sun follows the blind.** Under each opening a translucent box fades
  from the `light` token into the floor. Its height is an expression of the
  blind's percent closed, so dragging the blind moves the edge of the light
  on the floor; a shut blind leaves none. It is hidden at night and warmer in
  the evening. The door's light falls on a mat, so it shows in every theme.
- **Colours stay theme tokens.** Light, dark and night themes each repaint
  the same room; the sun is the `light` token at 55% over the rug and the mat,
  strong enough to show in every theme.
- **A drag box per blind.** A relative vertical drag over the window or the
  door moves its value by the finger's travel, down closing and up opening,
  and reports `cover.set` once on release. A small chip under each blind
  reads the percent closed. The door's box covers the whole door and two
  lamps hang in front of it: a tap on a lamp toggles it, and a press that starts
  on a lamp and moves is handed to the door's drag (UI-57), so the lamps do not
  take the blind's drag.

## Boards

Drawn for the 3:2 rectangles (480x320, 800x480): the lamps are 8 mm and
2.3 mm apart on 480x320, and the blind boxes clear 7 mm. It is not designed
for 320x240 or a round panel: the lamps hang 14 stage units apart, which is
under 7 mm centre to centre at 320 px, so their boxes would overlap.

## What it costs

Measured on a 32-bit build of the renderer at 480x320 and 800x480: 16,209 B
of heap is this document's own (16,781 B at peak), and 9,504 B of LVGL's
shared pool is used (10,944 B at its high-water mark in the evening on
480x320, 11,568 B on 800x480). The room is one `shapes` group of 110 shapes,
5 controls and 2 readouts. Nothing reads `tick`; the picture repaints when a
lamp's state or a blind's value changes, and once an hour for the clock.

## Look at

Noon: gold light falling from the window over the coffee table onto the rug,
as deep as the blind is open, and a strip of it on the mat under the door;
blue sky behind the glass. Night: no sun, a dusky sky, the floor lamp by the
window lit with a glow, a book on the table.

Evening state: the three lamps lit with a warm halo, both blinds half down with
"50 %" under each. Open: both blinds rolled up, the garden and the plants
in full view. Shut: the cloth over both openings, the lamps still lit.
