# slider

A volume slider built from three boxes: the track takes the finger, a fill
and a thumb follow it.

## What this demonstrates

- **The finger writes the value on the panel.** `drag.x` on the track maps
  the finger's travel across it onto `vol`, 0 to 100, and writes it as the
  finger moves. Nothing is sent until the finger lifts: then `on.drag-end`
  reports the value, snapped to `step`, once.
- **The visuals are ordinary bindings of that key.** The fill is
  `vol * 1%` of the track's width, the thumb sits at `vol` with `at`, and
  the readout is a label bound to the number.
- **The track's padding is the thumb's margin.** The finger is read across
  the content box, so at 0 and 100 the thumb's centre sits on the rail's
  ends.
- **A press is a tap until the finger moves.** Below 2 mm of travel
  nothing changes, and a start across the track is left to the page's
  scroll: both are defaults, as is a grab area grown to 7 mm round a
  thinner track.
- **The thumb lights while it is dragged.** Its `states.dragging` body
  paints it accent until the finger lifts.

## What it costs

Measured directly: 2,695 B live / 4,573 B at its peak of this document's
own memory, plus 11,528 B used / 12,376 B at its own high-water mark of
LVGL's shared pool.

## Look at

"Volume" with 40 in accent, and a rail filled to 40% with a round thumb at
the end of the fill. Drag it on the page: the fill, the thumb and the
number follow the finger.
