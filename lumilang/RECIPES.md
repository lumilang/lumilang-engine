# Recipes: a field whose own shape is the reading

A recipe here is a seeded `rand()` pattern that composes into a node's `at`, `hidden`, `class` or `rotate` - never a
node of its own - the way `_surfaces.py`'s materials compose into a `style`. `lumilang/BACKDROPS.md` is the material
half of this library: what a node's fill paints under a scene. This is the generative half: what a field of many
instances draws, and why its density or its fraction is the reading itself rather than a chart drawn beside one.
`lumilang/examples/_recipes.py` holds the functions; `rain/`, `apiary/` and `stargazer/` are its worked
demonstrations, not its only use - each composes the same handful of functions with its own grid, seed and salts.

**Why a second file, not a `BACKDROPS.md` section.** A material paints one node's own pixels from its place in its
box; a recipe places or gates *many* instances from a shared seed. They sit on different surfaces of the same rule
(UI-134 vs a `repeat` + `rand()`), need different parameters (a material's `at`/`size`/`alpha` against a recipe's
`seed`/`salts`/`threshold`), and a reader reaching for "how do I draw a textured ground" and one reaching for "how
do I draw a field that reports a count" want different documents. `lumilang/examples/_surfaces.py` and `_recipes.py`
stay separate libraries for the same reason, each imported where it is needed.

**Tiers.** Host = x86-64 callgrind instructions through the real renderer; memory = the document's own pool and
heap at target pointer sizes; esp32c3/esp32s3 = QEMU retired instructions on the real image. **1 frame = 2.5 M
instructions** is an assumption. Every figure below is the *whole demonstration screen's* first build - the field
dominates each screen's cost, but no number here isolates the field's node subtree alone; that would need a second,
flat comparison document per recipe (`BACKDROPS.md`'s own method) and was not built - noted as what is not
isolated, not claimed as if it were. Nothing ran on glass.

## 1. What a field recipe is for

Every reference the backdrops drew from (a dial, a graticule, a gauge) is static: the same marks whatever the
state. A field recipe answers the case a static material cannot: a *count* or a *fraction* that itself depends on a
live reading, built from many small instances rather than one bar or one number. The three demonstrations: a rain
rate as drops, stores as capped honeycomb cells, cloud cover as stars thinned. All three compose from the same
mechanisms below.

## 2. The mechanisms

| mechanism | call | what it does | fill level |
|---|---|---|---|
| placement | `cell_hash(seed, salt_x, salt_y)`, `jittered_at(seed, spread)` | one independent hash per field cell; a grid cell's centre nudged off-lattice in x and y | shapes, any board |
| visibility gate | `hidden_below(seed, metric, scale)`, `hidden_above(seed, metric, scale)` | a cell's own hash, scaled, compared against a live reading decides whether it draws at all | shapes, any board |
| class gate | `class_gate(seed, threshold_expression, when_under, when_over)` | every cell draws; its own hash against a threshold expression picks which of two classes it gets | shapes, any board |
| lean | `rotate_by(direction, speed, cap)` | one bound expression read by every instance's own `rotate`, so a field tilts as one gesture | shapes, any board |

Every mechanism is shapes (a `repeat` of boxes, lines or polygons, each with its own `at`/`hidden`/`class`/`rotate`
expression), not the fill kernel: a field's whole point is that each instance differs on its own hash, which the
kernel has no per-pixel concept of (BACKDROPS.md rule 10 is about *density* of marks on one surface; a field recipe
is about *count or shape across many* surfaces). Below the few-hundred-instance range shapes draw for less than any
fill trick that could fake the same look, and every mechanism draws identically on a board with no mark at all -
the esp32c3 figures below are the same document, not a degraded one.

## 3. The recipes

### Flagship: the rain streak (density-gated visibility)

**Use case:** any reading whose natural picture is a *scattered count* - a rain or snow rate, a signal's visible
bars, sparks off a process. **Call:** `hidden_below(seed, metric, scale)` on a field's `hidden`, paired with
`jittered_at` for placement and, where the reading has a direction, `rotate_by` for a uniform lean. **Parameters:**
`seed` (a state key salted, never a literal - the frame or tick that must repeat identically), `metric` (the live
reading), `scale` (the reading's full-field value - 8 mm/h left all streaks visible in `rain/`), `salt_x`/`salt_y` (this
gate's own salts, distinct from placement's). **Cost** (`rain/`, 1024x600, whole screen): 51.96 M instructions on
an ESP32-S3 (roughly 21 frames at 30 fps), 54.87 M on an ESP32-C3 (roughly 22 frames); the field's own document is
14,568 B of pool, 7,022 B of live memory. **Board tier:** any (class C, P or E - the mechanism is shapes, so an
e-paper panel draws it in ink and a PSRAM board caches the static sky behind it).

### Flagship: the capped-fraction field (threshold-gated class)

**Use case:** any reading that is naturally a *fraction filled* - a honeycomb's stores, a tally of completed units,
an inventory's occupied slots. **Call:** `class_gate(seed, threshold_expression, when_under, when_over)` on a field's
`class`; every cell still draws, so unlike the rain streak this never thins the field's silhouette, only its fill.
**Parameters:** `seed`, `threshold_expression` (an expression over the live reading, optionally biased by the row or
column index - `apiary/`'s stores arch heavier near the top via `1.4 - row * 0.05`), `when_under`/`when_over` (the
two class names). **Cost** (`apiary/`, 480x320, whole screen): 7.19 M instructions on an ESP32-S3 (roughly 3 frames
at 30 fps), 7.58 M on an ESP32-C3 (roughly 3 frames); the comb's own document is 4,644 B of pool, 4,232 B of live
memory. **Board tier:** any.

### The star-field reveal (density-gated visibility, inverted)

**Use case:** a reading that *thins* a field rather than filling it - cloud cover over stars, interference dropping
signal cells, wear removing marks. **Call:** `hidden_above(seed, metric, scale)` - the rain streak's mirror image,
same mechanism, opposite sense (the field empties as the reading rises, instead of filling). **Cost**
(`stargazer/`, 240 round, whole screen): 10.03 M instructions on an ESP32-S3 (roughly 4 frames), 10.87 M on an
ESP32-C3 (roughly 4 frames); the field's own document is 2,556 B of pool, 4,120 B of live memory. **Board tier:**
any; demonstrated on class C (no PSRAM, no mark) since the field is shapes, not a fill.

## 4. What did not make the library

Nothing in `rain/`, `apiary/` or `stargazer/` was dropped. Mechanisms tried on other screens (a seeded grain
scatter, a mirrored identicon gate, a verifiable dice pick, a severity-scaled organic outline, a row-biased
settling fill) are not here: no screen using one was accepted, so none has a demonstration to hold it up.
`BACKDROPS.md` section 3's retrospective (`vignette`, `glass` with three discs, `guilloche` as hairlines,
`checker`, `halftone` as rows of dots) is a different library, not repeated here.

## 5. Pitfalls met drawing the demonstrations

1. **A `box` has no `rotate` and no usable `fill-color` for an oriented mark inside a `shapes` group.** A tilted
   instance is a `polygon`, never a box; a box only ever draws upright.
2. **A percentage `width`/`height` inside a `shapes` group is not a literal `"N%"` string.** Size a cell with
   `{"expr": "N * 1%"}` - the literal form that works on an ordinary layout node draws nothing inside `shapes`.
3. **A `repeat` cannot nest three deep** (SPEC.md "F112: not drawn"). A two-level fern (branches off branches) is
   one flat repeat of independently-grown branches, each with its own literal zigzag from a handful of rand()
   calls.
4. **A central hub or dial can cover more of a small round face than its own touch floor suggests.** A 26 mm hub,
   sized correctly for a comfortable target, covered all but a sliver of the rings beside it on a 32 mm face;
   `uicheck` does not catch this (a pixel-budget mistake, not a contrast or touch-floor one) - check a hub against
   the picture it sits over, not just against its own minimum size.

## 6. I want X: which recipe

| I want | use | notes |
|---|---|---|
| a count that rises with a reading | `hidden_below` (rain streak) | pair with `rotate_by` for a direction |
| a count that falls with a reading | `hidden_above` (star-field reveal) | the same mechanism, inverted sense |
| a fraction filled, every cell visible | `class_gate` (capped-fraction field) | bias the threshold by row/column for an arch or a gradient |
