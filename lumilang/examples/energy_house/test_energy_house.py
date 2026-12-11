#!/usr/bin/env python3
"""energy_house on the five boards of lumilang/TOUCH.md section 13, in every
state case: uicheck clean, the battery the one target, and the links reading
the sign - the grid link's dot runs outward while the house exports and
inward while it imports, nothing moves at rest, and a one-frame display
class is graded the same.

    python3 lumilang/examples/energy_house/test_energy_house.py [--print]

Needs the host harness (LVGL) and `python3 lumilang/render_harness/build.py`.
"""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent.parent.parent
sys.path.insert(0, str(ROOT / "lumilang"))
import uicheck  # noqa: E402
from displaysim import read_png  # noqa: E402

BIN = ROOT / "lumilang" / "render_harness" / "build" / "render_harness"
DOC = HERE / "energy_house.lumi.json"
BOARDS = (("320x240", 167, "rect"), ("480x320", 165, "rect"), ("800x480", 133, "rect"),
          ("240x240", 188, "round"), ("466x466", 461, "round"))
CASES = {p.name[len("energy_house"):-len(".state.json")].lstrip("-") or "noon": json.loads(p.read_text())
         for p in sorted(HERE.glob("energy_house*.state.json"))}
NOT_THE_DOCUMENT = {"TOUCH-14"}   # the carrier's manifest, as watch-launcher's test says
BEAT = (900, 1050)                # two ticks one beat apart, no dot wrapping between them


def graded(size, dpi, shape, state, display, tmp):
    """The laid-out screen as uicheck reads it."""
    prefix = Path(tmp) / f"eh-{dpi}-{display}"
    cmd = [sys.executable, str(ROOT / "plugin" / "host" / "harness.py"), "render", "clock-face",
           "--doc", str(DOC), "--state", json.dumps(state), "--size", size, "--dpi", str(dpi),
           "--shape", shape, "--display", display, "--nav", "gesture", "--tick", "1000", "--seed", "1",
           "--dump", str(prefix)]
    r = subprocess.run(cmd, capture_output=True, text=True, cwd=str(ROOT))
    if r.returncode != 0:
        raise SystemExit(f"test_energy_house: harness refused {size}@{dpi} {display}:\n{r.stderr.strip()}")
    return uicheck.load(f"{prefix}-{size}.json")


def frame(size, dpi, shape, state, tick, tmp):
    """(pixels, boxes by id) of one frame at `tick`."""
    out, tree, reading = Path(tmp) / "f.png", Path(tmp) / "f.json", Path(tmp) / "state.json"
    reading.write_text(json.dumps(state))
    subprocess.run([str(BIN), "--doc", str(DOC), "--state", str(reading), "--size", size,
                    "--dpi", str(dpi), "--shape", shape, "--tick", str(tick), "--out", str(out),
                    "--dump", str(tree)], check=True, capture_output=True, timeout=60)
    return read_png(out), {n["name"]: n for n in json.loads(tree.read_text())["nodes"] if n["name"]}


def dot_x(png, other, box, dpi):
    """Centre column of the dot `png` draws on a horizontal link and `other`, a beat away, does not:
    read on a row 0.4 mm off the track's middle, which a dot covers and the track does not."""
    rows, theirs = png[2], other[2]
    y = box["y"] + box["h"] // 2 - round(0.4 * dpi / 25.4)
    px = lambda r, x: r[y][x * 3:x * 3 + 3]  # noqa: E731
    # The middle of the link: on a round panel the other arms' dots cross its end at the junction.
    cols = range(box["x"] + box["w"] // 5, box["x"] + box["w"] * 4 // 5)
    ground = max({bytes(px(theirs, x)) for x in cols}, key=[bytes(px(theirs, x)) for x in cols].count)
    mine = [x for x in cols if px(rows, x) != px(theirs, x) and bytes(px(rows, x)) != ground]
    return sum(mine) / len(mine) if mine else None


def check_touch(size, dpi, shape, tmp):
    """uicheck clean and the battery the one target, in every case and display class."""
    bad = []
    want = ["battery_r"] if shape == "round" else ["battery"]
    for case, state in CASES.items():
        for display in ("colour", "grey", "mono"):
            s = graded(size, dpi, shape, state, display, tmp)
            errs = uicheck.errors([f for f in uicheck.run(s) if f.rule not in NOT_THE_DOCUMENT])
            bad += [f"{size} {case} {display}: {e}" for e in errs]
            names = sorted(w.name for w in s.targets)
            if names != want:
                bad.append(f"{size} {case} {display}: targets {names}, want {want}")
    return bad


def check_sign(size, dpi, shape, tmp, show):
    """One dot on the grid link, whichever way: 1 kW is under the second dot's step."""
    link = "grid_arm" if shape == "round" else "grid_link"
    runs = {}
    for name, kw in (("export", -1.0), ("import", 1.0), ("rest", 0)):
        state = dict(CASES["noon"], grid_power=kw)
        a, boxes = frame(size, dpi, shape, state, BEAT[0], tmp)
        b, _ = frame(size, dpi, shape, state, BEAT[1], tmp)
        runs[name] = (dot_x(a, b, boxes[link], dpi), dot_x(b, a, boxes[link], dpi))
    if show:
        print(f"  {size} {shape}: {link} dot x {runs}")
    out, back, rest = runs["export"], runs["import"], runs["rest"]
    bad = []
    if None in out + back or not (out[1] > out[0] and back[1] < back[0]):
        bad.append(f"{size}: the grid link's dot runs to the grid exporting {out} and from it importing {back}")
    if rest != (None, None):
        bad.append(f"{size}: a link at 0 kW draws no dot: {rest}")
    return bad


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    ap.add_argument("--print", action="store_true", help="print each board's dot positions")
    a = ap.parse_args()
    if not BIN.exists():
        raise SystemExit(f"test_energy_house: {BIN} is not built - python3 lumilang/render_harness/build.py")
    bad = []
    with tempfile.TemporaryDirectory() as tmp:
        for size, dpi, shape in BOARDS:
            found = check_touch(size, dpi, shape, tmp) + check_sign(size, dpi, shape, tmp, a.print)
            print(f"{size} {shape} @ {dpi} dpi: {len(CASES)} cases x 3 display classes, {len(found)} failure(s)")
            bad += found
    for b in bad:
        print("FAIL " + b)
    print("energy_house: " + ("clean on five boards" if not bad else f"{len(bad)} failure(s)"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
