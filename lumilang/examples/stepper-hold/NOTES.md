# stepper-hold

A heating setpoint stepped by two big keys (UI-108).

## What this demonstrates

- **A tap steps, a hold runs.** Each key has the same `set` on `on.tap` and `on.repeat`: a tap moves the
  setpoint half a degree, a hold past the long press moves it every 200 ms (600 ms on e-paper), at most 50
  steps a hold. Letting go after a run is not one more tap.
- **The rate is the device's.** A document cannot ask for a faster run, so a held key cannot flood the
  server; here the steps are local `set`s and only the Set key reports.
- **Clamped in the expression.** `clamp(t + 0.5, 5, 30)` keeps the run inside the range at either end.

## What it costs

Nothing per frame while idle; a step is one local write and the label's patch. The run's gate is 8 B of
static RAM for the whole panel.

## Look at

At 480x480: the heading, `-` and `+` keys 16 mm square either side of `21`, the hint and the Set key.
