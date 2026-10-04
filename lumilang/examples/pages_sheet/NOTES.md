# pages_sheet

The local-key pages with a layer: More raises a bottom sheet with what the
mixer page has no room for, every channel of the desk.

## What this demonstrates

- **A sheet is a layer shown by a key.** `layers` holds one sheet,
  `"hidden": {"$": "more", "eq": 0}`; More sets `more` to 1 and Close, inside
  the sheet, sets it to 0. The scrim under the sheet takes every press
  outside it, so the page beneath cannot be touched while the sheet is up.
- **The list builds only what is in view.** The twelve channels are an `each`
  over a state array: the rows on screen and one either side are widgets, the
  rest are not, and the rows are reused as it scrolls.
- **Close is a key, not a tap outside.** A tap outside the sheet cannot
  change a key on the panel, so it could only ask the server; the key keeps
  closing local.

## What it costs

Page 2 with the sheet down: 46 widgets, 25.1 KB live / 25.7 KB peak of the
document's own memory, 13.0 KB / 13.4 KB of LVGL's pool; with it up, 18.1
KB. A document with layers rebuilds on every value change (10.9 M
instructions against 0.39 M for `pages`). Charged 83.5 KB, close to the 86.9
KB the panel allows.

## Look at

Closed: the mixer with More beside the dots. Open: "Every channel" over the
dimmed mixer, six rows in view and a scrollbar.
