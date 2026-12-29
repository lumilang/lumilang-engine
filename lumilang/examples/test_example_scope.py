#!/usr/bin/env python3
"""Which examples a pull request's example checks take (check_examples, check_boards), against planted diffs. @req CI-12

A file one check scopes itself (renders.lock, renderlock.py, boards.json, check_boards.py) no longer takes every example
in every check; this shows each check still sees what such a change can break.
"""
import argparse
import json
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import check_boards  # noqa: E402
import check_examples  # noqa: E402
import renderlock  # noqa: E402

FAILS = []
REPRESENTATIVE = set(json.loads((HERE / "representative.json").read_text())["examples"])
OUTSIDER = next(folder.name for folder in check_examples.example_dirs() if folder.name not in REPRESENTATIVE)


def check(ok, what):
    print(("  ok    " if ok else "  FAIL  ") + what)
    if not ok:
        FAILS.append(what)


def planted(paths, recorded=None):
    """check_examples' and check_boards' example names for a diff of `paths`; `recorded` is boards.json at the base."""
    check_examples.moved = check_boards.moved = lambda revision: paths
    check_boards.recorded_at = lambda revision: recorded
    arguments = argparse.Namespace(all=False, changed="base")
    return ({folder.name for folder in check_examples.chosen(arguments, check_examples.example_dirs())},
            {folder.name for folder in check_boards.chosen_examples(arguments)})


def test_recorded():
    check(isinstance(check_boards.recorded_at("HEAD"), dict), "boards.json at HEAD reads")
    check(check_boards.recorded_at("0" * 40) is None, "an unreadable base reads as unknown, not as empty")


def test_scope():
    every = {folder.name for folder in check_examples.example_dirs()}
    for path in check_examples.OWN_SCOPE_FILES:
        check(not check_examples.everything_moved([path]), f"{path} alone does not take every example")
    for path in ("lumilang/examples/render.sh", "lumilang/theme.py", "lumilang-tools"):
        check(check_examples.everything_moved([path]), f"{path} still takes every example")

    examples, boards = planted(["lumilang/examples/renders.lock", f"lumilang/examples/{OUTSIDER}/{OUTSIDER}.lumi.json"])
    check(examples == boards == REPRESENTATIVE | {OUTSIDER}, "a lock line with its example takes that example and the representative set")

    examples, boards = planted(["lumilang/examples/check_boards.py"])
    check(examples == REPRESENTATIVE and boards == every, "an edit to check_boards.py takes every example there alone")

    after = json.loads(check_boards.EXPECT.read_text())
    before = {key: value for key, value in after.items() if not key.startswith(OUTSIDER + "/")}
    before[f"{OUTSIDER}/{OUTSIDER}.lumi.json@nowhere"] = "check:capability"
    examples, boards = planted(["lumilang/examples/boards.json"], before)
    check(examples == REPRESENTATIVE and boards == REPRESENTATIVE | {OUTSIDER},
          "a boards.json change takes the examples its moved keys name, in check_boards alone")

    examples, _ = planted(["lumilang/examples/weather-epaper/weather-epaper.lumi.json"])
    check({"weather-epaper", "torture_home", "torture_home_full"} <= examples, "a changed example takes the ones built from it, step by step")

    _, boards = planted(["lumilang/examples/boards.json"], None)
    check(boards == every, "a base whose boards.json cannot be read takes every example")
    check(check_boards.moved_outcomes({"a/a.lumi.json@x": "check:y"}, {"b/b.lumi.json@x": "check:y"}) == {"a", "b"},
          "an added and a removed outcome both count")


def test_lock_only(scratch):
    """A renders.lock line changed with no example directory: renderlock.py check refuses it, so the narrow scope is safe."""
    lines = renderlock.LOCK.read_text().splitlines()
    index = next(number for number, line in enumerate(lines) if line.startswith(OUTSIDER + " "))
    lines[index] = f"{OUTSIDER} {'0' * 64}"
    lock = scratch / "renders.lock"
    lock.write_text("\n".join(lines) + "\n")
    original, renderlock.LOCK = renderlock.LOCK, lock
    try:
        check(renderlock.check() == 1, "renderlock.py check refuses a lock line its example's directory does not match")
    finally:
        renderlock.LOCK = original


def main():
    test_recorded()
    test_scope()
    with tempfile.TemporaryDirectory() as scratch:
        test_lock_only(Path(scratch))
    print("\nFAILED: " + "; ".join(FAILS) if FAILS else "\nall passed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
