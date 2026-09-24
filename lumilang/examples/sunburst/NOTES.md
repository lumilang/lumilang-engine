# sunburst

A sun/flower disc: sixteen petals radiating from a shared centre, each one
a rotated trapezoid - narrower where it meets the disc, wider at its own
outer tip - near-touching, so the ring reads as one continuous shape with
a seam between neighbours rather than sixteen separately outlined pieces.

## What this demonstrates

- **A petal is a `line`'s own 4-point polygon**, not a rotated shape: two
  points at a fixed inner radius, two more at an outer radius, connected
  in order and closed by `fill_color` into a solid quad, no stroke. All
  sixteen petals come from one `repeat` template - the document states
  one petal's shape once, not sixteen.
- **Every petal eases toward a fresh reading of its own, every fraction
  of a second**, off the render clock rather than a shared sweep: each
  one seeded independently by its own position in the ring, so the ring
  reads like sixteen channels of a level meter moving on their own beat,
  not one wave travelling around it.
- **A short mark just past each petal's own tip carries a second, real
  reading** - its length and small angular lean come from two state
  arrays through the `repeat`'s own `binding` dict (`value`, `offset`),
  each petal reading its own array slot directly, the same way its
  position in the ring (its index among the sixteen) is already available
  to it.
- **The disc is a plain circle, drawn after the petals** so it overlaps
  their inner ends - later in the document's own child order paints on
  top, the ordinary stacking rule, not a special case for a circle over a
  polygon.

The levels are a synthetic, deterministic stand-in for a real VU meter -
a seeded random target every 240ms, each petal gliding from one to the
next on a cosine ease, not a decoded signal.

## What it costs

Measured directly: 22,046 B live / 22,046 B at its peak of this
document's own memory, plus 31,376 B used / 33,288 B at its own
high-water mark of LVGL's shared pool.

## Look at

A dark, gradient-shaded disc at the centre, ringed by sixteen light
trapezoid petals meeting at a seam. Watching it for a few seconds: the
ring keeps moving, each petal's own length rising and falling
independently of its neighbours', and a faint mark just past each tip lengthens or shortens
with its own separate reading.
