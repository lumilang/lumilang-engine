#!/usr/bin/env python3
# @req UI-100
"""Edit mode on an arc, driven by keys through real LVGL: the step, the ends, one commit, the cancel.

    python3 lumilang/test_focus_edit.py

SPEC section 12, "Edit mode": act on an arc is edit mode and sets `edited`; next/previous step by `step`, else a twentieth
of the range (on a range of whole numbers at least two wide, whole numbers, at least one); act commits, once; back
restores the entry value. The ends are reached exactly (INTERACTION K2). A document's `value` change is what act reports.
KNOWN lists what the engine does not do yet: the case runs, prints XFAIL with the number it got, and fails only if it
starts to pass (then move it out). Needs `python3 lumilang/render_harness/build.py`; LUMILANG_RENDER_HARNESS names another binary.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
BIN = Path(os.environ.get("LUMILANG_RENDER_HARNESS", HERE / "render_harness" / "build" / "render_harness"))
FAILS = []
KNOWN = {
    "whole numbers: a range of 10 steps by one, not by a half": "#3867: SPEC section 12 asks for whole steps of at least one on a range of whole numbers",
}


def document(low, high):
    return {"lumilang": 1, "id": "focus_edit", "root": {"type": "col", "width": "fill", "height": "fill", "children": [
        {"type": "button", "id": "first", "text": "first", "on": {"tap": {"emit": "first.tap"}}},
        {"type": "arc", "id": "vol", "width": "20mm", "height": "20mm", "value": {"$": "vol", "min": low, "max": high},
         "on": {"change": {"emit": "vol.set"}}}]}}


def keys(*steps):
    """`next` to the arc (the first stop is the button), then each (role, ms)."""
    return ",".join(["next@100"] + [f"{role}@{ms}" for role, ms in steps])


def run(folder, low, high, start, key_list, tick=1500):
    """The values the document reported, in order, and the arc's states at the end."""
    doc, state, dump = (Path(folder) / name for name in ("doc.json", "state.json", "dump.json"))
    doc.write_text(json.dumps(document(low, high)))
    state.write_text(json.dumps({"vol": start}))
    done = subprocess.run([str(BIN), "--size", "320x240", "--doc", str(doc), "--state", str(state), "--key", key_list,
                           "--events", "--tick", str(tick), "--out", str(Path(folder) / "frame.png"), "--dump", str(dump)],
                          capture_output=True, text=True, check=True)
    reported = [float(found.group(1)) for found in re.finditer(r"@@EVENT value vol\.set vol (\S+)", done.stderr)]
    nodes = {node["name"]: node for node in json.loads(dump.read_text())["nodes"] if node["name"]}
    return reported, nodes["vol"]["state"]


def check(name, got, want, folder, low, high, start, key_list):
    reported, _ = run(folder, low, high, start, key_list)
    ok = reported == want
    if name in KNOWN:
        if ok:
            FAILS.append(f"{name}: passes now; it is no longer a known disagreement")
            print(f"FAIL  {name}: passes now; take it out of KNOWN")
        else:
            print(f"XFAIL {name}: reported {reported}, SPEC says {want} ({KNOWN[name]})")
        return
    if ok:
        print(f"ok    {name}")
    else:
        FAILS.append(name)
        print(f"FAIL  {name}: reported {reported}, want {want}")


def main():
    if not BIN.exists():
        sys.exit(f"{BIN} is not built: python3 lumilang/render_harness/build.py")
    with tempfile.TemporaryDirectory() as folder:
        cases = [
            ("a twentieth of the range: 5 on 0..100", 0, 100, 50, keys(("act", 200), ("next", 300), ("act", 500)), [55.0]),
            ("a twentieth of the range: 50 on 0..1000", 0, 1000, 500, keys(("act", 200), ("next", 300), ("act", 500)), [550.0]),
            ("previous steps down, twice", 0, 100, 50, keys(("act", 200), ("prev", 300), ("prev", 350), ("act", 500)), [40.0]),
            ("the top is reached exactly and held", 0, 100, 95, keys(("act", 200), ("next", 300), ("next", 350), ("next", 400), ("act", 500)), [100.0]),
            ("the bottom is reached exactly and held", 0, 100, 5, keys(("act", 200), ("prev", 300), ("prev", 350), ("act", 500)), [0.0]),
            ("a key that would pass the top lands on it", 0, 100, 98, keys(("act", 200), ("next", 300), ("act", 500)), [100.0]),
            ("a key that would pass the bottom lands on it", 0, 100, 2, keys(("act", 200), ("prev", 300), ("act", 500)), [0.0]),
            ("whole numbers: one key moves a range of 10 by one", 0, 10, 5, keys(("act", 200), ("next", 300), ("act", 500)), [6.0]),
            ("act commits once: a second edit that changes nothing reports nothing", 0, 100, 50,
             keys(("act", 200), ("next", 300), ("act", 400), ("act", 600), ("act", 800)), [55.0]),
            ("back restores the entry value and reports nothing", 0, 100, 50, keys(("act", 200), ("next", 300), ("next", 350), ("back", 450)), []),
            ("after a back the next edit starts from the entry value", 0, 100, 50,
             keys(("act", 200), ("next", 300), ("next", 350), ("back", 450), ("act", 600), ("next", 700), ("act", 800)), [55.0]),
            ("whole numbers: a range of 10 steps by one, not by a half", 0, 10, 5,
             keys(("act", 200), ("next", 300), ("next", 350), ("act", 500)), [7.0]),
        ]
        for name, low, high, start, key_list, want in cases:
            check(name, None, want, folder, low, high, start, key_list)
        _, editing = run(folder, 0, 100, 50, keys(("act", 200)))
        _, resting = run(folder, 0, 100, 50, keys(("act", 200), ("act", 300)))
        for name, ok in (("edit mode sets `edited`", "edited" in editing), ("and a commit clears it", "edited" not in resting)):
            print(("ok    " if ok else "FAIL  ") + name)
            if not ok:
                FAILS.append(name)
    print(f"{len(FAILS)} failed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
