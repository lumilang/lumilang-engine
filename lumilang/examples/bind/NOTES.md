# bind

A setpoint on one local key: a slider and an arc write `sp`, a bar and a
label read it.

## What this demonstrates

- **`bind` reads and writes one key on the panel.** The finger writes `sp` as
  it moves, and every reader follows in that frame.
- **A fractional step works.** `step: 0.5` lands a release in halves, and the
  label reads the value a release would land on.
- **`bind` stays on the panel.** Nothing is reported to the host.
