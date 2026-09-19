# line-gauge

A tank-level gauge: a `bar` showing the level, a tick-mark scale under it
built from nine `line` nodes. The worked example for issue #333 - `line`'s
first shipped use, and deliberately the composite case rather than a bare
`{"t": "line", ...}` fixture (the issue's own instruction: "never rendered
bare"). A bare-line fixture belongs in `lumilang/fixtures/` (parser/renderer
coverage); this directory is "here is the use case".

## What this demonstrates

- **`line` composed, not bare.** The scale is `lumilang/components.py`'s
  `axis(9, tick_len="3mm", style="tick")` - a `row` of nine `line` nodes,
  each a short vertical stroke, spaced evenly by `justify: between` across
  whatever width the device lays the row out at. No node here states a
  device pixel: each tick's `points` are percentages of its own box
  (SPEC.md, "a line's shape is the node's, its stroke is the class's"), and
  the row's own width is `"fill"` - the document says "nine ticks, spread
  evenly", the device decides where that lands.
- **A shape a document author reaches for through a Python function, not a
  new schema key.** `lumilang/components.py` exists now with one real
  component (design doc §2) rather than only a proposal - `axis()` is
  called here the way any generator script calls it, before the document is
  validated or sent; the device never sees the function, only the flat node
  tree it returned.
- **The `line_color`/`line_w` style-class pair** (`SPEC.md` §5, UI-29): the
  `tick` class in this document states both, and a tick with no class would
  draw the renderer's own default (`outline`, 2px) instead - `lumilangcheck`
  would report an unreferenced-key info line if `tick` named a key no line
  used, and does not here.
- The four-file example shape itself, same as `bar-progress/`: `generate.py`
  writes the committed `.lumi.json`, `../render.sh` renders it, this file
  explains it.

## Cost

One `bar`, one `label`, nine `line`s, two `col` containers and one `row` (the
axis) - fourteen nodes. Well inside `lumilang/BUDGET.md`'s per-document
figures; nothing here approaches a rule in that file worth citing. Each
line's own device cost falls through `node_bytes()`'s conservative default
(`panel/main/lumilang_budget.inc`) rather than a measured per-kind figure - see
the PR report for why that is the honest choice rather than a guessed
number.

## Look at

```
python3 generate.py            # (re)writes line-gauge.lumi.json
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
sh ../render.sh line-gauge    # writes line-gauge.png
```

`line-gauge.png`: a "Tank level" title over a card holding a bar at 68% and,
under it, nine short evenly-spaced tick marks - the scale the bar reads
against - rendered at the standard 320x240 @ 150dpi panel geometry
(`lumilang/manifest.example.json`'s own `panel` block) in colour.
