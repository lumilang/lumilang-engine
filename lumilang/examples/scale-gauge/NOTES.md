# scale-gauge

A `scale` node in `horizontal_bottom` mode - graduated ticks under a `bar`
fill - beside `plugin/plugins/clock-faces/greenglow.lumi.json`, the second
demonstration issue #363/UI-31 asks for: not a second clock skin, but the
primitive's other real shape. Where Greenglow is `round_inner` with three
value-bound needles, this is linear with none at all.

## What this demonstrates

- `scale_mode: horizontal_bottom`: the same `lv_scale` widget as a graduated
  bar, not a dial - LVGL's `lv_scale_mode_t` covers both, and this is the
  half a clock face alone never exercises.
- `scale_ticks: 11, scale_major_every: 5`: eleven ticks at every ten units,
  major at every fifth (0, 50, 100) - the same closed tick-count/major-every
  pair the clock face uses for hour marks, applied to a 0-100 range instead
  of a 60-tick clock.
- **No needles.** `lv_scale_set_line_needle_value()` is a no-op on any mode
  but `round_inner`/`round_outer` - unconditionally, in LVGL's own source,
  not a LumiLang restriction (`lumilang/lumilangcheck.py`'s `check_scale()` warns if
  a document tries anyway). A linear scale's own current value is a `bar`
  composed beside it instead, which is the honest composition this example
  is: two widgets, a fill and a graduation strip, reading as one gauge.
- `generate.py --check`'s own pipeline (bar-progress/'s convention): diff
  the committed document, then run it through `lumilangcheck.py` for real.
- A literal `value` on the `bar`, no `.state.json`: `render_harness` renders
  a document with no state at all (`render_document()` calls
  `lumilang_render(doc_json, NULL, &rep)`), matching bar-progress/'s own note.

## Cost

One `bar`, one `scale` (zero needles - `scale_needles` is absent, so
`count_nodes()`'s UI-31 term adds nothing), three `label`s, two `col`
containers - seven nodes. `lumilangcheck` reports the exact figure; well
inside `lumilang/BUDGET.md`'s per-document guidance.

## Look at

```
python3 generate.py            # (re)writes scale-gauge.lumi.json
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
./render.sh                    # writes scale-gauge.png
```

`scale-gauge.png`: a "Tank level" title over a card holding a bar at 68%,
a graduated tick strip underneath it, and a "68%" label - rendered at the
standard 320x240 @ 150dpi panel geometry in colour.
