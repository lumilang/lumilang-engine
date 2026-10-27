#!/usr/bin/env python3
# @req CI-33
"""The minimised worst cases the perf fuzzing found, each held under a bound per counter on every pull request.

    python3 lumilang/fuzz/test_worst.py             needs `python3 lumilang/render_harness/build.py`
    python3 lumilang/fuzz/test_worst.py --write     each listed bound set to its measured count plus MARGIN
    python3 lumilang/fuzz/test_worst.py selftest    a bound one under its count must fail

lumilang/fuzz/worst/NAME.doc.json is drawn once by render_harness --counters at 480x480 in the board's two bands
(MEA-8); worst.json names, per case, the counters it bounds: {"NAME": {"layouts": 40}}. A count over its bound
fails. The counts are equal on every run (at a fixed address layout), so a bound moves only with the engine: raise one with --write in the
change that explains why. render_harness is a gcc build without the fuzz build's edge counter, so work units
are bounded nightly (triage.py perf), not here.
"""
import json
import math
import platform
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
CASES = HERE / "worst"
BOUNDS = HERE / "worst.json"
BINARY = ROOT / "lumilang" / "render_harness" / "build" / "render_harness"
MARGIN = 1.10   # room for an engine change that costs a little; a regression costs more
TIMEOUT = 30


def fixed_layout():
    """`setarch -R` (no address randomisation) where the kernel allows it: expr_pool_probes counts the collisions of a
    hash of heap addresses, 172 to 205 from run to run when they move, 180 every time when they do not."""
    tool = shutil.which("setarch")
    if tool and subprocess.run([tool, platform.machine(), "-R", "true"], capture_output=True).returncode == 0:
        return [tool, platform.machine(), "-R"]
    return []


def measure(case):
    """The case's counts, from a process of its own."""
    result = subprocess.run([*fixed_layout(), str(BINARY), "--doc", str(case), "--size", "480x480", "--dpi", "160", "--partial",
                             "--counters", "--out", "/dev/null"], capture_output=True, text=True, errors="replace",
                            timeout=TIMEOUT)
    line = next((line for line in result.stderr.splitlines() if line.startswith("@@COUNTERS ")), None)
    if result.returncode or not line:
        sys.exit(f"test_worst: {case.name}: no counts (exit {result.returncode})\n{result.stderr[-2000:]}")
    return json.loads(line[len("@@COUNTERS "):])


def over(name, counts, bounds):
    """Each of this case's counters past its bound, as a line."""
    return [f"OVER  {name}: {counter} {counts[counter]} > {bound}" for counter, bound in bounds.items()
            if counts[counter] > bound]


def check(cases, table):
    bad = [f"worst.json names {name}, which has no case" for name in sorted(set(table) - set(cases))]
    bad += [f"{name} has no bound in worst.json" for name in sorted(set(cases) - set(table))]
    for name, case in sorted(cases.items()):
        if name not in table:
            continue
        counts = measure(case)
        found = over(name, counts, table[name])
        print(("over " if found else "ok   ") + f"{name}  " +
              ", ".join(f"{counter} {counts[counter]}/{bound}" for counter, bound in table[name].items()))
        bad += found
    return bad


def write(cases, table):
    for name, case in sorted(cases.items()):
        counts = measure(case)
        table[name] = {counter: math.ceil(counts[counter] * MARGIN) for counter in table.get(name, {"pool_built": 0})}
    BOUNDS.write_text(json.dumps(table, indent=1, sort_keys=True) + "\n")
    print(f"test_worst: wrote {len(table)} cases' bounds to {BOUNDS.relative_to(ROOT)}")
    return 0


def selftest(cases, table):
    """A bound set one under its count is caught: the check can fail."""
    name = sorted(set(cases) & set(table))[0]
    counter = next(iter(table[name]))
    counts = measure(cases[name])
    if not over(name, counts, {counter: counts[counter] - 1}) or over(name, counts, {counter: counts[counter]}):
        print(f"test_worst: selftest FAILED on {name} {counter}")
        return 1
    print(f"test_worst: selftest ok ({name} {counter}: {counts[counter]} passes its own count, fails one under)")
    return 0


def main(argv):
    if argv and argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    if not BINARY.exists():
        sys.exit(f"test_worst: {BINARY.relative_to(ROOT)} is missing: python3 lumilang/render_harness/build.py")
    cases = {case.name[: -len(".doc.json")]: case for case in CASES.glob("*.doc.json")}
    table = json.loads(BOUNDS.read_text())
    if not cases:
        sys.exit("test_worst: no cases in lumilang/fuzz/worst/")   # an empty set is not a passing one (CI-14)
    if "--write" in argv:
        return write(cases, table)
    if argv and argv[0] == "selftest":
        return selftest(cases, table)
    bad = check(cases, table)
    for line in bad:
        print(line)
    print(f"test_worst: {len(cases)} cases, {len(bad)} wrong")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
