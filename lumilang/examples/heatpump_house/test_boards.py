#!/usr/bin/env python3
"""heatpump_house graded on the five panels of lumilang/TOUCH.md section 13, each
at its own density and in every state case, and once on 1-bit glass: the host
harness lays the document out and dumps the tree, uicheck grades it, and the
targets a finger can reach are the ones the document means.

    python3 lumilang/examples/heatpump_house/test_boards.py

Needs the host harness (LVGL).
"""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parents[2]
sys.path.insert(0, str(ROOT / "lumilang"))
import uicheck  # noqa: E402

NAME = HERE.name
PANELS = (("320x240", 167, "rect"), ("480x320", 165, "rect"), ("800x480", 133, "rect"),
          ("240x240", 188, "round"), ("466x466", 461, "round"))
TARGETS = {"rect": ["bath", "dhw", "living", "mode"], "round": ["r_dhw", "r_living"]}
CARRIER = {"TOUCH-14"}   # the carrier plugin's manifest, not this document


def graded(size, dpi, shape, state, display, tmp):
    prefix = Path(tmp) / f"{shape}-{dpi}-{state.stem}-{display}"
    run = subprocess.run(
        [sys.executable, str(ROOT / "plugin" / "host" / "harness.py"), "render", "clock-face",
         "--doc", str(HERE / f"{NAME}.lumi.json"), "--state", str(state), "--size", size,
         "--dpi", str(dpi), "--shape", shape, "--display", display, "--nav", "gesture",
         "--tick", "1700", "--seed", "1", "--dump", str(prefix)],
        capture_output=True, text=True, cwd=str(ROOT))
    if run.returncode:
        raise SystemExit(f"{NAME}: the harness refused {size} {state.name}:\n{run.stderr.strip()}")
    return uicheck.load(f"{prefix}-{size}.json")


def main():
    states = sorted(HERE.glob(f"{NAME}*.state.json"))
    failures = []
    with tempfile.TemporaryDirectory() as tmp:
        for size, dpi, shape in PANELS:
            for state, display in [(s, "colour") for s in states] + [(states[0], "mono")]:
                screen = graded(size, dpi, shape, state, display, tmp)
                found = [f for f in uicheck.run(screen) if f.rule not in CARRIER]
                wrong = [str(e) for e in uicheck.errors(found)]
                names = sorted(w.name for w in screen.targets)
                if names != TARGETS[shape]:
                    wrong.append(f"targets {names}, want {TARGETS[shape]}")
                print(f"{size} {shape} @ {dpi} dpi, {state.name.split('.')[0].partition('-')[2] or 'heating'}, {display}: "
                      f"{len(names)} target(s), {len(wrong)} error(s), {len(found)} finding(s)")
                failures += [f"{size} {state.name} {display}: {w}" for w in wrong]
    for line in failures:
        print("FAIL " + line)
    print(f"{NAME}: " + (f"{len(failures)} failure(s)" if failures else "clean on all five panels"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
