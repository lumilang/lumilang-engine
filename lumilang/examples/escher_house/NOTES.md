# escher_house

The energy and heat-pump house painted after Escher.

## What this demonstrates

A print in greys: a wall of tessellated cubes behind the house, stairs that climb inside the rooms, the inverter an impossible triangle and the ground hatched like an engraving. Only the flows are in colour, yellow over the grey.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 35,324 B live / 35,468 B at its peak of this document's own memory once parsed, plus 23,812 B used / 25,176 B at its high-water mark of LVGL's shared pool, for 65 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The cube tessellation, the impossible triangle at the centre, yellow flows stepping around it. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
