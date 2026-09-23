# lumilang/examples/ — writing the docs

`INDEX.md` says what this directory is; this file says how each example's
own `generate.py` comments and `NOTES.md` should read. A 2026-09-23 pass
found most of them written as a decision log instead of documentation: a
docstring narrating "`fill`/`%` were tried first and do not work here...
verified by rendering, not assumed", a `NOTES.md` walking a header-bbox
crop bug through its own root cause. Real investigation, wrong home.

## NOTES.md is for a future document author, not a codebase archaeologist

Its reader wants two things: what this example demonstrates, and how to
look at it. Nothing else earns a place.

- **What this demonstrates** — a short list of facts about the *document*,
  each one a document author could not get from reading `generate.py`
  alone: which property does the interesting work, what it composes with,
  what a reader would otherwise not notice in the rendered picture.
- **Look at** — the commands (`python3 generate.py`, `python3 generate.py
  --check`, `sh ../render.sh <name>`) and, in one or two sentences, what
  the resulting picture actually shows — so a reader can tell a correct
  render from a broken one without running anything.

Not a decision log: not "the version before this put X, so Y instead", not
a bug walked through step by step, not a rejected approach argued against
before the one that shipped. That reasoning is real, it just belongs in
the PR that made the change (see below) — a `NOTES.md` documenting the
*document* answers "what is this"; a PR description documenting the
*change* answers "why does it look this way now", and conflating the two
makes the file both harder to read as an explanation and stale the moment
the document changes again.

## generate.py's own comments

A comment states what is non-obvious about a property or value choice, in
one line — not the alternatives it beat. `# Inside panel/PARTITIONS.md's
esp32 OTA slot (1,900,544 B).` earns its place; three sentences comparing
`fill`/`%` against millimetres, with the render_harness refusal quoted,
does not — cut to `# millimetres, not percent: a relative w/h draws
nothing on ticks/needle`. The module docstring names what the example
demonstrates and its issue/requirement; it is not a changelog of what the
document used to look like or which POC-marked feature was since removed
from it.

## Where the rest goes

The narrative history — what broke, what was tried and rejected, a
measured before/after — goes in the PR description that made the change.
That is already the right home for it: dated, found by `git log` on the
file, and it does not have to stay accurate as the document keeps changing
after it. `research/README.md`'s own rule is the one exception: once a
*register entry* (`requirements/<ID>.md`) cites a `~/research/` report as
evidence for a `next`/`done` claim, that report is committed to
`research/`. A worked example here is plain documentation, not a register
entry — it has nothing to cite a report from, so this material does not
need a `~/research/` report of its own; the PR description is where it
already lived and where it stays. (This pass moved nothing there: every
cut sentence recorded a decision from a change already merged, already
described in the PR that made it — nothing new was investigated, so
nothing new needed a report.)

## A real before/after — measured, not assumed

`wc -w`, before this pass's HEAD vs. the rewrite, across the eight
directories touched (`bar-progress`, `carousel`, `clock-face`,
`energy-flow`, `line-gauge`, `scale-gauge`, `tank-fill`, `window-blinds`;
`espresso/` and `components.py` were mid-fix elsewhere and are not in this
count):

| | before | after | cut |
|---|---|---|---|
| `generate.py` comment/docstring words | 2,281 | 1,344 | 41.1% |
| `NOTES.md` words | 6,254 | 2,170 | 65.3% |
| combined | 8,535 | 3,514 | **58.8%** |

Not 80%. The heavily-narrated files came closest to it -
`clock-face/NOTES.md` 1,438 → 362 (74.8%), `window-blinds/NOTES.md` 1,412
→ 371 (73.7%), `carousel/NOTES.md` 1,114 → 296 (73.4%), each after cutting
a full decision-log section (a sweep-table derivation, a "does NOT carry
over" comparison against two deleted prior versions, a runtime-harness
verification transcript). The already-lean files did not: `line-gauge/
generate.py`'s comments were 70 words before and 70 after — already one
line per non-obvious choice, nothing left to cut without deleting a fact;
`energy-flow/NOTES.md` (600 → 366, 39%) is mostly bullets stating a
distinct, load-bearing property of the document, not restatement. Forcing
a rounder number on either would have cut content, not narration — the
same trap `doc-diet`'s own §7 names for reference-dense files. Report the
real number.

## No register entry

This file documents a convention, the way `lumilang/CLAUDE.md` and
`panel/CLAUDE.md` do — it needed no `requirements.yml` entry when written,
and neither does this one.
