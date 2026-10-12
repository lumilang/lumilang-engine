#!/usr/bin/env python3
# @req UI-103
"""The panel's hit-shape arithmetic is the oracle: panel/test/hit_grid.c writes lumilang/hit_golden.txt from lumilang_hit_math.h,
and uihit.py (this file) and hitshape.js (test_hit_golden.mjs, run from here) must give its answer at every point.

    python3 lumilang/test_hit_golden.py            # fresh golden, Python copy, JavaScript copy
    python3 lumilang/test_hit_golden.py --write    # regenerate lumilang/hit_golden.txt after editing lumilang_hit_math.h
"""

import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(HERE))
import uihit  # noqa: E402

GOLDEN = HERE / "hit_golden.txt"
SHOWN = 6   # mismatches printed per copy


def generate():
    with tempfile.TemporaryDirectory() as directory:
        probe = Path(directory) / "hit_grid"
        compiler = shutil.which("cc") or shutil.which("gcc") or "cc"
        result = subprocess.run([compiler, "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "lumilang" / "engine"), "-I", str(ROOT / "lumilang" / "include"),
                            str(ROOT / "panel" / "test" / "hit_grid.c"), "-o", str(probe)], capture_output=True, text=True)
        if result.returncode:
            raise SystemExit("panel/test/hit_grid.c does not compile:\n" + result.stderr)
        return subprocess.run([str(probe)], capture_output=True, text=True, check=True).stdout


def cases(text):
    """The golden's cases: dicts with kind, name, w, h, the pixels asked (xs, ys, rows of '#' inside) and the shape's own lines."""
    out = []
    for line in text.splitlines():
        head, _, rest = line.partition(" ")
        if line.startswith("# ") or not line:
            continue
        if head in ("blob", "pad"):
            out.append({"rows": [], head: [int(token) for token in rest.split()] if head == "blob" else int(rest)})
        elif head in ("hit", "outline"):
            name, width, height = rest.split()
            out[-1].update(kind=head, name=name, w=int(width), h=int(height))
        elif head == "ring":
            out[-1]["ring"] = [int(token) for token in rest.split()]
        elif head in ("x", "y"):
            out[-1][head + "s"] = [int(token) for token in rest.split()]
        else:
            out[-1]["rows"].append(line)
    return out


def pieces(words):
    """A blob's words as uihit's hit list."""
    out, cursor = [], 1
    for _ in range(words[0]):
        kind, count = words[cursor] & 15, words[cursor] >> 4
        cursor += 1
        take = 2 * count if kind == 1 else 3 if kind == 3 else 4
        out.append({{1: "poly", 2: "ellipse", 3: "circle"}[kind]: words[cursor:cursor + take]})
        cursor += take
    return out


def asked(case):
    for row, y in enumerate(case["ys"]):
        for column, x in enumerate(case["xs"]):
            yield x, y, case["rows"][row][column] == "#"


def python_answer(case):
    if case["kind"] == "hit":
        hit = pieces(case["blob"])
        return lambda x, y: uihit.contains(hit, case["w"], case["h"], x, y)
    return lambda x, y: uihit.outline_contains(case["ring"], x, y, case["pad"])


def compare_python(golden):
    bad = []
    for case in golden:
        answer = python_answer(case)
        wrong = [(x, y, want) for x, y, want in asked(case) if answer(x, y) != want]
        if wrong:
            bad.append((case, wrong))
    return bad


def main():
    fresh = generate()
    if "--write" in sys.argv:
        GOLDEN.write_text(fresh)
        print(f"wrote {GOLDEN.relative_to(ROOT)}: {fresh.count(chr(10))} lines")
        return 0
    failed = 0
    if fresh != GOLDEN.read_text():
        print("FAIL  lumilang/hit_golden.txt is not what lumilang_hit_math.h gives: python3 lumilang/test_hit_golden.py --write")
        failed += 1
    golden = cases(fresh)
    points = sum(len(entry["xs"]) * len(entry["ys"]) for entry in golden)
    bad = compare_python(golden)
    for case, wrong in bad[:SHOWN]:
        shape = case["ring"] if case["kind"] == "outline" else case["blob"]
        print(f"FAIL  uihit {case['kind']} {case['name']} {case['w']}x{case['h']} {shape}: {len(wrong)} points differ, first (x, y, panel) {wrong[:3]}")
    failed += bool(bad)
    print(f"{'FAIL' if bad else 'ok  '}  uihit agrees with the panel on {points} points of {len(golden)} cases ({len(bad)} cases differ)")
    js = subprocess.run(["node", "--no-warnings", "test_hit_golden.mjs"], cwd=HERE)
    return 1 if failed or js.returncode else 0


if __name__ == "__main__":
    sys.exit(main())
