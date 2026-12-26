# watch-launcher

A watch-style launcher: eight app buttons on a ring round the time, drawn
for a round panel.

## What this demonstrates

- **One template, eight buttons.** A single `repeat` node holds one button;
  `i` and `total` place each copy with `at` at
  `{"radius": 37, "angle": "{i*360/total + spin}"}`, upright, from the
  centre of a `fill` box.
- **Each copy says and does something different.** `repeat.binding` names
  two string arrays, `icons` and `verbs`; each button's `text` and its tap's
  `emit` read its own element, so the ninth app is one more array entry, not
  one more node.
- **Sizes are shares of the ring.** Button and radius are percentages of the
  box, so the ring keeps its shape on any round panel; the time sits at
  `at: [50, 50]` inside it.
- **The ring spins under a finger.** A relative `angle` drag with `gesture: circle` on the ring
  writes `spin`, which every button's angle adds; the ring turns with the
  finger and settles on one app per 45 degrees when it lifts. A tap on a
  button still opens it; a turn that starts on one does not. `max-angle`
  360 states the full turn a relative angle would otherwise read as 270
  degrees. The middle, round the clock, is a dead zone by default: a
  finger crossing it holds the ring and comes out with no jump.
- **The buttons are under the 7 mm touch floor, and say so.** Eight targets
  with 2 mm between them fit about 3.8 mm each on a 240x240 1.28" round
  panel and 4.4 mm on a 466x466 1.43" one. A `note` on the button states the
  trade: this is a demo of the ring, not a launcher to ship. Four buttons
  are what fit at full size. Each still takes a press a finger's width
  round it, and a press between two goes to the nearer.

## What it costs

Measured directly: 2,992 B live / 4,457 B at its peak of this document's
own memory, plus 17,864 B used / 19,208 B at its own high-water mark of
LVGL's shared pool.

## Look at

Eight round buttons evenly spaced on a ring, music at three o'clock and the
rest clockwise from it, every icon upright, the time in the middle, and
every button clear of the round edge.
