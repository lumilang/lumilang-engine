# epaper-workshop

The print job in the garage workshop, for a 7.5-inch 1-bit e-paper at 800x480: the printer drawn with the part growing on its bed, the time left in large figures, and a column of the workshop's other states, each with its sign. Made-up data.

## What this demonstrates

- **The picture is the progress.** `layers` (0 to 44) shows that many layers of the bracket, a flange and then an upright, inside the outline of the finished part; the gantry and the head ride on the newest layer.
- **One hero, one column.** The time left is drawn in large figures from baked outlines; the door, the batteries, the freezer, the air and the tank are rows with a drawn sign each.
- **A finished job says so.** At 44 layers the figures give way to "Print finished" and the line below says what to do.
- **Still by design.** Nothing moves: on this glass a value snaps, and only the pixels that changed refresh.

## What it costs

33,172 bytes minified, 5,737 gzipped, 20 nodes. The LVGL pool peaks at 2,768 bytes on the host; heap on the panel not measured.

## Look at

Mid-print: the bracket's flange is done and its upright half up, "1:10" left in large figures and 64 % in the bar.
