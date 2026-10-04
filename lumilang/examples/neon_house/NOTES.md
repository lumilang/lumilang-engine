# neon_house

The energy and heat-pump house as a Japanese street in neon.

## What this demonstrates

A Japanese street at night: dark buildings behind, signs in kanji, a paper lantern, and every device and flow drawn as a neon tube - a dim wide glow under a bright core, in three weights for the power it carries.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 36,944 B live / 37,096 B at its peak of this document's own memory once parsed, plus 23,264 B used / 24,732 B at its high-water mark of LVGL's shared pool, for 63 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

Pink and cyan neon flows, the vertical sign in kanji, the glowing battery block. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
