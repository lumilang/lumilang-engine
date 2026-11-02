# LumiLang — what was considered and not built

A catalogue of the widget/visual-feature gaps that were looked at and did
not turn into a `type` kind, a style key, or an open issue that says "add" —
plus pointers to the ones that did. `SPEC.md`, `TOUCH.md`, `BUDGET.md` and
`lumilang.schema.json` are the format itself (see `lumilang/CLAUDE.md`'s own doc
index); this file is the record of the *other* branch of that decision,
so the same gap does not get re-investigated from nothing next time it is
raised.

Evidence: `research/lvgl-lumilang-gap-analysis.md` (2026-09-08, LVGL 9.4 read
against `lumilang/engine/lumilang_*.inc`) found the gaps; `research/lumilang-widget-expansion-design.md`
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
excuse. Authors who want "make this glow/soften" use the `shadow-*` style
keys (UI-137, SPEC.md section 5): an outside shadow or glow drawn from the
node's own shape, a soft edge that is a smoothstep within a few percent of a
Gaussian's, on a box, a disc, a line's capsule or a polygon's hull. It softens
the shadow's own edge only; nothing blurs what is behind a node or its
children, and a feathered edge for a node's own fill is not built (DEC records
what it needs).

## Deferred / low priority

**Drag, what v1 leaves out** (#887, UI-57). A tap on a drag node below the
slop (a jog wheel's play button) is refused rather than guessed at; a drag
inside an `each` row or a layer waits for #715, which switches patching off
there; an unbounded jog wheel needs a gain per turn, which `max - min` over
the gesture range stands in for; an XY drag reports each axis as its own
value, not one pair. Each waits for a real caller.

**`span`** (mixed-style rich text in one block). A genuinely narrow gap —
side-by-side `label`s cover "bold word in a sentence" but not a bold word
inside text that has to *wrap* — against LVGL's `lv_span.c`, the largest
widget `research/lumilang-widget-expansion-design.md` §1 considered (1,493
lines). Flagged with a `UI-*` id, landing last in the order (#342), or not
in this cycle at all.

**`buttonmatrix`** (single-object keypad). The system keyboard (`SPEC.md` §7, Text entry) is
that one object for text: up to 44 keys drawn by two widgets, built only while it is up. What
follows still holds for a keypad a document composes itself. `SPEC.md` §3's calculator example
already covers the exact use case by composing individual `button` children
— the open question is whether that costs more widget-pool RAM than LVGL's
own one-object `buttonmatrix` would, for a 16-27 key pad. **Not yet
measured**: `research/lumilang-widget-expansion-design.md` §1 restates this as
an open re-costing task (comparing N separate widget-pool objects against
one `lv_buttonmatrix`'s pool cost, `lumilang_budget.inc`'s own accounting),
flagged rather than resolved either way.

**`$defs/style` staying one flat bag, not split by node kind.** `$defs/node`
is now a closed `oneOf` per `type` (2026-09-19); `arc-color`/`track-color`/`arc-width`/
`from`/`to`/`arc-knob`/`arc-mode` are arc-only, `stroke-color`/`stroke-width`
line-only, and `scale-color`/`scale-width`/`scale-tick-length` scale-only in
`apply_style_obj()` exactly the same way the node properties just split
were - a `key` class with `arc-color` set validates today and is silently
unread. Not done here: a style is referenced by name from any node kind
(`"class": "halo"` says nothing about which nodes use it), so closing it the
same way means gating on the *referencing* node's `type`, not the class's own
shape - a different, larger change than discriminating `$defs/node` on its
own `type`, and `test_lumilang.py`'s `$defs/style`/`style_patch` cross-checks
would need the same per-kind treatment `test_node_kind_gating` just added.
Left as a flat bag, unwidened by this change; a real gap, not a hidden one.

**`build_text()` (`lumilang/engine/lumilang_build.inc`) reads `text` off every node
kind, not just `label`/`button`/`arc`.** `SPEC.md` §2 and `lumilang.schema.json`
both say `text` is those three kinds' alone, and `KNOWN_KINDS`
(`lumilang/engine/lumilang_action.inc`) agrees - but the function itself has no
kind check: `text` on a `bar`, a `spacer`, a `line`, anything, resolves to a
string and gets a centred label child drawn on it regardless, while
`count_ignored()` still reports it as unread. `panel/test/test_lumilang_action.py`
carries a fixture proving exactly this ("'text' on a bar is not read
here") without noticing the label it also draws. Not changed here: closing
this needs a real decision (widen the documented contract to every kind, or
add the kind check `build_text()` is missing) that is a renderer behaviour
question, not a schema-shape one, and is out of this change's scope.

**An animated, filled, wavy-top tank (UI-43) has landed** — a closed
polygon whose top edge ripples every frame off `tick`,
`y(i) = level - amplitude * sin(...)` in spirit. An earlier effort (branch
`tank-fill-gauge`, superseded, never merged into `main`) got only as far as
naming the two real gaps blocking it, together: `line.points` was
stroke-only, and nothing evaluated an expression against `tick` in the
schema or the render path (`lumilang_expr`/UI-42 existed as a standalone
evaluator, deliberately not wired in). That earlier branch built the
closest honest approximation instead — a static, Python-precomputed
8-point ripple frozen at generation time, stroked over a plain `bar`'s
fill. UI-43 closes both real gaps for real: a `points` array may mix
ordinary `[x, y]` literals with a `repeat` block that expands to `count`
points from one compiled expression per axis, classified into exactly one
of three re-evaluation triggers (plus a fourth, a box-resize retrigger, for
an expression that reads only a box-relative unit suffix), and `fill-color`
fills whatever polygon the array's own points describe (closing last back
to first) - no assumed box corners, no rect/band fast path, a decoupled
colour from the stroke's own `stroke-color`. A points-expr may also carry a
`%`/`mm`/`vw`/`vh` unit suffix, box-aware against the line's own resolved
width/height, desugared to a named-identifier lookup rather than a new
evaluator opcode. An earlier draft of this same requirement shipped
`poc_fill` (a boolean, always the stroke's own colour, hardcoding a tank's
own two bottom corners as the fill boundary) and a per-point expression
compile (up to 2xN separately-compiled, byte-identical formulas for one
shared wave) - corrected in place, before any second caller, once the
design review caught the same over-specialization `needle.nudge`/
`scale_needles` were retired for. **Still genuinely limited**: the
generalized `repeat`/loop node kind UI-42's own note deferred stays
deferred (`each` here is scoped to `points` only); an expression's result
cannot drive a *colour*, only a coordinate; a tick-driven point-expression
line inside a sheet (not the main screen) would animate off the wrong
state (`requirements/UI-43.md`'s own note has the mechanism), and one
naming a box unit reads that state when it is first laid out - unreached
by either real caller today; a points-expr's `mm` inherits issue #780's
single-DPI limitation. POC (lumilang/CLAUDE.md's FMT-3): espresso's tank and
`lumilang/examples/tank-fill/` are the only real callers of `tank()`, `each`
on `points`, `fill-color` and the box-aware unit suffixes.

**Text beyond a list of parts** (UI-132). A `text` list joins strings, keys and numbers, each with its own `step` and
`digits`. Not built: a template string (`"{h:02}:{m:02}"`: arithmetic still needs an `expr` inside the braces, and a second
grammar would need a parser in the expander, the key reads, the LSP and the device), decimals read from a state key,
thousands separators and locale, an array element in a part (#3116), a pick or a list inside a part (#1509), and
a time zone. A template may later desugar to the list in `lumilang-format` when texts are translated.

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

**Gradients (UI-40) have landed, as two stops on one axis** — `SPEC.md` §5's
`gradient-to`/`gradient-direction`, with the espresso example's `ml` bar as the first user.
Three things were considered beside it and not built.

*More than two stops, and radial or conical* are no longer a gap: LumiLang's own kernel paints them, with dither, grain and marks (`SPEC.md` §5, UI-134), at the price below.
The reasoning that kept them out of LVGL stands. Not a scoping preference: the
panel's LVGL is built with `LV_GRADIENT_MAX_STOPS` 2 and
`LV_USE_DRAW_SW_COMPLEX_GRADIENTS` 0, so a third stop or a second axis is not
a bigger version of this feature, it is a different LVGL build. Turning the
latter on costs ~5.6 KB of text and buys the worst-banding shape measured
(conical, 56 px) — `research/decisions.md` §7. Two stops on one axis is every
gradient the device draws, and expressing exactly that is what keeps the
per-object cost at 16 bytes of style property rather than a `lv_grad_dsc_t`
LVGL has to own.

*A third stop.* Measured against a real screen rather than argued: the blinds
redesign mockup drew the same view at four stops and at two, and two stops
covers a **sky** exactly. What it does not cover is a **slat face** — at two
stops the slat loses its lit top edge and reads as a flat brown bar. The fix
that recovers most of it is a 1 px lit edge line in the document, not a third
stop in the format. So the shape two stops fails to draw has a cheaper answer
than widening the format, which is worth knowing before the next proposal.

*A stop that names a token at a percentage.* The same mockup needed a daylight
colour the palette does not have, and mixed one:
`color-mix(in srgb, var(--cool) 26%, var(--fg))` — filling a window with plain
`cool`, a *state* colour, is what made an earlier version read as a sprite.
Not built, and deliberately **not foreclosed**: `gradient-to` is a `$ref` to
`$defs/colour`, so anything that vocabulary later admits reaches this key on
its own. A mix form is a change to what a colour *is*, reaching all sixteen
colour keys at once, not a gradient feature — and it should be decided there.

*A `bar_color` key, so a bar's fill could state its own near stop.* `gradient-to`
on a `bar` or `slider` ramps from the fill's existing colour, which is the
device's `accent`, because `background-color` there paints the box behind the fill and
always has (`SPEC.md` §5's arc row draws the same distinction). Naming the
near stop explicitly wants a key for the indicator's colour, which is a
second capability — the arc's `arc-color`/`track-color` pair is what it would
look like — and no document has asked for it yet.

*Making espresso's use pass the effects policy.* It does not, and the number
is recorded rather than designed around: the `ml` bar's ramp is 149 px of
`accent`→`heat` and `lumilang/vivid/analyse.py` measures **11 distinct colours
and a widest band of 41 px** in the committed render. `research/decisions.md`
§7 sets the bar at ~4 px of band, or a dithered ramp, and adds the measured
rule "a gradient earns its place at ≤ 32 px and nowhere else". Neither relief
is reachable: LVGL 9.4's software renderer has no dithering at all (only the
vg_lite GPU path has any, re-confirmed here against the tree), and the bar is
`w: fill`. So this is a capability that ships with a user whose own render
fails the policy that governs it — deliberately, because the example exists
to show where the cost is. A short ramp (a button border, a 2–20 px accent
edge) is the shape the policy does admit, and nothing in the format stops
one; what is missing is the ordered dither that would let a long one qualify,
which is renderer work of its own.

**`line` (UI-29, issue #333) has landed** — `SPEC.md` §2/§5 and
`lumilang.schema.json` carry it, and `lumilang/components.py` now exists with one
real composite (`lumilang/examples/`'s convention applied to a use `line`
alone did not have).

**No aspect ratio for a box.** Since UI-50 a shape's box may be `fill` or a
percentage, but the two sides resolve independently, so a percentage box on
a panel that is not square is not square either, and a polar shape in it is
an ellipse (`SPEC.md`'s Coordinates). `lumilang/examples/sunburst/` sizes its
dial `66%` by `88%`: square on a 4:3 panel, 12% wider than tall on 3:2. A
property tying one side to the other was considered and not built; no
second document has asked for one.

## Proved on one document, then over-generalised

`needle.nudge` (UI-32) and `scale.scale_needles` (UI-31) each shipped to
prove out exactly one production document - `recede.lumi.json`'s second
hand, `greenglow.lumi.json`'s three hands - and each was then written into
the register as a permanent, general capability rather than the experiment
it was. Both removed 2026-09-20: `scale_needles` duplicated what
`line.needle` already does more generally, and neither ever gained a
second, independently-motivated caller before this cleanup found them -
`lumilang/CLAUDE.md`'s "A POC is marked as one; a permanent change is not
built for one caller" is the standing rule this became.
