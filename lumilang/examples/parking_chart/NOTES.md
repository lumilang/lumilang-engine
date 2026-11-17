# parking_chart

A garage parking aid as a harbour pilot's chart: the bay is a dock, the car
a launch easing along a leading line to its fender, and the distance is
written in the margin.

## What this demonstrates

- **One state key drives the whole picture.** `d` is the distance to the stop
  line in centimetres: above 0 still to go, below 0 past the line. Above 100
  the screen says keep coming, from 100 down to 15 slow down, from 15 down to
  -15 stop, and below -15 back up. The state files beside the document hold
  one reading in each zone: 240 (`go`), 62 (`slow`), 4 (the default) and -28
  (`back`).
- **Everything that moves reads `d`.** The launch slides along the leading
  line, her wake shortens, the mooring lines hang slack and then pull taut
  to four bollards, and the fender squashes flat past the mark: lines and
  polygons whose points are expressions of `d`.
- **Print that stays put.** Coast, soundings, the compass rose and the dock
  are drawn in percent of one plate, so the sheet scales whole; smaller
  panels drop the soundings, then the rose and the title, by `when`.
- **A word per zone, drawn.** COME, SLOW, STOP and BACK are stroke polygons,
  thin pencil while there is room and a red rubber stamp, turned a few
  degrees, on the mark.
- **A page that throbs.** Past the line a `while` loop on the root flashes
  the table under the sheet in `danger`.
- **Paper keeps its colour.** The sheet is art in hex and looks the same in
  both themes; only the table under it follows the theme. The lamp on the
  paper is one square `fill-glow` box.
- **A figure that does not jump.** The centimetres are `fixed(abs(d), 0)`
  with a `reserve` of three digits, so the margin keeps its width.

## What it costs

Measured in the renderer built for 32 bits, on an 800x480 panel in the stop
state: 23,783 B of this document's own memory once parsed (24,388 B at its
peak while building), plus 15,372 B of LVGL's shared pool once drawn (17,848 B
at its high-water mark; 3,460 B of that is in use before any document loads).
It uses `fill-pattern` on the quay walls, the border and the hatched water and
a `shadow-*` in two places, so a panel whose firmware is built without
patterns, or without shadows, refuses the document. The picture is still
between readings until the car is past the line.

## Look at

A cream chart in a ruled border: sand-coloured land, pale water, a magenta
compass rose at the lower left, the launch lying in her berth with four
lines taut to four bollards and her bow on the fender, a large 4 and "cm" at
the top right, and STOP stamped in red across the lower right.
