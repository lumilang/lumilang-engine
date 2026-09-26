# sunburst-tri

The same sun/flower disc as `sunburst`, fed the same readings, with each of
its sixteen petals drawn as a single triangle: a wedge from the centre out
to two corners at the petal's reach, its tip hidden under the disc. The
shape is the one LVGL's own music demo draws its spectrum with.

## What this demonstrates

- **A petal is a 3-point `polygon`**: the tip at `[50, 50]`, the box's
  centre, and two polar corners, `{"radius": {"expr": "29+value"}, "angle":
  ±10}`, in one list. Written once at three o'clock and turned into place by
  `"rotate": {"expr": "i*360/total"}`, all sixteen from one `repeat` node.
- **Three points is one native triangle.** A polygon fills row by row, one
  draw task per pixel row; a polygon of exactly three points, outside a
  clipping box, is drawn as one antialiased triangle instead.
- **The disc hides what a triangle cannot shape.** A wedge from the centre
  has no flat inner edge; the disc, drawn after the petals, covers
  everything inside its rim, so the ring still reads as petals. Hidden is
  not free: a moving petal redraws the rectangle around its points, the
  disc over its tip included.
- **The same `levels` state, eased with `"ease": "follow"`**: each petal
  glides to a new reading over exactly the interval between readings. Dial,
  disc and fill are `sunburst`'s own; only the petal's points differ.

The levels are `sunburst`'s own synthetic stand-in for a VU meter, not a
decoded signal.

## What it costs

8,169 B live / 8,169 B at its peak of this document's own memory, plus
15,696 B used / 17,944 B at its own high-water mark of LVGL's shared pool.

Animating, fed a reading every 240 ms and drawn every 33 ms: 62.3% of a
160 MHz core, against 78.7% for `sunburst`, 146.2% for the same triangles
filled row by row with an edge, and 40.9% with their tips moved out to just
inside the disc. At rest, 0.14%. Counted instructions on a desktop build at
one per cycle, an estimate of a panel's load rather than a timing taken on
one.

## Look at

A dark, gradient-shaded disc ringed by sixteen light petals with a thin
dark seam between neighbours and clean, antialiased edges. While readings
arrive, each petal's length rises and falls smoothly on its own.
