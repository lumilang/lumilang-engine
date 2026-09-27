# ha_widgets

A Home Assistant wall panel's standard tile for the thirteen domains a tap
acts on: light, switch, scene, input_boolean, fan, climate, media player,
lock, vacuum, cover, script, button and input_button. The last tile opens the
second page, `ha_widgets_readings`, which holds the thirteen domains a tile
only reads.

## What this demonstrates

- **A widget library is a set of components.** Each widget family is
  defined once and used as a node per entity, with its name, icon and colour
  as parameters. This page uses two: `tile`, for what a tap switches, and
  `tile_run`, for a one-shot action that reports `run`.
- **A tap acts on the panel and tells the server.** A `tile`'s tap is
  `{"set": {"on": {"expr": "1 - on"}}, "emit": "toggle"}`. Inside the
  instance `kitchen` that writes `kitchen.on` and reports `kitchen.toggle`
  with the value written, so the tile goes dark in the frame the finger
  lifts, with no server. The server's next state wins.
- **A verb is scoped where the body writes it.** `movie`'s tap reports
  `movie.run` because `run` is written in `tile_run`'s body. A verb passed in
  as a parameter would arrive as the instance wrote it, unscoped, so each
  kind of tile names its own.
- **A colour is a parameter.** The circle's `checked` look takes its
  background from the `tone` parameter, a colour token, so one component
  lights `heat` for a light and `ok` for a locked door.
- **Two lines, one shown.** A document does not build a string on the
  panel, so a switch carries its on and its off line and `hidden` picks one
  from `on`.
- **A tile that opens a page.** The last tile's tap is a `nav`: the next
  page opens with no round trip.
- **A grid that counts.** `columns` is 2 on a compact panel, 3 on a regular
  one and 4 on a wide one, with 2 mm between the tiles.

## What it costs

Measured directly: 14,267 B live / 20,506 B at its peak of this document's
own memory, plus 45,728 B used / 47,488 B at its high-water mark of LVGL's
shared pool. A tile costs about 2.6 KB of the pool; 24 tiles on one page
reached 78 KB, which is why the catalogue is two pages.

## Look at

At 320x240, two columns: Kitchen lit orange at 64 %, Coffee maker dark and
Off. Tap Kitchen and its circle goes dark and its line reads Off; tap again
and it is back. The vacuum tile borrows the house glyph: the panel's icon
face has no vacuum.
