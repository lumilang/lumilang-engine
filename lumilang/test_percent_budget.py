#!/usr/bin/env python3
# @req CAP-1
"""A fractional `%` size rides carriers the pool has to hold, so the budget charges it: at the limit a document of them
builds, one widget past it is refused rather than halting in LV_ASSERT_MALLOC, and whole percents are charged nothing.

Pool 32 KB, the smallest a board has; each size is its own document on render_harness. benchmarks/fraction-carrier.yml
holds the figures the charge rests on. Needs lumilang/render_harness/build/render_harness (build.py)."""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
HARNESS = HERE / "render_harness" / "build" / "render_harness"
POOL = "32768"
REFUSED = 3   # ESP_ERR_NO_MEM, render_harness's exit for a refused document


def document(count, widget, **top):
    """`count` rows of `widget` in one box, the dearest kind measured; `top` beside the root."""
    rows = [{"type": "row", "id": f"r{index}", **widget} for index in range(count)]
    box = {"type": "box", "id": "holder", "width": "fill", "height": "fill", "children": rows}
    return {"lumilang": 1, "id": "fraction_budget", **top, "root": {"type": "col", "width": "fill", "height": "fill", "children": [box]}}


def built(doc, folder):
    """True for a build, False for a refusal; anything else, an assert above all, stops the test."""
    path = Path(folder) / "doc.json"
    path.write_text(json.dumps(doc))
    run = subprocess.run([str(HARNESS), "--doc", str(path), "--size", "320x240", "--dpi", "160", "--shape", "rect",
                          "--pool", POOL, "--verdict", "--out", str(Path(folder) / "out.png")],
                         capture_output=True, text=True, timeout=120)
    if run.returncode not in (0, REFUSED):
        sys.exit(f"FAIL exit {run.returncode}, neither a build nor a refusal:\n{run.stderr[-600:]}")
    return run.returncode == 0


def limit(widget, folder, **top):
    """The most rows that build, walking up one at a time past the point the pool must refuse."""
    count = 1
    while built(document(count + 1, widget, **top), folder):
        count += 1
        if count > 200:
            sys.exit("FAIL 200 rows built: the pool held by --pool did not bind")
    return count


def main():
    size = {"width": "50.5%", "height": "50.5%"}
    whole = {"width": "50%", "height": "50%"}
    with tempfile.TemporaryDirectory() as folder:
        most = limit(size, folder)
        print(f"fractional rows: {most} build, {most + 1} refused")
        if not built(document(most + 1, whole), folder):
            sys.exit("FAIL whole percents are charged: the same count is refused")
        one_axis = dict(size, height="50%")
        if built(document(most + 1, one_axis), folder):
            sys.exit("FAIL one fractional axis is not charged")
        by_class = {"class": "share"}
        if limit(by_class, folder, classes={"share": size}) != most:
            sys.exit("FAIL a class's fractional size is charged differently")
        patched = dict(whole, when={"compact": size})
        if built(document(most + 1, patched), folder):
            sys.exit("FAIL a `when` patch's fractional size is not charged")
    print("fraction budget: ok")


if __name__ == "__main__":
    main()
