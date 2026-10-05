# instrument_ais

A chart-plotter view around the own boat: range rings, a coastline, every
AIS target a triangle turned to its course with a six-minute speed vector,
coloured by kind, and the selected target's speed, course and closest point
of approach beside the chart. The `zoom` state halves the range; `north`
turns the chart north-up.

## What this demonstrates

- **One group draws the chart.** Sea, coast, rings, compass marks, the
  north marker, the heading line, twelve vector lines, twelve vessels and
  the own boat are one `shapes` widget.
- **Targets are arrays.** Bearing and range from the boat, course, speed and
  kind, one slot each; a negative range is an empty slot. A triangle's
  corners and its vector's tip are computed from those five values and the
  range on the panel.
- **One key zooms, one key turns.** `range` rescales every target, vector
  and the coastline; `up` (the heading, or 0) turns the whole chart between
  head-up and north-up.
- **The selection is an outline.** `sel` names a slot; that vessel's
  triangle picks an outlined class.
- **Round in any box.** Points are in units of the box's shorter side, so
  the rings stay circles on every panel.

## What it costs

32.9 KB of memory live, 35.4 KB at its peak, plus 8.7 KB of LVGL's pool
(9.5 KB high-water). It draws nothing between updates. A zoom is about
2.0 million instructions to apply and 4.7 million to draw at 480x320
(6.8 million at 800x480); turning the chart is 3.1 million to apply.

## Look at

A dark blue chart with a brown coast on the left, three rings, the yellow
own boat in the middle with its heading line straight up, nine coloured
triangles with white vectors, the one to the north outlined, and
"CPA 0.2 NM in 4 min" in red beside the chart.
