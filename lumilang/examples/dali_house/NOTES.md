# dali_house

The energy and heat-pump house painted after Dalí.

## What this demonstrates

A surreal plain under a low sun: the solar array stands on spindly stilts, the grid transformer on long legs, the battery on a brown plinth, and long shadows run to the right. The heat-pump view keeps the same land and house and swaps the devices.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 16,151 B live / 16,885 B at its peak of this document's own memory once parsed, plus 18,444 B used / 19,536 B at its high-water mark of LVGL's shared pool, for 47 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The stilted array above the roof, the water tower on the left, the red car in the garage with its wallbox lit. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
