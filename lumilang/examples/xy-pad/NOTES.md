# xy-pad

A camera aim pad: one finger sets pan and tilt together.

## What this demonstrates

- **Two parts, one drag.** `drag.x` writes `pan` over -90 to 90 and
  `drag.y` writes `tilt` over -45 to 45 growing upwards, from the same
  finger. On release `on.drag_end` reports each part's snapped value, named
  by its key.
- **The puck turns the values back into a place.** Its `at` maps pan onto
  0-100 across and tilt onto 0-100 down, the inverse of the drag's
  mapping, so the puck is always under the finger.
- **The pad's padding keeps the puck on the glass** at the extremes, for
  the same reason as the slider's.

## What it costs

Measured directly: 3,238 B live / 5,097 B at its peak of this document's
own memory, plus 11,920 B used / 12,912 B at its own high-water mark of
LVGL's shared pool.

## Look at

A pad with a cross through its centre and the puck up and to the right of
it (pan 30, tilt 10), both numbers in the heading. Drag on the page: the
puck follows the finger and both numbers change.
