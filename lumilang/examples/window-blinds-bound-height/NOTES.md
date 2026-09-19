# window-blinds-bound-height

What `UI-41` (a box's `h` may be a bound value) buys against the
`band`-node design track it is deliberately narrower than:
`research/screens/window-blinds.md`'s model, `y_i = max(i*gather, rail -
(n-i)*pitch)` with `pitch` foreshortened by `cos(turn)`, re-expressed as
nine plain `box` slats in a flex column, each slat's height alone bound to
its own state key (`slat0_h` .. `slat8_h`). No `axis`, no `n`, no `gather`,
no `turn` in the schema - the driver (`../blinds_physics.py`) computes
those and submits N plain numbers as state, the same way any other bound
value already works.

**The flex column does the position work.** `y_i` is non-decreasing in `i`
by construction (both branches of the `max` grow with `i`), so the
per-slat heights `y_(i+1) - y_i` sum telescopically to `y_i` at every
prefix - a plain top-aligned column reproduces the same picture the
absolute-positioned mockup computes explicitly. No `y`/position binding
exists in this document and none was needed.

**What this does not reproduce**: the mockup's slats overlap (each is a
fixed `pitch` tall, positioned with `translateY`, so a collected slat
hides most of the one below it under `z-index`); this document's slats are
edge-to-edge and shrink to `GATHER` px instead, which is a different
(thinner) silhouette at high collection, not the same rendering with a
missing decoration. Shadows, the sky gradient's token tint, and per-slat
lit-edge shading (`window-blinds.md`'s "not expressible" items 3-4) are
also not attempted here - out of scope for a height-only primitive.

**Measured** (`sweep.py`, `render_harness`, 480x360, window region only):

| sweep | renders | distinct pictures |
|---|---|---|
| drop 0->100% (2% steps) | 51 | **51** |
| tilt 0->90 deg (2 deg steps) | 46 | **46** |

Against the shipped `window-blinds/`'s class-flip baseline (8/51, 3/46,
`window-blinds.md`) - full continuity, at the cost of one schema property
instead of a node kind.

Not wired into `examples/INDEX.md`/`check_examples.py` (no `generate.py`
in this directory): this probes an undecided design track (the `band`
question `research/lumilang-generalized-draw-primitive-design.md` still
carries open), not a capability this repo has committed to shipping in the
shell yet.
