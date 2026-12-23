#!/usr/bin/env python3
"""@req CAP-15: the frame list's fill cut (lumilang/engine/lumilang_frame_mesh.c) fills exactly what each fill rule fills, on random
crossing, nested and repeated-point contours: test_frame_mesh.c built with the host's cc and its address and undefined-
behaviour checks, and run (a few seconds)."""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


def main():
    compiler = shutil.which("cc")
    if not compiler:
        sys.exit("test_frame_mesh: no cc on this machine")
    with tempfile.TemporaryDirectory() as scratch:
        program = Path(scratch) / "test_frame_mesh"
        include = ["-I", str(ROOT / "lumilang" / "engine")]
        built = subprocess.run([compiler, "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-Wall", "-Werror", "-o", str(program), str(Path(__file__).with_suffix(".c")),
                                str(ROOT / "lumilang" / "engine" / "lumilang_frame_mesh.c"), "-lm"] + include, capture_output=True, text=True)
        if built.returncode:
            sys.exit(built.stderr[-3000:])
        ran = subprocess.run([str(program)], capture_output=True, text=True)
        print(ran.stdout.strip())
        sys.exit(ran.returncode)


if __name__ == "__main__":
    main()
