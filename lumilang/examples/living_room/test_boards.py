#!/usr/bin/env python3
"""living_room graded on the panels of lumilang/TOUCH.md section 13, in every state case: the host harness
lays the document out and dumps the tree, uicheck grades it, the targets a finger can reach are the
three lamps and the two blinds, and the smallest lamp and the tightest gap between lamps are printed.
Drawn for the 3:2 rectangles 480x320 and 800x480, which must be clean; 320x240 and the round panels
are graded and reported but not required: three 8 mm lamps 14 stage units apart do not fit 320 px.

    python3 lumilang/examples/living_room/test_boards.py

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
DESIGNED_FOR = {"480x320", "800x480"}
TARGETS = ["blind_d", "blind_w", "lamp1", "lamp2", "lamp3"]
CARRIER = {"TOUCH-14"}   # the carrier plugin's manifest, not this document
LAMPS = ("lamp1", "lamp2", "lamp3")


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


def lamp_numbers(screen):
    """(smallest lamp side in mm, tightest gap between two lamps in mm) as the glass has them."""
    boxes = {w.name: w.visible_rect(screen.panel) for w in screen.targets if w.name in LAMPS}
    side = min(min(b[2], b[3]) for b in boxes.values())
    gap = min(uicheck._gap(boxes[a], boxes[b]) for i, a in enumerate(LAMPS) for b in LAMPS[i + 1:])
    return screen.panel.mm(side), screen.panel.mm(gap)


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
                if names != TARGETS:
                    wrong.append(f"targets {names}, want {TARGETS}")
                else:
                    side, gap = lamp_numbers(screen)
                    print(f"{size} {shape} @ {dpi} dpi, {state.name.split('.')[0].partition('-')[2] or 'default'}, {display}: "
                          f"lamps {side:.1f} mm, gap {gap:.1f} mm, {len(wrong)} error(s), {len(found)} finding(s)")
                if size in DESIGNED_FOR:
                    failures += [f"{size} {state.name} {display}: {w}" for w in wrong]
    for line in failures:
        print("FAIL " + line)
    print(f"{NAME}: " + (f"{len(failures)} failure(s)" if failures else "clean on the panels it is drawn for"))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
