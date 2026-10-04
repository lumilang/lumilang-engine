# pages_drill

A list of the four pages as page 0; a tap drills into one, a key comes back.

## What this demonstrates

- **A drill-down is the overview as rows.** Each row sets `page`; the page's
  `< Pages` key sets it back to 0. Nothing is pushed anywhere, so this is one
  level: a deeper stack is one more key per level.
- **Rows scroll** when a list is longer than the panel.

## What it costs

As `pages_overview`: 15 widgets for the list, 21.0 KB live / 23.3 KB peak of
the document's own memory, 4.2 KB / 4.5 KB of LVGL's pool; opening a page is
a rebuild (8.8 M instructions). Charged 82.6 KB.

## Look at

Four rows, Controls, Mixer, Living room and Clock, each ending in `>`.
