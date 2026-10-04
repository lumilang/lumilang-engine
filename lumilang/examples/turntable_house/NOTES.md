# turntable_house

The energy and heat-pump house as a turntable.

## What this demonstrates

The house on a turntable the finger turns: every corner is placed by an expression of a local `yaw` that a relative drag on the stage writes, faces are hidden by the sign of their normal against the view and shaded by its angle, so the panel itself turns the model with no round trip.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 227,908 B live / 227,932 B at its peak of this document's own memory once parsed, plus 23,256 B used / 24,448 B at its high-water mark of LVGL's shared pool, for 65 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The house three-quarter on its dark disc; drag sideways and it turns, the readings' leaders following their devices. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder.
