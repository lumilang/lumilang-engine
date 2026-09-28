# ha_widgets_settings

A Home Assistant wall panel's settings on the panel itself: brightness,
dark mode, how long before it goes back to page 1, its name and address,
and a restart.

## What this demonstrates

- **Rows from the same parts.** The slider, the switch and the stepper are
  the ones the cards use, each writing its own key and reporting it.
- **Tap again to restart.** Two keys share a place: Restart, shown while
  `armed` is 0, sets it to 1 and reports nothing; Tap again, shown while it
  is 1, reports `restart` and sets it back.

## What it costs

Measured directly: 12,578 B live / 17,430 B at its peak of this document's own memory,
plus 22,288 B used / 23,488 B at its high-water mark of LVGL's shared pool.

## Look at

At 800x480: the brightness at 80 %, dark mode on, 120 s. Tap Restart and it
turns to Tap again.
