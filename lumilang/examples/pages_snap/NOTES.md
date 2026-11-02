# pages_snap

`pages_scroll` with `"scroll-snap": "child"`: a release settles on the
nearest page.

## What this demonstrates

- **Snap is one property.** The same column as `pages_scroll`; on release
  the page nearest the top aligns to it, so the view is always a whole page.
  A drag of less than half a page springs back.
- **Every page is built.**

## What it costs

The same as `pages_scroll`: 143 widgets, 40.4 KB live / 40.8 KB peak, 38.3 KB
/ 38.8 KB of LVGL's pool, charged 76.8 KB.

## Look at

Page 1 whole, with a scrollbar on the right.
