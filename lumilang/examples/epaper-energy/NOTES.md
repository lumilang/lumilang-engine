# epaper-energy

The house's warmth and power, for a 7.5-inch 1-bit e-paper at 800x480: the house drawn in section with each room's temperature and humidity, the solar roof, the battery in the cellar and the heat pump outside, and the day's energy as totals and an hour-by-hour chart. Made-up data.

## What this demonstrates

- **A drawn scene that carries data.** Each room holds its own reading over a piece of furniture; the battery's bar grows with `battery`; tiles, earth and the solar cells are ink rules and hatching, never grey.
- **One form per series.** The house's use is filled bars, the roof's output a stepped outline over them, and the legend draws the same two forms. Hours not yet reached are 0 and draw nothing.
- **Fixed decimals.** `fixed(x, 1)` writes every temperature and total with one decimal, so 23.0 sits beside 22.5.
- **Still by design.** Nothing moves: on this glass a value snaps, and only the pixels that changed refresh.

## What it costs

26,268 bytes minified, 5,128 gzipped, 40 nodes. The LVGL pool peaks at 2,768 bytes on the host; heap on the panel not measured.

## Look at

A sunny June afternoon: the roof's outline peaks at noon above short bars of use, the battery is two thirds full and charging, and every room reads between 22.0 and 23.5 degrees.
