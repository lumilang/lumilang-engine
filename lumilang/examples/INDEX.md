# lumilang/examples/ — worked examples

One directory per capability, each regenerable and re-rendered rather than
hand-typed once (issue #332, design doc §3 —
`research/lumilang-widget-expansion-design.md`). Every directory here holds
`generate.py` (writes the committed `.lumi.json`, and a `.state.json` if the
example is bound to state), `render.sh` (calls `lumilang/render_harness/` and
writes a `.png`), and `NOTES.md` (what it demonstrates, what it costs).

`python3 lumilang/examples/check_examples.py` runs every `generate.py --check`
in one command and refuses if this file's listing drifts from the
directories on disk. `lumilang/fixtures/` is the sibling role for parser and
renderer test coverage ("assert this parses"); this directory is "look at
this and see what it looks like".

- `bar-progress/` — a `bar` node in a card with a label, literal (unbound)
  value. The worked example for #332 itself: proves the `generate.py` /
  `--check` / `render.sh` / `NOTES.md` pipeline against a node kind that
  already ships, before the first new kind (`line`, #333) needs it to
  already work.
- `scale-gauge/` — a `scale` node in `horizontal_bottom` mode: graduated
  ticks under a `bar` fill, no needles (LVGL positions those on a round
  scale only). The second demonstration of the `scale` node kind (#363,
  UI-31) - the shipped clock face
  (`plugin/plugins/clock-faces/greenglow.lumi.json`) is the first, round
  and needle-bound; this one is linear and needle-free, the primitive's
  other real shape.
- `line-gauge/` — a tank-level gauge: a `bar` and, under it, a tick-mark
  scale built from nine `line` nodes through `lumilang/components.py`'s
  `axis()`. `line`'s first shipped use (#333), and deliberately the
  composite case rather than a bare `line` fixture.
- `clock-face/` — a classical dial: twelve `line` ticks (`components.py`'s
  `dial()`) and one hand (`hand()`) that nudges the nearby marks inward as
  it sweeps past them (UI-32). The tick ring's `ticks` shape (independent
  radial segments, not a connected polyline) and the shared-anchor,
  proximity-nudge mechanism both worked out for issue #363's clock face.
- `flow-arrow/` — a labelled directional flow ("Solar" -> "Battery") built
  from one `line` node stating `points` and `cap.end` (UI-35): a real
  filled arrowhead, not a literal `->` in a label's text - the honesty gap
  the 2026-09-17 RV-power dashboard POC hit.
