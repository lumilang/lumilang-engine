# picasso_house

The energy and heat-pump house painted after Picasso.

## What this demonstrates

The house broken into planes seen from several sides at once: a facade in angular polygons, an attic window drawn as a mask's eye, a lamp-eye sun. Every device has a quiet silhouette that stays put, and its vivid version is drawn over it only in its own view.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 16,830 B live / 16,854 B at its peak of this document's own memory once parsed, plus 18,300 B used / 19,140 B at its high-water mark of LVGL's shared pool, for 46 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

Brown and ochre planes, the angular solar roof, white arrows from the panels down to the inverter and out to the car. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder over the same house.
