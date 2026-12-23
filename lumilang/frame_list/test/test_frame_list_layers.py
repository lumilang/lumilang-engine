#!/usr/bin/env python3
"""@req CAP-15: the frame list takes the display's frame and leaves a cache's copy to the CPU: test_frame_list_layers.c
built against the host's 32-bit LVGL (the phone's) with lumilang_frame_list.c, and run (a few seconds once LVGL is built)."""
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "host"))
import harness  # noqa: E402

DEPTH = "android"   # harness.ANDROID_COLOUR: the 32-bit build the list needs


def main():
    try:
        library = harness.build_lvgl(quiet=True, depth=DEPTH)
        program = harness.BUILD / "test_frame_list_layers"
        flags = [harness.OPT, "-std=gnu17", "-g", "-Wall", "-Werror", "-DLUMILANG_FRAME_LIST=1"] + [f"-I{path}" for path in harness.ENGINE_INCS] + harness.lv_flags(DEPTH)
        sources = [Path(__file__).with_suffix(".c"), harness.ENGINE / "lumilang_frame_list.c", harness.ENGINE / "lumilang_frame_mesh.c"]
        objects, _ = harness.compile_all([(path, "frame_list_layers__" + path.stem) for path in sources], flags, harness.BUILD / "obj-frame-list-layers", "test_frame_list_layers")
        harness.link(objects, program, extra=[str(library), "-lm", f"-Wl,-rpath,{library.parent}"])
    except harness.Refused as refused:
        sys.exit(f"test_frame_list_layers: could not build: {refused}")
    ran = subprocess.run([str(program)], capture_output=True, text=True)
    print((ran.stdout + ran.stderr).strip())
    sys.exit(ran.returncode)


if __name__ == "__main__":
    main()
