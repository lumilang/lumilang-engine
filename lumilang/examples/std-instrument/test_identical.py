#!/usr/bin/env python3
"""std-instrument draws the cookbook's I1 pixel for pixel on both round boards (FMT-21).

    python3 lumilang/examples/std-instrument/test_identical.py    needs render_harness/build.py first

Renders std-instrument (its `use` inlined by lumilanglib) and std-instrument-copy with render_harness at each
round board's own size and density, and fails on the first byte that differs.
@req FMT-21
"""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent.parent
HARNESS = ROOT / "lumilang" / "render_harness" / "build" / "render_harness"
BOARDS = (("240x240", 265), ("466x466", 461))


def render(doc, out, size, dpi):
    done = subprocess.run([str(HARNESS), "--doc", str(doc), "--state", str(HERE / "std-instrument.state.json"),
                           "--size", size, "--dpi", str(dpi), "--shape", "round", "--tick", "1000", "--out", str(out)],
                          capture_output=True, text=True)
    if done.returncode:
        sys.exit(f"FAIL: render_harness refused {doc.name} at {size}:\n{done.stderr[-2000:]}")
    return out.read_bytes()


def main():
    if not HARNESS.is_file():
        sys.exit(f"FAIL: {HARNESS} is not built - run python3 lumilang/render_harness/build.py")
    with tempfile.TemporaryDirectory() as scratch:
        inlined = Path(scratch, "inlined.lumi.json")
        inlined.write_text(subprocess.run(
            ["node", str(ROOT / "node_modules" / ".bin" / "lumilanglib"), "resolve", str(HERE / "std-instrument.lumi.json"),
             "--lib", str(ROOT / "lumilang" / "lib")], check=True, capture_output=True, text=True).stdout)
        failed = 0
        for size, dpi in BOARDS:
            library_png = render(inlined, Path(scratch, f"std-{size}.png"), size, dpi)
            copy_png = render(HERE / "std-instrument-copy.lumi.json", Path(scratch, f"copy-{size}.png"), size, dpi)
            same = library_png == copy_png
            failed += not same
            print(f"{'ok  ' if same else 'FAIL'} {size} round at {dpi} dpi: std-instrument "
                  f"{'draws' if same else 'does not draw'} the copied I1's bytes")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
