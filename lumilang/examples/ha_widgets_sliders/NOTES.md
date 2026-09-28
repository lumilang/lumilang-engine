# ha_widgets_sliders

A Home Assistant wall panel's double-width cards with a switch or a slider
beside the name: switches, input booleans, a light and a fan on and off, and
sliders for a light's brightness, a fan's speed, a garage door's position,
a blind's slat tilt and two numbers.

## What this demonstrates

- **A slider is a component with a range.** `ctl_slider` takes `lo`, `hi`,
  `step` and `unit`, so the same definition is 0-100 % in 25 % steps for a
  fan and 5-60 min for a wake-up light. A drag writes `<id>.v` on the panel
  as the finger moves; the card's line and the fill follow it, and
  `<id>.set` goes out once, on release, with the snapped value.
- **A fill's colour is a parameter.** The fill paints with the instance's
  `tone`, a colour token passed into its `style`.
- **The whole card is the switch's target.** `ctl_switch`'s tap flips `on`
  and its knob is placed by an eased `at`, so it slides rather than jumps.
- **Double-width cards, one column on a small panel.** The same grid takes
  one column on a compact panel and two on a regular or wide one.

## What it costs

Measured directly: 22,250 B live / 28,915 B at its peak of this document's
own memory, plus 57,592 B used / 58,624 B at its high-water mark of LVGL's
shared pool. A card here costs about 4.5 KB of the pool, against 2.6 KB for a
plain tile.

## Look at

At 800x480, two columns: Kitchen's fill at 64 % in orange, the fans' in
blue. Drag Kitchen's slider and its line reads the value under the finger;
tap Coffee maker and the knob slides across as the track lights.
