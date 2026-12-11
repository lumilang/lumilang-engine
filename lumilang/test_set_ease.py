#!/usr/bin/env python3
# @req UI-49 @req UI-57
"""A tap's `set` keeps the `ease` it moves: an eased `at` slides; without `ease` it lands.

    python3 lumilang/test_set_ease.py [--print]

A switch's knob: a pill whose tap sets `k` to 1 - k, its knob at
`k * 80 + 10` % across. With `ease` the knob is part way across mid-sweep
and at the far end once it has played; without, it is there in the frame
after the tap. A finger's drag still lands in its frame (test_drag_gesture.mjs).
Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import sys
import tempfile

import test_while as tw
from test_while import Run, fail, read_png
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc  # noqa: E402

KNOB = (247, 239, 239)   # `fg` on the default theme, the knob's fill


def pill_doc(ease):
    x = {"expr": "k * 80 + 10", "ease": {"duration": 300, "timing-function": "linear"}} if ease else calc("k * 80 + 10")
    knob = {"type": "box", "width": "5mm", "height": "5mm", "at": {"x": x, "y": 50},
            "style": {"background-color": "fg", "border-radius": "2.5mm"}}
    pill = {"type": "box", "id": "p", "width": "40mm", "height": "8mm", "on": {"tap": {"set": {"k": calc("1 - k")}}},
            "style": {"background-color": "surface-3", "border-radius": "4mm"}, "children": [knob]}
    return {"lumilang": 1, "id": "pill",
            "root": {"type": "col", "padding": "3mm", "children": [pill]}}


def knob_x(r, doc, tick):
    """The knob's centre column on the pill's middle row, or None."""
    out = r.png(doc, "--state", r.state("k0", {"k": 0}), "--tap", "p@100", "--tick", tick)
    if not out:
        return None
    w, _, rows = read_png(out)
    y = 18 + 24   # 3 mm padding and half the 8 mm pill at 150 dpi
    xs = [x for x in range(w) if all(abs(a - b) <= 24 for a, b in zip(rows[y][x * 3:x * 3 + 3], KNOB))]
    return (xs[0] + xs[-1]) / 2 if xs else None


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--print", action="store_true", help="print the knob's column per tick")
    args = ap.parse_args()
    if not tw.BIN.exists():
        print(f"test_set_ease: {tw.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    with tempfile.TemporaryDirectory() as tmp:
        r = Run(tmp)
        eased = {t: knob_x(r, pill_doc(True), t) for t in (90, 110, 250, 500)}
        snapped = {t: knob_x(r, pill_doc(False), t) for t in (90, 110)}
    if args.print:
        print(f"  eased {eased}\n  snapped {snapped}")
    if None in eased.values() or None in snapped.values():
        fail(f"the knob is drawn at every tick: eased {eased}, snapped {snapped}")
    else:
        start, end = eased[90], eased[500]
        mid = (eased[250] - start) / (end - start) if end != start else -1
        if end - start < 100:
            fail(f"the tap moves the knob across the pill: {eased}")
        if not 0.3 < mid < 0.7:
            fail(f"an eased knob is part way across 150 ms into a 300 ms linear sweep, not {mid:.2f}: {eased}")
        if eased[110] - start > (end - start) * 0.2:
            fail(f"an eased knob has barely moved 10 ms after the tap: {eased}")
        if abs(snapped[110] - end) > 2 or abs(snapped[90] - start) > 2:
            fail(f"without `ease` the knob lands in the frame after the tap: {snapped} (eased end {end})")
    print(f"test_set_ease: {'FAIL' if tw.FAILS else 'ok'} ({len(tw.FAILS)} failure(s))")
    return 1 if tw.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
