# ha_widgets_readings

The second page of a Home Assistant wall panel's tile catalogue: the
thirteen domains a tile reads rather than switches, from a humidity sensor
to a camera. The last tile opens the double-width cards, `ha_widgets_sliders`.

## What this demonstrates

- **One component, eleven instances.** Every reading here is `tile_info`.
  Its state line reads `state` and its circle lights while `on`, and inside
  the instance `humid` those are `humid.state` and `humid.on`: eleven
  instances, eleven pairs of keys, one definition.
- **A frame that holds a picture's place.** The camera and floor-plan tiles
  are `tile_picture`: a bordered frame the size of the card with the glyph
  in it, where the snapshot will draw once the format has an image node.
- **The server's words, not the panel's.** "Sunny 18 °C", "Sets 20:41" and
  "4:32 left" arrive as text. The panel formats nothing, so a server that
  speaks another language changes no document.
- **A tap asks for more.** Every tile reports `<id>.more`, where the
  entity's card would open.

## What it costs

Measured directly: 12,312 B live / 16,691 B at its peak of this document's
own memory, plus 43,944 B used / 45,608 B at its high-water mark of LVGL's
shared pool, about the same as the first page's.

## Look at

At 800x480, four columns: Window lit red and Open, Weather and Sun lit
yellow, Anna and Alarm green. The camera and floor-plan tiles are empty
frames. Anna's tile borrows the house glyph and the floor plan the eye: the
panel's icon face has no person or picture.
