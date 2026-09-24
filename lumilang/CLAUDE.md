# lumilang/ — the panel description format

LumiLang describes what a panel shows, not where pixels go; the device owns
layout. `SPEC.md` is the format — the one place saying what a document may
contain; `TOUCH.md` the finger-imposed design rules, as checkable numbers;
`BUDGET.md` what a document costs and which costs `lumilangcheck` decides (for
whoever writes a `.lumi.json`, generators included); `lumilang.schema.json`
the schema; `GAPS.md` what was considered and not built — refused,
deferred, or intentionally excluded, and why — with pointers to the issues
tracking what is in flight. Deliberately not the LVGL XML Specification, for
licence reasons (LIC-1). `BUDGET.md` was `SPEC.md` section 13 until
2026-09-06; that section is now a pointer, so an older "SPEC.md section 13"
citation lands in one hop.

## A POC is marked as one; a permanent change is not built for one caller

the owner's own standing rule: "The lumilang specification is still in flux and
may grow with POCs, changes by POCs should be identifiable. Changes in
lumilang should be generalised solutions to specific problems that can be
reused by other use-cases." Two obligations, not one:

1. **A proof-of-concept addition is marked as one** - a `poc_`-prefixed
   property name, or an equally clear marker on the requirement entry that
   adds it - until a second, independently-motivated real caller shows the
   mechanism actually generalizes. Unmarked, it reads as permanent from the
   moment it merges, whatever the intent was.
2. **A change that is not marked `poc_` must already be a generalized
   solution** to the class of problem it addresses, demonstrated reusable
   by more than the one use-case that motivated it - not shipped for a
   single caller and left there.

`needle.nudge` and `scale.scale_needles` (requirements/UI-31.md and
UI-32.md, both removed 2026-09-20) are the worked example for both halves:
each was built for exactly one caller, written into the register as a
permanent capability with neither a `poc_` marker nor a second caller, and
UI-31's own "three real watchfaces" acceptance line for `scale_needles`
was never actually met before that happened. `GAPS.md`'s "Proved on one
document, then over-generalised" section has the detail.

## Where the renderer is

**The renderer is `panel/main/lumilang.c`, and it is the only one.** This
directory owns the format (spec, schema, checkers); the code that reads a
document lives in the panel. A second copy here built nowhere, had diverged,
and was deleted 2026-09-04.

`lumilang.c` is an **amalgamation**: the domains live in `panel/main/lumilang_*.inc`
and `lumilang_internal.h`, `#include`d and compiled only through it, so the
renderer is one translation unit and every definition `static`. Never add a
part to `PANEL_SRCS`. Tools here that read the renderer's text —
`glyphcheck.py`, `test_lumilang.py`, `test_render_boundary.py` — read the parts
too; `panel/CLAUDE.md` says what happens to one that does not.

## The checkers

- `lumilangcheck.js <doc>` (node) — refuses a bad document before it is sent;
  the real CI gate and what every other caller (`examples/`,
  `.claude/hooks/lumilang-rapid-render.sh`) now shells out to.
  `lumilangcheck.py` is the same checks in Python, kept for `test_lumilang.py`/
  `test_lumilangcheck_expr.py`'s own coverage, not invoked as a gate anymore.
- `uicheck.py` — grades a laid-out tree dump (the `@@W` dump from `espsim
  tree` / `harness.py`) against TOUCH.md's rules, in mm via the dpi carried
  in the dump (150 if absent). TOUCH.md's numbers assume the bench
  geometries; other densities are SRV-6's problem — don't over-trust a green
  grade at an unusual density.
- `glyphcheck.py` — every named glyph exists in the face that draws it. Needs
  LVGL's cmaps (`LVGL_DIR`, seeded in every tinylab since before this checker
  existed — `k8s/esp32-lab/tiny-template.yml`), and fails closed when they
  are not reachable. CI runs it in `os-e2e`, which builds LVGL anyway; a
  tinylab already carries what it needs and can run it directly.
- `theme.py` — the host half of the UI-11 colour derivation, byte-for-byte
  equal to `panel/main/theme/`: two implementations on purpose, shared
  numbers and shared test, no shared code.
- `displaysim.py` — board simulation.
- `render_harness/` — build-once render tool for static documents (UI-27):
  `python3 render_harness/build.py` once, then any number of CLI renders or
  `--serve PORT` HTTP requests with no further compile. Unlike
  `plugin/host/harness.py render`: no plugin, no lifecycle, no dependency on
  `plugc.py`'s set composition. `render_harness/render_harness.c`'s header
  has the design (including why runtime image loading is a `box` id naming an
  asset file, not a new LumiLang node type); `dither.c` is the
  grey/mono/palette post-process.
- `test_render_boundary.py` — UI-20: LVGL is the renderer's dependency, not
  the panel's. Five classes may name an `lv_*` symbol (the renderer, the
  port, the `lvmock` double and its test, generated/vendored code, the
  benchmark that measures LVGL itself); everything else in `lumilang/`,
  `panel/` and `plugin/` fails. Today's offenders sit in an allowlist that
  can only shrink, each line carrying its route out — `migrate` (the file
  stops naming LVGL) or `delete` (the file goes once lumilang covers its work);
  counted and failed separately, because a `delete` line is a lumilang coverage
  gap, not the file owner's debt.
- `examples/` — one directory per capability, regenerated and re-rendered
  rather than hand-typed once (issue #332): `generate.py --check`, a
  `renders.conf` the shared `examples/render.sh` draws it from, a
  `NOTES.md`. `examples/INDEX.md` lists them; `examples/check_examples.py`
  runs every `--check` in one command and refuses if the index drifts from
  the directories on disk.

## Verifying (plain python3 plus node for lumilangcheck.js; a tinylab suffices)

    npm ci --prefix .                                                  # once, for lumilangcheck.js
    node --no-warnings lumilangcheck.js home.lumi.json --manifest manifest.example.json --state state.example.json
    python3 test_uicheck.py && python3 test_lumilang.py
    python3 theme.py check && python3 test_theme.py
    python3 test_layout.py && python3 test_displaysim.py
    python3 test_arc.py                    # UI-26; needs LVGL, as test_layout does
    python3 test_line.py                   # UI-29; needs LVGL, as test_arc does
    python3 test_render_boundary.py        # from the repo root, or anywhere
    python3 examples/check_examples.py     # every lumilang/examples/ generate.py --check
    python3 glyphcheck.py                  # every document, OS screen, manifest icon; needs LVGL

CI's `validate` job runs the ones needing no compiler; `test_layout.py` and
`test_arc.py` run in `os-e2e`, which has LVGL. `test_lumilang.py` keeps schema,
renderer reads and manifest from drifting apart (UI-7).

**A change touching `panel/main/lumilang_*.inc` or `lumilang_internal.h` needs
`panel/CLAUDE.md`'s own `## Verifying` too** — `test_lumilang_algo.py` builds
`lumilang.c` against `panel/test/lvmock/`'s faked LVGL, a distinct tier from
every check above (which links real LVGL or none), and it is the one
`os-e2e` runs first. A gradient fill (UI-40) went green on every check in
this list and broke there (2026-09-19): `lvmock` had no `bg_grad` symbols,
and nothing above would have caught it.
