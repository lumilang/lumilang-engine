# warhol_house

The energy and heat-pump house painted after Warhol.

## What this demonstrates

A screen print in four panels of flat, clashing colour - teal, violet, gold and blue - with the house and devices printed over them in pop colours and the readings on white cards with coloured bands.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 22,580 B live / 22,860 B at its peak of this document's own memory once parsed, plus 21,936 B used / 23,128 B at its high-water mark of LVGL's shared pool, for 59 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

Four colour bands behind the house, a tricolour solar strip on the roof, white arrows to the inverter, battery and car. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
