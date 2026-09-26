# tank-fill

A liquid-fill gauge on its own: a `polygon` — two literal bottom corners
plus a generated wave along the top — rippling every frame.

## What this demonstrates

- **A shape's points can mix authored corners with a generated run of
  points**, closing into a real polygon rather than a fixed rectangle.
- **A wave computed from one formula, not one point at a time.** The
  wave's x and y positions are each a single expression, evaluated once
  per point along the top edge — and that same expression reads the live
  fill level, so the whole shape's ripple and its water line move
  together from one continuously-running animation.
- **Fill and outline are separate properties** on the same shape — the
  water's surface line and its body can be styled independently, or share
  one colour, as this document does.

## What it costs

Measured directly: 2,841 B live / 3,408 B at its peak of this document's
own memory, plus 9,624 B used / 10,352 B at its own high-water mark of
LVGL's shared pool.

## Look at

A bordered square tank outline, filled to 55% with a rippled water
surface.
