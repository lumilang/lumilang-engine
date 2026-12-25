# lumilang/examples/ — writing the docs

`INDEX.md` says what this directory is; this file says how each example's
`generate.py` comments and `NOTES.md` should read. An example ported to
`@lumilang/scenes` has a `generate.mjs` of four lines instead, and its generator
is a registry entry there (pure JavaScript: no clock, file, network or environment).

## An example earns its place by what it tests

This directory is the measurement corpus as well as the showcase, and every
document here is rendered, checked and measured on every change for as long as
it stays. So adding one is a standing cost, and it is paid by coverage:

- Before adding an example, say which coverage it adds that no existing example
  gives: a property, a composition, a path through the renderer, a refusal, a
  budget edge, a board that nothing else reaches. `INDEX.md` and
  `check_boards.py --all` are how you find out, not memory.
- Coverage no existing example gives is the whole test. Looking good is not one,
  and neither is being asked for.
- A screen built to be shown rather than to be measured belongs in the website's
  gallery (`lumilang-web`), which draws documents from here but may also hold its own.
- An example that turns out to test nothing another already tests is removed, not
  kept for sentiment. Check `benchmarks/band.json`, the cap digests, the practice
  baseline and `representative.json` before claiming one carries weight: a
  document in none of them moves no figure anyone reads.

## NOTES.md ships to a public reader

`NOTES.md` renders on the public docs site beside the live document. Its
reader designs LumiLang documents and has never seen this repo. Never in it:

1. A requirement, issue or PR reference (`UI-47`, `#774`).
2. A testing or checker tool (`lumilangcheck`, `uicheck`, `harness.py`).
3. A command to run.

## What belongs

- **What this demonstrates** — facts about the document the picture alone
  doesn't show: which property does the work, what it composes with.
- **What it costs** — current live memory, peak while building, and LVGL's
  pool (used and high-water), measured. One snapshot, no history.
- **Look at** — one or two sentences on what a correct render shows.

No decision log, bug walkthrough or rejected approaches. A further section
only where the example's complexity needs it (`espresso/`: designing for N
panels, facts before binding a value; `heatpump/`: renderer limits a reader
will hit, stated as fact and fix).

## generate.py's own comments

One line stating what is non-obvious about a property or value: `#
millimetres, not percent: a relative w/h draws nothing on ticks/needle`.
Not the alternatives it beat. Requirement IDs are fine here.

## Regenerating an example

    python3 generate.py            # (re)writes the .lumi.json + state
    python3 generate.py --check    # CI's shape: diff + validate, write nothing
    node generate.mjs [--check]    # a ported example: the same two modes
    node generate.mjs --print      # a ported example's document with its `_comment` notes
    sh ../render.sh <name>         # every geometry in renders.conf
    python3 ../renderlock.py update [name...]  # render.sh, then those examples' renders.lock lines; CI fails a stale PNG
    python3 check_boards.py --all [--write]   # every example on every board; a refusal on a board is held in boards.json

A document kept past the device's budget on purpose (examples may exceed a
board to show where the architecture has to grow) goes in the example's
`over_budget/`, passed as `main(..., over_budget=...)`: `--check` then
requires lumilangcheck to refuse it on its budget alone, and INDEX.md says so.

A class one node uses is that node's `style` instead; `check_examples.py`
refuses it, and a class nothing uses (UI-52).

A check only one example needs sits beside it and runs in CI's `os-e2e`
(`espresso/test_corner.py`, `watch-launcher/test_launcher.py` and `test_tap.mjs`,
`thermostat/test_thermostat.mjs`, `animations/test_animations.mjs`, `room_scene/test_room.mjs` and `test_room.py`,
`room_glass/test_room.mjs` and `test_room.py`, `room_iso/test_room.py`,
`room_pixel/test_room_pixel.py`, `garden/test_garden.py`).

`<name>.bench.json` beside an example is its benchmark suite (MEA-16, `tools/framebench.py`): named cases, the first being the panel grid's fixed case.

CI's per-example checks run the examples in `representative.json` (one per kind of behaviour) and those a change touches; add an example there only when it exercises something no listed one does.

`check_docs.py` (CI validate, `--help`) runs lumilangcheck over every document `doclist.py` lists; the panel's own screens are checked as `screenpack.py` packs them, as system documents.

## An AI learns LumiLang from these documents (FMT-20)

They, and `plugin/plugins/`'s, are how LumiLang looks to a model, so they follow best practice:

- Gated by `practicecheck.py check` (CI validate, `--help`): no lumilangcheck warning, and no widget
  subtree of 6+ nodes written out 3+ times (one component with params, or a `repeat`).
  `practice-baseline.json` holds today's findings, each with its issue, and only goes down
  (`shrink`); a raise is a hand edit whose PR names the issue and reason, approved by the lumilang owner.
- A reviewer judges from the committed renders: one focal point, one accent, at most three font
  roles, hex only for art (MCP guide topic `design`).
- Not yet checked: clipping, overflow and targets under 6 mm after layout (#3000).

## A PR that changes what a screen shows

It carries `owner-test` until the owner has seen the renders, as one contact
sheet per PR (before|after crops folded in). It commits only the renders the gates
force: one per document on the reference board, dark; a light or ink variant only
where light is the point. The PR says the PNG count before and after.

Look at a render yourself and measure it (bbox centres, edge offsets, a diff
against the baseline; "pixel-identical" is a diff of zero, shown). Before it is called
fine, a context-free reviewer gets the images under neutral names with no hint.
A builder's "fixed" is no evidence.
