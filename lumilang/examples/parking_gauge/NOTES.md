# parking_gauge

A garage parking aid as one machined dashboard instrument, seen so close
that the panel crops its lower rim: a needle climbs a scale toward a bay
between two posts, under a ruby lamp.

## What this demonstrates

- **One state key drives the whole picture.** `d` is the distance to the stop
  line in centimetres: above 0 still to go, below 0 past the line. Above 100
  the screen says keep coming, from 100 down to 15 slow down, from 15 down to
  -15 stop, and below -15 back up. The state files beside the document hold
  one reading in each zone: 240 (`go`), 62 (`slow`), 4 (the default) and -28
  (`back`).
- **A needle on an eased binding.** The needle is three polygons in a
  `shapes` group turned by `rotate`; the group binds `d` with
  `"ease": "follow"`, so a new reading sweeps there like a damped movement.
- **A scale that opens up.** The angle is a sum of `clamp`s: 0.2 degrees a
  centimetre beyond 2 m, 0.3 down to 1 m, 0.5 through the last metre and
  1.3 past the bay, so an overshoot shows at once.
- **Metal from ramps and patterns.** The bezel is stacked discs: conic ramps
  with the same tone at both ends, `fill-pattern` rings for the lathe
  grooves and spokes for the fluted grip, all dithered. The dial's centre is
  a spun finish made the same way.
- **Paint that follows the needle.** Sixteen hazard stripes are one
  `repeat` of a parallelogram turned 2.6 degrees a step; they and the red
  arc past the bay are dull until the needle is over them.
- **One lamp, one glow.** The ruby lens lights on the mark and its
  `shadow-color` glow falls on the posts and the needle tip; past the line
  a `while` loop flashes it.
- **Odometer drums.** Each digit is a label on a box with a vertical ramp:
  the tens are `wrap(floor(abs(d) / 10), 10)`, so leading zeros stay.
- **Tokens for print, hex for metal.** Dial, print and needle follow the
  theme; nickel and ruby are stated, because metal and glass do not invert.

## What it costs

Measured in the renderer built for 32 bits, on an 800x480 panel in the stop
state: 16,343 B of this document's own memory once parsed (17,442 B at its
peak while building), plus 36,560 B of LVGL's shared pool once drawn (41,284 B
at its high-water mark; 3,460 B of that is in use before any document loads).
A panel with a 32 KB pool refuses the document on its budget, and so does one
whose firmware is built without shadows or without patterns: bezel, needle and
lamp need them.

## Look at

A nickel bezel around a black dial, cropped at the bottom, on a brushed
plate with four slotted screws; a white needle standing straight up between
two white posts under a lit ruby lamp; drums reading 004 over "CM TO GO" at
the right, and a plate with two red octagons and the word STOP below the hub.
