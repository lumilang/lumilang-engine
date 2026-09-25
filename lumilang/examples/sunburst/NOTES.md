# sunburst

A sun/flower disc: sixteen petals radiating from a shared centre, each one
a rotated trapezoid - narrower where it meets the disc, wider at its own
outer tip - near-touching, so the ring reads as one continuous shape with
a seam between neighbours rather than sixteen separately outlined pieces.

## What this demonstrates

- **A petal is a 4-point `polygon` written once, at three o'clock**: two
  polar points at a fixed inner radius, two at an outer one, then turned
  into place by `"rotate": {"expr": "i*360/total"}` - no `cos` or
  `sin` in any coordinate. All sixteen petals come from one `repeat`
  node, petal and tip mark side by side in the dial's box.
- **Nothing is sized in millimetres.** The dial is 66% by 88% of the
  screen - square on a 4:3 panel, a little wider than tall on 3:2 - and
  every petal, mark and the disc is `fill` or a percentage of it, so the
  whole flower scales with the panel. Its points are placed once the dial
  is laid out, and again if its size changes.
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
  top - and centred in the dial by `at: [50, 50]`.

The levels are a synthetic stand-in for a real VU meter - a fresh random
target per petal, fast up and slow down - not a decoded signal.

## What it costs

Measured directly: 15,132 B live / 15,132 B at its peak of this document's
own memory, plus 22,328 B used / 24,576 B at its own high-water mark of
LVGL's shared pool.

## Look at

A dark, gradient-shaded disc at the centre, ringed by sixteen light
trapezoid petals meeting at a seam. While readings arrive, each petal's
length rises and falls smoothly and independently of its neighbours', the
faint mark past its tip travelling with it.
