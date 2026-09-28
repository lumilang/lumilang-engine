# ha_widgets_alarm

A Home Assistant wall panel's alarm keypad: the mode to arm, the code as
dots, the digits, clear and enter.

## What this demonstrates

- **A number built on the panel.** Each digit's tap sets
  `code` to `len < 6 ? code * 10 + d : code` and `len` to one more, with no
  report: the code stays on the panel until enter.
- **Dots that cost one widget.** The six dots are a `repeat` inside a
  `shapes` group, each lit while `i < len`.
- **Sent once, then forgotten.** Enter sets `sent` from `code` and `target`
  from the chosen mode, clears `code` and `len`, and reports what it set:
  the server sees the code once, under `sent`, and the panel keeps nothing.
- **A keypad as a grid.** Twelve keys in a `row` of three `columns`.

## What it costs

Measured directly: 17,032 B live / 22,977 B at its peak of this document's own memory,
plus 29,208 B used / 30,248 B at its high-water mark of LVGL's shared pool.

## Look at

At 800x480: Home chosen, six dim dots, the keypad. Tap 4 and 2 and two dots
light; tap the check and they go dark.
