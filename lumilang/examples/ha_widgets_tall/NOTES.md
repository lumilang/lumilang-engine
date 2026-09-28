# ha_widgets_tall

A Home Assistant wall panel's cards two rows high: a blind's open, stop and
close keys over its slat tilt, an awning's position over its tilt, and a
thermostat's setpoint over its modes.

## What this demonstrates

- **One slider, nested twice.** The slider is a helper the components
  share, taking its own key, range and verb. A cover card writes `<id>.v`
  for its position and `<id>.t` for its tilt, and reports `<id>.set` and
  `<id>.tilt`, from the same definition.
- **A head that opens a card.** The thermostat's name row carries a `nav`
  whose target is the instance's `card` parameter, and its keys keep their
  own taps. Only the row opens the card, so no key sits inside another
  target.
- **Rows under rows.** Each card is a column: the head, then each control
  group across the card's width.

## What it costs

Measured directly: 27,105 B live / 36,961 B at its peak of this document's
own memory, plus 38,200 B used / 39,232 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: the blind at 60 % with its tilt at 45 %, the thermostat at
21.5 °C with heat lit. Drag the blind's tilt and it snaps to fives; tap the
thermostat's name to open its card.
