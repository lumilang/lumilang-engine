# number-entry

Three number fields a wall panel types on its own number pad (UI-107): a setpoint, a timer, an offset.

## What this demonstrates

- **A number is a field kind.** `kind: "number"` types on the number pad and reports a number, not text:
  `climate.setpoint` arrives as `21.5`, the same emit a slider makes.
- **The range shapes the pad.** `decimals: 1` gives the pad a point key and refuses a second place; a
  `min` below zero gives it a sign key; the timer, 0 to 240 in whole minutes, has neither.
- **Enter holds the range.** Outside `min`..`max` enter does nothing and the keyboard's top line shows the
  range in `danger`; the panel never sends a number the document did not allow.
- **A bound value is formatted.** The server's `21.5` shows with `decimals` places until someone types.

## What it costs

The same as a text field (`../text-entry/NOTES.md`): one widget per field, its text on the lumilang heap; the
range and places add 24 B a field.

## Look at

At 480x480: the heading, the setpoint `21.5`, the timer's hint and the offset `0`.
