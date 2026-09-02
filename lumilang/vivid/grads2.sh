#!/bin/sh
# Every gradient measurement in research/vivid.md section 3, from the pixels.
# Needs build.sh run twice: once plain, once with COMPLEX=1 against an LVGL
# built with the same define (see the note at the end).
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
B=${BIN:-$HERE/build/vividbench}
CX=${BIN_CX:-$HERE/build/vividbench_cx}
G=${OUT:-$HERE/build/grads}
mkdir -p "$G"
m() { n=$1; shift; printf '%-34s ' "$n"; python3 "$HERE/analyse.py" "$@"; }

echo "=== two-stop VER ramps, 320 px, LVGL 9.4 sw (there is no dithering) ==="
for spec in "enamel-ladder:#001c21:#104d52" "enamel-acc:#18555a:#52e3ef" \
            "lantern-ladder:#181000:#31291c" "lantern-acc:#735121:#ffc663" \
            "signal-ladder:#000000:#181818" "signal-acc:#a5285a:#ef9abd" \
            "hearth-ladder:#181008:#423831" "twohue-accent-cool:#52e3ef:#52baef" \
            "twohue-heat-cool:#ff965a:#52baef"; do
  n=${spec%%:*}; rest=${spec#*:}; c1=${rest%%:*}; c2=${rest##*:}
  "$B" grad "$G/$n.png" ver "$c1" "$c2" >/dev/null
  m "$n" "$G/$n.png" v 8 0 240 320
done

echo "=== short ramps: where a gradient earns its place ==="
for h in 32 24 16 8; do
  "$B" grad "$G/edge$h.png" ver "#18555a" "#52e3ef" $h >/dev/null
  m "enamel-edge-${h}px" "$G/edge$h.png" v 8 0 240 $h
done

echo "=== dither off/on: raw, and read through a 4 px window ==="
"$B" dith "$G/dith-off.png" "#001c21" "#104d52" off
"$B" dith "$G/dith-on.png"  "#001c21" "#104d52" on
m "dith-off raw"  "$G/dith-off.png" v 8 0 240 320
m "dith-on  raw"  "$G/dith-on.png"  v 8 0 240 320
m "dith-off eye4" "$G/dith-off.png" v 8 0 240 320 4
m "dith-on  eye4" "$G/dith-on.png"  v 8 0 240 320 4

echo "=== radial and conical: only exist with COMPLEX_GRADIENTS ==="
if [ -x "$CX" ]; then
  "$CX" grad "$G/radial.png"  radial  "#001c21" "#52e3ef" >/dev/null
  "$CX" grad "$G/conical.png" conical "#18555a" "#52e3ef" >/dev/null
  "$CX" grad "$G/linear.png"  linear  "#001c21" "#104d52" >/dev/null
  m "radial  vertical through centre" "$G/radial.png"  v 120 0 240 320
  m "radial  horizontal, centre out"  "$G/radial.png"  h 120 160 240 161
  m "conical a row above the centre"  "$G/conical.png" h 0 150 240 151
  m "linear  vertical"                "$G/linear.png"  v 8 0 240 320
else
  echo "  no $CX - build an LVGL with -DCONFIG_LV_USE_DRAW_SW_COMPLEX_GRADIENTS=1"
  echo "  and link vividbench.c against it; the stock build refuses these kinds,"
  echo "  which is the finding."
fi
