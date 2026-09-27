# ha_widgets_climate

A Home Assistant wall panel's thermostat card, as a tap on the thermostat's
card opens it: a back key and the name, power in the top bar, the setpoint
between round keys, the modes, and the fan and swing settings.

## What this demonstrates

- **A card is a component too.** The whole page is one instance, `living`,
  so its keys are `living.v`, `living.mode`, `living.fan` and `living.on`
  and a second thermostat would be a second instance.
- **Back is a parameter.** The back key's `nav` target is the instance's
  `back`: the card returns to whichever page opened it.
- **Segmented rows.** Fan and swing are keys each `checked` while their key
  holds its number, and a tap writes that number and reports it.
- **Wide first.** The card is drawn for the 7" panel first; on 320x240 it
  scrolls.

## What it costs

Measured directly: 12,158 B live / 17,572 B at its peak of this document's
own memory, plus 27,256 B used / 29,336 B at its high-water mark of LVGL's
shared pool.

## Look at

At 800x480: 21.5 °C large between minus and plus, heat lit among the modes,
Auto and Off selected. Tap High and it lights; tap power and it goes dark.
