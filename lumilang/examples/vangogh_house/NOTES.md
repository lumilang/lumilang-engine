# vangogh_house

The energy and heat-pump house painted after Van Gogh.

## What this demonstrates

The Starry Night over the Yellow House: wind bands and a double swirl are lines in three blues, stars have halos, a cypress licks up into the sky and the wheat field is short strokes. A flow's line thickens with its power - thin under 2 kW, medium to 6 kW, thick above.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 27,562 B live / 28,174 B at its peak of this document's own memory once parsed, plus 19,476 B used / 20,768 B at its high-water mark of LVGL's shared pool, for 49 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The swirl over the house, a cypress on each edge, yellow flows from the solar tag to the inverter, home and car. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
