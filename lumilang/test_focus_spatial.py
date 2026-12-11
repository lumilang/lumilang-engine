#!/usr/bin/env python3
# @req UI-100
"""A direction key moves focus to Android's weighted nearest stop in that direction, and never wraps, through real LVGL.

    python3 lumilang/test_focus_spatial.py

SPEC section 12, Keys: on a board with `up down left right act` the keys "move spatially (Android's weighting; no wrap)".
Android's FocusFinder weighs a candidate 13 x major^2 + minor^2, major the gap between the two boxes along the key's
direction and minor the offset between their centres across it, and a candidate behind the source (a negative gap) is
no candidate. Seven buttons are placed so that the nearest by gap, the nearest by centre and the nearest by weight
differ; from each one, in each direction, the stop the key reaches is the weighted nearest the test finds from the
laid-out boxes in the harness's own dump, or none (focus stays). A disabled button is no stop (SPEC: "Not a stop: `disabled`"). The stop reached is the one the dump says is `focused`.
Needs `python3 lumilang/render_harness/build.py`; LUMILANG_RENDER_HARNESS names another binary.
"""
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
BIN = Path(os.environ.get("LUMILANG_RENDER_HARNESS", HERE / "render_harness" / "build" / "render_harness"))
SIZE = "320x240"
# name: (x, y) percent of the box, the button's centre. Found by search so that weights of 12 and 14 pick another stop than
# 13 somewhere, a pair of boxes overlaps by a pixel (a gap of 0 is a candidate), and the disabled `h` would win some keys
STOPS = {"a": (88, 61, "10mm", "8mm"), "b": (38, 79, "18mm", "8mm"), "c": (74, 58, "10mm", "8mm"), "d": (41, 55, "14mm", "10mm"),
         "e": (19, 64, "10mm", "8mm"), "f": (22, 58, "14mm", "8mm"), "g": (30, 83, "10mm", "8mm")}
FAILS = []


def document():
    kids = [{"type": "button", "id": name, "text": name, "width": width, "height": height, "at": {"x": x, "y": y},
             "on": {"tap": {"emit": f"{name}.tap"}}} for name, (x, y, width, height) in STOPS.items()]
    kids.append({"type": "button", "id": "h", "text": "h", "width": "12mm", "height": "8mm", "at": {"x": 12, "y": 38}, "disabled": True,
                 "on": {"tap": {"emit": "h.tap"}}})   # not a stop: nearest to some keys, never reached
    return {"lumilang": 1, "id": "spatial", "root": {"type": "box", "width": "fill", "height": "fill", "children": kids}}


def run(folder, keys):
    doc, dump = Path(folder) / "doc.json", Path(folder) / "dump.json"
    doc.write_text(json.dumps(document()))
    subprocess.run([str(BIN), "--size", SIZE, "--doc", str(doc), "--key", keys, "--tick", "900",
                           "--out", str(Path(folder) / "frame.png"), "--dump", str(dump)], capture_output=True, text=True, check=True)
    rects = {node["name"]: (node["x"], node["y"], node["x"] + node["w"] - 1, node["y"] + node["h"] - 1)
             for node in json.loads(dump.read_text())["nodes"] if node["name"] in STOPS}
    nodes = json.loads(dump.read_text())["nodes"]
    return [node["name"] for node in nodes if node["name"] in STOPS and "focused" in node["state"]], rects


def toward(rects, source, key):
    """Android's weighted nearest in `key`'s half-plane, from the boxes alone; None when there is none."""
    start = rects[source]
    best = None
    for name, box in rects.items():
        if name == source:
            continue
        major = {"right": box[0] - start[2], "left": start[0] - box[2], "down": box[1] - start[3], "up": start[1] - box[3]}[key]
        if major < 0:
            continue
        across = ((box[1] + box[3] - start[1] - start[3]) if key in ("left", "right") else (box[0] + box[2] - start[0] - start[2])) / 2
        score = 13 * major * major + across * across
        if best is None or score < best[0]:
            best = (score, name)
    return best[1] if best else None


def main():
    if not BIN.exists():
        sys.exit(f"{BIN} is not built: python3 lumilang/render_harness/build.py")
    ran = moved = held = 0
    with tempfile.TemporaryDirectory() as folder:
        _, rects = run(folder, "next@100")
        # focus starts on the first stop, `a`; reach every other by tree order (next), then press the direction
        order = list(STOPS)
        for source in order:
            for key in ("up", "down", "left", "right"):
                hops = ",".join(f"next@{100 + 40 * turn}" for turn in range(order.index(source)))
                keys = ",".join(part for part in (hops, f"{key}@{100 + 40 * len(order)}") if part)
                verbs, _ = run(folder, keys)
                want = toward(rects, source, key) or source
                ran += 1
                moved += want != source
                held += want == source
                if verbs != [want]:
                    FAILS.append(f"{source} {key}")
                    print(f"FAIL  from {source} {key}: reached {verbs}, Android's weighting says {want}")
    print(f"{ran} moves checked ({moved} to another stop, {held} with nowhere to go and focus stays), {len(FAILS)} failed")
    if moved < 10 or held < 4:
        print("FAIL  the layout no longer exercises both")
        return 1
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
