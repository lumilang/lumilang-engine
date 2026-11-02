# music-player

**Not the house style — an unconstrained design, paired with an honest
capability audit.** The brief was to start fresh and design it without
constraints at all, with no colours or design rules. Two explicit
deliverables followed: the best original design LumiLang's current
capabilities can build with every effects-policy restraint other
examples are held to switched off, and an honest, itemized account of
what a card this ambitious runs into that can't be built today, and
why. That gap list is below, before the usual sections — it is the real
point of this example.

## Gap list — capability by capability

- **A real photographic album-art image.** Cannot be built on-device at
  all. Checked `lumilang.schema.json`/`lumilang/engine/lumilang_build.inc`/
  `lumilang_internal.h` directly: there is no image or bitmap node kind
  anywhere. The one place LumiLang *can* show a real photo is
  `render_harness`'s own preview tool — its own source header says so
  explicitly: "LumiLang's schema has no image node type today... images are
  not a new LumiLang node type here" — a `box` whose `id` names an asset
  file gets a real photo overlaid *after* layout, as a design-preview
  convenience. That mechanism never reaches a real panel. This document
  uses a plain gradient-filled circle in the photo's place, not a fake
  photo.
- **A circular mask on that photo.** Would follow for free from whatever
  fixes the point above — `clip: true` on a round `box` already masks
  drawn children to its own radius (UI-48); an image node would compose
  with it the same way.
- **Radiating rays around the circle.** The design calls for N separate
  light-blue bars at computed angles. LumiLang has no absolute or polar
  positioning primitive at all — confirmed directly against `docs/
  CLAUDE.md`'s own antipattern table ("no `x`/`y` — position follows from
  the tree") and the schema's node properties (no coordinate property
  exists on any node kind). The only real approximation: one `line`
  node's own `points`, a `repeat` block computing an inner/outer radius
  per point with `cos`/`sin` (the same mechanism a clock face's ticks
  use), which draws a single **connected** sunburst outline — not N
  independent bars. Genuinely a different shape, not a lesser version of
  the same one; stated here rather than left to look accidental.

  Checked whether `repeat` (UI-47) closes this gap by generating N
  separate `line` instances instead: it doesn't. `panel/main/
  lumilang_build.inc`'s `resolve_h()` explicitly feeds `c->repeat_i`/
  `c->repeat_total` into an `height`-expr binding, but the three call sites that
  evaluate a `line`'s own `repeat`-block points (`lumiexpr_eval(&entry->expr,
  seen, n_expanded, ...)`) pass only that block's own local point index and
  count — `c->repeat_i`/`c->repeat_total` never reach them. Confirmed
  empirically too: a 3-instance `repeat` of a line template referencing `i`
  in its own repeat block rendered three geometrically identical segments,
  not three progressively-rotated ones. `repeat` reaches `height` sizing, not
  `line.points` — a real, distinct gap from the missing-positioning one
  above, not just a restatement of it.

  UI-50/UI-51 close the general "N things around a circle" gap this points
  at: a `repeat` node's `i` reaches every expression in its subtree,
  `rotate` turns a shape into place, and `at: {radius, angle}` puts a box
  on a circle.
- **The icon row (heart, stats, download, comment).** Checked by
  rendering all 70 codepoints this build's icon font actually carries
  (`lumilang/engine/theme/icons_regular_24.c`'s own header: a curated Phosphor
  Regular subset, `lv_font_conv -r 0xe2c2,0xe2dc,...`) and reading each
  glyph directly, not guessing from the codepoint list. None of the four
  exist in that subset — no heart, no bar-chart/stats glyph, no download
  arrow, no chat bubble. `lumilangcheck.js` states the same limit in its own
  output: "70 glyphs are Phosphor PUA codepoints whose name table is not
  in this repository." Dropped from this document rather than faked with
  a wrong icon. A real, actionable fix exists — re-run the same
  `lv_font_conv` command with a wider codepoint list — it just wasn't
  done here.
- **The repeat/loop transport button.** Same font, same method: not in
  the curated 70. Dropped.
- **Shuffle, prev, play, pause, next.** All five are real, confirmed
  glyphs in this exact font (U+E422, U+E5A4, U+E3D0,
  U+E39E, U+E5A6) — built as-is, no substitution needed.
- **The glassmorphic translucent card.** Approximated, not matched. `opacity`
  on a box's own `background-color` is real and gives genuine alpha blending against
  whatever is behind it (used here, card at `opa: 235` over the gradient).
  What's missing is the *blur* half of "glassmorphic" — backdrop blur on
  whatever sits behind the translucent layer; no blur primitive exists
  anywhere in this renderer. The card here is a plain translucent panel, not a
  frosted one.
- **The filled circular play/pause button.** Buildable and built — a
  `box` with an oversized `radius` (bigger than the shape can use, so it
  reads as fully round) plus a gradient `background-color`/`gradient-to`, with the icon glyph laid directly on top.
- **Title/artist/genre, the scrubber, "ALL TRACKS."** All ordinary,
  already-proven mechanisms (`label`, `bar` with a bound `value`) — no
  gap here at all.

## What this demonstrates

- A `line`'s `points` can trace a real geometric shape from pure math
  (`each` + `cos`/`sin`, no state) when the format's lack of absolute
  positioning rules out the literal target shape.
- `opacity` gives real, working translucency; there is nothing beyond it to
  reach for "glass" here.
- The icon font's real coverage is a fixed, checkable list, not
  LVGL's own default `LV_SYMBOL_*` set — confirmed by rendering every
  glyph the font actually carries and reading each one directly.

## Look at

A magenta-to-pink gradient fills the panel; a pale, semi-transparent card
sits on top. Top-left: a track title, artist, and genre line. Below:
shuffle / previous / a filled play-pause circle / next, then a scrubber
with an elapsed-time reading and an "ALL TRACKS" link. Right: a 7-point
sunburst outline around a plain gradient-filled circle standing in for
the album photo.
