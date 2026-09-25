# line-gauge

A tank-level gauge: a bar showing the level, and a tick-mark scale under
it built from a row of plain `line` nodes.

## What this demonstrates

- **A `line` node composed into a bigger shape, not used bare.** The scale
  is a row of short vertical strokes, evenly spaced — no node states a
  device pixel: each tick's own points are percentages of its own box, and
  the row's width fills its parent, so the document says "nine ticks,
  spread evenly" and the device decides where that lands.
- **A repeated shape built through a helper function, not a new schema
  concept.** The tick row is ordinary LumiLang nodes generated before the
  document is sent — the device only ever sees the flat result.
- **A style class carries both a line's colour and its stroke width** as a
  pair, so every tick in the row draws identically without repeating
  either property nine times.

## What it costs

Measured directly: 7,989 B live / 9,616 B at its peak of this
document's own memory, plus 13,832 B used / 14,776 B at its own
high-water mark of LVGL's shared pool.

## Look at

A "Tank level" title over a card holding a bar at 68% and, under it, nine
short, evenly-spaced tick marks.
