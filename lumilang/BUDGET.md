# Authoring for the budget

`SPEC.md` is what a lumilang document *means*; `TOUCH.md` is what a finger
imposes on it; this file is what a document *costs*. Every mistake below
renders correctly — no picture, tree dump or post-render report tells an
author which document they wrote. **The audience is whoever writes a
`.lumi.json`, including the server that generates one**; the docs'
`?page=efficient` sums it per screen.

**What binds.** **36–47 KB of free internal DRAM** with Wi-Fi up `[esp32s3,
measured]`, plus a separate **96 KB LVGL pool** (internal DRAM on a board without PSRAM, PSRAM
on one with it, HW-28), with a
fixed room a load must find free before it starts (`pool_room()`; documents live in the heap, refused at its headroom). Flash is **46%
free** `[esp32s3 link, measured]` and not the constraint. Internal DRAM
outranks flash; of the two DRAM arenas the pool has the ceiling and the heap
is bigger.

**Every rule carries a measured number, its tier, the case where it does not
apply, and whether `lumilangcheck` enforces it. A rule with no number is not in
this file.**

## Rule 1 — a JSON value is 8 bytes of internal DRAM for the life of the screen

The renderer keeps the parsed document as an `luminode` tree (`luminode.h`,
`luminode_t` is 8 bytes by `_Static_assert`) plus one pooled copy of each
distinct name or free-text string; a word, an integer, a length and a
`#rrggbb` colour sit in the node and take no pool bytes. The document text is
never held, so whitespace and minifying cost nothing retained. The tree is
freed when the screen is deleted. `[derived from sizeof]`; not measured on a board since `FMT-2`.

**So the rule is "send fewer JSON values", not "make the file smaller".**

**When not to apply it.** Not by deleting `id`s: an id is a node and a pooled
string, and is what the post-render report (`SPEC.md` §8), `@@FEV` and every
`uicheck` rule name a widget by.

*Not checked.* `lumilangcheck` does not price a document.

## Rule 2 — the state is charged with the document

The state is parsed into its own tree (`s_state_owned`) held beside the
document, so Rule 1's 8 bytes a value apply to what the server pushes as
state; a fix aimed only at the document leaves that share standing.

**When not to apply it.** The state is the data. What the rule rules out is
sending fields the document does not read.

*Not checked*, for the same reason as rule 1.

## Rule 3 — make a state change move values, not structure

**The most actionable rule in the format.** Since `DEV-3`, a state-only
change on a recordable document calls only the setters whose values moved:

| a state change on a 51-widget screen | Ir | `[host, real LVGL 9.4.0, callgrind, -Os]` |
|---|---|---|
| **patched** — values moved, nothing else | **30,218** | 2.60× a hand-written `lv_label_set_text()` |
| **rebuilt** — the whole tree again | **7,332,335** | 244× the patched render |

The patched render moves the LVGL pool by **exactly zero** bytes; a rebuild
moves it by 56–80. Ir figures in Rules 3 and 4 were taken when lumilang.c parsed with cJSON and are not re-measured.

**Three constructs take a document off that path for every render, all
visible in the file**: an `each` anywhere; a `layers` array; more than
**256** bound properties (the renderer's recording table, #1122). A fourth —
**a conditional resolving differently**, a bound `hidden`, a conditional
style or a verb bound out of the state (`{"on":{"tap":{"emit":{"$":…}}}}`) —
costs the full rebuild only on the render where it *flips*.

Bind the value that changes. A row that appears and disappears twice a second
is a rebuild twice a second; the same row with a bound `text` is 30,218
instructions.

**When not to apply it.** A list *is* a list, a modal *is* a modal; that
rebuild is correct. A conditional style pays only on the flip: on for an hour
and off for an hour is twice a day.

*Not checked.* `lumilangcheck` does not predict the fast path.

## Rule 4 — `each` for a long or a variable-length list; write a short fixed one out

Both forms swept at every N from 1 to 35, same rows on the glass; two
crossovers in two arenas `[host, real LVGL 9.4.0, callgrind +
lv_mem_monitor()]`:

| | crossover | below it |
|---|---|---|
| LVGL pool | **N = 6** | an `each` **costs** pool: **+2,424 B at N = 4**, one hidden never-shown copy of the row (`virt_measure()`'s template holder), resident for the life of the screen |
| instructions, first render | **N = 5** | an `each` costs **+629,694 Ir** a render at N = 4 |

Below six rows **an `each` costs pool and instructions**. On the four-row fixtures `lumilang/fixtures/short_each.lumi.json` and
`short_literal.lumi.json`, **byte-identical framebuffers**
(`d38830d3c6d9b30b`, both):

| four rows, `[host, real LVGL 9.4.0, -Os]` | `each` | literal | Δ |
|---|---|---|---|
| build, Ir | 3,213,903 | 3,097,394 | `each` **+116,509** (+3.8%) |
| LVGL pool, used | 14,264 | 12,344 | `each` **+1,920** |

**What settles it is Rule 3:** an `each` is the renderer's fallback 4, so the
document rebuilds its whole tree on *every* state change — 7,332,335
instructions against 30,218.

**When not to apply it:**

- **The length varies.** A literal list cannot express it, and a changing
  length rebuilds either way.
- **The list is scrolled.** A virtualised scroll step costs **+3,262,287 Ir**
  over the literal form at N = 10; one traversal of a ten-row list spends the
  first-render saving after **1.6 of its 6 steps**. Above about N = 37 the
  literal arm's scroll handling catches up — past where documents are refused.
- **The list is long.** Above six rows there is no trade: the pool goes from
  **−912 B at N = 6** to **−49,072 B at N = 35**, and a list longer than the
  pool is only possible virtualised.

*Not checked.* `lumilangcheck` does not grade the choice.

## When a property belongs in a class

A style property a document's own classes could carry is written **once, in
the class**: a property restated on twenty nodes is twenty copies in RAM for
the life of the screen. `lumilangcheck` reports only a copy the node's own class
already sets.

**Hoist fat classes on repeated nodes; leave thin ones inline.** Declaring a
class costs `V+1` values and referencing it one value a node, or two where
the node already names a class and needs `["old","new"]`. `V` values on `n`
nodes are worth hoisting when `n·V > (V+1) + 2n` — *never* below three
values, whatever `n`. A pass that ignored this made six of nine shipped
documents bigger.

**There is no second cost on the glass.** A renderer sharing one
`lv_style_t` per class would pay a descriptor and a style-list entry per
object, so a class of `p` **paint** properties would only pay from
`k = (12 + 5(p+1)) / (5p − 8)` uses — **14 at p=2, 2 at p=8, never at p=1**.
UI-19 deliberately did not build that renderer: per `SPEC.md` §5, "What a
class costs", a class's paint is written onto each node that references it.
**The pool term is zero for every class, paint or layout**; the document
arithmetic is the whole decision.

The third cost is Rule 5's: one more **entry** per object that names a class
is +6.8% of the style read path against a property's +1.3% — ten properties
in one class, not two in each of five.

Neither is a reason to write a colour on a node: **no node property is a
colour, a font, a border or a radius** (`SPEC.md` §5). The choice is how many
classes to split a look into.

## Rule 5 — hoist fat classes onto repeated nodes; leave thin ones inline

The document arithmetic is in **"When a property belongs in a class"** above.
**A class costs CPU by *entries*, not by properties.** Three documents of 122
LVGL objects each, identical structure `[host, real LVGL, callgrind]`:

| | effect on the style **read** path |
|---|---|
| one extra **style entry** on an object — i.e. one more name in its `class` | **+6.8%** |
| one extra **property** inside a style already on the object | **+1.3%** |

Five to one, because `get_prop_core()` walks `obj->styles` and checks each
entry's `has_group` bitmask: length dominates. Entries per object is an
authoring choice, not a scaling term — flat at **≈1** across a 10× range of
screen size (clock 0.58, keypad 0.89, wide 0.74). **A fat class is nearly free
per read; a look split into three thin classes is not.**

**This is an authoring rule, not a renderer's.** Landing the format bought
**zero bytes** until documents were rewritten, and **only 2 of the 9 shipped
documents benefited as they stood** (−40% and −27% of their values; the other
seven, 0) `[host]` — both the Samsung remote's. Hoisting its repeated shape
into its classes is **666 → 399 JSON values** held while the screen is up,
**zero** in the LVGL pool, byte-identical framebuffer
(`requirements/CAP-2.md`, "What hoisting the remote into classes would buy").

**When not to apply it.** Below three values a bundle never pays to hoist,
whatever the node count — an optimiser without that guard made **six of
nine** shipped documents *bigger*. That is the whole "when not to": no class
has a pool term (above; an earlier draft said only layout classes).

**Applied, on the densest document that shipped then**, 2026-09-06 (a TV remote's key page; that remote is gone, its later form is `lumilang/fixtures/samsung_keys_flat.lumi.json`). `lumilangcheck` had
named the edit — *"written on all 18 nodes that reference 'key' and on no
others — moving it into 'key' costs nothing and saves 221 value(s)"* — and
the saving is in the **document**, not the pool `[host, real LVGL]`:

| `samsung_tv_keys` | before | after |
|---|---:|---:|
| JSON values | 666 | **333** |
| LVGL pool used / high-water | 34,664 / 35,448 | **34,664 / 35,448** |

The pool line is **identical to the byte** on a document that halved.
All three draw byte-identical framebuffers at 320x240, 480x320 and 800x480, both
breakpoints included.

Two things generalise. **Put the shape in the class that is already there**,
not in a `*_box` class beside it (`dense-remote` in
`panel/test/lvglcmp` measures the difference on this document). And **emit
only the classes a document references**: a declaration nothing reads is
document arena like any other value.

*Enforced, partly.* `lumilangcheck` reports, on the node, a property its own
class already sets; it does not recommend hoisting.

## Rule 6 — a screen swap has to fit both documents at once

**A swap peaks at 7,293 bytes of heap against 3,151 resting — +131%** on
grid/24 → grid/39 `[host, wrapped allocator, counted not sampled;
lvglcmp baseline]`:
`lumilang_render()` parses the incoming document *before* releasing the
outgoing one. **The pair** has to fit; two 20 KB documents that each fit do
not necessarily swap.

**When not to apply it.** Only where both are large, and only in the general
heap: lumilang deletes the outgoing widget tree before building the replacement
(`CAP-1`), so its **pool** peak on a swap is **49,664 B against a
hand-written arm's 74,888 — 34% lower**.

*Not enforced, and cannot be.* Which document follows which is the fleet's
navigation, not any one file's.

## Rule 7 — two font roles carry twenty glyphs, and two more nothing reaches

`display` and `numeral` are **20 glyphs each** — `0-9 : . , -` en-dash,
degree, `%`, `+` and a space `[esp32s3, read off the faces' own cmap
tables]`. A letter in one does not fail: it falls through to `montserrat_14`
and renders **at 14 px inside a 62 px line**.

`icon` and `icon-fill` are the only two roles **absent from `ROLE_LADDER`**,
so naming one is the only path that reaches `icons_regular_24` +
`icons_fill_24`, **27,565 B of flash**. Their 70 glyphs are Phosphor
Private-Use-Area codepoints (`0xE012–0xECD6`) and **the Phosphor name table
is not in this repository**: authoring is by raw codepoint.

**When not to apply it.** Flash is 46% free: a rendering rule with a flash
footnote. Just do not name `icon`/`icon-fill` by accident.

*Enforced, partly.* `lumilangcheck` reports a non-digit character in literal
text at `display` or `numeral`.

**What it cannot check.** The device's text size preference steps roles along
`caption → label → body → title → numeral → display`, so `"font": "xl"`
resolves to `title` today, **`numeral` at scale ≥ 1.118**, **`display` at ≥
1.5625** (`scaled_role()`) — a heading of letters at `xl` is **one device
setting away** from the 14-px fallback. Nothing shipped calls
`lumilang_set_scale()` yet; `UI-7` says it will. The device decides, not the
document.

## Rule 8 — a shadow costs the area it reaches, and a moving one repaints that area again

**A 20 mm card's shadow (`shadow-blur` 10, `shadow-y` 6) adds 0.44 M instructions to its first draw on esp32c3 and 0.29 M on
esp32s3, +93 % and +77 %** `[QEMU -icount, 240 round]`; the same look from three stacked boxes adds 0.76 M and 0.53 M and
804 B of pool where the shadow adds 28 to 56. Dragged, the card's step costs 0.75 M on c3 against 0.22 M bare: the repaint is
the old and new reach, 24,624 px flushed for 4,716 changed. The cost follows the reach (offset + spread + blur), so shorten
the blur before the node count.

**When not to apply it.** A hand that moves every second on a board with no `cache` under it: a tick of the watch_braid face
costs 6.07 M on c3 (2.4 frames) with three shadowed hands, 5.42 M with seven stacked polygons and 3.64 M with none, which is
811 to 896 instructions per repainted pixel of what lies under the hand. There the stacked polygons are 12 % cheaper and the
shadow is 1.5 KB of heap lighter.

*Enforced, partly.* `lumilangcheck` refuses a shadow on `ticks` and on a polyline, and charges 56 B of pool a shadowed node; it
does not price the reach.

## Rule 9 — a vector path costs its first draw, not its frames

**Twelve Material Design icons at 40 px as `path`s draw in 1.23 M instructions, 0.10 M an icon; the same twelve as inline
A8 images in 0.20 M** `[host x86-64, callgrind, render_harness, 480x320]`; neither draws again while nothing moves (a 3 s
tick drew the twelve once). Building them reads each `d` once, 0.38 M for the twelve. A path keeps 16 B, 4 B a point and
1 B a command (median panel icon 189 B, plus its `d` in the document, median 322 B), and a screen with any path keeps one
edge buffer of the polygon rasteriser's edges, 52 B each, sized to the most edges one draw cut (a 24 px panel icon cuts
53 at the median, 320 at most: 2.8 KB and 16.6 KB; at most 1,024 edges, 53 KB, past which curves are cut coarser).
A document's strings stop at 64 KB, about 200 median icons. The feature costs 3,928 B of esp32c3 image and 3,176 B of esp32s3
`[plugc build, flashcost's ship set, IDF v6.1, -Os, against main 94dd971]`.

*Enforced, partly.* `lumilangcheck` refuses more than 255 commands a path; it does not price the draw.

## What no check can decide

So the absence of a warning is not read as approval:

- **Whether a state change actually happens** — Rule 3 counts conditions;
  flip rate is traffic.
- **Whether a repeated bundle is the honest way to write a screen** — Rule 5
  warns, never fails.
- **Whether a list is scrolled** — Rule 4's exception.
- **Which document follows which** — Rule 6 needs the pair.
- **Whether a device will ever be set to a larger text size** — Rule 7.
- **Whether a state field is needed** — Rule 2 prices, does not judge.

The checks warn rather than refuse: **an inefficient document is still a
correct one, and a check that refuses over efficiency is a check somebody
routes around.**
