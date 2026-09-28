# ha_widgets_header

A Home Assistant wall panel's page with its header bar: the screen's name,
a chip for each of the eight domains that live there (a device tracker, a
zone, a counter, an event, a date, a text, a water heater, a humidifier),
and the alert an automation puts over the page.

## What this demonstrates

- **Chips from two arrays.** One chip in a `repeat` of eight, its glyph and
  text from the arrays `glyphs` and `texts`, in a row that scrolls sideways
  when they do not fit.
- **A layer raised by a global key.** The alert is a layer whose `hidden`
  reads `alert.up`. The header's bell, inside its own instance, sets
  `/alert.up`, the global key, and the layer appears; its OK key sets
  `up` back to 0 inside the alert's instance.
- **The tiles are the first page's.** The grid under the bar reuses the
  tiles of `ha_widgets`.

## What it costs

Measured directly: 16,099 B live / 21,619 B at its peak of this document's own memory,
plus 32,072 B used / 33,152 B at its high-water mark of LVGL's shared pool.

## Look at

At 320x240: Hall and its chips over four tiles. Tap the bell and the alert
covers the page; tap OK and it goes.
