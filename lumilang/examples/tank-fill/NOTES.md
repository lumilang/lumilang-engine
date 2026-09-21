# tank-fill

`components.tank()` (UI-43, issue #774) on its own: a closed polygon whose
top edge is computed from `{"expr":...}` points and ripples every frame off
`tick`, filled with `poc_fill`. Bare, not `espresso/`'s card, the same role
`line-gauge/` plays for a bar-over-axis composite - this is where to look to
see the primitive by itself.

## What this demonstrates

- **Two of UI-43's three re-evaluation triggers, in one call.** Every
  point's `x` is `{"expr": "i/(total-1)*100"}` - pure `i`/`total`, so
  `build_line_points()` evaluates it once and never stores it (the third
  trigger, "genuinely static," has no visible representative here because a
  static point cannot be told apart from a literal one by looking at the
  render - `panel/test/test_lumilang_action.py`'s host-tier tests are where
  that trigger's own classification is checked, not a rendered example).
  Every point's `y` reads both `tick` and the live `tank_l` state key in the
  same expression, so the whole line runs one continuous per-frame
  `lv_anim` (`line_pt_expr_run()`).
- **The fill is a real closed polygon, split for efficiency.** `poc_fill`
  on the wave line fills the flat region below the wave's own lowest point
  with one rect (`line_fill_liquid()`'s fast path) and the thin ripple band
  with a small per-scanline polygon fill - never the whole liquid height as
  one polygon per frame (issue #774's own explicit requirement).
- **`tank_l` still patches the ordinary way.** Nothing about `poc_fill` or
  an expression-valued point changes how a state key is bound - `tank_l` is
  read by name straight out of the state the same render already has,
  exactly as `bound()`/`lumiv_get_name()` already resolve any other binding.

## POC

`lumilang/CLAUDE.md`'s FMT-3: `tank()`, an expression-valued `points`
coordinate, and `poc_fill` have exactly one real caller each -
`espresso/`'s Water card and this document. A second, independently
motivated caller is what would remove the note.
