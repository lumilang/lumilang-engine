# scale-gauge

A `scale` node in `horizontal_bottom` mode - graduated ticks under a `bar`
fill - beside `plugin/plugins/clock-faces/greenglow.lumi.json`, the second
demonstration issue #363/UI-31 asks for: not a second clock skin, but the
primitive's other real shape. Where Greenglow is `round_inner`, ringed by
three `line.needle` hands sharing its box centre (UI-30), this is linear
with no hand at all.

## What this demonstrates

- `scale_mode: horizontal_bottom`: the same `lv_scale` widget as a graduated
  bar, not a dial - LVGL's `lv_scale_mode_t` covers both, and this is the
  half a clock face alone never exercises.
- `scale_ticks: 11, scale_major_every: 5`: eleven ticks at every ten units,
  major at every fifth (0, 50, 100) - the same closed tick-count/major-every
  pair the clock face uses for hour marks, applied to a 0-100 range instead
  of a 60-tick clock.
- **No hand at all, needing none of its own.** `scale` carries only its
  tick ring (UI-31); a hand is a separate `line.needle` node (UI-30) a
  document composes beside it when it wants one, the same primitive
  Greenglow's and Recede's hands both use now. A linear scale's own current
  value is a `bar` composed beside it instead, which is the honest
  composition this example is: two widgets, a fill and a graduation strip,
  reading as one gauge.
- `generate.py --check`'s own pipeline (bar-progress/'s convention): diff
  the committed document, then run it through `lumilangcheck.py` for real.
- A literal `value` on the `bar`, no `.state.json`: `render_harness` renders
  a document with no state at all (`render_document()` calls
  `lumilang_render(doc_json, NULL, &rep)`), matching bar-progress/'s own note.

## Cost

One `bar`, one `scale` (a flat 1 - `count_nodes()`'s scale term is no
longer variable, since `scale_needles` is gone), three `label`s, two `col`
containers - seven nodes. `lumilangcheck` reports the exact figure; well
inside `lumilang/BUDGET.md`'s per-document guidance.

## Look at

```
python3 generate.py            # (re)writes scale-gauge.lumi.json
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
sh ../render.sh scale-gauge   # writes scale-gauge.png
```

`scale-gauge.png`: a "Tank level" title over a card holding a bar at 68%,
a graduated tick strip underneath it, and a "68%" label - rendered at the
standard 320x240 @ 150dpi panel geometry in colour.
