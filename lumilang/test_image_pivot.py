#!/usr/bin/env python3
# @req UI-66
"""An image's `scale` and `rotate` looks pivot on its centre and keep its `fit`, on all five boards.

    python3 lumilang/test_image_pivot.py [--print]

A symmetric icon (mdi:plus) fitted into its box: pressed to `scale` 90 its
centroid stays on the pixel it was at rest and it is 90% of its fitted size,
not its source size; turning in a loop its centroid does not orbit. The fit
used to put LVGL's pivot in the corner, so a press shrank an icon into its
top-left and a turn swung it about it. Where the fit puts it at rest is
LVGL's (its centre (S - 1)/2 px up-left of the box's, S the fit scale);
what moves keeps that centre.
Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import read  # noqa: E402

BIN = HERE / "render_harness" / "build" / "render_harness"
BOARDS = (("320x240", 167, "rect"), ("480x320", 165, "rect"), ("800x480", 133, "rect"),
          ("240x240", 188, "round"), ("466x466", 461, "round"))   # tools/lumilangdump/test_ha_dump.py's
TURN = [{"state": read("on"), "rotate": {"from": 0, "to": 360}, "duration": 1000, "timing-function": "linear", "repeat": -1}]
FAILS = []


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def doc():
    def tile(box, img, look, tap):
        kid = {"type": "image", "id": img, "src": "mdi:plus", "alt": img, "width": "8mm", "height": "8mm",
               "tint": "fg", "while": look}
        node = {"type": "box", "id": box, "width": "10mm", "height": "10mm",
                "style": {"background-color": "surface-2"}, "children": [kid]}
        if tap:
            node["on"] = {"tap": f"{box}.go"}
        return node
    kids = [tile("b", "p", [{"state": "pressed", "scale": 90}], True), tile("r", "q", TURN, False)]
    return {"lumilang": 1, "id": "pivot", "root": {"type": "row", "width": "fill", "height": "fill", "gap": "2mm",
                                                "align": "center", "justify": "center", "children": kids}}


class Board:
    def __init__(self, tmp, size, dpi, shape):
        self.tmp, self.size, self.dpi, self.shape, self.n = tmp, size, dpi, shape, 0
        self.src = tmp / "pivot.lumi.json"
        self.src.write_text(json.dumps(doc()))
        self.on = tmp / "on.json"
        self.on.write_text(json.dumps({"on": 1}))
        self.off = tmp / "off.json"
        self.off.write_text(json.dumps({"on": 0}))
        _, self.boxes = self.render(self.off, "--tick", 0, dump=True)

    def render(self, state, *argv, dump=False):
        self.n += 1
        out, tree = self.tmp / f"{self.n}.png", self.tmp / f"{self.n}.json"
        cmd = [str(BIN), "--doc", str(self.src), "--state", str(state), "--size", self.size, "--dpi", str(self.dpi),
               "--shape", self.shape, "--out", str(out), *map(str, argv)] + (["--dump", str(tree)] if dump else [])
        subprocess.run(cmd, check=True, capture_output=True, timeout=60)
        boxes = {n["name"]: n for n in json.loads(tree.read_text())["nodes"] if n["name"]} if dump else None
        return read_png(out), boxes

    def glyph(self, png, name):
        """(centroid x, y, width) of the bright glyph pixels around node `name`'s box."""
        w, _, rows = png
        b = self.boxes[name]
        pad = b["w"] // 4
        sx = sy = sw = 0.0
        xs = []
        for y in range(max(0, b["y"] - pad), b["y"] + b["h"] + pad):
            for x in range(max(0, b["x"] - pad), min(w, b["x"] + b["w"] + pad)):
                lum = sum(rows[y][x * 3:x * 3 + 3]) / 3 - 128
                if lum > 0:
                    sx, sy, sw = sx + x * lum, sy + y * lum, sw + lum
                    xs.append(x)
        return (sx / sw, sy / sw, max(xs) - min(xs) + 1) if sw else None


def check(tmp, size, dpi, shape, show):
    b = Board(tmp, size, dpi, shape)
    rest = b.glyph(b.render(b.off, "--tick", 0)[0], "p")
    pressed = b.glyph(b.render(b.off, "--down", "b@100", "--tick", 400)[0], "p")
    still = b.glyph(b.render(b.off, "--tick", 0)[0], "q")
    turns = [b.glyph(b.render(b.on, "--tick", t)[0], "q") for t in (0, 125, 250, 375, 500, 625, 750, 875)]
    if show:
        print(f"  {size} {shape}: rest {rest} pressed {pressed} still {still} turning {[t[:2] for t in turns if t]}")
    if not (rest and pressed and still and all(turns)):
        return fail(f"{size}: every icon draws ({rest}, {pressed}, {still}, {turns})")
    if max(abs(pressed[0] - rest[0]), abs(pressed[1] - rest[1])) > 0.75:
        fail(f"{size}: pressed to scale 90 the icon's centre stays where it was at rest: {rest[:2]} -> {pressed[:2]}")
    if not 0.84 < pressed[2] / rest[2] < 0.96:
        fail(f"{size}: pressed it is 90% of its fitted size, not its source's: {rest[2]} px -> {pressed[2]} px")
    drift = max(max(abs(t[0] - still[0]), abs(t[1] - still[1])) for t in turns)
    if drift > 1:
        fail(f"{size}: a turning icon's centre does not orbit: {drift:.2f} px from {still[:2]}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--print", action="store_true", help="print each board's centroids")
    args = ap.parse_args()
    if not BIN.exists():
        print(f"test_image_pivot: {BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    for size, dpi, shape in BOARDS:
        with tempfile.TemporaryDirectory() as tmp:
            check(Path(tmp), size, dpi, shape, args.print)
    print(f"test_image_pivot: {'FAIL' if FAILS else 'ok'} ({len(FAILS)} failure(s), {len(BOARDS)} boards)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
