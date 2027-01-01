#!/usr/bin/env python3
"""The engine on LVGL as its maker ships it, which is what the ESP-IDF component gives anybody's project, draws the same pixels as
on the LVGL of host/patches/lvgl. A call to a function only those patches add fails here, unless lumilang_lvgl_stock.c has it.

    python3 host/test/test_stock_lvgl.py

The renderer's own objects are linked a second time, with that LVGL.
"""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE.parent))
import harness  # noqa: E402

RENDERER = ROOT / "lumilang" / "render_harness" / "build" / "render_harness"
STOCK = ROOT / "lumilang" / "ports" / "esp-idf" / "lumilang_lvgl_stock.c"
EXAMPLES = ROOT / "lumilang" / "examples"
DESIGNS = [EXAMPLES / name / f"{name}.lumi.json" for name in ("thermostat", "espresso", "room_glass", "ha_controls")] + sorted(
    (ROOT / "examples" / "esp-idf" / "hello").rglob("*.lumi.json"))
# The host renderer reads the pixel meter of host/patches/host, which counts and draws nothing.
METER = ("#include <stdint.h>\nuint64_t lv_pixel_meter_px[8], lv_pixel_meter_calls[8], lv_pixel_meter_flushed;\nuint8_t lv_pixel_meter_hint;\n")


def stock_renderer():
    """render_harness, linked with the pinned LVGL release built without a patch or a guard."""
    lvgl, folder = harness.LVGL_DEP.require(), harness.BUILD / "stock"
    folder.mkdir(parents=True, exist_ok=True)
    meter = folder / "meter.c"
    meter.write_text(METER)
    units = [(source, "__".join(source.relative_to(lvgl).parts)[:-2], []) for source in sorted(lvgl.glob("src/**/*.c"))]
    units += [(path, path.stem, []) for path in (STOCK, meter, harness.LV_ASSERT_HOOK / "lv_assert_hook.c")]
    flags = [flag for flag in harness.lv_flags() if not flag.startswith(("-DLUMILANG_LV_", "-DLUMILANG_PIXEL_METER"))]
    objects, _ = harness.compile_all(units, [harness.OPT, "-std=gnu17", "-w", "-fPIC", *flags], folder / "objects", "stock LVGL")
    library = folder / "liblvgl_stock.so"
    subprocess.run([harness.CC, "-shared", "-o", str(library), *map(str, objects), "-lm"], check=True)
    linked = Path(f"{RENDERER}.inputs").read_text().splitlines()   # what harness.link() gave the renderer
    patched = [item for item in linked if item.endswith(".so")]
    if len(patched) != 1:
        sys.exit(f"test_stock_lvgl: {RENDERER.name} is linked with {patched}, not with one LVGL library")
    renderer = folder / "render_harness"
    run = subprocess.run([harness.CC, *(str(library) if item in patched else item for item in linked), "-o", str(renderer), "-lm"],
                         capture_output=True, text=True)
    if run.returncode:
        sys.exit("test_stock_lvgl: FAIL: the engine calls what only patched LVGL has; give lumilang_lvgl_stock.c one\n" + run.stderr.strip())
    return renderer


def main():
    if not RENDERER.exists():
        sys.exit("test_stock_lvgl: run python3 lumilang/render_harness/build.py first")
    renderers = {"patched": RENDERER, "stock": stock_renderer()}
    failures = 0
    with tempfile.TemporaryDirectory() as scratch:
        for design in DESIGNS:
            state = Path(str(design).replace(".lumi.json", ".state.json"))
            pictures = {}
            for name, renderer in renderers.items():
                picture = Path(scratch) / f"{design.name}-{name}.png"
                run = subprocess.run([renderer, "--doc", design, "--size", "240x320", "--partial", "--out", picture,
                                      *(["--state", state] if state.exists() else [])], capture_output=True, text=True)
                pictures[name] = picture.read_bytes() if picture.exists() else run.stderr.strip()[-300:] or f"status {run.returncode}"
            if not isinstance(pictures["patched"], bytes) or pictures["patched"] != pictures["stock"]:
                failures += 1
                print(f"FAIL {design.name}: " + (pictures["stock"] if isinstance(pictures["stock"], str) else "other pixels than on patched LVGL"))
    print(f"test_stock_lvgl: {failures} failure(s)" if failures else f"test_stock_lvgl: ok: {len(DESIGNS)} designs")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
