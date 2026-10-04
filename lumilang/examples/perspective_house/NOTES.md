# perspective_house

The energy and heat-pump house as a perspective drawing.

## What this demonstrates

A cut-away house in two-point perspective: the facade opened to show the rooms, flows as coloured pipes running through the floors, readings on cards with leader lines to their devices.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 93,421 B live / 93,565 B at its peak of this document's own memory once parsed, plus 28,896 B used / 30,160 B at its high-water mark of LVGL's shared pool, for 83 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The open side wall showing the rooms, the orange home flow along the floor, the cards on the right. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder.
