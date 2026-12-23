# epaper-shopping

The household's shopping list by the kitchen door, for a 4.2-inch 1-bit e-paper at 400x300: up to ten things in two columns, each with a box, crossed off with a ruler stroke once bought. Made-up data.

## What this demonstrates

- **Every line is a stop.** The board's step key walks the lines, act ticks one off: it sets `doneN` at once and tells the server.
- **A stroke as long as the word.** The body face is monospaced, 10 px a character, so `lenN` (the name's length, sent with it) sizes the stroke.
- **Drawn, not picked.** The bag with its apple and loaf is a handful of paths in ink and paper.
- **Still by design.** Nothing moves: on this glass a value snaps, and only the pixels that changed refresh.

## What it costs

12,877 bytes minified, 1,976 gzipped, 26 nodes. The LVGL pool peaks at 2,840 bytes on the host; heap on the panel not measured.

## Look at

Seven things to get, three crossed off with a stroke the length of each name, and the bag by the title.
