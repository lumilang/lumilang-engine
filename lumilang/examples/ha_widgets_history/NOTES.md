# ha_widgets_history

A Home Assistant wall panel's history view: a sensor's day as sixteen bars,
the reading under a finger, and an on/off timeline under them.

## What this demonstrates

- **Sixteen bars, one widget.** The bars are a `repeat` inside a `shapes`
  group, each sized and placed by expressions over the numeric array
  `values`; none of them costs a widget of its own.
- **A finger picks a reading.** A `drag` on `x` writes `hour`, 0 to 15. The
  cursor's `at` follows it, the bar under it takes the `now` class, and of
  sixteen labels from the array `readings` the one whose `i` is `hour`
  shows.
- **A timeline from widths.** Six boxes whose widths are the array `runs`
  in percent, each lit while its entry of `run_on` is 1.

## What it costs

Measured directly: 11,493 B live / 12,568 B at its peak of this document's
own memory, plus 16,816 B used / 17,960 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: the ninth bar lit and the readout above it. Drag across the
chart and the cursor and the readout follow the finger.
