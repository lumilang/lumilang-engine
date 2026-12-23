# parking_tennis

A garage parking aid as the tennis ball on a string: a small petrol-blue car
rolls into a lamplit brick garage, seen from the side, until its windscreen
meets the ball, and a sign on a ceiling rod turns to say what to do. A finger
can push the car, too far as well.

## What this demonstrates

- **One state key drives the whole picture.** `d` is the distance to the stop
  line in centimetres: above 0 still to go, below 0 past the line. Above 100
  the sign points on and gives metres, from 100 down to 15 it counts
  centimetres, from 15 down to -15 stop, and below -15 back out. The state
  files beside the document hold one reading in each zone: 240 (`go`), 62
  (`slow`), 4 (the default) and -28 (`back`).
- **Steady between readings.** A sensor sends one reading after another. An
  `ease-out` roll starts again from each at speed, so ten readings a second
  look like one drive; `ease-in-out` stands still at each and lags by seconds.
- **True to scale.** 1.5 px is one centimetre everywhere, so the wheels turn
  by the distance rolled and the finger moves the car exactly as far as itself:
  the drag is `relative`, its range as wide as the stage.
- **Weight from differences.** The body pitches by the gaps between copies of
  `d` that ease at different speeds: nose up as it sets off, nose down as it
  stops, level while it rolls evenly.
- **A ball that hangs.** While the glass touches it, `asin` holds the ball on
  the windscreen; hit or let go, a sine swings it, as wide as the car was
  fast. Every part of the ball turns about the hook, its own box's middle.
- **Things remember.** The boxes go with the bumper at once and come home by
  themselves: the larger of the live push and an eased copy of it.
- **Eases under a finger.** A finger's write lands at once, past any `ease`,
  except in a `shapes` group that reads `g.uptime`. The groups here do, so the
  ball swings and the sign turns while the finger holds the car.
- **The light is the state.** One bulb: its light widens as the car settles on
  the mark, the highlight on roof and bonnet stays under it as the car passes,
  and every shadow falls away from it. It fails for a moment when the reading
  is lost or found, so the car leaves in the dark, and the sign turns blank
  until it asks. An eased `at` has no value for a missing key, so a car that is
  found again starts at the ball and rolls back to its place as the light returns.
- **A sign with a shape per zone.** Blue disc, amber diamond, red octagon,
  red-rimmed board, grey disc with a question mark for no reading: no zone
  leans on colour or language alone.
- **One shape.** The stage is composed for a panel of 800x480 and offered
  there only.

## What it costs

All 16 eased values a document may hold. The room behind the car is one
`cache`d box; nothing is repainted at rest, and a frame in which the car rolls
redraws the car and what it uncovers, about a third of the panel.

## Look at

The petrol-blue car with its round tail, its windscreen against a yellow-green
tennis ball on a slightly slanted string, a racket on the back seat, the brick
wall lit warm round a bare bulb, a red glow behind the car at the open door,
and a red octagon reading STOP at the top right above two cardboard boxes and
a paint tin.
