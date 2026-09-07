# Authoring for the budget

`SPEC.md` is what a lumilang document *means*; `TOUCH.md` is what a finger
imposes on it; this file is what a document *costs*. Every mistake below
renders correctly — no picture, tree dump or post-render report tells an
author which document they wrote. **The audience is whoever writes a
`.lumi.json`, including the server that generates one.**

**What binds.** **36–47 KB of free internal DRAM** with Wi-Fi up `[esp32s3,
measured]`, plus a separate **96 KB LVGL pool**, also internal DRAM, with a
hard ceiling `budget_check()` refuses documents against. Flash is **46%
free** `[esp32s3 link, measured]` and not the constraint. Internal DRAM
outranks flash; of the two DRAM arenas the pool has the ceiling and the heap
is bigger.

**Every rule carries a measured number, its tier, the case where it does not
apply, and whether `lumilangcheck` enforces it. A rule with no number is not in
this file.**

## Rule 1 — a byte of document is about eight bytes of internal DRAM

**7.81, 8.10 and 8.02 bytes of ESP internal DRAM per byte of document**, over
four documents from 434 to 3,213 bytes, read from `esp_get_free_heap_size()`
on a non-tracing image `[qemu esp32c3, measured]`. Held for the life of the
screen and past it: `on_screen_deleted()` frees none of it, so a `list/50`
screen leaves **25,696 bytes still held with no screen up** `[host]` until the
next render. A 2 KB document is about 17 KB on the board — a third to a half
of free internal DRAM — for one screen.

The retained set is exactly three things `[host + qemu, allocation-site
attribution]`:

| | per unit `[qemu esp32c3]` | why |
|---|---|---|
| one JSON value | **44 B** | one `cJSON` struct, 40 B, in a TLSF block of 44 |
| one string — every object **key** and every string **value** | **16 B** | `parse_string()` copies each into its own allocation; a shipped document's strings average five characters and cannot be given less than a 16-byte block |
| one byte of the file, whitespace included | **1 B** | `dup_txt()` keeps the document verbatim so a refused render can be undone (`DEV-9`) |

A grid key — one button object with six members — is **7 values and 12
string copies**, **572 bytes**, against **574.8** measured. The counts are
identical on both tiers; only the price moves.

**So the rule is "send fewer JSON values", not "make the file smaller".** One
value returns about **60 bytes**; one byte of whitespace returns **one**.
Minifying is 7–12% of retained cost — the small half.

**When not to apply it.** Not by deleting `id`s: an id is about 60 bytes and
is what the post-render report (`SPEC.md` §8), `@@FEV` and every `uicheck`
rule name a widget by.

*Enforced.* `lumilangcheck` prices every document at the target's allocator,
prints the figure and its share of free DRAM, and refuses against a manifest
carrying `doc_dram_bytes`. It reproduces the measurement: 7.00 values and
12.00 strings per grid key, 16,684 B and 37,276 B on grid/24 and grid/60.

## Rule 2 — the state is charged with the document, and on a list it is the larger half

**102 of `list/50`'s 137 retained cJSON nodes belong to the state array, not
the document** `[host, allocation-site attribution]`, and the larger `dup_txt`
allocation is the state's. Rule 1's 44 and 16 bytes apply to what the server
pushes as state; a fix aimed only at the document leaves three quarters of
that screen's cost standing.

**When not to apply it.** The state is the data. What the rule rules out is
sending fields the document does not read.

*Enforced, partly.* `lumilangcheck --state` prices the state with the document;
it says what a field costs, not whether it is needed.

## Rule 3 — make a state change move values, not structure

**The most actionable rule in the format.** Since `DEV-3`, a state-only
change on a recordable document calls only the setters whose values moved:

| a state change on a 51-widget screen | Ir | `[host, real LVGL 9.4.0, callgrind, -Os]` |
|---|---|---|
| **patched** — values moved, nothing else | **30,218** | 2.60× a hand-written `lv_label_set_text()` |
| **rebuilt** — the whole tree again | **7,332,335** | 244× the patched render |

The patched render moves the LVGL pool by **exactly zero** bytes; a rebuild
moves it by 56–80.

**Four constructs take a document off that path for every render, all
visible in the file**: an `each` anywhere; a `layers` array; a verb bound out
of the state (`{"on":{"tap":{"emit":{"$":…}}}}`); more than **32** bound
properties (the renderer's recording table). A fifth — **a conditional
resolving differently**, a bound `hidden` or a conditional style — costs the
full rebuild only on the render where it *flips*.

Bind the value that changes. A row that appears and disappears twice a second
is a rebuild twice a second; the same row with a bound `text` is 30,218
instructions.

**When not to apply it.** A list *is* a list, a modal *is* a modal; that
rebuild is correct. A conditional style pays only on the flip: on for an hour
and off for an hour is twice a day.

*Enforced.* `lumilangcheck` decides all four from the document and names which
fired. The fifth's *frequency* is fleet traffic, not a file, so it counts the
conditions and prices one flip.

## Rule 4 — `each` for a long or a variable-length list; write a short fixed one out

Both forms swept at every N from 1 to 35, same rows on the glass; three
crossovers in three arenas `[host, real LVGL 9.4.0, callgrind +
lv_mem_monitor() + massif]`:

| | crossover | below it |
|---|---|---|
| LVGL pool | **N = 6** | an `each` **costs** pool: **+2,424 B at N = 4**, one hidden never-shown copy of the row (`virt_measure()`'s template holder), resident for the life of the screen |
| instructions, first render | **N = 5** | an `each` costs **+629,694 Ir** a render at N = 4 |
| general heap | **N = 2** | above two rows an `each` **saves** heap, because a literal list repeats the whole row object per item: **+3,254 B an item against a virtualised list's +427** |

Below six rows **an `each` mostly moves internal DRAM from one arena to the
other**. On the four-row fixtures `lumilang/fixtures/short_each.lumi.json` and
`short_literal.lumi.json`, **byte-identical framebuffers**
(`d38830d3c6d9b30b`, both):

| four rows, `[host, real LVGL 9.4.0, -Os]` | `each` | literal | Δ |
|---|---|---|---|
| build, Ir | 3,213,903 | 3,097,394 | `each` **+116,509** (+3.8%) |
| LVGL pool, used | 14,264 | 12,344 | `each` **+1,920** |
| general heap held | 8,677 | 14,118 | `each` **−5,441** |

Part of the heap column is Rule 1's whitespace term (2,997 B against 1,450);
minified and priced at the *target's* allocator the gap narrows to
**3,280 B** and does not close, because the literal parses 39 more JSON
values. The pool column does not move with formatting.

**What settles it is Rule 3:** an `each` is the renderer's fallback 4, so the
document rebuilds its whole tree on *every* state change — 7,332,335
instructions against 30,218 — for a net two kilobytes.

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

*Enforced, both directions.* `lumilangcheck` reports an `each` whose realised
row count is below six, and a run of six or more structurally identical
siblings written out — priced per document at this target's allocator,
counting only the rows' shared *structure*.

## When a property belongs in a class

A style property a document's own classes could carry is written **once, in
the class**: a property restated on twenty nodes is twenty copies in RAM for
the life of the screen. `lumilangcheck` reports the exceptions; its docstring
carries the arithmetic.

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
| one extra **style entry** on an object — i.e. one more name in its `s` | **+6.8%** |
| one extra **property** inside a style already on the object | **+1.3%** |

Five to one, because `get_prop_core()` walks `obj->styles` and checks each
entry's `has_group` bitmask: length dominates. Entries per object is an
authoring choice, not a scaling term — flat at **≈1** across a 10× range of
screen size (clock 0.58, keypad 0.89, wide 0.74). **A fat class is nearly free
per read; a look split into three thin classes is not.**

**This is an authoring rule, not a renderer's.** The **−24,096 B** of
internal DRAM quoted for the style-class format change is measured **between
the shipped flat document and a hoisted fixture**; landing the format bought
**zero bytes** until documents were rewritten, and **only 2 of the 9 shipped
documents benefited as they stood** (−40% and −27% of their values; the other
seven, 0) `[host]` — both the Samsung remote's. Hoisting its repeated shape
into its classes is **666 → 399 JSON values and −15,516 B held** while the
screen is up, **zero** in the LVGL pool, byte-identical framebuffer
(`requirements/CAP-2.md`, "What hoisting the remote into classes would buy").

**When not to apply it.** Below three values a bundle never pays to hoist,
whatever the node count — an optimiser without that guard made **six of
nine** shipped documents *bigger*. That is the whole "when not to": no class
has a pool term (above; an earlier draft said only layout classes).

**Applied, on the densest document that ships**, 2026-09-06. `lumilangcheck` had
named the edit — *"written on all 18 nodes that reference 'key' and on no
others — moving it into 'key' costs nothing and saves 221 value(s)"* — and
the saving is the **document arena**, not the pool `[host, real LVGL; arena
figures lumilangcheck's esp32c3-calibrated allocator]`:

| `samsung_tv_keys` | before | after |
|---|---:|---:|
| JSON values | 666 | **333** |
| retained internal DRAM | 61,088 B | **29,484 B** |
| …as a share of the board's free DRAM | **127–166%** | 61–80% |
| LVGL pool used / high-water | 34,664 / 35,448 | **34,664 / 35,448** |

The pool line is **identical to the byte** on a document that halved.
`pairing` moved 28,516 → 18,176 B and `offline` 9,844 → 8,968 B; all three
draw byte-identical framebuffers at 320x240, 480x320 and 800x480, both
breakpoints included.

Two things generalise. **Put the shape in the class that is already there**,
not in a `*_box` class beside it (`shipped-remote-multiclass` in
`panel/test/lvglcmp` measures the difference on this document). And **emit
only the classes a document references**: a declaration nothing reads is
document arena like any other value.

*Enforced.* `lumilangcheck`'s style-duplication rule, with the guard above as
its threshold. It **prints** the LVGL pool break-even, for whoever reopens
the sharing question, and **does not gate** on it: it prices a renderer that
shares an `lv_style_t`, and even there gating would trade tens of bytes of
internal DRAM for single bytes of a static slab — the document term is 20–60×
the larger where the two disagree.

## Rule 6 — a screen swap has to fit both documents at once

**A swap peaks at 39,391 bytes of heap against 25,638 resting — +54%** on
grid/24 → grid/39 `[host, wrapped allocator, counted not sampled]`:
`lumilang_render()` parses the incoming document *before* releasing the
outgoing one. **The pair** has to fit; two 20 KB documents that each fit do
not necessarily swap.

**When not to apply it.** Only where both are large, and only in the general
heap: lumilang deletes the outgoing widget tree before building the replacement
(`CAP-1`), so its **pool** peak on a swap is **44,408 B against a
hand-written arm's 66,824 — 33% lower**.

*Not enforced, and cannot be.* Which document follows which is the fleet's
navigation, not any one file's.

## Rule 7 — two font roles carry twenty glyphs, and two more nothing reaches

`display` and `numeral` are **20 glyphs each** — `0-9 : . , -` en-dash,
degree, `%`, `+` and a space `[esp32s3, read off the faces' own cmap
tables]`. A letter in one does not fail: it falls through to `montserrat_14`
and renders **at 14 px inside a 62 px line**.

`icon` and `icon_fill` are the only two roles **absent from `ROLE_LADDER`**,
so naming one is the only path that reaches `icons_regular_24` +
`icons_fill_24`, **27,565 B of flash**. Their 70 glyphs are Phosphor
Private-Use-Area codepoints (`0xE012–0xECD6`) and **the Phosphor name table
is not in this repository**: authoring is by raw codepoint.

**When not to apply it.** Flash is 46% free: a rendering rule with a flash
footnote. Just do not name `icon`/`icon_fill` by accident.

*Enforced, partly.* `lumilangcheck` reports a non-digit character in literal
text at `display` or `numeral`, and the flash a named icon role pulls in.

**What it cannot check.** The device's text size preference steps roles along
`caption → label → body → title → numeral → display`, so `"font": "xl"`
resolves to `title` today, **`numeral` at scale ≥ 1.118**, **`display` at ≥
1.5625** (`scaled_role()`) — a heading of letters at `xl` is **one device
setting away** from the 14-px fallback. Nothing shipped calls
`lumilang_set_scale()` yet; `UI-7` says it will. The device decides, not the
document.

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
