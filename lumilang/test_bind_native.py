#!/usr/bin/env python3
# @req UI-141 @req UI-124
"""`bind` on the real slider and arc objects, which lvmock replaces: a tap off the knob writes the key, a key's commit lands on the step.
An arc with no value keeps lv_arc's range, 0..100: a finger turned to its track's end reports 100. A slider's or a bar's
`padding` insets its fill, floor((length - 2 x padding) x fraction) long and at least 4 px thick, under a knob as thick as
the box on the fill's end, and a press maps over the inset: one in a padding band reads the end it is past.

    python3 lumilang/test_bind_native.py

Numbers from SPEC "Bind": a 200 px track from x 10 on 16..30, step 0.5. Needs `python3 lumilang/render_harness/build.py`.
"""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

from displaysim import read_png

BIN = Path(__file__).absolute().parent / "render_harness" / "build" / "render_harness"
BOUND = {"$": "sp", "min": 16, "max": 30, "step": 0.5}
DOC = {"lumilang": 1, "id": "bind", "root": {"type": "col", "gap": 8, "padding": 10, "children": [
    {"type": "slider", "id": "track", "width": 200, "height": 20, "bind": BOUND},
    {"type": "arc", "id": "ring", "width": 120, "height": 120, "bind": BOUND},
    {"type": "label", "id": "reading", "text": "{sp}"}]}}
RANGELESS = {"lumilang": 1, "id": "rangeless", "root": {"type": "col", "padding": 10, "children": [
    {"type": "arc", "id": "ring", "width": 120, "height": 120, "on": {"change": "ring.set"}}]}}
LEVEL = {"$": "v", "min": 0, "max": 100}
PADDED = {"lumilang": 1, "id": "padded", "root": {"type": "col", "gap": 20, "padding": 30, "children": [   # a knob at an end stays on the screen
    {"type": "slider", "id": "inset", "width": 240, "height": 30, "padding": 6, "value": LEVEL, "on": {"change": "inset.set"}},
    {"type": "slider", "id": "thin", "width": 240, "height": 30, "padding": 14, "value": LEVEL},   # 2 px left: the fill's 4 px floor
    {"type": "bar", "id": "level", "width": 240, "height": 30, "padding": 6, "value": LEVEL},
    {"type": "slider", "id": "upright", "width": 30, "height": 100, "padding": 6, "value": LEVEL, "on": {"change": "upright.set"}}]}}


def drawn(folder, document, *touch, state=None):
    """One render of `document` on `state` (sp at 20 when none) under `touch`: the finished harness run."""
    (folder / "doc.json").write_text(json.dumps(document))
    (folder / "state.json").write_text(json.dumps(state or {"sp": 20}))
    return subprocess.run([BIN, "--doc", folder / "doc.json", "--state", folder / "state.json", "--size", "320x320", "--dpi", "150",
                           "--out", folder / "out.png", "--dump", folder / "tree.json", "--tick", "800", *touch], check=True, capture_output=True)


def nodes_of(folder):
    tree = json.loads((folder / "tree.json").read_text())
    return tree if isinstance(tree, list) else tree["nodes"]


def reading(folder, *touch):
    """What the label bound to `sp` shows after `touch`."""
    drawn(folder, DOC, *touch)
    return next(node["text"] for node in nodes_of(folder) if node.get("name") == "reading")


def reported(folder, *touch):
    """The last number the ring with no value reported after `touch`."""
    events = drawn(folder, RANGELESS, "--events", *touch).stderr.decode().splitlines()
    return next((line.split()[-1] for line in reversed(events) if line.startswith("@@EVENT value ring.set")), "nothing")


class Padded:
    """PADDED drawn at `value`: each part's extent read off the pixels, each pixel taken as the nearest palette colour."""

    def __init__(self, folder, value, palette=None):
        drawn(folder, PADDED, state={"v": value})
        self.rows = read_png(folder / "out.png")[2]
        self.boxes = {node["name"]: node for node in nodes_of(folder) if node.get("name")}
        self.palette = palette

    def colour(self, x, y):
        return tuple(self.rows[y][3 * x:3 * x + 3])

    def part(self, x, y):
        return min(self.palette, key=lambda name: sum((one - other) ** 2 for one, other in zip(self.colour(x, y), self.palette[name])))

    def extent(self, name, along, fixed, low, high):
        """The first and last of `low`..`high` where `name` shows on the line through `fixed` (along x, else along y)."""
        hits = [at for at in range(max(low, 0), min(high, 319) + 1) if self.part(*((at, fixed) if along else (fixed, at))) == name]
        return (hits[0], hits[-1]) if hits else None


def drawn_cases(shot, name, padding, value):
    """(what, shown, want) for node `name`, padded by `padding`, drawn at `value` in `shot`: main's arithmetic."""
    box = shot.boxes[name]
    x1, y1, x2, y2, middle = box["x"], box["y"], box["x"] + box["w"] - 1, box["y"] + box["h"] - 1, box["y"] + box["h"] // 2
    end = x1 + padding + (box["w"] - 2 * padding) * value // 100 - 1   # floor((w - 2P) x fraction) from x1 + P
    rows = (y1 + padding, y2 - padding) if box["h"] - 2 * padding >= 4 else (middle - 2, middle + 2)
    fill, knob = shot.extent("fill", True, middle, x1 - 40, x2 + 40), shot.extent("knob", True, middle, x1 - 40, x2 + 40)
    label, cases = f"{name} (padding {padding}) at {value}", []
    if name == "level" or value == 50:   # a band shows the track where no knob stands over it
        cases.append((f"{label}: the track is the whole box", (shot.part(x1 + 1, middle), shot.part(x2 - 1, middle)), ("track", "track")))
    if name == "level":
        cases.append((f"{label}: the fill's columns", fill, (x1 + padding, end) if value else None))
    else:
        across = knob and shot.extent("knob", False, (knob[0] + knob[1]) // 2, y1 - 12, y2 + 12)
        cases.append((f"{label}: the knob's middle", knob and (knob[0] + knob[1]) / 2, end - 0.5))
        cases.append((f"{label}: the knob is thicker than the box", bool(across) and across[1] - across[0] > y2 - y1, True))
    if value:   # at 0 a slider's knob edge over the track may read as fill; the knob's middle holds the fill's end there
        shown_to = fill and (fill[1] if name == "level" or not knob else knob[0])   # a slider's fill ends under its knob
        column = (fill[0] + shown_to) // 2 if fill else x1 + padding
        cases.append((f"{label}: the fill starts", fill and fill[0], x1 + padding))
        cases.append((f"{label}: the fill's rows", shot.extent("fill", False, column, y1 - 10, y2 + 10), rows))
    return cases


def tapped_cases(folder, boxes):
    """(what, shown, want) for taps in the padding bands and at the centre of `inset`, and in the bands of `upright`."""
    inset, upright = boxes["inset"], boxes["upright"]
    x1, x2, y1, y2 = inset["x"], inset["x"] + inset["w"] - 1, upright["y"], upright["y"] + upright["h"] - 1
    taps = [("inset", x, inset["y"] + inset["h"] // 2, want)
            for x, want in ((x1 + 1, "0"), (x1 + 5, "0"), (x1 + inset["w"] // 2, "50"), (x2 - 5, "100"), (x2 - 1, "100"))]
    taps += [("upright", upright["x"] + upright["w"] // 2, y, want) for y, want in ((y1 + 1, "100"), (y1 + 5, "100"), (y2 - 5, "0"), (y2 - 1, "0"))]
    cases = []
    for name, x, y, want in taps:
        events = drawn(folder, PADDED, "--events", "--tap", f"{x}:{y}@200", state={"v": 37}).stderr.decode().splitlines()
        shown = next((line.split()[-1] for line in reversed(events) if line.startswith(f"@@EVENT value {name}.set")), "nothing")
        cases.append((f"a tap at {x}:{y} on {name} (padding 6)", shown, want))
    return cases


def padding_cases(folder):
    """(what, shown, want) for the padded slider, its thin twin and the padded bar at 0, 50 and 100, then the taps."""
    empty, full = Padded(folder, 0), Padded(folder, 100)
    inset, level = empty.boxes["inset"], full.boxes["level"]
    middle = inset["y"] + inset["h"] // 2
    palette = {"ground": empty.colour(2, 2), "track": empty.colour(inset["x"] + inset["w"] // 2, middle),
               "knob": empty.colour(inset["x"] + 5, middle), "fill": full.colour(level["x"] + level["w"] // 2, level["y"] + level["h"] // 2)}
    cases = []
    for value in (0, 50, 100):
        shot = Padded(folder, value, palette)
        for name, padding in (("inset", 6), ("thin", 14), ("level", 6)):
            cases += drawn_cases(shot, name, padding, value)
    return cases + tapped_cases(folder, empty.boxes)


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
        results = [(what, answer(Path(folder), *touch), want) for what, answer, touch, want in cases] + padding_cases(Path(folder))
    for what, shown, want in results:
        print(f"  {'ok  ' if shown == want else 'FAIL'}  {what}: {shown}, want {want}")
        failed += shown != want
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
