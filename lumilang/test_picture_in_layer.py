#!/usr/bin/env python3
"""test_picture_in_layer - a picture scaled by its box's look is drawn into an ARGB8888 layer, through LVGL's picture-into-ARGB8888 blender.

    python3 lumilang/test_picture_in_layer.py

Needs `python3 lumilang/render_harness/build.py` and gdb. Counts the hits of a breakpoint on lv_draw_sw_blend_image_to_argb8888 while the host
harness draws lumilang/fixtures/picture_in_layer.lumi.json (at least one) and, as the control that the count can be zero, lumilang/fixtures/image.lumi.json
(none). Exit 0 passed, 1 failed, 2 could not run.

@req UI-173
"""
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).absolute().parent.parent
HARNESS = ROOT / "lumilang" / "render_harness" / "build" / "render_harness"
BLENDER = "lv_draw_sw_blend_image_to_argb8888"


def hits(document):
    """How often the harness drawing `document` entered the blender."""
    command = ["gdb", "-batch", "-ex", "set breakpoint pending on", "-ex", f"break {BLENDER}", "-ex", "ignore 1 1000000", "-ex", "run",
               "-ex", "info breakpoints", "--args", str(HARNESS), "--doc", str(document), "--size", "480x480", "--dpi", "150", "--out", "/dev/null"]
    shown = subprocess.run(command, capture_output=True, text=True, check=True).stdout
    found = re.search(r"already hit (\d+) time", shown)
    return int(found.group(1)) if found else 0


def main():
    if not shutil.which("gdb") or not HARNESS.is_file():
        print("test_picture_in_layer: needs gdb and lumilang/render_harness/build.py", file=sys.stderr)
        return 2
    fixtures = ROOT / "lumilang" / "fixtures"
    layered, control = hits(fixtures / "picture_in_layer.lumi.json"), hits(fixtures / "image.lumi.json")
    print(f"{BLENDER}: {layered} hits drawing picture_in_layer, {control} drawing image")
    if layered and not control:
        return 0
    print("FAIL: picture_in_layer must enter the blender and image must not")
    return 1


if __name__ == "__main__":
    sys.exit(main())
