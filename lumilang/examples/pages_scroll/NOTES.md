# pages_scroll

The four pages of `pages` stacked in a column that scrolls freely.

## What this demonstrates

- **No key, no snap.** `"scroll": "y"` on the column and each page
  `height: 100%`: the view rests wherever the finger lets go, half of one page
  and half of the next if that is where it stopped. Each page carries its own
  dots.
- **Every page is built**, as in the carousel.

## What it costs

143 widgets; 40.4 KB live / 40.8 KB peak of the document's own memory, 38.3
KB used / 38.8 KB high-water of LVGL's pool; charged 76.8 KB. `pages` has the
comparison.

## Look at

Page 1 with a scrollbar on the right; the mixer starts below the fold.
