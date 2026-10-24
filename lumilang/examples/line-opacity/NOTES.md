# line-opacity

A dial and a small trend chart whose quieter lines are faded by `opacity`
instead of by a hand-mixed colour.

## What this demonstrates

- **A line's `opacity` fades all it paints.** The dial's tick
  shadow is the tick ring drawn again in the page colour at 45 %, offset by
  half a pixel; the ghost needle is the hand's own stroke at 30 %, held at
  the previous reading. The gridlines are 25 % of the text colour, so they
  stay faint on a light theme and a dark one alike.
- **A flow line fades with its dots.** The feed under the chart is one
  `line` with a `flow` motion at 60 %: its rail and its moving dots blend
  together over the card.
- **Nothing is pre-mixed against a known background.** Each faded line
  shows what lies beneath it, so the same classes work over any surface.
- A polyline drawn translucent blends each segment on its own, so its
  joints show a little denser; the trend here stays opaque for that reason.

## What it costs

Measured directly on a 320x240 panel: 2,913 B live / 3,069 B at its peak of
this document's own memory, plus 4,784 B used / 6,196 B at its high-water
mark of LVGL's shared pool. A faded line costs no more memory than an opaque one.

## Look at

A "Line opacity" title over a round dial with eleven ticks, each with a
soft shadow, an accent hand at 72 and a faint copy of it at 48; beside it a
card with three faint gridlines under a rising accent trend, and a green
feed line with moving dots below the card.
