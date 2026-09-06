# Authoring for the budget

`SPEC.md` is what a lumilang document *means*, and it is the only place that says
what one may contain; `TOUCH.md` is what a finger imposes on it. This file is
what a document *costs*, and it exists because every one of the mistakes below
renders correctly — a wasteful document and a careful one put the same pixels
on the glass, so nothing in the picture, the tree dump or the post-render
report will ever tell an author which one they wrote.

**The audience is whoever writes a `.lumi.json`, and that includes the server
that generates one.** A rule here is a rule for both.

**What actually binds, stated once, because every rule below is priced against
it.** The panel has **36–47 KB of free internal DRAM** with Wi-Fi up
`[esp32s3, measured]`, and a separate **96 KB LVGL pool**, also internal DRAM,
with a hard ceiling that `budget_check()` refuses documents against. Flash is
**46% free** `[esp32s3 link, measured]` and is not the constraint. So a rule
that saves internal DRAM outranks one that saves flash, and where the two
arenas of internal DRAM disagree, the pool is the one with a ceiling and the
general heap is the one that is bigger.

**Every rule below carries a measured number, the tier it was taken on, and
the case where it does not apply. A rule with no number is not in this
file.** Where a rule is one `lumilangcheck` enforces, it says so; where a
machine cannot decide it, it says that instead and says why.

## Rule 1 — a byte of document is about eight bytes of internal DRAM

**7.81, 8.10 and 8.02 bytes of ESP internal DRAM per byte of document**, over
four documents from 434 to 3,213 bytes, read from `esp_get_free_heap_size()`
on an ordinary non-tracing image `[qemu esp32c3, measured]`. The renderer
holds it for the life of the screen, and past it: `on_screen_deleted()` frees
none of it, so a `list/50` screen leaves **25,696 bytes still held with no
screen up** `[host]`, released only by the next render.

That is the headline authoring fact. A 2 KB document is about 17 KB on the
board — a third to a half of the free internal DRAM — for one screen.

**Where the eight comes from, because the shape moves it.** The retained set
is exactly three things and there is no fourth `[host + qemu, allocation-site
attribution]`:

| | per unit `[qemu esp32c3]` | why |
|---|---|---|
| one JSON value | **44 B** | one `cJSON` struct, 40 B, in a TLSF block of 44 |
| one string — every object **key** and every string **value** | **16 B** | `parse_string()` copies each into its own allocation; a shipped document's strings average five characters and cannot be given less than a 16-byte block |
| one byte of the file, whitespace included | **1 B** | `dup_txt()` keeps the document verbatim so a refused render can be undone (`DEV-9`) |

A grid key — one button object with six members — is **7 values and 12 string
copies**, which is **572 bytes**, against the **574.8** measured. Those counts
are identical on both tiers: only the price moves.

**So the actionable form of the rule is not "make the file smaller". It is
"send fewer JSON values".** Deleting one value returns about **60 bytes**;
deleting one byte of whitespace returns **one**. Minifying is worth having —
it is 7–12% of a document's retained cost — and it is the small half.

**When not to apply it.** Not by deleting `id`s. An id is one string, about
60 bytes, and it is what the post-render report (`SPEC.md` §8), `@@FEV` and every
`uicheck` rule name a widget by; a screen whose widgets cannot be named costs
more to debug than 60 bytes buys.

*Enforced.* `lumilangcheck` prices every document at the target's own allocator
and prints the figure and its share of the board's free DRAM, and refuses
against a manifest carrying `doc_dram_bytes`. The check reproduces the
measurement it comes from: 7.00 values and 12.00 strings per grid key, and
16,684 B and 37,276 B on grid/24 and grid/60 against the same two figures in
the attribution report.

## Rule 2 — the state is charged with the document, and on a list it is the larger half

**102 of `list/50`'s 137 retained cJSON nodes belong to the state array, not
to the document** `[host, allocation-site attribution]`, and the larger of the
two `dup_txt` allocations is the state's.

So Rule 1's arithmetic applies to what the server pushes as state, at the same
44 and 16 bytes a value and a string. A fix aimed only at the document would
leave three quarters of that screen's cost standing.

**When not to apply it.** The state is the data; it is not padding, and
trimming it is a decision about what the screen shows. What the rule rules out
is sending fields the document does not read — those are pure cost.

*Enforced, partly.* `lumilangcheck --state` prices the state with the document.
It cannot tell you which fields are needed; it can tell you what they cost.

## Rule 3 — make a state change move values, not structure

**This is the most actionable rule in the format.** Since `DEV-3` landed, a
state-only change on a document the renderer was able to record re-resolves
the bindings it wrote down and calls only the setters whose values moved:

| a state change on a 51-widget screen | Ir | `[host, real LVGL 9.4.0, callgrind, -Os]` |
|---|---|---|
| **patched** — values moved, nothing else | **30,218** | 2.60× a hand-written `lv_label_set_text()` |
| **rebuilt** — the whole tree again | **7,332,335** | 244× the patched render |

and the patched render moves the LVGL pool by **exactly zero** bytes where a
rebuild moves it by 56–80.

A document does not get that automatically. **Four constructs take it off the
path for every render, whatever the state does, and all four are visible in
the file**: an `each` anywhere in it; a `layers` array; a verb bound out of
the state (`{"on":{"tap":{"emit":{"$":…}}}}`); and more than **32** bound
properties, which is the size of the table the renderer records into. A fifth
— **a conditional resolving differently**, a bound `hidden` or a conditional
style — costs the full rebuild only on the render where it *flips*, and
nothing on the renders where it does not.

So: bind the value that changes. Do not express a change of value as a change
of structure. A row that appears and disappears twice a second is a rebuild
twice a second; the same row with a bound `text` is 30,218 instructions.

**When not to apply it.** A list *is* a list, a modal *is* a modal, and a
document that genuinely needs one should have one — the rebuild is correct,
not a fault. The rule is for the case where an author had a choice and did not
know there was one. And a conditional style is cheap in the steady state: it
costs only on the flip, so a state that is on for an hour and off for an hour
pays twice a day.

*Enforced.* `lumilangcheck` decides all four from the document alone and names
which one fired. It cannot decide the fifth's *frequency* — how often a
condition flips is a property of the fleet's traffic, not of the file — so it
counts the conditions and prices one flip.

## Rule 4 — `each` for a long or a variable-length list; write a short fixed one out

The two forms of a list were swept against each other at every N from 1 to 35,
same rows on the glass either way. There are three crossovers, in three
different arenas — host tier, real LVGL 9.4.0, callgrind plus
`lv_mem_monitor()` plus massif:

| | crossover | below it |
|---|---|---|
| LVGL pool | **N = 6** | an `each` **costs** pool: **+2,424 B at N = 4**, one hidden never-shown copy of the row (`virt_measure()`'s template holder), resident for the life of the screen |
| instructions, first render | **N = 5** | an `each` costs **+629,694 Ir** a render at N = 4 |
| general heap | **N = 2** | above two rows an `each` **saves** heap, because a literal list repeats the whole row object per item: **+3,254 B an item against a virtualised list's +427** |

The pool and the heap disagree below six rows, and the honest statement is
that **an `each` on a short list mostly moves internal DRAM from one arena to
the other**. Measured directly, on the two four-row fixtures
`lumilang/fixtures/short_each.lumi.json` and `short_literal.lumi.json`, which
draw **byte-identical framebuffers** (`d38830d3c6d9b30b`, both):

| four rows, `[host, real LVGL 9.4.0, -Os]` | `each` | literal | Δ |
|---|---|---|---|
| build, Ir | 3,213,903 | 3,097,394 | `each` **+116,509** (+3.8%) |
| LVGL pool, used | 14,264 | 12,344 | `each` **+1,920** |
| general heap held | 8,677 | 14,118 | `each` **−5,441** |

Part of that heap column is Rule 1's whitespace term rather than the list
form: both fixtures are pretty-printed by the same formatter, and a literal
list of four rows is simply a longer file (2,997 B against 1,450). Minified
and priced at the *target's* allocator the gap narrows to **3,280 B** and does
not close, because the literal document really does parse 39 more JSON values.
The pool column does not move with formatting at all.

**What settles it is not either of those columns. It is Rule 3:** an `each` is
the renderer's fallback 4, so a document carrying one rebuilds its whole tree
on *every* state change — 7,332,335 instructions against 30,218 — and a four
row list is exactly the case where that is given up for a net two kilobytes.

**When not to apply it.** Three cases, and each has a number:

- **The list's length varies.** Write the `each`. A literal list cannot
  express a changing length at all, and a changing length rebuilds either way.
- **The list is scrolled.** A virtualised scroll step costs **+3,262,287 Ir**
  over the literal form at N = 10, so one traversal of a ten-row list spends
  the whole first-render saving after **1.6 of its 6 steps**. Above about
  N = 37 the literal arm's own scroll handling catches up, but that is past
  the point where documents are refused.
- **The list is long.** Above six rows there is no trade left: the pool goes
  from **−912 B at N = 6** to **−49,072 B at N = 35**, and a list longer than
  the pool is only possible virtualised.

*Enforced, both directions.* `lumilangcheck` reports an `each` whose realised row
count is below six, and a run of six or more structurally identical siblings
written out — the second priced per document, at this target's allocator, and
counting only the rows' shared *structure*, because what the rows say has to
be expressed either way.

## When a property belongs in a class

A style property a document's own classes could carry is written **once, in
the class** — not on each node that wants it. The renderer holds the parsed
document for the life of the screen, so a property restated on twenty nodes
is twenty copies of it in RAM while that screen is up, and nothing about the
screen says so. `lumilangcheck` reports the exceptions, and its own docstring
carries the arithmetic.

Hoisting is not free, though, and the rule in one line is **hoist fat classes
on repeated nodes; leave thin ones inline.** The cost that decides it is the
document's:

Declaring a class costs `V+1` values and referencing it costs one value a
node, or two where the node already names a class and needs `["old","new"]`.
So `V` values on `n` nodes are worth hoisting when `n·V > (V+1) + 2n` — which
is *never* below three values, whatever `n` is. A pass that ignored this made
six of nine shipped documents bigger.

**And on this renderer there is no second cost on the glass.** That is worth
saying in as many words, because `lumilangcheck` carries the arithmetic for one
and an author who reads it without this paragraph will price a cost that is
not there. A renderer that made each class a single shared `lv_style_t` would
pay a descriptor and a style-list entry per object, so a class of `p`
**paint** properties would only pay from `k = (12 + 5(p+1)) / (5p − 8)` uses
— **14 at p=2, 2 at p=8, and never at p=1** — and a thin class on a handful of
nodes would be worse shared than inline. UI-19 deliberately did not build that
renderer: as `SPEC.md` §5, "What a class costs", says, a class's paint is
written onto each node that references it exactly as it was when a class
carried paint alone. So **the pool term is zero for every class today, paint or layout**,
and the document arithmetic is the whole of the decision. `lumilangcheck` reports
the pool break-even and deliberately does not gate on it, which keeps the
figure in front of whoever revisits the sharing question instead of losing it.

A third cost, in a third place, is rule 5's, below: a class is one more
**entry** on every object that names it, and an entry is +6.8% of the style
read path against a property's +1.3%. That is the number that says to
carry ten properties in one class rather than two in each of five.

Neither figure is a reason to write a colour on a node. There is no way to:
**no node property is a colour, a font, a border or a radius** (`SPEC.md`
§5), so paint reaches a widget through `s` or not at all. The choice these numbers govern
is how many classes to split a look into, not whether to use them.

## Rule 5 — hoist fat classes onto repeated nodes; leave thin ones inline

The arithmetic is in **"When a property belongs in a class"** above, and is not
repeated here. What belongs in this rule is the number that decides how
many classes to split a look into, and the correction that makes the whole
thing an authoring rule rather than a renderer one.

**A class costs CPU by *entries*, not by properties.** Three documents of 122
LVGL objects each, identical structure `[host, real LVGL, callgrind]`:

| | effect on the style **read** path |
|---|---|
| one extra **style entry** on an object — i.e. one more name in its `s` | **+6.8%** |
| one extra **property** inside a style already on the object | **+1.3%** |

Five to one, because `get_prop_core()` walks `obj->styles` and checks each
entry's `has_group` bitmask: length dominates, depth is second order. And
entries per object is an authoring choice, not a scaling term — measured flat
at **≈1** across a 10× range of screen size (clock 0.58, keypad 0.89, wide
0.74).

**So a fat class is nearly free per read, and a look split into three thin
classes is not.** Carry ten properties in one class rather than two in each of
five.

**And the correction that makes this an authoring rule rather than a
renderer's:** the **−24,096 B** of internal DRAM that a style-class format
change is quoted for is measured **between the shipped flat document and a
hoisted fixture**. It is an authoring win. Landing the format buys **zero
bytes** until documents are rewritten, and when that was written **only 2 of
the 9 shipped documents benefited as they stood** (−40% and −27% of their
values; the other seven, 0) `[host]`. This rule is what turns that 24 KB from
potential into real, and the block below is the first instalment: both of
those two are the Samsung remote's, and both have since been rewritten.

Measured once more on a shipped document, and the two arenas separate cleanly:
hoisting the Samsung remote's repeated shape into its classes is **666 → 399
JSON values and −15,516 B held** while the screen is up, and **zero** in the
LVGL pool — same screen, byte-identical framebuffer. The table, and why the
pool figure is structural rather than a rounding accident, is in
`requirements/CAP-2.md`, "What hoisting the remote into classes would buy".

**When not to apply it.** Below three values a bundle never pays to hoist,
whatever the number of nodes — an optimiser without that guard made **six of
nine** shipped documents *bigger*. That is the whole of the "when not to" on
this renderer: **no class has a pool term at all**, because UI-19 landed
class-carried shape without making a class a shared `lv_style_t` — a class's
paint is written onto each node that references it, exactly as before
(`SPEC.md` §5, "What a class costs"). An earlier draft of this rule singled
layout classes out as the ones with a zero pool term; every class has one now, and the
document arithmetic decides on its own.

**Applied, on the densest document that ships.** The Samsung remote's three
documents were hoisted on 2026-09-06, which is what turns the paragraph above
from potential into a figure. `lumilangcheck` had been naming the exact edit for
some time — *"written on all 18 nodes that reference 'key' and on no others —
moving it into 'key' costs nothing and saves 221 value(s)"* — and the saving
is the **document arena**, not the pool `[host, real LVGL; arena figures
lumilangcheck's esp32c3-calibrated allocator]`:

| `samsung_tv_keys` | before | after |
|---|---:|---:|
| JSON values | 666 | **333** |
| retained internal DRAM | 61,088 B | **29,484 B** |
| …as a share of the board's free DRAM | **127–166%** | 61–80% |
| LVGL pool used / high-water | 34,664 / 35,448 | **34,664 / 35,448** |

The pool line is the one to read twice: **identical to the byte**, on a
document that halved. `pairing` moved 28,516 → 18,176 B and `offline` 9,844 →
8,968 B; all three draw byte-identical framebuffers at 320x240, 480x320 and
800x480, both breakpoints included.

Two things that generalise beyond this plugin. **Put the shape in the class
that is already there**, not in a `*_box` class beside it — that is this
rule's own entries-versus-properties finding applied to itself, and
`shipped-remote-multiclass` in `panel/test/lvglcmp` measures the difference on
this very document. And **emit only the classes a document references**: once
a class carries shape it is fat, and a declaration nothing reads is document
arena like any other value.

*Enforced.* `lumilangcheck`'s style-duplication rule, with the guard above as its
threshold. It **carries** the LVGL pool break-even and deliberately **does not
gate** on it — twice over now, since the break-even prices a renderer that
shares an `lv_style_t` and this one does not. It is kept, printed and not
enforced so that the figure is in front of whoever reopens the sharing
question; and even on a renderer that did share, gating on it would trade
tens of bytes of internal DRAM for single bytes of a static slab, the document
term being 20–60× the larger where the two disagree.

## Rule 6 — a screen swap has to fit both documents at once

**A swap peaks at 39,391 bytes of heap against 25,638 resting — +54%** on
grid/24 → grid/39 `[host, wrapped allocator, counted not sampled]`, because
`lumilang_render()` parses the incoming document *before* it releases the
outgoing one.

So the number that has to fit is **the pair**, not the larger of the two. Two
20 KB documents that each fit comfortably do not necessarily swap.

**When not to apply it.** It only bites where both documents are large. And it
is the one place the renderer is *ahead* of hand-written code: lumilang deletes
the outgoing widget tree before building the replacement (`CAP-1`), so its
**pool** peak on a swap is **44,408 B against a hand-written arm's 66,824 —
33% lower**. The overshoot is in the general heap and nowhere else.

*Not enforced, and cannot be.* Which document follows which is a property of
the fleet's navigation, not of any one file. A check would have to be given
the pair.

## Rule 7 — two font roles carry twenty glyphs, and two more nothing reaches

`display` and `numeral` are **20 glyphs each** — `0-9 : . , -` en-dash,
degree, `%`, `+` and a space — and nothing else `[esp32s3, read off the faces'
own cmap tables]`. A document that puts a letter in one of them does not fail:
every letter falls through to `montserrat_14`, so it renders **at 14 px inside
a 62 px line**. Those roles are for numbers and for nothing else.

`icon` and `icon_fill` are the only two roles **absent from `ROLE_LADDER`**,
so the scale ladder can never produce them and a document naming one is the
only path that reaches `icons_regular_24` + `icons_fill_24`, **27,565 B of
flash**. Their 70 glyphs are Phosphor Private-Use-Area codepoints
(`0xE012–0xECD6`) and **the Phosphor name table is not in this repository**,
so nobody can author against them except by raw codepoint.

**When not to apply it.** Flash is 46% free, so this is not a size rule and no
document should be contorted for it — it is a rendering rule with a flash
footnote. The one thing worth doing is not naming `icon`/`icon_fill` by
accident.

*Enforced, partly.* `lumilangcheck` reports a non-digit character in literal text
drawn at `display` or `numeral`, and reports the flash a named icon role
pulls in.

**What it cannot check, and this is the interesting half.** A device's text
size preference steps the roles along a ladder — `caption → label → body →
title → numeral → display` — so a heading written `"font": "xl"` resolves to
`title` today, to **`numeral` at scale ≥ 1.118** and to **`display` at
≥ 1.5625**, read out of `scaled_role()`. A heading of letters at `xl` is
therefore **one device setting away** from the same 14-px fallback. Nothing in
the shipped image calls `lumilang_set_scale()` yet, so the path is cold; `UI-7`
states the preference as intended product behaviour, so it will not stay cold.
A check cannot fire on this, because whether it happens depends on a device's
setting and not on the document.

## What no check can decide

Said plainly, so that the absence of a warning is not read as approval:

- **Whether a state change actually happens.** Rule 3 prices a rebuild and
  counts the conditions that cause one; how often the fleet flips them is
  traffic, not a file.
- **Whether a repeated bundle is the honest way to write a screen.** Rule 5's
  check warns and never fails, for this reason.
- **Whether a list is scrolled.** Rule 4's exception turns on it and no
  document says.
- **Which document follows which.** Rule 6 needs the pair.
- **Whether a device will ever be set to a larger text size.** Rule 7's ladder.
- **Whether a state field is needed.** Rule 2 can price it and cannot judge it.

Every one of those is a place where the number is real and the judgement is a
person's. The checks cover the rest, and they warn rather than refuse:
**an inefficient document is still a correct one, and a check that refuses
over efficiency is a check somebody routes around.**
