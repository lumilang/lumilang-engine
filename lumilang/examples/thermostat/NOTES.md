# thermostat

A thermostat: turn the ring round its centre, or tap + and -, to set
16-30 °C in half degrees.

## What this demonstrates

- **The gesture's range is not the value's.** `drag.angle` with
  `gesture: circle`, for the point rides the arc, reads the finger's angle over `min-angle` 135 to `max-angle` 45, 270 degrees
  clockwise with the gap at the bottom, and maps that onto 16 to 30. A
  finger that carries on into the gap stays at the end; it never jumps
  from 30 to 16.
- **Half-degree steps, reported as written.** `step: 0.5` snaps on
  release, and the value reaches the server as 22.5, not a scaled integer.
- **A key computes the step on the panel.** Each key's tap is a `set`
  whose value is an expression, `clamp(sp + 0.5, 16, 30)`, so the ring
  and the number move in the frame the finger lifts, with no round trip.
  The `emit` beside it reports the new value from `sp`, exactly as the
  ring's `drag-end` does, so the server hears one kind of message
  whichever control was used. At 16 or 30 a tap leaves the value where it
  is and reports it again.
- **The number keeps its place.** The label's binding carries the range and
  `step`, so it always shows one decimal and keeps the width of its widest
  value; the unit beside it never moves.
- **Everything reads one key.** The arc's `value`, the dot's `at` angle
  (the drag's mapping inverted) and the label all bind `sp`.
- **The centre is a dead zone.** Within 5 mm of it (`zone.ring.inner`)
  the angle means nothing, so a finger there holds the value; leaving it,
  the ring reads the finger again.
- **A pressed look.** The keys' class carries a `{"state": "pressed"}` look, so a
  finger on a key darkens it before anything else happens.

Holding a key does not repeat the step: tap once per half degree.

## What it costs

Measured directly: 4,961 B live / 6,835 B at its peak of this document's
own memory, plus 13,408 B used / 16,432 B at its own high-water mark of
LVGL's shared pool.

## Look at

A 270-degree ring open at the bottom, filled from its left end to 21.5,
the dot at the end of the fill, "21.5 °C" in the middle, and a round +
key above a round - key to its right. Turn the ring or tap a key on the
page: the ring, the dot and the number follow.
