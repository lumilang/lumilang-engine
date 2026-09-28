# ha_widgets_readings

The second page of a Home Assistant wall panel's tile catalogue: the
thirteen domains a tile reads rather than switches, from a humidity sensor
to a camera. The last tile opens the double-width cards, `ha_widgets_sliders`.

## What this demonstrates

- **One component, eleven instances.** Every reading here is `tile_info`.
  Its state line reads `state` and its circle lights while `on`, and inside
  the instance `humid` those are `humid.state` and `humid.on`: eleven
  instances, eleven pairs of keys, one definition.
- **Pictures under a name.** The camera and floor-plan tiles are
  `tile_picture`: an `image` bound to `<id>.picture`, cropped to the card,
  with the name over it. The server fills the key with its link; this
  gallery with small inline samples.
- **The server's words, not the panel's.** "Sunny 18 °C", "Sets 20:41" and
  "4:32 left" arrive as text. The panel formats nothing, so a server that
  speaks another language changes no document.
- **A tap asks for more.** Every tile reports `<id>.more`, where the
  entity's card would open.

## What it costs

Measured directly: 27,170 B live / 34,145 B at its peak of this document's
own memory, plus 44,824 B used / 45,832 B at its high-water mark of LVGL's
shared pool, about the same as the first page's.

## Look at

At 800x480, four columns: Window lit red and Open, Weather and Sun lit
yellow, Anna and Alarm green; the porch and the floor plan as pictures.
Every icon is Home Assistant's default for its domain: `mdi:account` for
Anna, `mdi:ray-vertex` for a number.
