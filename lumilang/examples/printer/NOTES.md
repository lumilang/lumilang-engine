# printer

The panel of a 3D printer, 480 x 480, on the machine itself. `printer-de` is the same screen in German.

## What this demonstrates

- **A solid cut at a height.** The planter is 32 triangles. Each is a polygon whose upper corners slide along its edges
  with the layer number, so one key, `layer`, builds the part. The rim is a `repeat` inside `points`: one formula for the
  16 corners of whatever layer lies now. What is still to come is drawn as lines from the cut to the top.
- **One projection for everything.** The bed is seen straight from the front, 30 degrees from above, so a bed of
  220 x 220 mm is a plain rectangle and a millimetre is the same everywhere. The head's `x`, `y` and `zh` place it.
- **The thread is the wiring.** One line from the spool's winding to the head, 16 points of one formula. `thread` cuts it.
- **A view slides over the bed.** `view` picks it and `was` keeps the one before alive while it slides out, so two of the
  four are built at most. Time, spool, pause and stop never leave.
- **The nozzle under the finger.** In the height view the drag is relative and slower than the finger, so 0.01 mm can be
  hit; the beads keep their cross-section, so they go flat and wide as the gap closes.

## State

`run` 0 idle, 1 heating, 2 printing, 3 pausing after this layer, 4 paused, 5 finished. `alarm` 1 filament, 2 first layer,
3 heating, 4 loose part, 5 no connection, 6 take the part off. `rem` is in minutes at 100 % speed, `now` in minutes of the
day. `end0` to `end3` hold the layer at which a part was skipped, 999 while it is printed.

## What it costs

On a 64-bit host at 480 x 480: heap 122 KB with no view, 136 KB with two, 149 KB at most while building. A frame under a
finger takes 1.5 to 5.9 million instructions, a step of the head 3 to 4 million.

## Look at

The rim closes round the part at every layer, the thread meets the winding, and the beads touch without a gap at 0.20 mm.
