#!/usr/bin/env python3
"""Pull to refresh on a scroller of buttons: a drag past its start, lifted, reports `on.pull` once; short of the reach,
none; while `refreshing` holds, none. A drag down from a button past the 2 mm slop is the pull's and never taps; a tap
without movement taps; a finger slid down onto another button taps neither. Timed pointer events through render_harness.

    python3 lumilang/test_scroll_pull.py

Also builds render_harness-overscroll0 and checks that an image without the scroll option never pulls. Prints each
case; exits 1 on a wrong one. @req UI-207"""
import subprocess
import sys
from pathlib import Path

import hostscenario

SIZE = "480x480"
TOP = 200   # the finger's y at the press, inside the list
BUTTON = 35   # the first button's middle: 12 mm rows at 150 dpi from the list's top
PULL = {"set": {"scan": 1}, "emit": "rooms.scan"}


def document(items):
    """A list of `items` rows that pulls; few rows fit its view, as one room does."""
    rows = [{"type": "button", "id": f"room{number}", "width": "fill", "height": "12mm", "text": f"room {number}",
             "on": {"tap": {"emit": f"room.{number}"}}} for number in range(items)]
    scroller = {"type": "col", "id": "list", "width": "fill", "height": "60mm", "scroll": "y", "gap": "2mm",
                "on": {"pull": PULL}, "refreshing": "{scan == 1}", "children": rows}
    return {"lumilang": 1, "id": "pull", "root": {"type": "col", "width": "fill", "height": "fill", "children": [scroller]}}


def pull(pixels, start_ms=100, lift=True, step=8, top=TOP):
    """A finger at `top` pulled down by `pixels` in `step` px reads 16 ms apart, then lifted: (steps, the lift's ms)."""
    moves = [(top + step * read, start_ms + 16 * read) for read in range(1, pixels // step + 1)]
    lift_ms = moves[-1][1] + 10
    steps = ["--down", f"240:{top}@{start_ms}"] + [word for y, ms in moves for word in ("--move", f"240:{y}@{ms}")]
    if lift:
        steps += ["--up", f"240:{moves[-1][0]}@{lift_ms}"]
    return steps, lift_ms


def reports(doc, steps, tick, state=None):
    """(pulls, taps): the `rooms.scan` and `room.*` reports the run made by `tick`."""
    frame = hostscenario.render(doc, state=state, size=SIZE, args=(*steps, "--tick", tick))
    verbs = [event[0] for event in frame.events]
    return verbs.count("rooms.scan"), sum(verb.startswith("room.") for verb in verbs)


def pulls(doc, steps, tick, state=None):
    return reports(doc, steps, tick, state)[0]


def cases():
    """(name, reports seen, reports wanted) for every case the capability promises."""
    rows = []
    for items, shape in ((1, "one row that fits"), (20, "a list longer than its view")):
        doc = document(items)
        steps, lift_ms = pull(160)
        rows.append((f"{shape}: a 160 px pull, lifted, reports once", pulls(doc, steps, lift_ms + 600), 1))
        steps, lift_ms = pull(40)
        rows.append((f"{shape}: a 40 px pull, short of the reach, reports nothing", pulls(doc, steps, lift_ms + 600), 0))
        steps, lift_ms = pull(160, lift=False)
        rows.append((f"{shape}: a 160 px pull still held reports nothing yet", pulls(doc, steps, lift_ms + 300), 0))
        steps, lift_ms = pull(160)
        rows.append((f"{shape}: while `refreshing` holds, a pull reports nothing", pulls(doc, steps, lift_ms + 600, state={"scan": 1}), 0))
        first, first_lift = pull(160, step=32)   # two presses within the harness's 24 touches
        second, second_lift = pull(160, start_ms=first_lift + 500, step=32)
        rows.append((f"{shape}: a second pull while the first one's refresh runs does not stack", pulls(doc, first + second, second_lift + 600), 1))
    for items, shape in ((1, "one button that fits"), (20, "a list of buttons longer than its view")):
        doc = document(items)
        steps, lift_ms = pull(160, top=BUTTON)
        rows.append((f"{shape}: a pull from a button refreshes and taps nothing", reports(doc, steps, lift_ms + 600), (1, 0)))
        still = ["--down", f"240:{BUTTON}@100", "--up", f"240:{BUTTON}@180"]
        rows.append((f"{shape}: a tap without movement taps the button", reports(doc, still, 700), (0, 1)))
    doc = document(3)
    steps, lift_ms = pull(80, top=BUTTON)   # from the first button onto the second, short of the reach
    rows.append(("a finger slid down onto another button taps neither and pulls nothing", reports(doc, steps, lift_ms + 600), (0, 0)))
    doc = document(20)
    away = ["--down", f"240:{TOP + 160}@100"] + [word for read in range(1, 21) for word in ("--move", f"240:{TOP + 160 - 8 * read}@{100 + 16 * read}")]
    away += ["--up", f"240:{TOP}@430"]
    rows.append(("a drag away from the start reports nothing", pulls(doc, away, 1000), 0))
    return rows


def without_the_option():
    """An image built without the scroll option never pulls: (name, seen, wanted), or the build's failure."""
    executable = Path(hostscenario.HARNESS).with_name("render_harness-overscroll0")
    build = subprocess.run([sys.executable, "lumilang/render_harness/build.py", "--overscroll", "0"], capture_output=True, text=True)
    if build.returncode or not executable.exists():
        return [("render_harness --overscroll 0 builds", build.stderr[-300:], "")]
    hostscenario.HARNESS = executable
    try:
        steps, lift_ms = pull(160)
        return [("an image without the scroll option: a 160 px pull reports nothing", pulls(document(1), steps, lift_ms + 600), 0)]
    finally:
        hostscenario.HARNESS = executable.with_name("render_harness")


def main():
    bad = 0
    for name, seen, wanted in cases() + without_the_option():
        print(f"{'ok  ' if seen == wanted else 'FAIL'}  {name}: {seen} report(s), {wanted} wanted")
        bad += seen != wanted
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
