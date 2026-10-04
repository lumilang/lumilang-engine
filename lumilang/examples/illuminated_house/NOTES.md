# illuminated_house

The energy and heat-pump house as an illuminated manuscript.

## What this demonstrates

A page of a book of hours: the tabs open with gilded initials, a vine border runs round the page, the sky is a starred blue field and the readings sit on parchment banderoles.

Two screens in one document: a tap on a tab sets a local `view` key, and every device, flow and reading of the other screen is hidden by it, so switching needs no round trip. Every house here reads the same keys; the car comes and goes with `ev_present`.

## What it costs

Measured in the energy view with the car charging, on a 480x320 panel: 48,317 B live / 48,317 B at its peak of this document's own memory once parsed, plus 29,620 B used / 30,768 B at its high-water mark of LVGL's shared pool, for 86 widgets. The style is the point; nothing was slimmed to fit a board.

## Look at

The gilded E and H on the tabs, the vine border, the starry blue sky over the house. The heat-pump tab swaps in the heat pump, the rooms and the hot-water cylinder.
