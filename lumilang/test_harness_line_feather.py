#!/usr/bin/env python3
# @req UI-205
"""render_harness --line-feather AMOUNT draws clock-moved lines with the phone's soft edges; the plain build refuses the flag.

    python3 lumilang/test_harness_line_feather.py     (builds render_harness and render_harness-line_feather1)

Four shallow lines move with g.uptime. At amount 0 their frame is the coarse two-pixel step a moving line draws on a board; at 100
it has more soft edge pixels, as the phone's renderer draws it. A build without LUMILANG_LINE_FEATHER exits 2 on the flag instead of
drawing hard lines quietly.
"""
import json
import subprocess
import sys
import tempfile
from collections import Counter
from pathlib import Path

HERE = Path(__file__).resolve().parent
BUILD = HERE / "render_harness" / "build"
sys.path.insert(0, str(HERE))
from pngread import decode_png  # noqa: E402

SIZE = "320x240"


def document():
    lines = [{"type": "line", "class": "ink", "width": "100%", "height": "100%", "at": ["{20 + g.uptime % 4000 / 100}", 50],
              "points": [[5, 8 + 22 * index], [70, 14 + 22 * index]]} for index in range(4)]
    return {"lumilang": 1, "id": "feather", "classes": {"ink": {"stroke-color": "#f0f0f0", "stroke-width": 2}},
            "root": {"type": "shapes", "width": "fill", "height": "fill", "children": lines}}


def build(*flags):
    run = subprocess.run([sys.executable, str(HERE / "render_harness" / "build.py"), *flags], capture_output=True, text=True)
    if run.returncode:
        sys.exit(f"test_harness_line_feather: build.py {' '.join(flags)} failed: {run.stderr[-300:]}")


def render(binary, doc, out, *flags):
    return subprocess.run([str(BUILD / binary), "--doc", str(doc), "--size", SIZE, "--epoch", "30000", "--tick", "100", "--out", str(out), *flags],
                          capture_output=True, text=True)


def soft_pixels(png):
    """Pixels that are neither the ground nor the line's own colour: its edge ramp."""
    rows = decode_png(png.read_bytes())[2]
    pixels = Counter(bytes(row[offset:offset + 3]) for row in rows for offset in range(0, len(row), 3))
    solid = {colour for colour, _ in pixels.most_common(2)}
    return sum(count for colour, count in pixels.items() if colour not in solid)


def checks(scratch):
    fails = []
    doc = scratch / "feather.lumi.json"
    doc.write_text(json.dumps(document()))
    counts = {}
    for amount in (0, 100):
        run = render("render_harness-line_feather1", doc, scratch / f"a{amount}.png", "--line-feather", str(amount))
        if run.returncode:
            sys.exit(f"test_harness_line_feather: --line-feather {amount} exited {run.returncode}: {run.stderr[-300:]}")
        counts[amount] = soft_pixels(scratch / f"a{amount}.png")
    if not counts[100] > counts[0]:
        fails.append(f"soft edge pixels at amount 0 and 100 are {counts[0]} and {counts[100]}: the flag does not reach the lines")
    if render("render_harness", doc, scratch / "plain.png", "--line-feather", "100").returncode != 2:
        fails.append("the plain render_harness took --line-feather instead of refusing it")
    return fails, counts


def main():
    build()
    build("--line-feather", "1")
    with tempfile.TemporaryDirectory() as directory:
        fails, counts = checks(Path(directory))
    for failure in fails:
        print(f"FAIL {failure}")
    if not fails:
        print(f"ok   soft edge pixels of moving lines: {counts[0]} at amount 0, {counts[100]} at 100; the plain build refuses the flag")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
