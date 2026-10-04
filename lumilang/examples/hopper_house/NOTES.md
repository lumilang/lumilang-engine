# hopper_house

The energy and heat-pump house painted after Hopper.

## What this demonstrates

A late-afternoon street: low sun and long shadows, a figure at a lit upstairs window, a water tower and railway in the background, everything in muted greens, ochres and brick.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 23,974 B live / 24,666 B at its peak of this document's own memory once parsed, plus 23,012 B used / 24,480 B at its high-water mark of LVGL's shared pool, for 63 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The figure at the window, the water tower over the garage, the rails across the foot of the screen. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
