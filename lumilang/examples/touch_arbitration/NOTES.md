# touch_arbitration

Which gesture a stroke belongs to, shown as it happens: tap over drag over scroll.

## What this demonstrates

- **Left, a touch register** on panel-local state alone, so it works with no
  server: taps counted by a `set` expression (`taps + 1`) with the last tap's
  name, each drag's value as the finger writes it, and each drag's `pressed`
  key (1 while the finger holds it). The scroll offset is not state a document
  can read; watch the scrollbar instead.
- **Right, a scroller** holding a vertical blind (`drag.y`, `to_top`) with a
  `stop` button inside it, a horizontal slider, a plain tap tile and Home
  Assistant's cover tile: a head row that taps and a 9 mm rail below it
  (`drag.x`), the `dimmer` component exactly as the integration sends it.
- **The rules.** A press that lifts within 2 mm is a tap, `stop` included, and
  the blind does not move. Past 2 mm along a drag's axis the drag owns the
  stroke until the finger lifts: wandering up or down afterwards never scrolls
  the page, and the tap under it never fires. A first move across a slider's
  axis goes to the page scroll and writes nothing.

## What it costs

49 nodes; 3.4 KB live / 4.6 KB peak of the document's own memory, 17.8 KB
used / 18.4 KB high-water of LVGL's pool at 320x240.

## Look at

The register on the left with zero taps; the blind at 40 % with `stop` on it,
the slider at 30 %, and the tap tile below them. HA's cover tile is below the fold.
