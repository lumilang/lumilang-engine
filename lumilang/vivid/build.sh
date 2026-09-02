#!/bin/sh
# Build lumilang/vivid/vividbench against the host LVGL the harness already builds,
# with -include lv_target_config.h so it goes down the same #if branches the
# firmware does. COMPLEX=1 additionally defines
# CONFIG_LV_USE_DRAW_SW_COMPLEX_GRADIENTS - note that this only affects THIS
# translation unit; radial and conical also need the shared library rebuilt with
# the same define, which is what makes "they are not compiled in" a fact about
# the panel rather than about a flag.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
LVGL=${LVGL:-/opt/tinylab/lvgl}
HOST=$ROOT/plugin/host
OUT=${OUT:-$HERE/build/vividbench}
mkdir -p "$(dirname "$OUT")"
python3 "$HOST/harness.py" lvgl >/dev/null 2>&1 || true
EXTRA=""
[ "${COMPLEX:-0}" = "1" ] && EXTRA="-DCONFIG_LV_USE_DRAW_SW_COMPLEX_GRADIENTS=1"
cc -O2 -std=gnu17 -w \
   -I"$LVGL" -I"$LVGL/src" -I"$(dirname "$LVGL")" -I"$HOST/render" \
   -include "$HOST/lv_target_config.h" $EXTRA \
   "$HERE/vividbench.c" "$HOST/render/png_write.c" \
   -o "$OUT" -L"$HOST/build" -llvgl_host -lm -Wl,-rpath,"$HOST/build"
echo "built $OUT (complex=${COMPLEX:-0})"
