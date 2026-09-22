# tank-fill

`components.tank()` (UI-43, issue #774) on its own: a closed polygon - two
literal bottom corners plus one `each`-generated wave along the top -
ripples every frame off `tick`, filled via `fill_color` (decoupled from the
stroke's `line_color`) with the fixed `water` domain token. Bare, not
`espresso/`'s card, the same role
`line-gauge/` plays for a bar-over-axis composite - this is where to look to
see the primitive by itself.

## What this demonstrates

- **Mixed literal and generated points, closing into a real polygon.**
  `points` is `[[0, 100], {"each": {...}}, [100, 100]]` - the two authored
  corners are ordinary literals, the wave is one `each` block. No corner
  injection in the renderer: the tank shape comes entirely from the points
  this document wrote, closed last-to-first.
- **One compiled expression per axis, not one per point.** `each.x`/
  `each.y` each compile once and run `count` times with `i`/`total` bound
  per point - UI-43's original per-point compile produced up to 2xN
  byte-identical `lumiexpr_t` for this exact wave; this is at most 2.
  `x` is pure `i`/`total` (case 3, genuinely static - evaluated once and
  never stored, the trigger that has no visible representative in the
  render itself, same as before); `y` reads both `tick` and the live
  `tank_l` state key in the same expression, so the whole line runs one
  continuous per-frame `lv_anim` (`line_pt_expr_run()`).
- **`y`'s own box-relative meaning is one bare `vh`, factored across the
  whole formula**: `vh*(100 - level - wave)`, not three separate `Nvh`
  suffixes on the level/100/amplitude terms - algebraically identical
  (`vh` is a per-evaluation constant) but 6 compiled nodes cheaper, and
  the 24-node cap (`LUMIEXPR_MAX_INSTR`) does not have that much room to
  spare on this formula. No bare-number-means-percent reliance either
  way: every number inside the parens stays plain dimensionless
  arithmetic, and the result is box-relative only because of the explicit
  `vh` out front.
- **Fill and stroke are genuinely decoupled.** The `wave` style sets
  `water` for both meniscus and body. They remain separate properties: a
  later water-highlight token can change one without changing the other.
- **`tank_l` still patches the ordinary way.** Nothing about `fill_color`,
  `each`, or an expression-valued point changes how a state key is bound -
  `tank_l` is read by name straight out of the state the same render
  already has, exactly as `bound()`/`lumiv_get_name()` already resolve any
  other binding.

## POC

`lumilang/CLAUDE.md`'s FMT-3: `tank()`, `each` on `points`, `fill_color` and
the box-aware unit suffixes have exactly one real caller each - `espresso/`'s
Water card and this document. A second, independently motivated caller is
what would remove the note.
