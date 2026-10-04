# castle_house

The energy and heat-pump house as a castle.

## What this demonstrates

The house as a castle courtyard on an isometric island: the home is the keep, the battery a tower, the car a cart, readings on parchment labels.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 58,561 B live / 58,669 B at its peak of this document's own memory once parsed, plus 29,080 B used / 30,240 B at its high-water mark of LVGL's shared pool, for 82 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The keep with its solar roof, the round tower holding the battery, the cart by the garage. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder.
