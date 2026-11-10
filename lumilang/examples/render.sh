#!/bin/sh
# Render lumilang/examples/<name>/ documents to PNG with render_harness.
#     sh lumilang/examples/render.sh [name...]    (no name: every example)
#     variants per example: renders.conf, `size display tick [suffix [case [doc [theme]]]]` (`-`: none),
#     size being WxH, or WxHr for a round panel; `case` draws <name>-<case>.state.json
#     (`-`: the example's own), `doc` draws <name>-<doc>.lumi.json (`-`: <name>.lumi.json),
#     `theme` is DIRECTION-MODE (lumen-dark), the theme a server sends with the document
#     `# size WxH[r]` renders nothing: the docs page's opening geometry, kept where no PNG is committed
set -e
case ${1:-} in -h|--help) sed -n "2,8p" "$0"; exit 0 ;; esac
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
BIN=${BIN:-$ROOT/lumilang/render_harness/build/render_harness}

if [ ! -x "$BIN" ]; then
    echo "render.sh: $BIN is not built - run:" >&2
    echo "    python3 $ROOT/lumilang/render_harness/build.py" >&2
    exit 1
fi

[ $# -gt 0 ] || set -- $(cd "$ROOT/lumilang/examples" && ls */renders.conf | cut -d/ -f1)
inlined=$(mktemp)
emitted=$(mktemp)
trap 'rm -f "$inlined" "$emitted"' EXIT

for name in "$@"; do
    dir=$ROOT/lumilang/examples/$name
    [ -f "$dir/renders.conf" ] || { echo "render.sh: no $name/renders.conf" >&2; exit 1; }
    # <name>.sequence.json is a whole run of readings, applied in turn
    # before the screenshot; it wins over the one settled reading so an
    # example whose point is history renders one that happened.
    state=
    for s in sequence state; do
        [ -f "$dir/$name.$s.json" ] && { state="--state $dir/$name.$s.json"; break; }
    done
    # <name>/press holds node ids down in every render (the pressed state).
    press=
    [ -f "$dir/press" ] && press="--press $(cat "$dir/press")"
    while read -r size display tick suffix scene screen theme; do
        case $size in ''|'#'*) continue ;; esac
        drawn=$state
        case $scene in ''|-) ;; *) drawn="--state $dir/$name-$scene.state.json" ;; esac
        # A document with `use`, or one writing a kind lumilanglib lowers (`scale`, `ticks`, `needle`: lumilang/libdoc.py),
        # is drawn as lumilanglib resolves it (FMT-5), once per document.
        [ "$screen" = - ] && screen=
        [ "$suffix" = - ] && suffix=
        src=$dir/$name${screen:+-$screen}.lumi.json
        if [ "$src" != "${last:-}" ]; then
            last=$src doc=$src
            if grep -qE '"(use|scale|ticks|needle)"' "$doc"; then
                node "$ROOT/node_modules/.bin/lumilanglib" resolve "$doc" --lib "$ROOT/lumilang/lib" \
                    | node "$ROOT/node_modules/.bin/lumilang-format" --stdin json > "$inlined"
                doc=$inlined
            fi
            # Paint on a node is the checker's to move (FMT-25): the renderer reads only `style`.
            if python3 "$ROOT/lumilang/panelformat.py" "$doc"; then
                node --no-warnings "$ROOT/node_modules/.bin/lumilangcheck" "$doc" --emit > "$emitted" || {
                    echo "render.sh: lumilangcheck refuses $src; fix it before drawing it" >&2; exit 1; }
                doc=$emitted
            fi
        fi
        # A trailing `r` on the size is a round panel. That is a different
        # layout and not a crop - `round` is a size class a document patches
        # against (SPEC.md section 4) - and nothing here could ask for one.
        shape=rect
        case $size in *r) shape=round; size=${size%r} ;; esac
        # shellcheck disable=SC2086
        "$BIN" --doc "$doc" $drawn \
               --size "$size" --dpi 150 --shape "$shape" \
               --display "$display" --tick "$tick" $press ${theme:+--theme "$theme"} \
               --out "$dir/$name$suffix.png"
    done < "$dir/renders.conf"
done
