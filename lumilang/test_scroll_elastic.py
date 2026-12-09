#!/usr/bin/env python3
"""Elastic ends and a flick's coast of a non-snap scroller, and a snap pager's page: timed pointer events through render_harness.

    python3 lumilang/test_scroll_elastic.py [--mode none|bounce|clamp] [--pagers]

--mode names the scroller's `overscroll` key (none: no key); with no --mode it runs bounce and clamp. Prints the numbers; exits 1 on a wrong one.
With no --mode it also builds render_harness-overscroll0 and checks that it clamps a scroller stating bounce. @req UI-198"""
import glob
import json
import subprocess
import sys
from pathlib import Path

import hostscenario

SIZE = "480x480"
STATES = {"bounce": {"overscroll": "bounce"}, "clamp": {"overscroll": "clamp"}, "none": {}}
TOP = 250   # the finger's y at the press, inside the list


def document(mode):
    items = [{"type": "button", "width": "fill", "height": "12mm", "text": f"item {number}"} for number in range(20)]
    scroller = {"type": "col", "id": "list", "width": "fill", "height": "60mm", "scroll": "y", "gap": "2mm", "children": items}
    scroller.update(STATES[mode])
    return {"lumilang": 1, "id": "sc", "root": {"type": "col", "width": "fill", "height": "fill", "children": [scroller]}}


def run(doc, steps, tick):
    return hostscenario.render(doc, size=SIZE, args=(*steps, "--tick", tick)).node("list")


def path(down, moves, up_ms=None):
    """--down at `down` (x, y, ms), --move through `moves` (y, ms), --up after the last."""
    steps = ["--down", f"240:{down[0]}@{down[1]}"] + [word for y, ms in moves for word in ("--move", f"240:{y}@{ms}")]
    if up_ms is not None:
        steps += ["--up", f"240:{moves[-1][0]}@{up_ms}"]
    return steps


def drag_past_top(doc, pixels, step=8):
    """The finger pulls the list down at its top by `pixels` in `step` px reads 16 ms apart: how far the content moved."""
    moves = [(TOP + step * read, 100 + 16 * read) for read in range(1, pixels // step + 1)]
    return path((TOP, 100), moves), moves[-1][1] + 10


def rest_time(doc, steps, up_ms):
    """The first 20 ms tick, counted from the lift, at which the offset is back at 0 and settled; None within 600 ms."""
    for after in range(20, 600, 20):
        node = run(doc, steps, up_ms + after)
        if node["scroll_y"] == 0 and node["settled"]:
            return after
    return None


def flick(doc, speed):
    """Up the list by `speed` px per 16 ms for 6 reads then lift: (offset at the lift, offset at rest)."""
    moves = [(TOP - speed * read, 100 + 16 * read) for read in range(1, 7)]
    lift_ms = moves[-1][1] + 16
    steps = path((TOP, 100), moves, lift_ms)
    return run(doc, steps, lift_ms)["scroll_y"], run(doc, steps, lift_ms + 700)["scroll_y"]


def pagers():
    """Each pager example's scrollers swiped along their snap axis: (name, scroller, offset, picture digest) rows to compare between builds."""
    rows = []
    for path_ in sorted(glob.glob("lumilang/examples/pages_*/pages_*.lumi.json") + glob.glob("lumilang/examples/carousel/*.lumi.json")
                        + glob.glob("lumilang/examples/sonos_mixer/sonos_mixer.lumi.json") + glob.glob("lumilang/fixtures/each*.lumi.json")
                        + glob.glob("lumilang/examples/ha_concepts/ha_concepts-glass-*.lumi.json")):
        doc = json.load(open(path_))
        base = hostscenario.render(doc, size=SIZE, args=("--tick", 300))
        for name, row in base.nodes.items():
            if not row.get("snap"):
                continue
            across = row["snap"] == "x"
            for delta in (-1, 1):
                reads = [(row["cx"] + delta * 40 * read, 100 + 16 * read) if across else (row["cy"] + delta * 40 * read, 100 + 16 * read) for read in range(1, 6)]
                steps = ["--down", f"{row['cx']}:{row['cy']}@100"] + [word for along, ms in reads for word in ("--move", f"{along}:{row['cy']}@{ms}" if across else f"{row['cx']}:{along}@{ms}")]
                steps += ["--up", f"{reads[-1][0]}:{row['cy']}@196" if across else f"{row['cx']}:{reads[-1][0]}@196"]
                frame = hostscenario.render(doc, size=SIZE, args=(*steps, "--tick", 900))
                node = frame.nodes[name]
                rows.append((path_.split("/")[-1], name, delta, node.get("scroll_x"), node.get("scroll_y"), frame.digest))
    return rows


def check(mode, stated=None):
    """Prints the numbers of a scroller that states `stated` (default `mode`) and the problems against what `mode` must do."""
    doc = document(stated or mode)
    bad = []
    out = {}
    for pixels in (40, 96):
        steps, tick = drag_past_top(doc, pixels)
        out[pixels] = run(doc, steps, tick)["scroll_y"]
        print(f"mode {mode}: finger pulled {pixels} px past the top: content offset {out[pixels]} px")
    steps, tick = drag_past_top(doc, 96)
    up_ms = tick + 6
    steps += ["--up", f"240:{TOP + 96}@{up_ms}"]
    back = rest_time(doc, steps, up_ms)
    print(f"mode {mode}: lifted at 96 px: offset {run(doc, steps, up_ms - 1)['scroll_y']} -> back at 0 after {back} ms")
    coasts = []
    for speed in (2, 4, 8, 16):
        lift, rest = flick(doc, speed)
        coasts.append(rest - lift)
        print(f"mode {mode}: flick {speed} px per 16 ms: offset at lift {lift}, at rest {rest}, coast {rest - lift} px")
    if mode == "bounce":
        for pixels in out:   # the read that crosses the end moves in full (elastic_diff()), every later one by a quarter
            if abs(-out[pixels] - (8 + (pixels - 8) // 4)) > 2:
                bad.append(f"a {pixels} px drag past the end is not a quarter of the finger's travel after its first read")
        if back is None or back > 400:
            bad.append(f"a stretched scroller is not back within 400 ms of the lift ({back})")
        if min(coasts) <= 0 or coasts != sorted(coasts):
            bad.append(f"a flick does not coast further the faster it is: {coasts}")
    elif out[96] != 0 or any(coasts):
        bad.append("a clamping scroller gave past its end or coasted")
    return bad


def clamps_without_the_option():
    """An image built without the option scrolls a document that states bounce as clamp: the problems found."""
    executable = Path(hostscenario.HARNESS).with_name("render_harness-overscroll0")
    build = subprocess.run([sys.executable, "lumilang/render_harness/build.py", "--overscroll", "0"], capture_output=True, text=True)
    if build.returncode or not executable.exists():
        return [f"render_harness --overscroll 0 does not build: {build.stderr[-300:]}"]
    hostscenario.HARNESS = executable
    try:
        return check("clamp", "bounce")
    finally:
        hostscenario.HARNESS = executable.with_name("render_harness")


def main():
    if "--pagers" in sys.argv:
        for row in pagers():
            print(*row)
        return 0
    modes = [sys.argv[sys.argv.index("--mode") + 1]] if "--mode" in sys.argv else ["bounce", "clamp"]
    bad = [line for mode in modes for line in check(mode)]
    if "--mode" not in sys.argv:
        bad += clamps_without_the_option()
    for line in bad:
        print("BAD", line)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
