# thermostat_glass

A thermostat that is one surface of warmth. Its height at the rim is the
room, its height in the middle is what you want. A finger lifts one away from
the other; while it heats, the sides rise to meet the hill. When the surface
lies level, the room is right, the second number has sunk in, and one drop
jumps.

## What this demonstrates

- **A form instead of a scale.** The surface is drawn from the black above
  it: a hill, a valley and a ring, each one `path` of curves stretched to the
  size it has just now. The same forms a few pixels lower, in cream, leave the
  line of light; its hills are a little narrower, so the line keeps its weight
  on a slope.
- **Movement from a few eased numbers.** `binding` eases the level, the rise
  and the calm; every form only reads them. Nothing is written twice and no
  frame is drawn while nothing changes.
- **An invitation.** Until somebody has touched it, the surface lifts once
  every five seconds as if a finger lay under it. While it heats, the hill
  beats at the same time, more softly.
- **Three compositions.** Round glass has the hill in the middle. Square sets
  the hill to the right and the room's figure to the left. Wide has room for
  the night: a valley with the moon in it, as far under the room as the night
  is set. A finger pulls it up or down as it pulls the hill; the night stays a
  degree under the day.
- **Off is a sign to tap.** A small sign lies at the foot of the hill. Off,
  the glass goes dark, the night's valley flattens, a button lies on the
  surface and the last wish waits faintly above it; a tap there, or anywhere,
  switches on again with that wish. A pull while it is off starts at the
  room's temperature.
- **Figures that roll.** `reading` is a window one figure high over strips of
  outlines (`path`), which carry into the next wheel as a counter does.

## State

| key | |
|---|---|
| `room`, `goal` | degrees Celsius; the surface shows 16 to 26 |
| `heating` | 1 while the heating runs: the glass turns coral |
| `on` | 0 when the thermostat is off; `goal` keeps the last wish |
| `wake` | where a pull while it is off starts: the server keeps it at `room` |
| `known` | 0 when the room's sensor does not answer: the line breaks into dashes |
| `night` | the night's temperature, set on wide glass; drawn at most a degree under `goal` |
| `new` | 1 until the first `climate.set`: the surface invites a finger |
| `held`, `lean` | the panel's own: a finger is down, and which way it pulls |

Letting go of the hill reports `climate.set` with `goal` in half degrees, and
of the valley `climate.set_night` with `night`. A tap on the sign reports
`climate.power` with `on`. The server keeps the night at least a degree under
the day: it answers a night pulled higher with `goal - 1`, and lowers the
night with a day set under it.

## Look at

The line of light has one weight from edge to edge; only the steepest hill
thins it a little. The digits stand exactly over the crest and the degree sign hangs
beside them. At 16 degrees the figure still clears the round edge.

The figures are outlines of Hanken Grotesk Medium, copyright The Hanken
Grotesk Project Authors, SIL Open Font License 1.1.

## What it costs

Measured in the renderer built for 64 bits, at one size each: the document
holds 30,232 B of heap after the build at 480x480 and at 466x466 round, and
33,194 B at 800x480. LVGL's pool holds 584 B after the build on the two smaller
panels and 736 B on the wide one. Under a finger the
surface and the wish are drawn again, the rest of the glass is not; at rest
nothing is drawn.
