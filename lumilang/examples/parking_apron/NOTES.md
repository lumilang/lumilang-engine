# parking_apron

A garage parking aid as an airport marshaller on a wet stand at night. The
driver is the aircraft; the two lit wands are the signal, and the opening
between their tips is the distance still to go.

## What this demonstrates

- **One state key drives the whole picture.** `d` is the distance to the stop
  line in centimetres: above 0 still to go, below 0 past the line. Above 100
  the screen says keep coming, from 100 down to 15 slow down, from 15 down to
  -15 stop, and below -15 back up. The state files beside the document hold
  one reading in each zone: 240 (`go`), 62 (`slow`), 4 (the default) and -28
  (`back`).
- **Poses are expressions of `d`.** Arms, cuffs and wands are polygons whose
  `rotate` and place read `d`: a wide green V while there is room, amber
  wands that swing up and in through the last metre until their tips meet
  over his cap. The red cross on the mark and the level red bar past it are
  groups of their own, hidden outside their zones.
- **The night is drawn once.** Sky, tarmac, the far airfield, the paint and
  the unlit lamp housings sit in one box with `cache`, so a new reading
  repaints only the marshaller, the lamps and the sign.
- **Lamps from one `repeat`.** The ten in-pavement lamps of the stop bar are
  one repeat whose `hidden` compares `d` with the lamp's index, so they
  light pair by pair from the outside in.
- **Soft light is a `fill-glow` box.** The haze on the horizon, the far mast
  and the red air behind the crossed wands are plain boxes with
  `fill-glow`; a round light is a square box.
- **Motion only where it means something.** The wrists beckon on
  `g.uptime` while the car is far, and past the line the chevrons on the
  ground step toward the car every 300 ms.
- **A drawn readout.** The sign's digits are seven polygons each, lit or
  dark by a class picked from the hundreds, tens and ones that the group's
  `binding` takes from `d` with `wrap` and `floor`.
- **Art in hex.** It is a night picture in both themes, so every colour is
  stated; the only text sits on the sign.

## What it costs

Measured in the renderer built for 32 bits, on an 800x480 panel in the stop
state: 36,325 B of this document's own memory once parsed (37,153 B at its
peak while building), plus 11,560 B of LVGL's shared pool once drawn (12,216 B
at its high-water mark; 3,460 B of that is in use before any document loads).
The tarmac is a `fill-pattern`, so a panel whose firmware is built without
patterns refuses the document. On the mark the picture is still; the wands
beckon while the car is far and the chevrons run past the line.

## Look at

The marshaller from cap to thigh in a lime jacket with silver tape, both
arms up and two red wands crossed over his head in a red glow; ten red lamps
with their reflections on red-washed tarmac behind his legs; a black sign at
the top right reading STOP on a red band over a yellow seven-segment 4.
