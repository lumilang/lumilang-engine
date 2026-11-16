# parking_diorama

A garage parking aid as a night diorama: a small garage with one wall cut
away, a toy car and the lamp it parks under.

## What this demonstrates

- **One state key drives the whole picture.** `d` is the distance to the stop
  line in centimetres: above 0 still to go, below 0 past the line. Above 100
  the screen says keep coming, from 100 down to 15 slow down, from 15 down to
  -15 stop, and below -15 back up. The state files beside the document hold
  one reading in each zone: 240 (`go`), 62 (`slow`), 4 (the default) and -28
  (`back`).
- **A scene in metres.** Three `shapes` groups with the same `camera` hold
  the room, the car and the lamp as cuboids, faces and polylines in world
  units; the panel projects them, shades each face by the camera's light and
  sorts them.
- **Moving a whole group.** A solid's `position` takes no state, so the
  car's group is moved along the bay by its camera's `position`, an
  expression of `d`.
- **Three exact tones a solid.** A solid named `car` is painted from the
  classes `car0`, `car1` and `car2`: the face toward the viewer, the face
  toward the door and the top.
- **Three moods, one geometry.** Every surface lists its class and a second
  one picked by `d`: unlit while the car is far, lit on the mark, alarm red
  past the line.
- **Shadow and lamps that follow the car.** The car's shadow is a face on
  the floor whose corners read `d`; head and brake lamps are `fill-glow`
  boxes placed by the same projection.
- **Text on a wall.** The sign's word is drawn from faces that lie on the
  sign's own front with `on-face`.
- **A wash past the line.** A `while` loop throbs a `danger` wash over the
  picture below -15 cm.

## What it costs

Measured in the renderer built for 32 bits, on an 800x480 panel in the stop
state: 55,152 B of this document's own memory once parsed (62,712 B at its
peak while building), plus 6,964 B of LVGL's shared pool once drawn (7,616 B
at its high-water mark; 3,460 B of that is in use before any document loads).
It needs no pattern and no shadow, so a panel whose firmware is built without
them draws it all the same. Only the wash past the line runs on a clock.

## Look at

A blue-grey garage tilted toward the viewer on a wooden plinth, lit from a
copper lamp; a turquoise car centred in a round pool of light with its nose
on the hazard stripes; a sign on the back wall reading STOP in red; at the
top left a large 4, "cm to the line" and a red octagon beside "Stop".
