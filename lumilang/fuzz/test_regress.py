#!/usr/bin/env python3
# @req CI-32
"""Every minimised fuzz finding and crafted hostile document, drawn once under ASan+UBSan: fixed stays fixed.

    python3 lumilang/fuzz/test_regress.py            needs `python3 lumilang/render_harness/build.py --sanitize`
    python3 lumilang/fuzz/test_regress.py --list     each case and what it is expected to do

lumilang/fuzz/regress/NAME.doc.json (and NAME.state.json beside it, when there is one) is rendered by
render_harness-san at 480x480; NAME.args beside it holds more of its arguments, whitespace-separated (`--key jump_next@100`). A case passes when the render exits 0, or 3 (refused), with no sanitizer report, inside
TIMEOUT seconds. regress.json names the cases a finding still breaks: {"NAME": "B-F03"}. Such a case is
expected to fail and is reported as `xfail B-F03`; once it passes it fails this test as `XPASS`, so the fix
that cured it removes its line in the same change. Under 2 minutes for the whole set.
"""
import json
import os
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
CASES = HERE / "regress"
EXPECT = HERE / "regress.json"
BIN = ROOT / "lumilang" / "render_harness" / "build" / "render_harness-san"
TIMEOUT = 30
SAN = ("ERROR: AddressSanitizer", "runtime error:", "LVGL assert", "ERROR: LeakSanitizer")


def run(case):
    state = case.with_name(case.name.replace(".doc.json", ".state.json"))
    command = [str(BIN), "--doc", str(case), "--size", "480x480", "--dpi", "160", "--out", os.devnull]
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
    hit = next((line for line in out.splitlines() if any(s in line for s in SAN)), None)
    if result.returncode in (0, 3) and not hit:   # 3: lumilang_load refused it, which is a hostile document handled
        return True, ""
    return False, hit or f"exit {result.returncode}"


def check(cases, expect):
    """Each case's line printed; the wrong ones returned."""
    bad = []
    for c in cases:
        n = c.name[: -len(".doc.json")]
        ok, why = run(c)
        finding = expect.get(n)
        if ok and finding:
            bad.append(f"XPASS {n}: {finding} no longer breaks it - remove its line from regress.json")
        elif not ok and not finding:
            bad.append(f"FAIL  {n}: {why}")
        mark = "pass " if ok else "xfail" if finding else "FAIL "
        print(f"{mark} {n}" + (f"  ({finding}: {why})" if finding else ""))
    return bad


def main():
    expect = json.loads(EXPECT.read_text())
    cases = sorted(CASES.glob("*.doc.json"))
    names = [c.name[: -len(".doc.json")] for c in cases]
    if "--list" in sys.argv:
        for n in names:
            print(f"{n:40} {'xfail ' + expect[n] if n in expect else 'pass'}")
        return 0
    if not BIN.exists():
        sys.exit(f"test_regress: {BIN.relative_to(ROOT)} is missing: python3 lumilang/render_harness/build.py --sanitize")
    bad = [f"regress.json names {n}, which has no case" for n in sorted(set(expect) - set(names))]
    bad += check(cases, expect)
    for b in bad:
        print(b)
    print(f"test_regress: {len(cases)} cases, {len(bad)} wrong")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
