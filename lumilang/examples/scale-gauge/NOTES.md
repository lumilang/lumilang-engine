# scale-gauge

A `scale` node in its linear form: graduated ticks under a bar fill, no
needle.

## What this demonstrates

- **A `scale` can be a straight graduated strip, not just a round dial.**
  The same node kind that draws a clock face's ring of ticks also draws a
  horizontal one.
- **Tick count and major-tick spacing are both stated plainly** — eleven
  ticks total, a major mark at every fifth, giving readable marks at 0, 50
  and 100.
- **No hand at all.** A linear scale's current value is shown by a bar
  composed beside it, not by a needle — a needle only makes sense on a
  round scale.
- **A value can be a plain literal, with no state behind it at all** — not
  every document needs live data to be a useful example.

## What it costs

Measured directly: 2,111 B live / 3,593 B at its peak of this document's
own memory, plus 10,544 B used / 11,464 B at its own high-water mark of
LVGL's shared pool.

## Look at

A "Tank level" title over a card holding a bar at 68%, a graduated tick
strip underneath, and a "68%" label.
