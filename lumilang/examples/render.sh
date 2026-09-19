#!/bin/sh
# Render lumilang/examples/<name>/ documents to PNG with render_harness.
#     sh lumilang/examples/render.sh [name...]    (no name: every example)
#     variants per example: renders.conf, `size display tick [suffix]`
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BIN=${BIN:-$ROOT/lumilang/render_harness/build/render_harness}

if [ ! -x "$BIN" ]; then
    echo "render.sh: $BIN is not built - run:" >&2
    echo "    python3 $ROOT/lumilang/render_harness/build.py" >&2
    exit 1
fi

[ $# -gt 0 ] || set -- $(cd "$ROOT/lumilang/examples" && ls */renders.conf | cut -d/ -f1)

for name in "$@"; do
    dir=$ROOT/lumilang/examples/$name
    [ -f "$dir/renders.conf" ] || { echo "render.sh: no $name/renders.conf" >&2; exit 1; }
    [ -f "$dir/$name.state.json" ] && state="--state $dir/$name.state.json" || state=
    while read -r size display tick suffix; do
        case $size in ''|'#'*) continue ;; esac
        # shellcheck disable=SC2086
        "$BIN" --doc "$dir/$name.lumi.json" $state \
               --size "$size" --dpi 150 --shape rect \
               --display "$display" --tick "$tick" \
               --out "$dir/$name$suffix.png"
    done < "$dir/renders.conf"
done
