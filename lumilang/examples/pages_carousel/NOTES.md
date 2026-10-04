# pages_carousel

The four pages of `pages` side by side in a row that scrolls sideways and
snaps one page at a time.

## What this demonstrates

- **A carousel is a scrolling row of full-width pages.** `"scroll": "x"` and
  `"scroll_snap": "child"` on the row, each page `width: 100%`: the page
  follows the finger and settles on the nearest page when it lifts.
- **The dots are in each page, not over the row.** A scroll position is not
  state, so nothing outside the row can know which page is showing; each page
  carries its own row of dots with its own lit, and they slide with it. They
  cannot be tapped to jump.
- **Every page is built.** All four pages are widgets from the start, so the
  switch is a scroll, and every update reaches every page.

## What it costs

143 widgets built; 40.4 KB live / 40.8 KB at its peak of this document's own
memory, plus 38.3 KB used / 38.8 KB at its high-water mark of LVGL's pool;
charged 76.8 KB. A page change is a scroll (0.07 M instructions before the
frame), but a value change anywhere rebuilds all four pages (36.4 M), because
page 1 cannot be patched, and the mixer's meter computes off screen. `pages`
has the comparison.

## Look at

Page 1 with the first of its dots lit and a scrollbar along the bottom; the
other pages are one swipe away, not in the frame. A slow swipe moves one
page; a quick flick can land two pages on.
