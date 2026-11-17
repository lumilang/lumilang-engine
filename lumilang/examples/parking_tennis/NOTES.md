# parking_tennis

A garage parking aid as the tennis ball on a string: a small blue car rolls
into a lamplit garage, seen from the side, until its windscreen meets the
ball, and an enamel road sign on the wall says what to do.

## What this demonstrates

- **One state key drives the whole picture.** `d` is the distance to the stop
  line in centimetres: above 0 still to go, below 0 past the line. Above 100
  the screen says keep coming, from 100 down to 15 slow down, from 15 down to
  -15 stop, and below -15 back up. The state files beside the document hold
  one reading in each zone: 240 (`go`), 62 (`slow`), 4 (the default) and -28
  (`back`).
- **A scale that is not linear.** The car's place is a sum of `clamp`s of
  `d`, so the last metre gets most of the travel and an overshoot lunges.
- **A value per zone without a branch.** A comparison is 1 or 0, so the
  ball's place is `(d<-15)*(on the roof) + (d>=-15)*(on the string)`; the
  string's angle comes from `acos` once the glass pushes the ball.
- **The light is the state.** The bulb's cone, the pool on the floor and the
  red of the brake lamp are stacked `fill-glow` boxes, hidden or shown by
  zone, so the room answers before any word is read.
- **A sign with a shape per zone.** A blue square with an arrow, an amber
  diamond counting the centimetres, a red octagon, a white board reading
  BACK: no zone leans on colour alone.
- **One drawn alphabet.** STOP, BACK and the digits are stroke polygons the
  generator builds; nothing is typeset in a font role.
- **No `shadow-*` key.** Every cast shadow is an offset shape, so a panel
  built without shadows draws the same picture.
- **Smaller panels crop, they do not rearrange.** The stage is one box of a
  fixed size per size class at the right edge of a row, so a smaller panel
  loses the garage door side and keeps ball, sign and boxes.

## What it costs

Measured in the renderer built for 32 bits, on an 800x480 panel in the stop
state: 33,234 B of this document's own memory once parsed (34,279 B at its
peak while building), plus 13,192 B of LVGL's shared pool once drawn (14,140 B
at its high-water mark; 3,460 B of that is in use before any document loads).
One `fill-pattern` (the pegboard) is in it, so a panel whose firmware is built
without patterns refuses the document. The picture is still between readings;
past the line the rim of the BACK board throbs.

## Look at

The blue car parked with its windscreen against a yellow-green tennis ball
that hangs on a slack string under a bright bulb, short contact strokes at
the glass, the garage wall lit warm, a red glow behind the car, and a red
octagon reading STOP at the top right above two cardboard boxes.
