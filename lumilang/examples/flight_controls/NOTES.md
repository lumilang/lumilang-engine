# flight_controls

A small flight display flown by the finger: an attitude indicator with sky
and ground, a pitch ladder and a roll scale, an airspeed tape, an altimeter
tape and a heading tape with its bug.

## What this demonstrates

- **The dial is the stick, and it springs back.** A press anywhere on the
  attitude indicator writes `roll` from the finger's x and `pitch` from its
  y, from touch-down (`drag.start: press`): left of centre banks left, below
  it pulls the nose up. Both parts carry `rest: 0` and an `ease`, and the
  drag's `release: spring` sweeps the aircraft back to level over 700 ms
  once the finger lifts. Nothing is sent: the stick is the panel's own.
- **The same keys, let go differently.** The Snap pad writes the same two
  keys relatively, its 20 mm of travel the whole range, with
  `release: restore`: the aircraft jumps back to the attitude the press
  found instead of sweeping there. Its dot shows the stick wherever either
  control moved it.
- **The attitude indicator is one `shapes` group.** Every point is in units
  of the box's shorter side, so the dial stays round in any box: pitch
  slides the horizon and the ladder, roll turns them with `rotate`, and four
  corner masks in the page colour make the round window. The binding has no
  `ease` of its own: the finger moves the dial, the spring animates it. No
  rung is `hidden`: a rung pitched past the dial sits under the masks, so a
  finger never rebuilds anything.
- **Dials that read the stick.** The speed and altitude tapes are ticks and
  labels placed from the server's arrays around the reading; their magenta
  trend bars read `pitch` too: nose up, the speed trend runs down and the
  altitude trend up.
- **A bug that stays.** A drag along the heading tape moves the magenta bug
  by the finger's own distance (`mode: relative`, a `travel` matching the
  tape's fixed 36 mm width) and keeps it: `release: keep`, with no `on`, so
  nothing is sent.
- **Round.** On a round panel the tapes, captions and readouts hide by
  `when`, leaving the dial, the heading tape and the pad.

## What it costs

Measured directly at 480x320: 34,231 B live / 36,163 B at its peak of this
document's own memory, plus 20,284 B used / 21,028 B at its high-water mark
of LVGL's shared pool; 54 nodes, 55 widgets. A step of the stick applies in
place and rebuilds nothing; with the frame that repaints it, about 4.5
million x86-64 instructions (9.0 million wasm32) for the dial alone, because
the whole dial turns. A roll step on the whole page costs about 0.9 million
to apply and 3.1 million to repaint (1.3 and 6.2 million wasm32). A frame
with nothing moving costs about 6,700.

## Look at

Held at 480x320: the horizon banked 25 degrees with the ground low on the
right, "P 8 R 25" and a bright "Stick" over it, the speed trend bar below
112 and the altitude one above 2450, the Snap dot right of and below centre,
and the bug at 30 with "BUG 300". Round: the dial alone above the heading
tape and the pad.
