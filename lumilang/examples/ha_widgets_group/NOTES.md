# ha_widgets_group

A light group's lamps: one card per lamp with its power, its brightness and,
behind an ellipsis key, its hue.

## What this demonstrates

- **One component per lamp.** `lamp` is used four times, so `left.v`,
  `right.v`, `hall.v` and `stairs.v` are four brightnesses and a drag on one
  reports `left.set` alone.
- **A row the panel reveals.** The ellipsis key flips `more` with a `set`
  and no report; the hue row is `hidden` while `more` is 0.

## What it costs

Measured directly: 25,171 B live / 31,315 B at its peak of this document's
own memory, plus 40,512 B used / 41,512 B at its high-water mark of LVGL's
shared pool.

## Look at

At 320x240: Left at 70 % with its hue row open, Right at 40 % below it. Tap
Right's ellipsis and its hue row opens; drag its brightness and only its
line follows.
