# pages_overview

A grid of the four pages as page 0: a tap opens one full screen, and a key on
the page comes back.

## What this demonstrates

- **Overview and focus are the local key again.** Page 0 is a grid of keys,
  each `{"set": {"page": 4}}`; every page has a `< Pages` key setting `page`
  back to 0. Only the grid or one page is ever built.
- **Each key is a whole cell**, far above a finger's 7 mm, so a picker works
  on a round or small panel where four dots would be tight.

## What it costs

The grid alone: 15 widgets, 21.0 KB live / 23.3 KB peak of the document's own
memory (all four pages are in the document), 4.3 KB used / 4.5 KB high-water
of LVGL's pool. Opening a page rebuilds the screen with it (8.8 M
instructions). Charged 82.8 KB, every page counted. `pages` has the
comparison.

## Look at

Four tiles, 1 Controls, 2 Mixer, 4 Living room, 5 Clock.
