# knob

A thermostat knob: turn it round its centre to set 16-30 °C in half
degrees.

## What this demonstrates

- **The gesture's range is not the value's.** `drag.angle` reads the
  finger's angle over `min_angle` 135 to `max_angle` 45, 270 degrees
  clockwise with the gap at the bottom, and maps that onto 16 to 30. A
  finger that carries on into the gap stays at the end; it never jumps
  from 30 to 16.
- **Half-degree steps, reported as written.** `step: 0.5` snaps on
  release, and the value reaches the server as 22.5, not a scaled integer.
- **Everything reads one key.** The arc's `value`, the dot's `at` angle
  (the drag's mapping inverted) and the label all bind `sp`.
- **The centre is a dead zone.** Inside radius 15 the angle means
  nothing, so a press there changes nothing.

## What it costs

Measured directly: 2,976 B live / 4,850 B at its peak of this document's
own memory, plus 11,008 B used / 14,144 B at its own high-water mark of
LVGL's shared pool.

## Look at

A 270-degree ring open at the bottom, filled from its left end to 21.5,
the dot at the end of the fill, and "21.5 °C" in the middle. Turn it on
the page: the ring, the dot and the number follow the finger.
