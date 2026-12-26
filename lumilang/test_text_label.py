#!/usr/bin/env python3
# @req UI-19
"""The label a node makes for its `text` paints no box over the node's border and focus ring.

    python3 lumilang/test_text_label.py [--keep DIR]

SAME: a pill button whose text is a no-break space, a label with a box and no ink, draws the frame it draws
with no text - at rest, held, focused, after a class pick repaints it and held after that - in colour
and as 1-bit pixels, each case's dump showing that state; with "Step" its border and focus ring
(EDGE px of its edge) draw the same. DIFFERENT: a thinner border changes that band, so the band sees
the border. Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
BIN = HERE / "render_harness" / "build" / "render_harness"
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import pick, read  # noqa: E402

SIZE, DPI = "400x300", 119   # the NM-EPD-420
EDGE = 4                     # px from the button's edge: its 3 px border and its ring, never its text
PILL = {"background-color": "surface-2", "border-width": 3, "border-color": "fg", "border-radius": "4mm",
        "padding": "3mm"}
CASES = {"rest": [], "held": ["--press", "b"], "focused": ["--key", "next@100"], "repainted": ["--tap", "b@100"],
         "repainted, held": ["--tap", "b@100", "--down", "b@300"]}
REST_FILL = "#393029"   # surface-2 on the default theme: `repainted` must have left it
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def document(text, border=3):
    """A pill button whose class pick moves on a tap; `text=None` is its twin with no label."""
    button = {"type": "button", "id": "b", "width": "40mm", "height": "8mm",
              "class": ["pill", pick(read("on", eq=1), "lit", "dim")],
              "on": {"tap": {"set": {"on": 1}}}}
    if text is not None:
        button["text"] = text
    classes = {"pill": dict(PILL, **{"border-width": border}), "lit": {"background-color": "accent"},
               "dim": {"background-color": "surface-2"}}
    return {"lumilang": 1, "id": "text_label", "classes": classes,
            "root": {"type": "col", "width": "fill", "height": "fill", "padding": "4mm", "children": [button]}}


def render(folder, name, doc, case, color):
    src, png, dump = (Path(folder) / f"{name}.{suffix}" for suffix in ("lumilang.json", "png", "dump.json"))
    src.write_text(json.dumps(doc))
    state = Path(folder) / "state.json"
    state.write_text('{"on": 0}')
    subprocess.run([str(BIN), "--doc", str(src), "--size", SIZE, "--dpi", str(DPI), "--color", color,
                    "--state", str(state), "--tick", "1000", "--out", str(png), "--dump", str(dump)] + CASES[case],
                   check=True, capture_output=True)
    box = next(node for node in json.loads(dump.read_text())["nodes"] if node["name"] == "b")
    return read_png(png)[2], box


def reached(case, color, box):
    """The case drew the state it names, so its SAME is not a rest frame twice."""
    want = {"held": "pressed" in box["state"], "focused": "focused" in box["state"],
            "repainted, held": "pressed" in box["state"],
            "repainted": box["bg"] != REST_FILL, "rest": box["bg"] == REST_FILL}[case]
    if not want:
        fail(f"{case}, {color}: the button did not reach that state (state {box['state']}, fill {box['bg']})")


def band(rows, box):
    """The RGB pixels within EDGE of the button's edge."""
    x0, y0, x1, y1 = box["x"], box["y"], box["x"] + box["w"], box["y"] + box["h"]
    return [bytes(rows[y][3 * x:3 * x + 3]) for y in range(y0, y1) for x in range(x0, x1)
            if min(x - x0, x1 - 1 - x, y - y0, y1 - 1 - y) < EDGE]


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--keep", help="leave the renders in DIR")
    args = parser.parse_args()
    if not BIN.exists():
        print(f"no {BIN}: run python3 lumilang/render_harness/build.py first", file=sys.stderr)
        return 2
    with tempfile.TemporaryDirectory() as scratch:
        folder = args.keep or scratch
        Path(folder).mkdir(parents=True, exist_ok=True)
        for color in ("rgb565", "i1"):
            for case in CASES:
                name = f"{case}-{color}".replace(", ", "-")
                bare, bare_box = render(folder, f"{name}-bare", document(None), case, color)
                blank, box = render(folder, f"{name}-blank", document("\u00a0"), case, color)
                reached(case, color, box)
                step, _ = render(folder, f"{name}-step", document("Step"), case, color)
                same = (box == dict(bare_box, text=box["text"]) and blank == bare
                        and band(step, box) == band(bare, box))
                if same:
                    print(f"ok    {case}, {color}: the text's label paints no box")
                else:
                    fail(f"{case}, {color}: the text's label paints a box (renders in {folder})")
            other, box = render(folder, f"thin-{color}", document("Step", border=1), "rest", color)
            base, _ = render(folder, f"rest-{color}-step", document("Step"), "rest", color)
            if band(other, box) == band(base, box):
                fail(f"{color}: a thinner border leaves the band unchanged, so it does not see the border")
    print(f"{len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
