#!/usr/bin/env python3
# @req UI-101
"""The key-focus ring is visible on a black or white fill of every shape on a 1-bit panel, inside the node's box.

    python3 lumilang/test_focus_mono.py [--keep DIR]

Six buttons (rounded, pill, circle; each filled black or white) drawn as the NM-EPD-420 draws them (400x300, i1,
light mono theme), each focused in turn by `next` keys. SAME: focus moves no node's box, and every pixel it changes
lies inside the focused node's box (so the dirty area is the box). DIFFERENT: on each of the four sides, a scan from the
box's edge inward finds at least RING_MIN changed pixels, and in all at least a one-pixel outline of them; a black fill
with a black ring changes none, which is what the old ring did. Colour glass: the same nodes on the colour theme change
nothing past the ring's own width. Needs `python3 lumilang/render_harness/build.py`; LUMILANG_RENDER_HARNESS names another
binary (the mutation: a build without the band fails on the black fills).
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
BIN = Path(os.environ.get("LUMILANG_RENDER_HARNESS", HERE / "render_harness" / "build" / "render_harness"))
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402

SIZE, DPI = "400x300", "119"   # the NM-EPD-420
RING = 3                       # px: 0.6 mm at 119 dpi
RING_MIN = 2                   # changed pixels a scan from each side must find, the ring's least width
FILLS = {"black": "fg", "white": "bg"}   # a gradient or grey is drawn flat on mono (SPEC "A fill may run between two colours")
SHAPES = {"rounded": ("20mm", "10mm", 8), "pill": ("20mm", "10mm", 999), "circle": ("11mm", "11mm", 999)}
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def document():
    """Three rows of three buttons: a shape per row, a fill per column, each a tap target and so a focus stop."""
    rows = []
    for shape, (width, height, radius) in SHAPES.items():
        rows.append({"type": "row", "gap": "3mm", "children": [
            {"type": "button", "id": f"{shape}_{name}", "width": width, "height": height,
             "style": {"background-color": colour, "border-radius": radius},
             "on": {"tap": {"set": {"x": 1}}}} for name, colour in FILLS.items()]})
    return {"lumilang": 1, "id": "focus_mono", "root": {"type": "col", "width": "fill", "height": "fill",
                                                     "padding": "4mm", "gap": "3mm", "children": rows}}


def render(folder, name, color, theme, steps):
    """A frame and its node dump after `steps` next keys (none: the frame at rest)."""
    src, png, dump = (Path(folder) / f"{name}.{suffix}" for suffix in ("lumilang.json", "png", "dump.json"))
    src.write_text(json.dumps(document()))
    keys = ["--key", ",".join(f"next@{100 + 50 * step}" for step in range(steps))] if steps else []
    subprocess.run([str(BIN), "--doc", str(src), "--size", SIZE, "--dpi", DPI, "--color", color, "--theme", "hearth-light",
                    "--theme-display", theme, "--tick", "3000", "--out", str(png), "--dump", str(dump)] + keys,
                   check=True, capture_output=True)
    nodes = {node["name"]: node for node in json.loads(dump.read_text())["nodes"] if node["name"]}
    return read_png(png)[2], nodes


def box_of(node):
    return node["x"], node["y"], node["x"] + node["w"] - 1, node["y"] + node["h"] - 1


def changed(rest, focused):
    return {(x, y) for y, (rest_row, focused_row) in enumerate(zip(rest, focused)) if rest_row != focused_row
            for x in range(len(rest_row) // 3) if rest_row[3 * x:3 * x + 3] != focused_row[3 * x:3 * x + 3]}


def scans(box):
    """Each side's pixels from the edge inward, down the box's middle."""
    x0, y0, x1, y1 = box
    middle_x, middle_y, depth = (x0 + x1) // 2, (y0 + y1) // 2, 3 * RING
    return {"left": [(x0 + step, middle_y) for step in range(depth)], "right": [(x1 - step, middle_y) for step in range(depth)],
            "top": [(middle_x, y0 + step) for step in range(depth)], "bottom": [(middle_x, y1 - step) for step in range(depth)]}


def check(case, box, delta, mono):
    x0, y0, x1, y1 = box
    outside = [point for point in delta if not (x0 <= point[0] <= x1 and y0 <= point[1] <= y1)]
    if outside:
        fail(f"{case}: {len(outside)} changed pixels outside the node's box, first {outside[0]}")
    for side, line in scans(box).items():
        found = sum(point in delta for point in line)
        if mono and found < RING_MIN:
            fail(f"{case}: {found} changed pixels on the {side} side, under {RING_MIN}")
        if not mono and any(point in delta for point in line[RING:]):
            fail(f"{case}: colour glass changed a pixel past the ring on the {side} side")
    outline = 2 * (x1 - x0 + y1 - y0)
    if mono and len(delta) < outline:
        fail(f"{case}: {len(delta)} changed pixels, under a one-pixel outline of {outline}")


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    parser.add_argument("--keep", help="keep the renders in this directory")
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as scratch:
        folder = args.keep or scratch
        Path(folder).mkdir(exist_ok=True)
        for color, theme, mono in (("i1", "mono", True), ("rgb565", "colour", False)):
            rest, rest_nodes = render(folder, f"{theme}_rest", color, theme, 0)
            for step, name in enumerate(rest_nodes):
                focused, nodes = render(folder, f"{theme}_{name}", color, theme, step or len(rest_nodes))
                case = f"{name}, {theme}"
                lit = [node for node in nodes.values() if "focused" in node["state"]]
                if [node["name"] for node in lit] != [name]:
                    fail(f"{case}: focus is on {[node['name'] for node in lit]}")
                    continue
                if {key: box_of(node) for key, node in nodes.items()} != {key: box_of(node) for key, node in rest_nodes.items()}:
                    fail(f"{case}: focus moved a node's box")
                before = len(FAILS)
                check(case, box_of(nodes[name]), changed(rest, focused), mono)
                if len(FAILS) == before:
                    print(f"ok    {case}")
    print(f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
