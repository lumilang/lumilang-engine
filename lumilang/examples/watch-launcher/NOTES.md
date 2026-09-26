# watch-launcher

A watch-style launcher: eight app buttons on a ring round the time, drawn
for a round panel.

## What this demonstrates

- **One template, eight buttons.** A single `repeat` node holds one button;
  `i` and `total` place each copy with `at` at
  `{"radius": 37, "angle": {"expr": "i*360/total"}}`, upright, from the
  centre of a `fill` box.
- **Each copy says and does something different.** `repeat.binding` names
  two string arrays, `icons` and `verbs`; each button's `text` and its tap's
  `emit` read its own element, so the ninth app is one more array entry, not
  one more node.
- **Sizes are shares of the ring.** Button and radius are percentages of the
  box, so the ring keeps its shape on any round panel; the time sits at
  `at: [50, 50]` inside it.
- **The buttons are under the 7 mm touch floor, and say so.** Eight targets
  with 2 mm between them fit about 3.8 mm each on a 240x240 1.28" round
  panel and 4.4 mm on a 466x466 1.43" one. A `note` on the button states the
  trade: this is a demo of the ring, not a launcher to ship. Four buttons
  are what fit at full size.

## What it costs

Measured directly: 3,104 B live / 3,886 B at its peak of this document's
own memory, plus 17,784 B used / 19,128 B at its own high-water mark of
LVGL's shared pool.

## Look at

Eight round buttons evenly spaced on a ring, music at three o'clock and the
rest clockwise from it, every icon upright, the time in the middle, and
every button clear of the round edge.
