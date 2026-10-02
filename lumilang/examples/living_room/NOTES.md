# living_room

A living room seen from the front, drawn as vector shapes: a window with
plants on the sill and a radiator under it, a clock and a mirror, a glazed
door, a sofa with a blanket on a zigzag rug, a coffee table, two chairs, a
stack of foam tiles, and in front a big table and a jacket over a high
chair. Three pendant lamps hang in the middle and two roller blinds cover
the window and the door.

## What this demonstrates

- **A whole scene is a handful of `shapes` groups.** Every piece of
  furniture is a polygon, line or ellipse in the stage's 0-100 units, styled
  by a class that names a theme colour, so the room scales to any panel and
  follows the theme. A group holds 32 shapes, so the picture is four
  groups stacked back to front, and the controls come after them.
- **A blind is a polygon whose far edge is an expression.** The cloth runs
  from the roller down to a y that is an expression over `blind_w` or
  `blind_d` (percent closed, 0 open, 100 shut); the rail rides the same
  expression. Nothing else moves, so only the cloth repaints.
- **A lamp is a condition, not a second picture.** `lamp1`..`lamp3` pick the
  cage, wire and bulb classes with `then`/`else` on the lamp's key, and two
  glow ellipses are `hidden` while it is off. A tap on the 8 mm box over it
  reports `light.toggle` from that lamp; the picture changes when the state
  that comes back says so.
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

Counted, not timed: a 27,122 B document of 122 nodes - 4 `shapes` groups
holding 52 polygons, 23 lines and about 30 ellipses, 5 controls and 2
readouts - and 63 classes. Nothing reads `tick`, so the picture repaints
only when a lamp's state or a blind's value changes.

## Look at

Evening: the three lamps lit with a warm halo, both blinds half down with
"50 %" under each. Open: both blinds rolled up, the garden and the plants
in full view. Shut: the cloth over both openings, the lamps still lit.
