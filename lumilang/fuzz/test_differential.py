#!/usr/bin/env python3
# @req CI-34
"""Every kept differential class judged again by lumilangcheck and the renderer: a disagreement found stays found.

    python3 lumilang/fuzz/test_differential.py          needs render_harness-san (build.py --sanitize) and `npm ci`
    python3 lumilang/fuzz/test_differential.py --list   each case, its board and what it is expected to do

lumilang/fuzz/differential/NAME.doc.json (NAME.state.json beside it, when there is one) is a nightly class's smallest
input, put there by `differential.py keep`. differential.json names its board and, while the class is open, its
issue: such a case must still disagree the same way (`xfail #N`), and agreeing fails as XPASS until the fix that
cured it deletes the issue from its line. A case with no issue must agree. Under a minute for the whole set.
"""
import json
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import differential  # noqa: E402


def judge(server, manifests, name, entry):
    """The case's line printed; what is wrong with it returned, or None."""
    document = differential.CASES / f"{name}.doc.json"
    state = document.with_name(f"{name}.state.json")
    state = state if state.exists() else None
    board = entry["board"]
    classes, check, answer = differential.classify(server, board, manifests[board], document, state)
    found = [(direction, code, frame) for direction, code, frame in classes   # an expected difference is agreement
             if not differential.expected_reason(direction, code, check, answer)]
    directions = {direction for direction, _, _ in found}
    expected = entry["class"].split()[0]
    if "issue" not in entry:
        print(f"{'FAIL ' if found else 'pass '} {name} [{board}]")
        return f"FAIL  {name}: {', '.join(f'{direction} {code}' for direction, code, _ in found)}" if found else None
    print(f"{'xfail' if expected in directions else 'XPASS'} {name} [{board}] (#{entry['issue']}: {entry['class']})")
    if expected in directions:
        return None
    return f"XPASS {name}: #{entry['issue']} ({entry['class']}) no longer disagrees - remove its issue from " \
           f"differential.json"


def listing(cases, expected):
    for name in cases:
        entry = expected.get(name, {})
        expect = f"xfail #{entry['issue']}" if "issue" in entry else "agree"
        print(f"{name:40} {entry.get('board', '?'):18} {expect}")
    return 0


def judge_all(cases, expected):
    """What is wrong with each listed case, judged on its board."""
    with tempfile.TemporaryDirectory() as scratch_name:
        scratch = Path(scratch_name)
        server = differential.LumiLangcheck(scratch)
        try:
            boards = sorted({expected[name]["board"] for name in cases if name in expected})
            manifests = {board: differential.manifest_for(board, scratch) for board in boards}
            return [problem for name in cases if name in expected
                    for problem in [judge(server, manifests, name, expected[name])] if problem]
        finally:
            server.stop()


def main():
    expected = json.loads(differential.EXPECT.read_text())
    cases = sorted(path.name[:-len(".doc.json")] for path in differential.CASES.glob("*.doc.json"))
    if "--list" in sys.argv:
        return listing(cases, expected)
    for needed, how in ((differential.RENDERER, "python3 lumilang/render_harness/build.py --sanitize"),
                        (differential.LUMILANGCHECK, "npm ci")):
        if not needed.exists():
            sys.exit(f"test_differential: {needed.relative_to(differential.ROOT)} is missing: {how}")
    wrong = [f"differential.json names {name}, which has no case" for name in sorted(set(expected) - set(cases))]
    wrong += [f"{name} has no line in differential.json" for name in cases if name not in expected]
    wrong += judge_all(cases, expected)
    for problem in wrong:
        print(problem)
    print(f"test_differential: {len(cases)} cases, {len(wrong)} wrong")
    return 1 if wrong else 0


if __name__ == "__main__":
    sys.exit(main())
