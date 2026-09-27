# level

A tank's fill level, set by dragging up and down the tank.

## What this demonstrates

- **A vertical drag that grows upwards.** `drag.y` with
  `"direction": "to_top"` makes the top of the tank 100 and the floor 0;
  without it, down is the way values grow, as in the Coordinates.
- **One key sizes and places the water.** Its height is `lvl * 1%` of the
  tank, and `at` puts its centre `lvl / 2` up from the floor, so it always
  stands on the bottom.
- **A coarse step.** The value snaps to 5% when the finger lifts, and
  `on.drag_end` reports that.

## What it costs

Measured directly: 2,730 B live / 4,608 B at its peak of this document's
own memory, plus 11,248 B used / 13,312 B at its own high-water mark of
LVGL's shared pool.

## Look at

A tall tank filled to 60% with water, and "Fill to 60 %" beside it. Drag
anywhere in the tank on the page: the water rises and falls with the
finger.
