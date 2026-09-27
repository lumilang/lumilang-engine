# mixer

A mixing desk's channel: an EQ knob and a channel fader with an LED meter
beside it. Turn the knob to cut or boost by up to 12 dB; push the fader up
and the meter climbs into its yellow and red cells.

## What this demonstrates

- **A knob is a turned line.** `drag.angle` reads 300 degrees of travel,
  clockwise from `min_angle` 120 to `max_angle` 60, onto -12 to +12 dB, so
  0 dB lands at twelve o'clock where the notch is. The indicator is one
  `line` pointing straight up whose `rotate` is `gain * 12.5`: the scale,
  notch and cap never move.
- **A fader is a placed cap.** `drag.y` growing `to_top` maps the track
  onto -60 to +10 dB, and the cap's `at` y is the same mapping inverted.
  The track's padding is half the cap, so its centre reaches both ends.
- **Half-dB steps, reported as written.** Both drags snap to `step: 0.5`
  on release and report through `on.drag_end`: `eq.low` with 3.5, not a
  scaled integer. The readouts above each control are labels bound to the
  same keys, clear of the finger.
- **Pressed looks without a second node.** The knob's skirt and the fader's
  cap light their border through `states.dragging` while the finger holds
  them.
- **A server's value glides.** `ease` on the pointer's `rotate` and the
  cap's `at` sweeps a value the server sends; the finger's own value is
  never eased.
- **The meter needs no server.** Its level is a `points` expression over
  `tick`: a kick every 500 ms decaying over it, plus `rand` stepping every
  125 ms and blended between steps, added to `fader` and floored to 3 dB
  cells. A line the page colour masks the lit cells above the level; every
  cell is then drawn again at a quarter opacity in its zone's colour, so
  the unlit ones still read green, yellow and red.

## Known gaps

- The fader's bottom mark reads -60, not −∞: the device's fonts carry
  neither the minus sign nor the infinity sign.
- A label bound to a key shows the number as it is, so a boost reads 3.5
  rather than +3.5.

## What it costs

Measured directly: 20,524 B live / 20,524 B at its peak of this document's
own memory, plus 35,992 B used / 37,744 B at its own high-water mark of
LVGL's shared pool. The meter redraws every frame: about 5% of a 160 MHz
CPU, estimated.

## Look at

A dark knob with its line at 3.5 dB, turned 44 degrees clockwise from the
notch, and a fader at 0 dB with its green cells lit into the first yellow
one.
Push the fader to the top on the page and the meter reaches red; pull it to
the bottom and it goes dark.
