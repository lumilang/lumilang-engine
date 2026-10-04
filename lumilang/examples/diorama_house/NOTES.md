# diorama_house

The energy and heat-pump house as a clay diorama.

## What this demonstrates

The house modelled in metres and projected through a camera: cuboids, cylinders and spheres in clay colours on a floating island of grass and soil, each face lit by one sun, with shadows cast on the ground and walls. The heat-pump view keeps the island and swaps the devices.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 63,319 B live / 63,343 B at its peak of this document's own memory once parsed, plus 18,436 B used / 19,904 B at its high-water mark of LVGL's shared pool, for 48 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The island tilted toward the viewer, blue flow tubes along the path, the car at the garage. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder.
