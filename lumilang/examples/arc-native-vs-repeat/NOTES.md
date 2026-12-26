# arc-native-vs-repeat

One value, `v`, shown twice: on an `arc`, and as 51 hatch polygons
turned by a `drag` box, the round cookbook's third recipe.

## What this demonstrates

- **An arc is one widget.** The device draws its track, its swept part
  and its knob itself, so the arc costs one node however it is styled.
  `arc-color` on the main and indicator parts colours the two strokes.
- **A finger on the ring turns it.** A press in the arc's dead centre
  does nothing; a press on the ring brings the value to the finger, and
  a finger that leaves an end across the gap holds that end. Each move
  reports the value through `on.change`.
- **The repeat is the same gesture, built by hand.** Its `drag.angle`
  part sets `gesture: circle`, as every hand-built arc slider does, and maps the same 135 to 45 degree sweep onto `v`; each hatch takes
  the `dim` class past the value. At a 2.7 degree pitch it moves in
  steps of 2.

## What it costs

Measured directly on a 32-bit build: 2,817 B live / 3,081 B at its peak
of this document's own memory, plus 2,692 B of LVGL's shared pool for
the whole screen (both dials, both captions).

## Look at

Two dials of the same size, both filled to 62 % from the lower left.
The arc's ends and knob are round; the polygons are separate strokes.
