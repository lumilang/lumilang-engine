# ha_widgets_light

A Home Assistant wall panel's light cards: a lamp without colour as a
standing slider, and an LED strip's colour card with brightness, hue and
white, side by side on a wide panel and one under the other on a small one.

## What this demonstrates

- **A standing slider.** The desk lamp's slider is a `drag` on `y` growing
  `to_top`; its fill is a box `v * 1%` high placed on the floor with `at`.
- **A rainbow that costs one widget.** The hue track is a `shapes` group of
  ten boxes, each a hex colour, drawn by one widget behind the slider's
  thumb. The white track is a two-stop gradient from warm to cool.
- **Keys to other pages.** The colour card's top bar carries keys whose
  `nav` targets are the instance's `effects` and `lamps` parameters.
- **Two cards, one or two columns.** On a compact panel the pair turns from
  a row into a scrolling column through `when`.

## What it costs

Measured directly: 21,293 B live / 26,598 B at its peak of this document's
own memory, plus 26,632 B used / 28,848 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: the desk lamp's fill at 64 %, the strip's hue thumb on orange
and its white near the warm end. Drag the hue across and the thumb follows
the rainbow.
