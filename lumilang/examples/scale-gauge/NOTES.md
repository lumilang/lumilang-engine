# scale-gauge

A `scale` node in `horizontal_bottom` mode - graduated ticks under a `bar`
fill, no needle. The `scale` kind's other real shape (issue #363, UI-31)
beside the shipped clock face, which is round and needle-bound.

## What this demonstrates

- `scale_mode: horizontal_bottom` - the same `lv_scale` widget as a
  graduated bar rather than a dial.
- `scale_ticks: 11, scale_major_every: 5` - eleven ticks at every ten
  units, major at every fifth (0, 50, 100).
- **No hand at all.** `scale` carries only its tick ring; a linear scale's
  current value is a `bar` composed beside it - LVGL's needle call is a
  no-op off the round modes, and `lumilangcheck` refuses a document that
  tries.
- A literal `value`, no `.state.json` - `render_harness` renders a
  document with no state at all.

## Look at

    python3 generate.py            # (re)writes scale-gauge.lumi.json
    python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
    sh ../render.sh scale-gauge    # writes scale-gauge.png

`scale-gauge.png`: a "Tank level" title over a card holding a bar at 68%,
a graduated tick strip underneath, and a "68%" label.
