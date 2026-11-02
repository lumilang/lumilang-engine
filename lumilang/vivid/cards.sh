#!/bin/sh
# One effects card per direction and mode, drawn from that theme's own tokens.
# OUT defaults to lumilang/vivid/build/shots.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
BIN=${BIN:-$HERE/build/vividbench}
OUT=${OUT:-$HERE/build/shots}
mkdir -p "$OUT"
for d in ${DIRS:-hearth instrument lumen enamel signal lantern}; do
  for m in dark light night; do
    args=$(cd "$ROOT" && python3 - "$d" "$m" <<'PY'
import sys
sys.path.insert(0, "lumilang")
import theme as T
d, m = sys.argv[1], sys.argv[2]
tok, _ = T.derive(d, "", m, "colour")
print(" ".join(T.hexs(tok[k]) for k in
      ("bg", "surface-1", "surface-3", "outline", "fg", "muted",
       "accent", "accent-container", "on-accent-container", "on-accent")))
PY
)
    "$BIN" card "$OUT/effects-$d-$m.png" $args
  done
done
ls "$OUT" | wc -l
