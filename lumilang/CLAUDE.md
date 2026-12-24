# lumilang/ — the panel description format

LumiLang describes what a panel shows, not where pixels go; the device owns
layout. `SPEC.md` is the format — the one place saying what a document may
contain; `TOUCH.md` the finger-imposed design rules, as checkable numbers; `DESIGN.md` the order of the design decisions, the backdrop choice, the brief template;
`INTERACTION.md` what every control must let a finger reach, and the check that holds it (UI-129);
`BUDGET.md` what a document costs and which costs `lumilangcheck` decides (for
whoever writes a `.lumi.json`, generators included). `BACKDROPS.md` which backdrop suits which board, and its cost. The schema
(`lumilang.schema.json`), `names.json` (every word the format defines,
kebab-case, which `tools/lumilanggen.py` builds the firmware word table from
and holds the schema to, FMT-4), `motion.json` and `route.json` live in
`../lumilang-tools/packages/lumilangcheck/`, the `@lumilang/check`
package (WEB-15) - a git submodule, `git submodule update --init lumilang-tools` after a clone, done by every lab at start; `tools/lumilang_rename.py` rewrites a document from the old
names (#905); `lumilang-format` formats one, XML or JSON, with the code the LSP
and the docs editor's Format run, and every example's `generate.py` writes through it (WEB-14); `GAPS.md` what was considered and not built — refused,
deferred, or intentionally excluded, and why — with pointers to the issues
tracking what is in flight. Deliberately not the LVGL XML Specification, for
licence reasons (LIC-1). An old "SPEC.md section 13" citation means
`BUDGET.md`.

## A POC is marked as one; a permanent change is not built for one caller

1. **A proof-of-concept addition is marked as one** - a `poc_`-prefixed
   property name, or an equally clear marker on the requirement entry that
   adds it - until a second, independently-motivated real caller shows the
   mechanism actually generalizes. Unmarked, it reads as permanent from the
   moment it merges, whatever the intent was.
2. **A change that is not marked `poc_` must already be a generalized
   solution** to the class of problem it addresses, demonstrated reusable
   by more than the one use-case that motivated it - not shipped for a
   single caller and left there.

`GAPS.md`'s "Proved on one document, then over-generalised" section is the
worked example.

Every vocabulary proposal is judged against FMT-16 first: of loops, state
and mutation, a construct combines at most two; logic that needs all three
goes to Python (PLG-102, PLG-103) (2026-10-21). The core is not frozen
(2026-10-22): an argument for format stability goes to the owner as an open
question. Keys and values are kebab-case only, with no second spelling on the
panel or the send path; the MCP and the language server alone know old
names and auto-fix them and CSS habits, one applied-fixes note per rewrite,
rather than refusing (DEC-211, 2026-10-22). An issue about a LumiLang limitation
states a measurable goal: a pixel golden, CPU per frame, flash and RAM per
chip (2026-10-22). LumiLang has one expression language, the value language of
`SPEC.md`: a document-facing computation (a fill kernel, a per-pixel rule) is
written in it, never in a second mini-language (2026-11-16).

## A valid form a model writes wrongly is a teaching gap

When models keep writing a form the checker accepts (an icon name drawn as
text), fix the guide: a rule line and a verified partial example, saying what
the wrong form draws. Add no checker rule or repair hack for it; a checker that
is actually wrong is a separate defect.

## Where the renderer is

**The renderer is `lumilang/engine/lumilang.c`, and it is the only one.** This
directory owns the format (spec, schema, checkers) and the engine that reads a
document: `engine/` (sources, listed once in `engine/sources.cmake`; its file
map is `engine/CLAUDE.md`) and `include/` (the headers integrations include).

`lumilang.c` is an **amalgamation**: the domains live in `lumilang/engine/lumilang_*.inc`
and `lumilang_internal.h`, `#include`d and compiled only through it, so the
renderer is one translation unit and every definition `static`. Never add a
part to a source list. Tools here that read the renderer's text —
`glyphcheck.py`, `test_lumilang.py`, `test_render_boundary.py` — read the parts
too; `panel/CLAUDE.md` says what happens to one that does not.

`python3 tools/wasmsim/wasmsim.py check` (`--help`) holds its wasm32 build to the host's, drawn on node by
`tools/wasmsim/wasmrun.mjs` (`--help`); `wasmsim.py render` and `ram` run it under WAMR (`wasmrun.c`).
`frame_list/` (CAP-15) draws a whole frame on a graphics chip from the engine's ordered list (`LUMILANG_FRAME_LIST`, `include/lumilang_frame_list.h`; no firmware sets it): `webgl/` the browser's WebGL2 painter and the wasm module's doors to it, `opengl/` the OpenGL ES 3.0 host, `shaders/` both hosts' one program. `python3 frame_list/test/frame_list_compare.py DOC...` (`--help`; `$CHROME`) draws documents both ways and names those that differ by more than an edge's blending; `test_frame_list.py` holds small documents to it.

`python3 tools/enginegate.py` (`--help`; CI-64, CI-65) is the engine's merge gate in `.github/workflows/gates.yml`: callgrind Ir per phase and heap per band document (`render_harness --phases`) against main's cached figures and `benchmarks/instruction-cap.json` and `ram-cap.json`, and the engine's code and static RAM per chip, compiled alone, against `flash-cap.json`; one report comment per pull request.

`python3 tools/lumilangmin.py measure` (`--help`; MEA-22) builds `lumilang/minimal`, the engine with every optional part out and no log line (UI-208) and the LVGL it needs alone, for esp32c3 and esp32s3 and prints its flash and the RAM its two-label, two-button document needs; `check` holds its pixels to the full engine's, `parts` prints each part's cost.

**A renderer function that loops, or calls one that does, states its cost**
in the comment above it: `/* @cost O(shapes) per patch; shapes <= 1024 */`,
and `bounded: <why>` where an inner loop is small. `tools/loopscan.py check`
holds it (CI-26); `tools/patsweep.py` measures it (MEA-7), and `tools/stresscorpus.py`
measures a fix on every example, pattern and stress document; method: skill `complexity-audit`.

## The checkers

- `lumilangcheck <doc>` (node, `node_modules/.bin/lumilangcheck` after a root
  `npm ci`) — refuses a bad document before it is sent; the CI gate every
  caller shells out to; `test_lumilangcheck.mjs` holds its rules, `--help` its
  flags. `check()` returns structured findings; it shares `lumiexpr.js`
  (grammar, and which names an expression reads where), `lumilangwalk.js` (the
  document walk) and `lumilangnames.js` with `@lumilang/lsp`.
- `lumilanginterface <doc> [state.json] [--sidecar]` (lumilangcheck package) — a document's state keys with role, range, unit, label and emitted verb, per component instance, and a draft Home Assistant sidecar of `{{placeholders}}`; `--survey` counts what parses (WEB-71, WEB-72).
- `lumilangexpand.js` (in the lumilangcheck package) — writes a document's components out per instance, the
  oracle for what `lumilang/engine/lumilang_scope.inc` builds from a definition;
  lumilangcheck checks the written-out document and places each finding on its
  source (`host/test/test_lumilang_expand.py` holds the two equal, UI-58).
- `lumilanglib resolve <doc> --lib lib` (FMT-5) inlines a document's `use` from `lib/`; the Python renderers and
  checks read a document through `libdoc.py`, the docs build and test_lumilangcheck.mjs through the package.
- lumilang-tools' `specialise.js` — resolve's last step, what every sender gets: std scale instances written out and folded, a single-use one folded into its definition.
- `tools/scale_components.py lumilang/lib/std/components` (`--help`) — writes the std scale, ticks and hand components lower.js lowers to.
- `uicheck.py` — grades a laid-out tree dump (the `@@W` dump from `espsim
  tree` / `harness.py`) against TOUCH.md's rules, in mm via the dpi carried
  in the dump (150 if absent). TOUCH.md's numbers assume the bench
  geometries; other densities are SRV-6's problem — don't over-trust a green
  grade at an unusual density.
- `labelcheck.py DOC... [--size WxH] [--near]` (`--help`) — names a document's labels that a later draw covers (5 % of the ink or more) or whose tenth-worst pixel is under 3.0:1 against the text colour, measured on pixels drawn by `render_harness/build.py --label-check`; `test_label_check.py` holds its known answers (DES-4).
- `test_full_colour.py [--set band,probe,all] [--depths 24,32] [--update]` (`--help`) — draws the fixed band and the probe set with `render_harness/build.py --depth 24` and `--depth 32` beside the 16-bit harness: every document draws, its tree dump and its RGB565-quantised frame match the 16-bit ones within the golden's tolerance, and its frame hash matches `full_colour_golden.json`; `selftest` shows the wrong frame fails; `paths` names the golden's documents, so a pull request editing one runs the step; CI draws every tracked document in the scheduled run (CAP-11).
- `hit_golden.txt` — lumilang_hit_math.h's answers on a grid (UI-103), written by the test and not committed; `test_hit_golden.py` holds `uihit.py` and lumilang-tools'
  `hitshape.js` to it, and `--write` regenerates it after a change to the C.
- `glyphcheck.py` — every named glyph exists in the face that draws it, and
  every generated face's digits share one advance (UI-11). Needs
  LVGL's cmaps (`LVGL_DIR`, seeded in every tinylab) and fails closed
  without them. CI runs it in `os-e2e`.
- `theme.py` — the host half of the UI-11 colour derivation, byte-for-byte
  equal to `lumilang/engine/theme/`: two implementations on purpose, shared
  numbers and shared test, no shared code.
- `theme_js.py check` — lumilang-tools' `@lumilang/theme` (the derivation in JavaScript, UI-46)
  carries this theme.json and a fixture of theme.py's answers; `write` regenerates both into the submodule.
- `theme_contract.py check` — the panel provides exactly the theme tokens
  lumilang-tools' `theme-contract.json` publishes (FMT-9); `THEME.md` is that
  reference theme's guide, not the format.
- `displaysim.py` — board simulation.
- `tools/lumilanglog.py decode` — a device prints renderer warnings as `F<n>` and
  values; this puts the text back. `check` holds LUMILOG()'s numbering (DEV-15).
- `tools/msgcheck.py check` — warnings and errors follow `lumilang-tools/MESSAGES.md`;
  an over-length exception goes in `tools/msg-baseline.json` with its reason (BIZ-2).
- `render_harness/` — build-once render tool for static documents (UI-27):
  `python3 render_harness/build.py` once (the records-only build, UI-157; `--records 1` the same as `render_harness-records1`), then any number of CLI renders or
  `--serve PORT` HTTP requests with no further compile; `--press ID` holds a
  node down (`--release MS` lets go); `--tap ID@MS` or `--tap X:Y@MS` taps a node's centre or a point through LumiLang's grab areas; `--key ROLE@MS` presses a keypad key, focus started (at most 24 keys and touches); `--focus ACTION@MS` makes the panel's ring calls (show, hide, hold, release, idles, group), focus started animated; `--move X:Y@MS` moves a finger `--down` put there; `--color rgb565s` draws as a byte-swapped board does; `--theme-display mono` is an e-paper's theme; `--dump FILE.json` writes the
  laid-out tree as a flat, parent-linked node array, for a verify-retry
  loop - not the console `@@TREE` framing; `--verdict --pool BYTES` prints what a
  load made of it at another board's pool (CI-34); `build.py --exact-motion 1` builds `render_harness-exact_motion1`, which draws moving edges as at rest, as a phone wallpaper does (UI-205). Its header has the design.
- `tools/corpus_parity.py --base A --head B [--shape round]` — every tracked document drawn by two harnesses, pictures and dumps compared; a records-only head's refusals ranked by reason and its drawn documents counted identical or wrong; `selftest` shows it fail (UI-156).
- `tools/motion_oracle.py record|compare|selftest|list` — the frames of every document that moves, and of the probe documents in `fixtures/motion_oracle/` (a theme change or a rebuild while a control moves, mono, round, a scripted drag, two controls at once, a patched property of a node that states `transition-property`, every 16 ms tick of a 600 ms motion), drawn at matched ticks of the harness's virtual clock on a base head and again on a later one; `compare` names each differing frame with its pixels and box and each arm's counts, `selftest` shows it fail; it sees no frame between two sampled ticks and no board timing (UI-165).
- `tools/mixtable.py` — the built-in moves' two mixes (the style transition's curve at 255, and the look engine's at 1024), compared over every curve, every duration to 2000 ms and every time in it: the largest level difference of a colour mix and of a number mix, nothing drawn (UI-166).
- `fuzz/` — the renderer's libFuzzer targets and triage (CI-32; `seq` runs scripts of state, time, touch and
  keys under rules, CI-35), `measure.py` a campaign's numbers, `differential.py` lumilangcheck against the renderer
  (CI-34), `test_worst.py` the perf fuzzing's worst cases under per-counter bounds (CI-33, MEA-8), `test_regress.py`
  each finding at 480x480 and on every board (`tools/fleetboards.py`: a board's screen, dpi and pool), `malformed.py`
  the malformed-input cases (SEC-7, `--check` in CI); `fuzz/README.md`.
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
  rather than hand-typed: `generate.py --check` (or `generate.mjs --check`), a
  `renders.conf` the shared `examples/render.sh` draws it from, a
  `NOTES.md`. `examples/INDEX.md` lists them; `examples/check_examples.py`
  runs the representative set's `--check` (`--all`: every one) through one
  `examples/lumilangcheck_server.mjs`, and refuses if the index drifts from
  the directories on disk. A new capability ships its reference examples
  here, rendered on round and rectangular boards, or its PR is not done
  (2026-10-22). An example may exceed a board's limits on purpose: keep it
  whole, record per board what breaks with figures, refuse with a log line,
  never crash, one issue per limit hit (2026-10-02). The `generate.py`
  drawing kits are not refactored or deduplicated (2026-10-10).
- `fixtures/kernels/` — corpus documents that each isolate one paint kernel, gradient, covered fill or translucent fill, for measuring a kernel change undiluted (MEA-14); `generate.py` writes them, `--check` diffs them; keep the document count a multiple of six, or lvbase's band (every sixth document) shifts.

## Every drag in the examples reaches both ends (CI-44)

`node panel/test/test_interaction.mjs` (from the root, after `python3 tools/wasmsim/wasmsim.py build`) sweeps every
drag part, and every arc or slider with an `on`, in every example document to both ends through render.wasm, on the
five boards and the docs page's geometry, and judges the D, R and A invariants of `INTERACTION.md` (UI-129). The
strokes come from the control's own range, step, direction, mode, travel and angle range, so a new example or
control is covered with nothing to write. `--examples NAME --verbose` prints one example's strokes and reports; each
failure prints its rerun line. `panel/test/interaction-known.json` holds today's failures, each under its open
issue: a new one fails the check, and so do a held one that passes, one with no issue and, in CI (`--issues`), one
whose issue is closed. `--record` rewrites the entries the run covered; give each new one its issue.

## Words: ingredient, recipe, cookbook

One meaning each, here, in the docs and in the MCP guide (full text:
`requirements/UI-86.md`, `## definitions`).

- **Ingredient**: one reusable building block a generator function draws,
  such as a sky, a house, a flow line or a status card. Its card gives typed
  parameters, the state keys that drive it, its fragment, its renders on
  five boards, its cost and a counterexample.
- **Recipe**: a worked solution to one user goal, such as "an energy house
  with flows". It gives the ingredients and their layout, the state-key
  conventions, the steps, the variants, the pitfalls with their fixes, the
  budget and the renders. It composes ingredients and is followed end to end.
- **Cookbook**: the rules every recipe obeys (each with its why and its
  number), the ingredient cards and the recipes, generated from the scene
  library and checked against it (UI-86).

## Verifying (plain python3 plus node for lumilangcheck; a tinylab suffices)

    npm ci --prefix ..                                                 # once, for lumilangcheck
    ../node_modules/.bin/lumilangcheck home.lumi.json --manifest manifest.example.json --state state.example.json
    python3 test_uicheck.py && python3 test_lumilang.py
    python3 theme.py check && python3 test_theme.py && python3 theme_contract.py check && python3 theme_js.py check
    python3 test_layout.py && python3 test_displaysim.py
    python3 test_arc.py                    # UI-26; needs LVGL, as test_layout does
    python3 test_line.py                   # UI-29; needs LVGL, as test_arc does
    python3 test_paint.py                  # UI-134; needs render_harness/build.py first; the fill kernel's golden, bands, ground and ink
    python3 test_render_boundary.py        # from the repo root, or anywhere
    python3 test_inline_style.py           # UI-52; needs render_harness/build.py first
    python3 test_focus_mono.py             # UI-101; needs render_harness/build.py first
    python3 test_image.py                  # UI-60; needs render_harness/build.py first
    python3 test_picture_in_layer.py       # UI-173; a scaled box's picture enters LVGL's picture-into-ARGB8888 blender; needs render_harness/build.py first and gdb
    python3 test_text_list.py              # UI-132; a value string's text, in a label, a group and a run; needs render_harness/build.py first
    python3 test_specification_layout.py   # UI-7; SPEC.md section 3's examples and rules against the panel; needs render_harness/build.py first
    python3 test_overspecified_layout.py   # UI-155; over-specified layouts against SPEC.md section 3, boxes, picture and checker findings; needs render_harness/build.py first
    python3 examples/check_examples.py     # every lumilang/examples/ generate.py / generate.mjs --check
    python3 ../tools/keywordcheck.py check # FMT-22; every key and pair in an example and a test, gaps baselined
    python3 test_vocabulary_refusal.py     # FMT-22; a closed vocabulary refuses a word it does not define
    node test_keyword_words.mjs            # FMT-22; the words no other test names, in fixtures/keyword_words.json; colour_sweep.py --check
    python3 glyphcheck.py                  # every document, OS screen, manifest icon; needs LVGL
    python3 ../tools/kindkeys.py check     # FMT-24, FMT-32; which keys each kind reads, against kind-keys.json, up to the named debt RATCHET; render_harness/build.py --trace first

`test_lumilang.py` keeps schema, renderer reads and manifest from drifting
apart (UI-7).

**A change touching `lumilang/engine/lumilang_*.inc` or `lumilang_internal.h` needs
`panel/CLAUDE.md`'s own `## Verifying` too.** The engine's C tests (`host/test/`, run by
`host/test/lumilang_cc.py` on the records build over the host LVGL) run in this repository's CI; the faked-LVGL
tier is retired with the object build (DEC-294).
