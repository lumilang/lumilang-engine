#!/usr/bin/env python3
# @req UI-15
"""An `each` that does not scroll along its items lays them out as the same template written out as children would.

    python3 lumilang/test_each_layout.py

The lumilang AI challenge's lists (2026-10-21): a grid of eight contacts drew all of them in one cell, a wrapping row
and a forecast row showed two of eight and six and pushed what came after off the panel, a col with no height showed
two of four. Each is drawn twice, from state and written out, and the two must give the same boxes and the same
pixels, with the sibling after the list on the panel. A list that does not scroll builds no more than its budget
window, and says so; one that scrolls is still virtualised. Needs `python3 lumilang/render_harness/build.py`.
"""
import copy
import json
import re
import sys
import tempfile

import test_while as while_test
from test_while import Run, fail
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import read  # noqa: E402

ITEM = {"type": "box", "id": "item", "width": "12mm", "height": "6mm", "style": {"background-color": "accent"},
        "children": [{"type": "label", "id": "name", "text": read(".name")}]}
NAMES = [f"n{index}" for index in range(8)]

# the list as the challenge wrote it, the items it held
CASES = {
    "a two-column grid": ({"type": "row", "columns": 2, "width": "fill", "gap": "1mm"}, 8),
    "a wrapping row": ({"type": "row", "wrap": True, "width": "fill", "gap": "1mm"}, 8),
    "a plain row": ({"type": "row", "gap": "1mm"}, 6),
    "a col with no height": ({"type": "col", "gap": "1mm"}, 4),
}


def screen(listing):
    """`listing` and a box after it, in a col filling the panel."""
    after = {"type": "box", "id": "after", "width": "10mm", "height": "4mm", "style": {"background-color": "danger"}}
    return {"lumilang": 1, "id": "lists", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "1mm",
                                                "gap": "1mm", "children": [dict(listing, id="list"), after]}}


def from_state(listing, count):
    return screen(dict(listing, each={"$": "items", "limit": count}, children=[ITEM]))


def written_out(listing, count):
    items = []
    for index in range(count):
        item = copy.deepcopy(ITEM)
        item["id"] = f"item_{index}"
        item["children"][0].update(id=f"name_{index}", text=NAMES[index])
        items.append(item)
    return screen(dict(listing, children=items))


def drawn(run, doc, state):
    """The PNG's bytes and every named node's box, or (None, {})."""
    dump = run.tmp / "tree.json"
    out = run.png(doc, "--state", state, "--tick", 400, "--dump", dump)
    if not out:
        return None, {}
    nodes = json.loads(dump.read_text())["nodes"]
    return out.read_bytes(), {node["name"]: (node["x"], node["y"], node["w"], node["h"]) for node in nodes if node["name"]}


def check_like_children(run, state):
    for what, (listing, count) in CASES.items():
        pixels, boxes = drawn(run, from_state(listing, count), state)
        want_pixels, want = drawn(run, written_out(listing, count), state)
        items = sum(1 for name in boxes if name.startswith("item_"))
        after = boxes.get("after")
        print(f"{what}: {items} of {count} items, the box after at {after}")
        if items != count:
            fail(f"{what}: {items} of {count} items built")
        if boxes != want:
            fail(f"{what}: from state {sorted(boxes.items())}, written out {sorted(want.items())}")
        if pixels != want_pixels:
            fail(f"{what}: from state and written out draw different pixels")
        if not after or after[1] + after[3] > while_test.H:
            fail(f"{what}: the box after the list is off the panel at {after}")


def check_cap(run):
    """Thirty items in a col that does not scroll: the budget window built, the rest counted and named."""
    state = run.state("thirty", {"items": [{"name": f"r{index}"} for index in range(30)]})
    _, boxes = drawn(run, from_state({"type": "col"}, 40), state)
    built = sum(1 for name in boxes if name.startswith("item_"))
    said = re.search(r"each 'list': (\d+) of 30 items built", run.err)
    print(f"thirty items, no scroll: {built} built; the log says {said and said.group(0)}")
    if built != 17 or not said or said.group(1) != "17":
        fail(f"thirty items in a col that does not scroll: {built} built, log {said and said.group(0)!r}; want 17 and a line")

    scrolling = from_state({"type": "col", "scroll": "y", "height": "20mm"}, 40)
    _, boxes = drawn(run, scrolling, state)
    realised = sum(1 for name in boxes if name.startswith("item_"))
    print(f"thirty items, scrolling: {realised} realised")
    if not 0 < realised < 17:
        fail(f"a scrolling list realised {realised} of 30 items: it is no longer virtualised")


def main():
    if not while_test.BIN.exists():
        print(f"test_each_layout: {while_test.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    with tempfile.TemporaryDirectory() as scratch:
        run = Run(scratch)
        check_like_children(run, run.state("items", {"items": [{"name": name} for name in NAMES]}))
        check_cap(run)
    print(f"each layout: {len(while_test.FAILS)} failure(s)")
    return 1 if while_test.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
