# clock-face

A classical dial: twelve evenly-spaced tick marks and three hands, all
bound to real time.

## What this demonstrates

- **Tick marks, not a connected line.** A dial's ring of marks is a set of
  separate strokes, not points joined edge to edge — the two draw
  differently even though both come from a `line` node.
- **Several shapes sharing one pivot with no special mechanism.** The dial
  and all three hands are direct children of one plain container, so they
  share that container's own centre point for free.
- **The first worked example of a panel-shape breakpoint.** The dial is
  sized in millimetres (a relative size draws nothing on this kind of
  shape) and patched smaller on a round panel, larger on a wide one —
  every stroke width is patched the same two ways, since a line's
  thickness is a physical constant, not a percentage of the box.
- **The seconds hand reaches further than the others, is the thinnest,
  and its own colour** — the same convention a real analogue clock uses
  to keep it legible against the minute and hour hands.
- **Three real times, not one frozen angle** — the committed picture and
  two further readings are all genuinely different times, not the same
  angle relabelled.
- **A live page**: the docs site's own version of this example redraws
  itself from the real wall clock, once a second.

## What it costs

Measured directly: 6,562 B live / 9,377 B at its peak of this
document's own memory, plus 10,240 B used / 10,752 B at its own
high-water mark of LVGL's shared pool.

## Look at

A twelve-mark dial reading 10:48:54 — the hour hand short and thick, the
minute hand longer and thinner, the second hand longest, thinnest, and in
the accent colour. On a wide panel the same dial is bigger and
thicker-stroked; on a round panel, smaller — both centred, nothing
clipped.
