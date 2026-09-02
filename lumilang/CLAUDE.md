# lumilang/ — the panel description format

LumiLang describes what a panel shows, not where pixels go; the device owns
layout. `SPEC.md` is the format, `TOUCH.md` the finger-imposed design rules
(stated as checkable numbers), `lumilang.schema.json` the schema. Deliberately
not the LVGL XML Specification, for licence reasons (LIC-1).

## The one warning that matters

**The live renderer is `panel/main/lumilang.c`.** `lumilang/renderer/lumilang.c` is a
stale duplicate nothing builds or references — it has already diverged. Do
not edit it expecting anything to change; if you touch rendering, work in
`panel/main/`.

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

## Verifying (all plain python3; a tinylab suffices)

    python3 lumilangcheck.py home.lumi.json --manifest manifest.example.json --state state.example.json
    python3 test_uicheck.py && python3 test_lumilang.py
    python3 theme.py check && python3 test_theme.py
    python3 test_layout.py && python3 test_displaysim.py

CI's `validate` job runs exactly these; `test_lumilang.py` is what keeps schema,
renderer reads and manifest from drifting apart (UI-7).
