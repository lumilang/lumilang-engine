# lichtenstein_house

The energy and heat-pump house painted after Lichtenstein.

## What this demonstrates

A comic panel: flat primaries with black outlines, readings in speech bubbles, a ZAP! over the solar panels, and a sky of Ben-Day dots. The dots are a few hundred small boxes in shapes groups.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 42,917 B live / 43,733 B at its peak of this document's own memory once parsed, plus 18,196 B used / 19,244 B at its high-water mark of LVGL's shared pool, for 46 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

A dotted blue sky, a red roof, yellow-on-black arrows, the car in a garage panel on the left. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
