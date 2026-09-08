# LumiLang — what was considered and not built

A catalogue of the widget/visual-feature gaps that were looked at and did
not turn into a `t` kind, a style key, or an open issue that says "add" —
plus pointers to the ones that did. `SPEC.md`, `TOUCH.md`, `BUDGET.md` and
`lumilang.schema.json` are the format itself (see `lumilang/CLAUDE.md`'s own doc
index); this file is the record of the *other* branch of that decision,
so the same gap does not get re-investigated from nothing next time it is
raised.

Evidence: `research/lvgl-lumilang-gap-analysis.md` (2026-09-08, LVGL 9.4 read
against `panel/main/lumilang_*.inc`) found the gaps; `research/lumilang-widget-expansion-design.md`
(2026-09-08, same day) corrected the priority it weighed them under —
**UX and visual quality outrank physical constraints, because a physical
constraint can usually be engineered around** — and re-decided every
"deliberate exclusion" against that. Both are committed copies of
`~/research/` originals, per `research/README.md`'s convention for a report
a committed document (this one) cites.

## Refused outright

**Blur** (frosted-glass / backdrop blur). True backdrop blur does not exist
in LVGL 9.4's software renderer — confirmed twice, independently, from real
code, not inferred: `lumilang/vivid/vividbench.c`'s own header states "LVGL
9.4's software renderer has no blur and no backdrop read-back," and
`research/lumilang-widget-expansion-design.md` §1 ("The one real 'no': blur")
confirms from the measurement side that nothing in the tree gives a draw a
read of what is already behind it, which a partial-buffer device does not
have anyway. This is the one exclusion in the whole review that is a
physical impossibility on the target hardware, not a cost being used as an
excuse. Authors who want "make this glow/soften" are pointed at the
`shadow_*` style keys (issue #332's sibling work, #338 in the landing
order) instead — a box-shadow "glow" is a real Gaussian corner blur on a
small element, just not a general-purpose one.

## Deferred / low priority

**`span`** (mixed-style rich text in one block). A genuinely narrow gap —
side-by-side `label`s cover "bold word in a sentence" but not a bold word
inside text that has to *wrap* — against LVGL's `lv_span.c`, the largest
widget `research/lumilang-widget-expansion-design.md` §1 considered (1,493
lines). Flagged with a `UI-*` id, landing last in the order (#342), or not
in this cycle at all.

**`buttonmatrix`** (single-object keypad). `SPEC.md` §3's calculator example
already covers the exact use case by composing individual `button` children
— the open question is whether that costs more widget-pool RAM than LVGL's
own one-object `buttonmatrix` would, for a 16-27 key pad. **Not yet
measured**: `research/lumilang-widget-expansion-design.md` §1 restates this as
an open re-costing task (comparing N separate widget-pool objects against
one `lv_buttonmatrix`'s pool cost, `lumilang_budget.inc`'s own accounting),
flagged rather than resolved either way.

## Intentionally excluded, non-resource reasons

**`tileview`** (swipeable tile grid). Still excluded, but the reason
matters: `TOUCH.md` rule 5 ("undiscoverable gestures are never the only
route") is a stated interaction-design doctrine this project chose, not a
RAM/flash/CPU constraint standing in for a "no." The corrected priority
(engineer around a physical limit) does not license overriding a different,
deliberate section of this project's own UX rules —
`research/lumilang-widget-expansion-design.md` §1 flags this distinction
explicitly, because collapsing "we decided not to" into "we can't afford
it" would misdescribe every future decision that cites it.

**Checkbox visual glyph** (a square on/off widget distinct from `toggle`).
Kept excluded. This is the one item in the review where *adding* it would
cost real design-consistency UX rather than save it: two widgets
communicating the identical on/off semantic force every future document
author to pick arbitrarily between them. Not a constraint dressed up as a
reason — a genuine redundancy.

## In flight / planned

Issues #331-#342, all linked to umbrella issue #326, track the corrected
landing order from `research/lumilang-widget-expansion-design.md` §4: the
`K_*` dispatch mask widened to `uint16_t` (#331, this file's own sibling
change) and `lumilang/examples/` standing up (#332) landed first as
scaffolding. `dropdown`+`keyboard`, gradients, shadows, `img` and `arclabel`
follow, each sequenced on a real dependency, not just difficulty — see #326
for the full set and current status of each.

**`line` (UI-29, issue #333) has landed** — `SPEC.md` §2/§5 and
`lumilang.schema.json` carry it, and `lumilang/components.py` now exists with one
real composite (`lumilang/examples/`'s convention applied to a use `line`
alone did not have).
