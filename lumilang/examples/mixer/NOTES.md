# mixer

A mixing desk's channel: an EQ knob and a channel fader with an LED meter
beside it. Turn the knob to cut or boost by up to 12 dB; push the fader up
and the meter climbs into its yellow and red cells.

## What this demonstrates

- **A knob is a turned line.** `drag.angle` reads 300 degrees of travel,
  clockwise from `min-angle` 120 to `max-angle` 60, onto -12 to +12 dB, so
  0 dB lands at twelve o'clock where the notch is. The drag is `relative`:
  the value moves by the angle turned and never jumps to the finger. Its
  middle, `zone.ring.inner` 3.5 mm, holds the value, and a finger crossing
  it comes out the far side with no jump; `zone.pad` grabs 2 mm round it. The indicator is one
  `line` pointing straight up whose `rotate` is `gain * 12.5`: the scale,
  notch and cap never move.
- **A fader is a placed cap.** `drag.y` growing `to-top` maps the track
  onto -60 to +10 dB, and the cap's `at` y is the same mapping inverted.
  The track's padding is half the cap, so its centre reaches both ends.
- **Half-dB steps, reported as written.** Both drags snap to `step: 0.5`
  on release and report through `on.drag-end`: `eq.low` with 3.5, not a
  scaled integer. The readouts above each control are labels bound to the
  same keys, clear of the finger.
- **Pressed looks without a second node.** The knob's skirt and the fader's
  cap light their border through `states.dragging` while the finger holds
  them.
- **A server's value glides.** `ease` on the pointer's `rotate` and the
  cap's `at` sweeps a value the server sends; the finger's own value is
  never eased.
- **The meter is audio_mixer's.** `_meter.py` defines the `vu_meter`
  component both examples instance: ten 4 dB cells from -40 dB,
  seven green, two yellow, one red, fed the fader's reading as `db` plus
  noise stepping every 100 ms, so it moves with no server at all.
- **Ten cells, one widget.** The cells are the children of one `shapes`
  group, which computes the level once per frame as a named
  `binding` and repaints only the cells that changed. A cell is lit below
  the level and takes the `dim` class, a quarter opacity of its zone's
  colour, above it.

## Known gaps

- The fader's bottom mark reads -60, not −∞: the device's fonts carry
  neither the minus sign nor the infinity sign.
- A label bound to a key shows the number as it is, so a boost reads 3.5
  rather than +3.5.

## What it costs

Measured directly: 19,038 B live / 22,227 B at its peak of this document's
own memory, plus 23,336 B used / 25,088 B at its own high-water mark of
LVGL's shared pool. Drawn every 33 ms with the fader at 0 dB, the meter
costs 1.3% of a 160 MHz core, and 0.24% with it at the bottom, where nothing
moves: counted instructions on a desktop build at one per cycle, an estimate
rather than a timing.

## Look at

A dark knob with its line at 3.5 dB, turned 44 degrees clockwise from the
notch, and a fader at 0 dB with most of its green cells lit.
Push the fader to the top on the page and the meter reaches red; pull it to
the bottom and it goes dark.
