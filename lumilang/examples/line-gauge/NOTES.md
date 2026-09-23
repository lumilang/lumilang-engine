# line-gauge

A tank-level gauge: a `bar` showing the level, a tick-mark scale under it
built from nine `line` nodes. `line`'s first shipped use (issue #333),
deliberately the composite case rather than a bare `{"t": "line", ...}`
fixture - bare-line coverage belongs in `lumilang/fixtures/`.

## What this demonstrates

- **`line` composed, not bare.** The scale is `components.py`'s
  `axis(9, tick_len="3mm", style="tick")` - a `row` of nine short vertical
  strokes, spaced evenly by `justify: between`. No node states a device
  pixel: each tick's `points` are percentages of its own box, and the
  row's own width is `"fill"` - the document says "nine ticks, spread
  evenly", the device decides where that lands.
- **A shape reached through a Python function, not a new schema key** -
  `axis()` runs before the document is validated or sent; the device only
  ever sees the flat node tree it returns.
- **The `line_color`/`line_w` style-class pair** (SPEC.md §5, UI-29) - the
  `tick` class states both; a tick with no class draws the renderer's
  default instead.

## Look at

    python3 generate.py            # (re)writes line-gauge.lumi.json
    python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
    sh ../render.sh line-gauge     # writes line-gauge.png

`line-gauge.png`: a "Tank level" title over a card holding a bar at 68%
and, under it, nine short evenly-spaced tick marks.
