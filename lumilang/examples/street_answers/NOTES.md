# street_answers

A lamp over a table by the window. Pull it up and its light reaches further; across the street, window after window does as
you do. Pull too fast and the blinds fall from house to house, then the street looks out again. A tap switches the lamp.

## What this demonstrates

- **Light that is worked out.** `level` places every edge: the pool on the table is an ellipse, the light on the wall the cone's
  cut, the cup's shadow the length the lamp gives it. The bright middle ends where level x height / distance cubed passes one
  value, and the half shade widens with the way the light has come, narrow over the lamp, broad behind the chair.
- **Material that only a light shows.** Planks, panelling and roof tiles are ink on ink. Nothing is drawn in the dark; the
  light uncovers it.
- **Neighbours with habits.** One group reads `g.uptime`, so its named values keep their own `ease` while a finger drags. They
  make the street: one follows in 380 ms, one takes 1700 ms, one starts only when you stop, and one, worked out from the first
  two, goes too far and comes back. Each window reads one and has a level at which it joins.
- **A joke made of two numbers.** `before` follows `level` in 1300 ms. When your hand is 40 ahead of it, `nerves` rises: the
  windows light up, then each dark blind falls at its own share of it, near house first, and opens again, near house last. A
  line of lamplight stays under each.
- **A tap and a pull on one lamp.** A node with `on.tap` lies inside the node with the `drag`. A press that stays within 2 mm is
  the tap; past it the drag takes over from where the finger landed, so the lamp then catches up those 2 mm in one frame.
- **Small repaints.** Each part of the wall has its own frame, so a pull never repaints the street; the windows are listed one
  house after the other, because a group repaints in four areas at most.

## The values

| key | meaning |
|---|---|
| `level` | the lamp, 0 to 100; `lamp.level` reports it during and after a pull and at a tap |
| `before` | the level a tap brings back; a tap reports it with `lamp.level` too |
| `globe` | the ball on the sill, 0 or 1; `globe.set` reports a tap |
| `online` | 0: the lamp has lost its colour and takes no touch, and `note` says why on a tag that hangs on the cord, two lines of about 14 letters |
| `nod` | 1 for a second, once: a fingertip lifts the lamp a little, light and street go with it |
| `held` | the screen's own; a server sends 0 |

## What it costs

Measured on an x86-64 host, 64-bit pointers, 40-line bands, the harness's own copy of the picture left out.

| | 800x480 | 480x480 |
|---|---|---|
| document | 94,228 B | 76,265 B |
| heap after the build | 90,391 B | 73,564 B |
| instructions a frame, slow pull 3 to 100, median of 78 | 4,502,525 | 3,690,773 |
| the worst of those 78 | 6,572,636 | 7,494,710 |

It keeps no `cache` surface, so it needs no picture memory of its own. Not measured on a board.

## Look at

The edge of the lamp's light is one curve from the table over the wall to the chair. At 0 only one window opposite is warm.
Where a picture shows an outline round a shape, a gradient or a highlight, something is wrong.
