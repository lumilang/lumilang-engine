# voxel_house

The energy and heat-pump house as voxels.

## What this demonstrates

Everything is blocks: the house, the trees, the island and the car are lit cuboids, flows are rows of small cubes, and the panel draws them back to front.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 67,279 B live / 67,971 B at its peak of this document's own memory once parsed, plus 23,396 B used / 24,864 B at its high-water mark of LVGL's shared pool, for 62 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The blocky island, cube trails for the flows, the blue car on the drive. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder.
