# ball_and_ring

A thermostat for round glass with no words on it. The black ball is the room,
the ring is what you want, and the lit pits between them are the way still to
go: red where the home warms, blue where it cools.

## What this demonstrates

- **One run of dots for both ways.** A dot's size is its distance to the ball
  and to the ring, both counted in the direction from one to the other. Its
  colour is a `class` picked by that direction, so nothing is written twice, and
  it changes only while the dot has no size: the ring crosses the ball without
  a flash of the wrong colour.
- **A signed ease.** `drop` runs from 0 to 1 after warming and from 0 to -1
  after cooling. Its size drives the closing wave, its sign the wave's colour,
  which so outlives the `heat` that started it.
- **A key that may be missing.** `cools` is read in one `binding` of its own.
  A server that never sends it leaves that binding 0 and the rest works.
- **Figures that roll.** `drum` is a window one figure high over strips of
  outlines (`path`), carried from wheel to wheel as an odometer's.

## State

| key | |
|---|---|
| `target`, `room` | degrees Celsius; the scale runs from 16 to 28 |
| `heat` | what the home does now: 1 warms, -1 cools, 0 neither: the ring closes on the ball |
| `cools` | 1 when the home can cool. It decides what a finger below the room's temperature is promised: blue dots, or small grey ones without it |
| `known` | 0 when the room's sensor does not answer: the ball rolls into the quarter without pits |
| `held` | the panel's own: 1 while a finger is on the ring |

Releasing the ring reports `target.set` in half degrees; the server answers
with `heat`. A home that only warms sends 1 and 0 and needs nothing else. In
Home Assistant, `heat` is a climate entity's `hvac_action` (`heating`,
`cooling`, else 0) and `cools` whether its `hvac_modes` hold a cooling one.
Keep `heat` for 1.8 seconds after the room arrives, and the wave runs out.

## Look at

Blue and red are mirrors of each other: the same dots, light behind the ball,
and wave.

## What it costs

At 466x466 the document holds 40,339 B of its own memory, measured in the
renderer built for 64 bits.
