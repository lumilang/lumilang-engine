# lowpoly_house

The energy and heat-pump house as low poly.

## What this demonstrates

A flat-shaded low-poly model: every face's shade is quantised into classes from one sun, back faces culled, objects painted back to front, and flows are tubes routed in 3D and drawn as stacked strokes so they read round.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 88,041 B live / 88,065 B at its peak of this document's own memory once parsed, plus 26,956 B used / 28,424 B at its high-water mark of LVGL's shared pool, for 76 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The angular roof, the purple grid flow, round blue tubes into the battery. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder.
