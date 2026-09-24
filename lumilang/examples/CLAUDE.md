# lumilang/examples/ — writing the docs

`INDEX.md` says what this directory is; this file says how each example's
`generate.py` comments and `NOTES.md` should read.

## NOTES.md ships to a public reader — write it like that

`NOTES.md` renders directly on the public docs site, next to the live
document a person is looking at. Its reader is someone designing a LumiLang
document of their own. They have never seen this repository's register,
its checkers, its PR history, or its issue tracker, and none of that
should leak in front of them. Three things are purged on sight, no matter
how small the file is otherwise:

1. **A requirement, issue or PR reference** (`UI-47`, `#774`, `PLG-92`,
   and the like) — this repo's own internal bookkeeping, meaningless and
   distracting to a reader who is not maintaining it.
2. **Any testing or checker tool** (`lumilangcheck`, `uicheck`, `TOUCH-14`,
   `harness.py`, a `test_*.py` file) — how this repository verifies its
   own examples is not something a document author needs to know to use
   the format.
3. **A command to run** (`python3 generate.py`, `sh ../render.sh ...`) —
   a reader on the docs site cannot run one anyway; regenerating an
   example is a maintainer's task, not a reader's (see the bottom of this
   file for those).

A file that's already short is not exempt — `line-gauge/NOTES.md` was 213
words and still carried two requirement IDs and a `Look at` section that
was three shell commands.

## What actually belongs

Its reader wants three things: what this example demonstrates, what it
costs, and what the picture in front of them shows. Nothing else earns a
place.

- **What this demonstrates** — a short list of facts about the *document*
  that a reader could not get from staring at the picture alone: which
  property does the interesting work, what it composes with, why it's
  built the way it is. Each one a real, standalone fact, not a fragment of
  a sentence about the mechanism next to it.
- **What it costs** — a plain, current-state snapshot of what this
  document holds in memory right now: how much it holds live, its peak
  while building, and LVGL's own shared pool (used and its own high-water
  mark) - real numbers off a real measurement tool, every example, not
  just the dense ones. This is a different, defensible category from the
  historical byte-ledger this file's own rewrite cut everywhere else: one
  current fact about the document, stated once, not a delta chain of "down
  from X once Y happened." No tool name, no requirement ID, same as
  everywhere else in this file.
- **Look at** — one or two sentences describing what the rendered picture
  actually shows, so a reader can tell a correct render from a broken one
  without running anything themselves. Never a command.

Not a decision log: not "the version before this put X, so Y instead,"
not a bug walked through step by step, not a rejected approach argued
against before the one that shipped. That reasoning is real and worth
keeping — it just belongs in the PR that made the change, not in a file
whose only reader is someone who wants to use the format, not
relitigate how it got this way.

## More sections are earned by real complexity, not decoration

Most examples need only the three sections above. A genuinely more complex
document earns a genuinely more useful structure — three precedents:

- **`espresso/`** demonstrates six motion roles and adapts across six
  panels in one document. Splitting "what this demonstrates" into the
  *capabilities* (what moves and why), a **"designing one document for N
  panels"** section (the responsive rules a reader would otherwise have
  to reverse-engineer from the JSON), and a **"facts worth knowing before
  you bind a value"** section (real gotchas about how bindings resolve -
  units, magnitude precision, why a control isn't just a bound label)
  makes each of those three questions answerable on its own, rather than
  one long undifferentiated list.
- **`heatpump/`** hit three real renderer limitations while it was being
  built - a relatively-sized shape needing a real layout ancestor, a
  container not sizing to its own content, two size classes silently
  overlapping. These are load-bearing facts a reader designing a document
  like this one will hit too; keep the fact and the fix, cut how it was
  found ("hit four times independently," "confirmed by direct testing")
  - the finding process is real work, but it's the PR's story, not the
  document's.
- **A real measurement that contradicts what a property's name implies**
  (`heatpump/`'s flow/return gradient, which passes through only 8 distinct
  colours across its own width and barely separates from a flat fill) is
  worth a sentence beyond the plain snapshot - stated as the fact it is,
  not hidden because it's unflattering.

Adding a section is still adding prose: only do it when the question it
answers is one a reader of *this* example actually has, and the plain
"what this demonstrates" / "look at" shape can't answer it on its own.

## generate.py's own comments

A comment states what is non-obvious about a property or value choice, in
one line — not the alternatives it beat. `# Inside panel/PARTITIONS.md's
esp32 OTA slot (1,900,544 B).` earns its place; three sentences comparing
`fill`/`%` against millimetres, with the render_harness refusal quoted,
does not — cut to `# millimetres, not percent: a relative w/h draws
nothing on ticks/needle`. A docstring says what a function does and why
it's shaped that way now; it is not a changelog of what it used to do.
`generate.py` is a maintainer-facing file, not a public one — a
requirement ID here is fine; a paragraph re-litigating a since-merged
decision is not, for the same reason it isn't in `NOTES.md`.

## Where the rest goes

The narrative history — what broke, what was tried and rejected, a
measured before/after — goes in the PR description that made the change.
That is already the right home for it: dated, found by `git log` on the
file, and it does not have to stay accurate as the document keeps
changing after it. `research/README.md`'s own rule is the one exception:
once a *register entry* cites a `~/research/` report as evidence for a
`next`/`done` claim, that report is committed to `research/`. A worked
example here is plain documentation, not a register entry — it has
nothing to cite a report from.

## A real before/after — measured, not assumed

`wc -w`, across all ten `NOTES.md` files, before this pass's HEAD vs. the
rewrite:

| | before | after | cut |
|---|---|---|---|
| combined, all 10 `NOTES.md` | 7,411 | 2,754 | **62.8%** |

Two files carried nearly all of it: `espresso/NOTES.md` (3,274 → 785,
76%) and `heatpump/NOTES.md` (1,968 → 423, 78.5%) had gone untouched by
an earlier pass on the other eight, and had grown into exactly the
decision-log/checker-citation shape this file warns against - proof this
rule needs applying to *every* example, including the ones that look
done. The other eight had already been cut once; this pass mainly
removed requirement IDs, checker mentions and commands the first pass
missed, landing more modestly (10-40%) since there was less narrative
left to find.

Not every file should hit 80%. A short, already-lean file (`bar-progress`
at 113 words) has nowhere near as far to fall as a file that had become a
decision log; report the real number, not a target restated as achieved.

## Regenerating an example

This is for whoever is editing a `generate.py`, not for `NOTES.md` - it
never belongs there.

    python3 generate.py            # (re)writes the .lumi.json + state
    python3 generate.py --check    # CI's shape: diff + validate, write nothing
    sh ../render.sh <name>         # every geometry in renders.conf

## No register entry

This file documents a convention, the way `lumilang/CLAUDE.md` and
`panel/CLAUDE.md` do — it needed no `requirements.yml` entry when written,
and neither does this one.
