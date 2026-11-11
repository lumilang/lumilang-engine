#!/usr/bin/env python3
# @req UI-141 @req UI-124
"""`bind` on the real slider and arc objects, which lvmock replaces: a tap off the knob writes the key, a key's commit lands on the step.
An arc with no value keeps lv_arc's range, 0..100: a finger turned to its track's end reports 100.

    python3 lumilang/test_bind_native.py

Numbers from SPEC "Bind": a 200 px track from x 10 on 16..30, step 0.5. Needs `python3 lumilang/render_harness/build.py`.
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

BIN = Path(__file__).resolve().parent / "render_harness" / "build" / "render_harness"
BOUND = {"$": "sp", "min": 16, "max": 30, "step": 0.5}
DOC = {"lumilang": 1, "id": "bind", "root": {"type": "col", "gap": 8, "padding": 10, "children": [
    {"type": "slider", "id": "track", "width": 200, "height": 20, "bind": BOUND},
    {"type": "arc", "id": "ring", "width": 120, "height": 120, "bind": BOUND},
    {"type": "label", "id": "reading", "text": "{sp}"}]}}
RANGELESS = {"lumilang": 1, "id": "rangeless", "root": {"type": "col", "padding": 10, "children": [
    {"type": "arc", "id": "ring", "width": 120, "height": 120, "on": {"change": "ring.set"}}]}}


def drawn(folder, document, *touch):
    """One render of `document` under `touch`: the finished harness run."""
    (folder / "doc.json").write_text(json.dumps(document))
    (folder / "state.json").write_text('{"sp":20}')
    return subprocess.run([BIN, "--doc", folder / "doc.json", "--state", folder / "state.json", "--size", "320x320", "--dpi", "150",
                           "--out", folder / "out.png", "--dump", folder / "tree.json", "--tick", "800", *touch], check=True, capture_output=True)


def reading(folder, *touch):
    """What the label bound to `sp` shows after `touch`."""
    drawn(folder, DOC, *touch)
    tree = json.loads((folder / "tree.json").read_text())
    nodes = tree if isinstance(tree, list) else tree["nodes"]
    return next(node["text"] for node in nodes if node.get("name") == "reading")


def reported(folder, *touch):
    """The last number the ring with no value reported after `touch`."""
    events = drawn(folder, RANGELESS, "--events", *touch).stderr.decode().splitlines()
    return next((line.split()[-1] for line in reversed(events) if line.startswith("@@EVENT value ring.set")), "nothing")


def main():
    if not BIN.exists():
        print("test_bind_native: render_harness is not built")
        return 1
    cases = [("a tap 140 px along the track lands on 25.8, snapped", reading, ("--tap", "150:20@200"), "26"),
             ("a key's commit on a step of 0.5 lands in halves", reading, ("--key", "next@100,act@200,up@300,act@400"), "20.5"),
             ("a tap on the ring moves nothing", reading, ("--tap", "200:100@200"), "20"),
             ("a ring with no value, turned from the top to its track's end", reported, ("--down", "70:17@200,123:70@260,107:107@320"), "100")]
    failed = 0
    with tempfile.TemporaryDirectory() as folder:
        for what, answer, touch, want in cases:
            shown = answer(Path(folder), *touch)
            print(f"  {'ok  ' if shown == want else 'FAIL'}  {what}: {shown}, want {want}")
            failed += shown != want
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
