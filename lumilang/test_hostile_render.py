#!/usr/bin/env python3
"""A `%` of a parent sized by its content resolves parent first (SPEC.md "Layout resolution order"), so LVGL is
never handed sizes that ask for each other: the B-F03 corpus documents, which made LVGL give up its layout and assert
(a restart on the panel), render through render_harness (real lumilang.c, real LVGL, sanitised) at 480x480 and 320x240,
two 50% boxes in a hugging col are 0/0 alone and 50/50 beside a 100 px sibling, two bound 60% ones beside a
20 px one are 12/12, where they grew without end, and a `min_height` or a grid leaves such a share a share.

    python3 lumilang/test_hostile_render.py      (`python3 lumilang/render_harness/build.py` first)

@req SEC-22
"""
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent

BIN = HERE / "render_harness" / "build" / "render_harness"
CORPUS = ROOT / "research" / "lumilang-hardening-2026-10" / "corpus"
SANITIZER = ("ERROR: AddressSanitizer", "runtime error:", "ERROR: LeakSanitizer")
fails = []


def renders(doc, size, dump=None):
    with tempfile.TemporaryDirectory() as tmp:
        out = Path(tmp) / "o.png"
        more = ["--dump", str(dump)] if dump else []
        r = subprocess.run([str(BIN), "--doc", str(doc), "--size", size, "--dpi", "163", "--out", str(out), *more],
                           capture_output=True, text=True, timeout=120,
                           env={**os.environ, "ASAN_OPTIONS": "detect_leaks=0"})
        bad = next((m for m in SANITIZER if m in r.stderr), None)
        if r.returncode or bad or not out.exists():
            fails.append(f"{doc.name} at {size}: exit {r.returncode}: {r.stderr.strip()[-400:]}")
        return r.stdout + r.stderr


def heights(text, names):
    """The laid-out heights of the nodes `names` (a regex class) once `text` is drawn at 480x480, in tree order."""
    with tempfile.TemporaryDirectory() as tmp:
        doc, dump = Path(tmp) / "doc.lumi.json", Path(tmp) / "tree.json"
        doc.write_text(text)
        renders(doc, "480x480", dump)
        tree = dump.read_text() if dump.exists() else ""
    return [int(match[1]) for match in re.finditer(r'"name":"[' + names + r']","type":"[a-z_]+","x":-?\d+,"y":-?\d+,"w":\d+,"h":(\d+)', tree)]


# SPEC.md "Layout resolution order": the parent is measured without its % children, then they take their share.
SHARES = (
    ("two 50% boxes in a hugging col", "ab", [0, 0],
     '{"lumilang":1,"root":{"type":"col","children":[{"type":"box","id":"a","height":"50%"},{"type":"box","id":"b","height":"50%"}]}}'),
    ("two 50% boxes in a hugging col beside 100 px", "ab", [50, 50],
     '{"lumilang":1,"root":{"type":"col","children":[{"type":"box","id":"s","height":100},'
     '{"type":"box","id":"a","height":"50%"},{"type":"box","id":"b","height":"50%"}]}}'),
    # A minimum only bounds a hugging col: 100% along it is its share, of 100 px, or of the 200 px floor (#2077).
    ("100% in a col held at least 40 px, beside 100 px", "sa", [100, 100],
     '{"lumilang":1,"root":{"type":"col","min_height":40,"children":[{"type":"box","id":"s","height":100},{"type":"box","id":"a","height":"100%"}]}}'),
    ("100% in a col held at least 200 px, beside 100 px", "sa", [100, 200],
     '{"lumilang":1,"root":{"type":"col","min_height":200,"children":[{"type":"box","id":"s","height":100},{"type":"box","id":"a","height":"100%"}]}}'),
    # A grid stretches nothing: 100% spanning a hugging grid is a share of the 30 px row and its 10 px gap (#2094).
    ("100% spanning a hugging grid above a 30 px row", "as", [40, 30],
     '{"lumilang":1,"root":{"type":"row","columns":3,"children":[{"type":"box","id":"a","span":3,"height":"100%"},{"type":"box","id":"s","height":30}]}}'),
)


def main():
    if not BIN.exists():
        print(f"test_hostile_render: {BIN} is not built; run python3 lumilang/render_harness/build.py", file=sys.stderr)
        return 2
    for size in ("480x480", "320x240"):
        renders(CORPUS / "bf03b_wrap_loop.lumi.json", size)
    for what, names, want, text in SHARES:
        if (got := heights(text, names)) != want:
            fails.append(f"{what}: {got}, not {want}")
    # The same through the bound arm: two {"expr": "60%"} boxes beside a 20 px one grew without end (B-F03c).
    if (got := heights((CORPUS / "bf03c_bound_loop.lumi.json").read_text(), "abs")) != [12, 12, 20]:
        fails.append(f"two bound 60% boxes beside 20 px in a hugging col: {got}, not [12, 12, 20]")
    for f in fails:
        print(f"FAIL  {f}")
    print(f"test_hostile_render: {3 + len(SHARES)} renders, {len(fails)} failure(s)")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
