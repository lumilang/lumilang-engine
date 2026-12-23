# epaper-calendar

The month on the kitchen wall with the bin collections, for a 7.5-inch 1-bit e-paper at 800x480: today as a large figure, which bin goes out tonight drawn as a bin, and the month as a grid where each collection is a shape. Made-up data.

## What this demonstrates

- **Shapes instead of colours.** Rest is a black square, paper a ring, packaging a triangle, organic a leaf: each reads on one ink, and the legend repeats them.
- **A month from three arrays.** `days`, `names` and `wastes` hold the 42 cells of six weeks; one repeat draws the numbers and one the symbols, and `weeks` sets how tall the grid is.
- **The bin carries tonight's symbol.** `tonight` picks the plate on the bin's front; act on the board's key sets it to 0 and tells the server the bin is out.
- **Still by design.** Nothing moves: on this glass a value snaps, and only the pixels that changed refresh.

## What it costs

19,542 bytes minified, 4,005 gzipped, 62 nodes. The LVGL pool peaks at 2,816 bytes on the host; heap on the panel not measured.

## Look at

Wednesday the 23rd framed in the grid, the bin with a ring on its plate and "Paper out tonight" beside the large 23.
