#!/usr/bin/env python3
# @req UI-133
"""`||` and `&&` in a bound size: the operand that decides, patched in place, tied to the keys it reads.

    python3 lumilang/test_expression_logic.py

A box's `width` is `{"expr": ...}`; the laid-out width (render_harness --dump) is the answer. A state array is a
build and then patches, each step the whole state, and `--builds` says whether a patch rebuilt the tree. Needs `python3 lumilang/render_harness/build.py`.
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc  # noqa: E402

HERE = Path(__file__).absolute().parent
BIN = HERE / "render_harness" / "build" / "render_harness"
FAILS = []
SIZES = {   # id -> the expression its width reads
    "or": "level || 50", "and": "door && 70", "chain": "a || b || 9", "mixed": "door == 1 || level > 10 ? 90 : 20",
    "both": "level * 2 || door && 30", "ghost": "never_sent || 50",
}
DOCUMENT = {"lumilang": 1, "id": "logic", "root": {"type": "col", "width": "fill", "height": "fill", "children": [
    {"type": "box", "id": name, "height": 4, "width": {"expr": expression, "min": 7} if name == "ghost" else calc(expression)}
    for name, expression in SIZES.items()]}}
START = {"level": 0, "door": 0, "a": 0, "b": 0}


def widths(directory, steps):
    """The laid-out width of each box after `steps` (state objects, built then patched), and the builds that took."""
    src, state, dump = directory / "doc.json", directory / "state.json", directory / "dump.json"
    src.write_text(json.dumps(DOCUMENT))
    state.write_text(json.dumps(steps))
    done = subprocess.run([str(BIN), "--doc", str(src), "--state", str(state), "--size", "320x240", "--dpi", "150",
                           "--out", str(directory / "out.png"), "--dump", str(dump), "--builds"], capture_output=True, text=True)
    if done.returncode:
        FAILS.append(f"render_harness refused it: {done.stderr.strip()}")
        return {}, 0
    nodes = {node["name"]: node["w"] for node in json.loads(dump.read_text())["nodes"] if node["name"] in SIZES}
    builds = int(done.stderr.split("@@BUILDS")[1].split()[0])
    return nodes, builds


def expect(label, got, want):
    bad = {name: (got.get(name), value) for name, value in want.items() if got.get(name) != value}
    if bad:
        FAILS.append(f"{label}: (got, want) {bad}")
    print(f"{'FAIL' if bad else 'ok  '} {label}")


def main():
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        sizes, _ = widths(folder, [START])
        expect("every key at its declared 0: the fallback of each", sizes, {"or": 50, "and": 0, "chain": 9, "mixed": 20, "both": 0, "ghost": 7})
        sizes, _ = widths(folder, [{**START, "level": 80, "door": 1, "a": 5, "b": 6}])
        expect("keys with readings: the deciding operand", sizes, {"or": 80, "and": 70, "chain": 5, "mixed": 90, "both": 160, "ghost": 7})
        sizes, builds = widths(folder, [START, {**START, "level": 30}])
        expect("a patch moves the width of the box that reads the key", sizes, {"or": 30, "mixed": 90, "both": 60})
        expect("... in place, with no second build", {"builds": builds}, {"builds": 1})
        sizes, _ = widths(folder, [START, {**START, "level": 30}, START])
        expect("a patch back to 0 takes the fallback again", sizes, {"or": 50, "mixed": 20, "both": 0})
        sizes, _ = widths(folder, [START, {**START, "b": 4}])
        expect("a key only `chain` reads moves it and nothing else", sizes, {"or": 50, "and": 0, "chain": 4})
        sizes, _ = widths(folder, [{**START, "a": 3}, {**START, "a": 3, "b": 8}])
        expect("a || b: the second moving under a non-zero first changes nothing", sizes, {"chain": 3})
    print(f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
