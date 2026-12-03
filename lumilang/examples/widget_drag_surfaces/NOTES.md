# widget_drag_surfaces

A slider, an arc and an X/Y pad written as plain nodes, the way they are for a panel: no boxes cut into steps, no
second document for a phone's home screen.

## What this demonstrates

- **A value surface is one node.** The slider and the arc set their key and report a change; the pad is a `box` whose
  `drag` has an `x` and a `y` part and reports where the finger lifted.
- **A screen that only gets taps lays the steps itself.** An Android home-screen widget gives the engine a press and
  never a drag, so the app puts a tap area every 3.5 mm along each track, both ends included, and each tap sets the
  value of its position. A slider 59 mm long has 17, an arc 30 mm across 19, a pad 15 mm square 5 x 5; the pad's
  last pixel reads 99 %, not 100.
- **A `step` wider than 3.5 mm sets the spacing,** so two areas never mean the same value; a relative drag, which a
  press alone does not move, gets none; a widget holds 64 areas in all, and where its surfaces want more each is spaced
  wider by the same factor, down to its two ends.

## What it costs

Not measured.

## Look at

A slider across the top at 60 %, below it an arc swept to 40 % and a square pad with a dot at its middle and "50 / 50"
under it.
