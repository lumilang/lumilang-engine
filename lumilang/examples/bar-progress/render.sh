#!/bin/sh
# Render bar-progress.lumi.json to bar-progress.png with render_harness.
# render_harness is built once, out-of-tree (lumilang/CLAUDE.md: "build-once
# render tool... any number of CLI renders... no further compile"); this
# script does not rebuild it, only invokes the binary from a prior
# `python3 lumilang/render_harness/build.py`.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../.." && pwd)
BIN=${BIN:-$ROOT/lumilang/render_harness/build/render_harness}

if [ ! -x "$BIN" ]; then
    echo "render.sh: $BIN is not built - run:" >&2
    echo "    python3 $ROOT/lumilang/render_harness/build.py" >&2
    exit 1
fi

"$BIN" --doc "$HERE/bar-progress.lumi.json" --size 320x240 --dpi 150 \
       --shape rect --display colour --out "$HERE/bar-progress.png"
