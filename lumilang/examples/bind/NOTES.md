# bind

A setpoint on one local key: a slider, an arc slider and a knob write `sp`,
a bar and a label read it.

## What this demonstrates

- **`bind` reads and writes one key on the panel.** The finger writes `sp` as
  it moves, and every reader follows in that frame.
- **A fractional step works.** `step: 0.5` lands a release in halves, and the
  label reads the value a release would land on.
- **An arc slider and a knob.** The large arc has a point, which follows the
  finger round the arc. The small one has none and says `gesture: vertical`: it
  is dragged up and down, 40 mm for its whole range.
- **`bind` stays on the panel.** Nothing is reported to the host.
