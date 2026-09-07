# lumilang/ — the panel description format

LumiLang describes what a panel shows, not where pixels go; the device owns
layout. `SPEC.md` is the format — the one place that says what a document may
contain — `TOUCH.md` the finger-imposed design rules (stated as checkable
numbers), `BUDGET.md` what a document costs and which of those costs
`lumilangcheck` decides, `lumilang.schema.json` the schema. Deliberately not the
LVGL XML Specification, for licence reasons (LIC-1).

`SPEC.md` + `TOUCH.md` is the path for deciding what a screen shows;
`BUDGET.md` is the path for making it fit, and its audience is whoever writes
a `.lumi.json`, a generator included. `BUDGET.md` was `SPEC.md` section 13
until 2026-09-06; that section is now a pointer, so an older citation of
"SPEC.md section 13" still lands in one hop.

## Where the renderer is

**The renderer is `panel/main/lumilang.c`, and it is the only one.** This
directory owns the format — the spec, the schema, the checkers — and the code
that reads a document lives in the panel. There was a second copy here until
2026-09-04; it built nowhere, had already diverged, and was deleted rather
than kept as a thing to edit by mistake.

`lumilang.c` is an **amalgamation**: the domains live in `panel/main/lumilang_*.inc`
and `lumilang_internal.h`, which it `#include`s and which are compiled only
through it, so the renderer is still one translation unit and every definition
in it is still `static`. Never add a part to `PANEL_SRCS`. Tools here that
read the renderer's text — `glyphcheck.py`, `test_lumilang.py`,
`test_render_boundary.py` — read the parts too, and `panel/CLAUDE.md` says
what happens to one that does not.

## The checkers

- `lumilangcheck.py <doc>` — refuses a bad document before it is sent.
- `uicheck.py` — grades a laid-out tree dump (the `@@W` dump from
  `espsim tree` / `harness.py`) against TOUCH.md's rules. It works in mm via
  the dpi carried in the dump (150 if absent); TOUCH.md's numbers assume the
  bench geometries, and other densities are explicitly SRV-6's problem —
  don't over-trust a green grade at an unusual density.
- `glyphcheck.py` — every named glyph exists in the face that draws it. Needs
  LVGL's cmaps, so it runs in CI's `os-e2e` job only, and fails closed.
- `theme.py` — the host half of the UI-11 colour derivation, held
  byte-for-byte equal to `panel/main/theme/`: two implementations on purpose,
  shared numbers and shared test, no shared code.
- `displaysim.py` — board simulation.
- `render_harness/` — a build-once render tool for static documents (UI-27):
  compile it once (`python3 render_harness/build.py`), then any number of CLI
  renders or `--serve PORT` HTTP requests against the resulting binary render
  different documents with no further compile. Unlike
  `plugin/host/harness.py render`, it has no plugin, no lifecycle and no
  dependency on `plugc.py`'s set composition - see the header comment in
  `render_harness/render_harness.c` for the design, including why runtime
  image loading is a `box` id naming an asset file rather than a new LumiLang
  node type, and `dither.c` for the grey/mono/palette pixel post-process.
- `test_render_boundary.py` — UI-20: LVGL is the renderer's dependency,
  not the panel's. Five classes may name an `lv_*` symbol (the renderer,
  the port, the `lvmock` double and the test that asserts against it,
  generated/vendored code, and the benchmark that measures LVGL itself);
  everything else in `lumilang/`, `panel/` and `plugin/` fails. The files that break it today are seeded in an allowlist that
  can only shrink, each line carrying the route that retires it —
  `migrate` (the file stops naming LVGL) or `delete` (the file goes,
  once lumilang covers its work). The two are counted, printed and failed
  differently, because a `delete` line is a lumilang coverage gap and not
  debt owed by the file's owner.

## Verifying (all plain python3; a tinylab suffices)

    python3 lumilangcheck.py home.lumi.json --manifest manifest.example.json --state state.example.json
    python3 test_uicheck.py && python3 test_lumilang.py
    python3 theme.py check && python3 test_theme.py
    python3 test_layout.py && python3 test_displaysim.py
    python3 test_arc.py                    # UI-26; needs LVGL, as test_layout does
    python3 test_render_boundary.py        # from the repo root, or anywhere

CI's `validate` job runs the ones that need no compiler; `test_layout.py`
and `test_arc.py` run in `os-e2e`, which is the job that already has LVGL.
`test_lumilang.py` is what keeps schema, renderer reads and manifest from
drifting apart (UI-7).
