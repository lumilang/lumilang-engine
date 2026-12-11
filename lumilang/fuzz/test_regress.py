#!/usr/bin/env python3
# @req CI-32
"""Every minimised fuzz finding and crafted hostile document, drawn once under ASan+UBSan: fixed stays fixed.

    python3 lumilang/fuzz/test_regress.py            needs `python3 lumilang/render_harness/build.py --sanitize`
    python3 lumilang/fuzz/test_regress.py --list     each case and what it is expected to do
    python3 lumilang/fuzz/test_regress.py --no-boards --jobs 8

lumilang/fuzz/regress/NAME.doc.json (and NAME.state.json beside it, when there is one) is rendered by
render_harness-san at 480x480; NAME.args beside it holds more of its arguments, whitespace-separated
(`--key jump_next@100`). Each document case is drawn again on every board in boards/*.yml, at the board's own screen,
density, shape, pixels and LVGL pool (tools/fleetboards.py), and is named NAME@BOARD there: a document the 480x480
host draws can still exhaust a 32 KB pool or a 1280x720 screen's draw. NAME.seq, a seq input (a document, its state
and a script, CI-35), is run once by the seq target built with the host's cc (fuzz_lumilang.py replay_build(), objects in
$FUZZ_LUMILANG_BUILD). NAME.allocfail, a document, is loaded by the allocfail target (the same build) once with each of its
allocations refused in turn, twice, and fails on a sanitizer report or a heap the second sweep left larger. A case passes when it exits 0, or 3 (refused), with no sanitizer report, inside TIMEOUT seconds.
regress.json names the cases a finding still breaks: {"NAME": "B-F03", "NAME@BOARD": "#N"}. Such a case is expected
to fail and is reported as `xfail B-F03`; once it passes it fails this test as `XPASS`, so the fix that cured it removes
its line in the same change. Under 2 minutes for the whole set once the seq build's LVGL objects are kept.
"""
import argparse
import concurrent.futures
import json
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent.parent

CASES = HERE / "regress"
EXPECT = HERE / "regress.json"
BIN = ROOT / "lumilang" / "render_harness" / "build" / "render_harness-san"
TIMEOUT = 30
REPORTS = ("ERROR: AddressSanitizer", "runtime error:", "LVGL assert", "ERROR: LeakSanitizer", "ERROR: lumilang-seq",
           "ERROR: lumilang-allocfail")
REPLAYED = {".seq": "seq", ".allocfail": "allocfail"}   # a case's suffix: the replay target that runs it


def name_of(case):
    return case.name.removesuffix(".doc.json").removesuffix(".seq").removesuffix(".allocfail")


HOST_SCREEN = ["--size", "480x480", "--dpi", "160"]


def run(case, replay_binaries=None, screen=HOST_SCREEN):
    if case.suffix in REPLAYED:
        command = [str(replay_binaries[case.suffix]), str(case)]
    else:
        state = case.with_name(case.name.replace(".doc.json", ".state.json"))
        command = [str(BIN), "--doc", str(case), *screen, "--out", os.devnull]
        if state.exists():
            command += ["--state", str(state)]
        more = case.with_name(case.name.replace(".doc.json", ".args"))
        if more.exists():
            command += more.read_text().split()
    env = dict(os.environ, DEBUGINFOD_URLS="", ASAN_OPTIONS="detect_leaks=0",
               UBSAN_OPTIONS=f"halt_on_error=1:print_stacktrace=1:suppressions={HERE / 'ubsan.supp'}")
    try:
        result = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=TIMEOUT, env=env)
    except subprocess.TimeoutExpired:
        return False, f"no answer in {TIMEOUT} s"
    out = result.stdout + result.stderr
    hit = next((line for line in out.splitlines() if any(report in line for report in REPORTS)), None)
    if result.returncode in (0, 3) and not hit:   # 3: lumilang_load refused it, which is a hostile document handled
        return True, ""
    return False, hit or f"exit {result.returncode}"


def runs(cases, boards):
    """(name, case, screen) for each case at 480x480 and each document case on each board."""
    out = [(name_of(case), case, HOST_SCREEN) for case in cases]
    out += [(f"{name_of(case)}@{board['id']}", case, fleetboards.harness_args(board))
            for case in cases if case.suffix not in REPLAYED for board in boards]
    return out


def check(cases, expect, replay_binaries=None, boards=(), jobs=4):
    """Each run's line printed; the wrong ones returned."""
    bad = []
    todo = runs(cases, boards)
    with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
        results = pool.map(lambda job: run(job[1], replay_binaries, job[2]), todo)
        for (name, _, _), (ok, why) in zip(todo, results):
            finding = expect.get(name)
            if ok and finding:
                bad.append(f"XPASS {name}: {finding} no longer breaks it - remove its line from regress.json")
            elif not ok and not finding:
                bad.append(f"FAIL  {name}: {why}")
            mark = "pass " if ok else "xfail" if finding else "FAIL "
            print(f"{mark} {name}" + (f"  ({finding}: {why})" if finding else ""))
    return bad, len(todo)


def unknown(expect, names, cases, boards):
    """regress.json's lines that name no case (a NAME@BOARD one only when the boards run), and names given twice."""
    known = set(names) | {name_of(case) for case in cases}
    bad = [f"regress.json names {name}, which has no case" for name in sorted(set(expect) - known)
           if boards or "@" not in name]
    return bad + [f"two cases are named {name}" for name in sorted({name for name in names if names.count(name) > 1})]


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--list", action="store_true", help="print each run and what it is expected to do")
    parser.add_argument("--no-boards", action="store_true", help="draw each document at 480x480 only")
    parser.add_argument("--jobs", type=int, default=4, help="harness runs at once (default 4)")
    arguments = parser.parse_args()
    expect = json.loads(EXPECT.read_text())
    cases = sorted(CASES.glob("*.doc.json")) + sorted(CASES.glob("*.seq")) + sorted(CASES.glob("*.allocfail"))
    if not arguments.no_boards:   # every board in boards/*.yml: the firmware's board data, beside the engine there
        global fleetboards
        sys.path.insert(0, str(ROOT / "tools"))
        import fleetboards
    boards = [] if arguments.no_boards else fleetboards.profiles()
    names = [name for name, _, _ in runs(cases, boards)]
    if arguments.list:
        for name in names:
            print(f"{name:40} {'xfail ' + expect[name] if name in expect else 'pass'}")
        return 0
    if not BIN.exists():
        sys.exit(f"test_regress: {BIN.relative_to(ROOT)} is missing: python3 lumilang/render_harness/build.py --sanitize")
    replay_binaries = {}
    if any(case.suffix in REPLAYED for case in cases):
        sys.path.insert(0, str(HERE))
        import fuzz_lumilang
        replay_binaries = {suffix: fuzz_lumilang.replay_build(target) for suffix, target in REPLAYED.items()
                           if any(case.suffix == suffix for case in cases)}
    bad = unknown(expect, names, cases, boards)
    wrong, ran = check(cases, expect, replay_binaries, boards, arguments.jobs)
    bad += wrong
    for line in bad:
        print(line)
    print(f"test_regress: {len(cases)} cases, {ran} runs on 480x480 and {len(boards)} boards, {len(bad)} wrong")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
