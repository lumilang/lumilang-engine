# ha_widgets_media

A Home Assistant wall panel's double-width cards for a media player's volume
and playback, a thermostat's modes, and the run key of a scene, a script, a
button and an input button.

## What this demonstrates

- **A key that sets and reports.** The mute key's tap flips `<id>.muted` and
  reports `<id>.mute` in one action, and two glyphs, each `hidden` by the
  other's condition, show which way it stands.
- **Checked by a comparison.** Each mode key is `checked` while
  `mode == k`, so one key is lit and a tap moves the light.
- **Written out, not repeated.** A `set` is read at the tap, where a
  `repeat`'s `i` is not bound, so the four mode keys are four nodes, each
  setting its own number. On a compact panel the fourth hides: three 7 mm
  keys are what half a card holds.

## What it costs

Measured directly: 19,938 B live / 28,568 B at its peak of this document's
own memory, plus 46,560 B used / 48,080 B at its high-water mark of LVGL's
shared pool.

## Look at

At 320x240, one column: the television at 35 % beside its speaker key, the
study with its heat key lit. Tap the snowflake and the light moves to it;
tap the speaker and it turns to a crossed one while the card goes dark.
