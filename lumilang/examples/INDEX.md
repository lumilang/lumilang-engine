# lumilang/examples/ — worked examples

One directory per capability, each regenerable and re-rendered rather than
hand-typed once (issue #332, design doc §3 —
`research/lumilang-widget-expansion-design.md`). Every directory here holds
`generate.py` (writes the committed `.lumi.json`, and a `.state.json` if the
example is bound to state), `render.sh` (calls `lumilang/render_harness/` and
writes a `.png`), and `NOTES.md` (what it demonstrates, what it costs).

`python3 lumilang/examples/check_examples.py` runs every `generate.py --check`
in one command and refuses if this file's listing drifts from the
directories on disk. `lumilang/fixtures/` is the sibling role for parser and
renderer test coverage ("assert this parses"); this directory is "look at
this and see what it looks like".

- `bar-progress/` — a `bar` node in a card with a label, literal (unbound)
  value. The worked example for #332 itself: proves the `generate.py` /
  `--check` / `render.sh` / `NOTES.md` pipeline against a node kind that
  already ships, before the first new kind (`line`, #333) needs it to
  already work.
