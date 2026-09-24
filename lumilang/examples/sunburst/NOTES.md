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
- **Each petal's length is its own slot of the `levels` array**, named
  `value` in the `repeat`'s `binding` dict, and that entry says `"ease":
  "follow"`: a new reading does not jump, the petal glides to it over
  exactly the interval between readings, so a steady feed keeps the ring
  moving without ever lagging behind it. The easing is the device's; the
  server only sends numbers.
- **One eased entry, two readers.** The petal and the short mark just past
  its tip both read `value`, and both move together from one animation per
  petal. The mark also leans by `offset`, a second array with no `ease`,
  so the lean snaps to each new reading.
- **The disc is a plain circle, drawn after the petals** so it overlaps
  their inner ends - later in the document's own child order paints on
  top, the ordinary stacking rule, not a special case for a circle over a
  polygon.

The levels are a synthetic stand-in for a real VU meter - a fresh random
target per petal, fast up and slow down - not a decoded signal.

## What it costs

Measured directly: 22,046 B live / 22,046 B at its peak of this
document's own memory, plus 31,376 B used / 33,288 B at its own
high-water mark of LVGL's shared pool.

## Look at

A dark, gradient-shaded disc at the centre, ringed by sixteen light
trapezoid petals meeting at a seam. While readings arrive, each petal's
length rises and falls smoothly and independently of its neighbours', the
faint mark past its tip travelling with it.
