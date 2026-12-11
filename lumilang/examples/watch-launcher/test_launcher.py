#!/usr/bin/env python3
"""watch-launcher graded on the two round panels lumilang/TOUCH.md section 13
names, at their own densities: the host harness lays it out and dumps the
tree, uicheck grades it, and every icon in the state is a glyph the icon face
carries (glyphcheck cannot see state values).

    python3 lumilang/examples/watch-launcher/test_launcher.py

Needs the host harness (LVGL) and LVGL_DIR for glyphcheck. @req UI-51
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent.parent.parent
sys.path.insert(0, str(ROOT / "lumilang"))
import glyphcheck  # noqa: E402
import uicheck  # noqa: E402

DOC = HERE / "watch-launcher.lumi.json"
STATE = HERE / "watch-launcher.state.json"
ROUND = (("240x240", 188), ("466x466", 461))  # TOUCH.md section 13's small and large round
# The carrier's manifest, not this document, is what TOUCH-14 grades.
NOT_THE_DOCUMENT = {"TOUCH-14"}


def dump(size, dpi, tmp):
    prefix = Path(tmp) / f"wl-{dpi}"
    r = subprocess.run(
        [sys.executable, str(ROOT / "plugin" / "host" / "harness.py"), "render", "clock-face",
         "--doc", str(DOC), "--state", str(STATE), "--size", size, "--dpi", str(dpi),
         "--shape", "round", "--nav", "gesture", "--tick", "1000", "--seed", "1",
         "--dump", str(prefix)], capture_output=True, text=True, cwd=str(ROOT))
    if r.returncode != 0:
        raise SystemExit(f"test_launcher: harness refused {size}@{dpi}:\n{r.stderr.strip()}")
    return uicheck.load(f"{prefix}-{size}.json")


def main():
    if {"-h", "--help"} & set(sys.argv[1:]):
        print(__doc__.strip())
        return 0
    bad = []
    n = len(json.loads(STATE.read_text())["verbs"])
    with tempfile.TemporaryDirectory() as tmp:
        for size, dpi in ROUND:
            s = dump(size, dpi, tmp)
            found = [f for f in uicheck.run(s) if f.rule not in NOT_THE_DOCUMENT]
            errs = uicheck.errors(found)
            names = sorted(w.name for w in s.targets)
            print(f"{size} round @ {dpi} dpi: {len(names)} target(s), {len(errs)} error(s), "
                  f"{len(found) - len(errs)} advice")
            bad += [f"{size}: {e}" for e in errs]
            if names != sorted([f"app_{i}" for i in range(n)] + ["ring"]):
                bad.append(f"{size}: targets {names}, want app_0..app_{n - 1} and the ring's drag")
    reach = glyphcheck.Check().reach("icon")
    missing = [f"U+{ord(c):04X}" for c in json.loads(STATE.read_text())["icons"] if ord(c) not in reach]
    if missing:
        bad.append(f"icons the icon face lacks: {', '.join(missing)}")
    for b in bad:
        print("FAIL " + b)
    print("watch-launcher: " + ("clean on both round panels" if not bad else f"{len(bad)} failure(s)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
