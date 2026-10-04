# mondrian_house

The energy and heat-pump house painted after Mondrian.

## What this demonstrates

The house as a De Stijl grid: every device is a cell of flat red, yellow, blue or white between black bars, and the readings sit in white cells of their own. Cells are boxes placed by `at` on whole-percent rows and columns, chosen so a bar is the same width across and down. The battery's charge is blue rising from the foot of its cell, and the flows are dashed tracks along the bars.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 18,347 B live / 19,111 B at its peak of this document's own memory once parsed, plus 20,640 B used / 21,708 B at its high-water mark of LVGL's shared pool, for 55 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

Black bars on white, the exporting figure in the green header cell, dashed tracks running between Solar, Inverter, Battery, Home and the car. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
