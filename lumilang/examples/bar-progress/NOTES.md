# bar-progress

A `bar` node inside a card, with a label showing the same value as text. The
worked example for issue #332 - `lumilang/examples/`'s standing demonstration
practice (design doc §3, `~/research/lumilang-widget-expansion-design.md`,
committed at `research/lumilang-widget-expansion-design.md`) - proving the
`generate.py` / `--check` / `render.sh` / `NOTES.md` pipeline against a node
kind that already ships (`bar`, in `KNOWN_KINDS` since before this batch),
not a new one. See the PR that added this directory for why: item 3 in the
design doc's landing order (`line`, with its own composite-widget example)
is separate, later work.

## What this demonstrates

- The four-file example shape itself: `generate.py` writes the committed
  `.lumi.json`, `render.sh` renders it, this file explains it.
- `generate.py --check` regenerates the document in memory, diffs it against
  the committed file, and then runs the committed file through
  `lumilang/lumilangcheck.py` - a document that diffs clean but that `lumilangcheck`
  would refuse is not a good example, so both are checked, not just bytes.
- A literal `value` (not a `$` binding): this example carries no
  `.state.json`. `lumilang/render_harness/render_harness.c`'s `render_document()`
  calls `lumilang_render(doc_json, NULL, &rep)` - state is always `NULL` there,
  because the harness renders *static* documents (its own header: "A
  genuinely tiny render harness for static LumiLang documents"). A bound
  example needs a render path this tool does not have and is future work,
  not a gap this example tries to paper over.

## Cost

One `bar`, two `label`s, two `col` containers (the card and the root) - five
nodes. Well inside `lumilang/BUDGET.md`'s per-document figures; nothing here
approaches a rule in that file worth citing.

## Look at

```
python3 generate.py            # (re)writes bar-progress.lumi.json
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
./render.sh                    # writes bar-progress.png
```

`bar-progress.png`: a "Download" title over a card holding a bar at 62% and
a "62%" label underneath it, rendered at the standard 320x240 @ 150dpi panel
geometry (`lumilang/manifest.example.json`'s own `panel` block) in colour.
