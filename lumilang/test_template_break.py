#!/usr/bin/env python3
"""UI-59: a shapes group's template runs draw, dump and report what the same document expanded draws.

Every document in test_template_break/ pushes one edge of the template path (counts at 0, 1, the limits and from
expressions or state; nesting; state, class and `hidden` per instance; mixed and too many parts; eases, ticks; layers,
scrollers, components, taps and focus). Each is drawn by render_harness and by render_harness-templates0 (every
repeat expanded, the oracle) at 480x480 and 320x240, through the states, taps, keys and focus calls cases.json gives;
the pictures, dumps, reported events and logged
warnings must be identical, and both arms must draw. known.json holds today's differences, each under its open
issue: a new difference fails, and so does a held one that no longer differs.

    python3 lumilang/test_template_break.py              build both harnesses, compare every case
    python3 lumilang/test_template_break.py --no-build   use the harnesses already built
    python3 lumilang/test_template_break.py --cases a,b  only these cases
    python3 lumilang/test_template_break.py --heap       also print LumiLang's heap after the build, per arm
    python3 lumilang/test_template_break.py --help       this text

@req UI-59
"""

import argparse
import json
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).absolute().parent
CASES = HERE / "test_template_break"
HARNESS = HERE / "render_harness"
ARMS = {"templates": HARNESS / "build" / "render_harness", "expanded": HARNESS / "build" / "render_harness-templates0"}
SIZES = ("480x480", "320x240")
STEP_MS = 100


def build():
    for extra in ([], ["--templates", "0"]):
        subprocess.run([sys.executable, str(HARNESS / "build.py"), *extra], check=True, stdout=subprocess.DEVNULL)


def draw(binary, name, case, size, work):
    """One arm's picture bytes, dump text, reported events and heap after the build for `case` at `size`."""
    out = work / f"{binary.name}-{name}-{size}"
    state = work / f"{name}.state.json"
    state.write_text(json.dumps(case["states"]))
    argv = [str(binary), "--doc", str(CASES / f"{name}.lumi.json"), "--size", size, "--out", f"{out}.png",
            "--dump", f"{out}.json", "--state", str(state), "--step-ms", str(STEP_MS), "--events", "--counters",
            "--tick", str(case.get("tick", STEP_MS * len(case["states"])))]
    for flag in ("tap", "key", "focus", "down", "move", "up"):
        if flag in case:
            argv += [f"--{flag}", case[flag]]
    run = subprocess.run(argv, capture_output=True, text=True)
    events = [line for line in run.stderr.splitlines() if line.startswith("@@EVENT")]
    log = sorted({line for line in run.stderr.splitlines() if line.startswith(("W (lumilang)", "E (lumilang)"))})   # each once: a repeat count is no verdict
    heap = None
    for line in run.stderr.splitlines():
        if line.startswith("@@COUNTERS "):
            heap = json.loads(line.split(" ", 1)[1]).get("heap_built")
    picture = Path(f"{out}.png").read_bytes() if Path(f"{out}.png").exists() else b""
    dump = Path(f"{out}.json").read_text() if Path(f"{out}.json").exists() else ""
    return {"exit": run.returncode, "picture": picture, "dump": dump, "events": events, "log": log, "heap": heap}


def differences(name, case, work):
    """What differs between the arms for `case`, one word per kind and size, and each arm's heap per size."""
    found, heaps = [], {}
    for size in SIZES:
        arms = {arm: draw(binary, name, case, size, work) for arm, binary in ARMS.items()}
        heaps[size] = {arm: result["heap"] for arm, result in arms.items()}
        if any(result["exit"] or not result["picture"] for result in arms.values()):
            found.append(f"undrawn@{size}")
        for kind in ("exit", "picture", "dump", "events", "log"):
            if arms["templates"][kind] != arms["expanded"][kind]:
                found.append(f"{kind}@{size}")
    return found, heaps


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--no-build", action="store_true", help="use the harnesses already built")
    parser.add_argument("--cases", help="comma-separated case names (default: every case)")
    parser.add_argument("--heap", action="store_true", help="print LumiLang's heap after the build per arm and size")
    args = parser.parse_args()
    started = time.monotonic()
    if not args.no_build:
        build()
    cases = json.loads((CASES / "cases.json").read_text())
    known = json.loads((CASES / "known.json").read_text())
    names = args.cases.split(",") if args.cases else sorted(cases)
    failures = 0
    with tempfile.TemporaryDirectory() as scratch:
        for name in names:
            found, heaps = differences(name, cases[name], Path(scratch))
            held = known.get(name, {})
            verdict = "same" if not found else "differs " + " ".join(found)
            if found and held.get("differs") != found:
                failures += 1
                verdict += f"  FAIL: not as known.json holds ({held.get('differs')})"
            elif not found and held:
                failures += 1
                verdict += f"  FAIL: known.json holds a difference (issue {held.get('issue')}) that is gone"
            print(f"{name:32} {verdict}" + (f"  heap {json.dumps(heaps)}" if args.heap else ""))
    print(f"{len(names)} cases, {failures} failed, {time.monotonic() - started:.1f} s")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
