# bar-progress

A firmware download screen: version, a `bar` against bytes downloaded, and
the percentage as a number underneath. `bar`'s first `lumilang/examples/`
entry (issue #332) - the four-file shape (`generate.py`, `--check`,
`render.sh`, `NOTES.md`) every later example follows.

## What this demonstrates

- Every number is a `$` binding driven by `bar-progress.sequence.json`
  (sixteen readings climbing to 62%), the same pattern `espresso/`'s pour
  uses - not a literal, so the bar actually moves.
- `generate.py --check` regenerates in memory, diffs against the committed
  file, and runs the result through `lumilangcheck.py` - a document that diffs
  clean but that `lumilangcheck` refuses is not a good example.

## Look at

    python3 generate.py            # (re)writes bar-progress.lumi.json + state + sequence
    python3 generate.py --check    # CI's shape: diff + lumilangcheck, write nothing
    sh ../render.sh bar-progress   # writes bar-progress.png and -tick300.png

`bar-progress.png`: "Download" over "v0.1.3", a bar at 62% against "1.0 /
1.6 MB" and "62%". The docs site's index card picks up the sequence file
automatically, so the card shows the bar climbing rather than frozen.
