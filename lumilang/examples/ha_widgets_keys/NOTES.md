# ha_widgets_keys

A Home Assistant wall panel's double-width cards with keys beside the name:
steppers for a thermostat, a number and an input number, choosers for a
select and an input select, and rows of keys for a vacuum, a gate and a
timer.

## What this demonstrates

- **A step computed on the panel.** A stepper's `+` is
  `{"set": {"v": {"expr": "clamp(v + step, lo, hi)"}}, "emit": "set"}`:
  `lo`, `hi` and `step` are the instance's parameters, `v` its own key, so
  the thermostat steps by 0.5 °C and stops at 30.
- **A chooser over a list the server sent.** `ctl_select`'s keys step `sel`
  through four entries, wrapping at either end. The names are the state
  array `<id>.options`, one label per entry from a `repeat`, each shown
  while `sel` is its index.
- **One key-row component per domain.** A verb is scoped only where a
  component's body writes it, so the gate's keys (`open`, `stop`, `close`),
  the vacuum's and the timer's are three components generated from one
  description, each verb in its own body. A key with a second glyph, like
  play and pause, flips `on` as it reports.

## What it costs

Measured directly: 24,618 B live / 33,943 B at its peak of this document's
own memory, plus 57,800 B used / 59,824 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480, two columns: Living room at 21.5 °C between its keys, Washer on
Cotton. Tap `+` and the number reads 22; tap `>` and the washer shows
Synthetics. At 320x240 the chooser keeps its keys and its option, and the
entity's name gives way.
