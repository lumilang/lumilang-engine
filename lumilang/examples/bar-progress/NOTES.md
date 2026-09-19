# bar-progress

A firmware download screen: the version being fetched, a `bar` moving
against the bytes it carries, and the same percentage as a number
underneath it. The worked example for issue #332 - `lumilang/examples/`'s
standing demonstration practice (design doc §3,
`~/research/lumilang-widget-expansion-design.md`, committed at
`research/lumilang-widget-expansion-design.md`) - proving the `generate.py` /
`--check` / `render.sh` / `NOTES.md` pipeline against a node kind that
already ships (`bar`, in `KNOWN_KINDS` since before this batch), not a new
one. Item 3 in the design doc's landing order, `line` with its own
composite-widget example, is `line-gauge/`.

Every number on this screen is a `$` binding now, not a literal - it
started as a title over a bar hardcoded to `value: 62` and a label
hardcoded to `"62%"`, which cannot show a download in progress because it
cannot show anything else.

## What this demonstrates

- **The four-file example shape itself**, unchanged from the original:
  `generate.py` writes the committed `.lumi.json`, `../render.sh` renders
  it, this file explains it.
- **A bound `bar`, driven by a sequence.** `bar-progress.sequence.json` is
  sixteen readings, each a whole tick of progress toward the settled 62% in
  `bar-progress.state.json`, applied through the ordinary patch path the
  same way `espresso/`'s pour is - `render_harness` accepts `--state` with
  either a single object or a JSON array of them (`render_harness.c`'s own
  `--state` handling), which this directory's own older note had not yet
  been updated to say.
- **What an OTA screen plausibly shows, and what it leaves out.** The
  version string (`panel/base.txt`'s own scheme - `v0.1.3` follows the
  committed `0.1.2`), and bytes downloaded against a total sized against a
  real esp32 OTA slot (`panel/PARTITIONS.md`, 1,900,544 B - this document
  assumes 1.6 MB). Speed/ETA is left off: a filename, a byte count and a
  percentage already fill a 320x240 card without crowding a fourth line in.
- **`generate.py --check` still regenerates in memory, diffs against the
  committed file, and runs it through `lumilang/lumilangcheck.py`** - a document
  that diffs clean but that `lumilangcheck` would refuse is not a good example.

## Cost

Eight nodes (a `bar`, three `label`s, two `row`/`col` containers plus the
card and the root) - `lumilangcheck` reports 4,608 B of widget pool and 6,432 B
of internal DRAM retained while this screen is up (13-17% of the 36-47 KB
an esp32c3 has free), comfortably inside `lumilang/BUDGET.md`'s per-document
figures.

## What the grade said

`uicheck` returns 0 errors and 0 advice at 320x240.

## Look at

```
python3 generate.py            # (re)writes bar-progress.lumi.json + state + sequence
python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
sh ../render.sh bar-progress   # writes bar-progress.png (settled, 62%) and -tick300.png (mid-sweep)
```

`bar-progress.png`: "Download" over "v0.1.3", a bar at 62% against
"1.0 / 1.6 MB" and "62%". The docs site's index card (`docs/src/lib/
cycles.js`) picks up `bar-progress.sequence.json` automatically - the same
glob that already drives `espresso/`'s card - so the card shows the bar
climbing, not a frozen 62%.
