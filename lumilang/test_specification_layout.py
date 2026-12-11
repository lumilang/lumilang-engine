#!/usr/bin/env python3
# @req UI-7
"""What `SPEC.md` section 3 says about layout is what the panel does.

    python3 lumilang/test_specification_layout.py [--picture]

EXAMPLES: every ```json block in the section passes lumilangcheck, renders, and lands where WORKED says; a block with no
entry fails. RULES: a sentence of the section with no example of its own, as a small document and the boxes it must
give. All at the bench, 320x240 at 167 dpi: 1 mm is 7 px, 2 mm 14, 3 mm 20, 7 mm 46, 9 mm 60.
--picture rewrites `layout-spacing.png` from the `spacing` example: the render, doubled, with its padding, gaps,
margin and spacer tinted from the dump. Needs `python3 lumilang/render_harness/build.py` and `npm ci`.
"""
import json
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

HERE = Path(__file__).absolute().parent
BIN = HERE / "render_harness" / "build" / "render_harness"
CHECK = HERE.parent / "node_modules" / ".bin" / "lumilangcheck"
PICTURE = HERE / "layout-spacing.png"
sys.path.insert(0, str(HERE))
from displaysim import read_png  # noqa: E402

STATE = {"temp_txt": "21.5 °C"}
FAILS = []


def lumilang_keys(keys):
    """A call's keyword arguments as LumiLang keys: `margin_left=5` is `margin-left`."""
    return {key.replace("_", "-"): value for key, value in keys.items()}


def box(name, width=None, height=None, **keys):
    return {"type": "box", "id": name, **({"width": width} if width is not None else {}),
            **({"height": height} if height is not None else {}), **lumilang_keys(keys)}


def page(kind, *children, **keys):
    return {"type": kind, "id": "root", "width": "fill", "height": "fill", "gap": 0, **lumilang_keys(keys), "children": list(children)}


GROW = {"type": "spacer", "id": "s"}
FILLED = {"width": "fill", "height": "fill"}

# Each example's root id: the boxes (x, y, width, height) that the prose around it claims.
WORKED = {
    "keys": {"keys": (0, 0, 320, 198), "k7": (0, 0, 70, 92), "kd": (251, 0, 69, 92), "k0": (0, 106, 153, 92), "ke": (167, 106, 153, 92)},
    "shares": {"fixed": (0, 0, 60, 46), "one": (67, 0, 62, 46), "three": (136, 0, 184, 46)},
    "spacing": {"back": (14, 16, 60, 46), "name": (101, 29, None, 20), "push": (None, 38, None, 1), "power": (254, 25, 52, 28)},
    "reading": {"what": (7, 20, None, 20), "temp": (None, 20, None, 20)},
    "scene": {"room": (None, 14, None, 20), "lamp": (50, 89, 60, 60)},
    "rooms": {"rooms": (0, 0, 320, 145), "r1": (0, 0, 303, 60), "r3": (0, 134, 303, 60)},
}

# (rule, root node, {id: (x, y, width, height)}); None in a box leaves that number unchecked.
RULES = [
    ("a stretched box's padding sits inside its width", page("col", box("a", None, 40, padding=10), align="start"), {"a": (0, 0, 320, 40)}),
    ("a gap not written is 8 px on the bench", page("row", box("a", 40, 20), box("b", 40, 20), gap=None), {"b": (48, 0, 40, 20)}),
    ("a box stacks children at its content box's top-left", {"type": "box", "id": "root", **FILLED, "padding": 10, "children": [box("a", 40, 40), box("b", 20, 20)]},
     {"a": (10, 10, 40, 40), "b": (10, 10, 20, 20)}),
    ("a button stacks its children", page("col", {"type": "button", "id": "t", "width": 100, "height": 40, "padding": 0, "children": [box("a", 20, 20), box("b", 20, 20)]}),
     {"a": (0, 0, 20, 20), "b": (0, 0, 20, 20)}),
    ("hidden takes no space and no gap", page("row", box("a", 40, 20), box("b", 40, 20, hidden=True), box("c", 40, 20), gap=10), {"c": (50, 0, 40, 20)}),
    ("hidden takes no cell", page("row", box("a"), box("b", hidden=True), box("c"), columns=2), {"c": (160, 0, 160, 240)}),
    ("a repeat's children join the flow", page("row", {"type": "repeat", "count": 2, "children": [box("a", 20, 20, margin_left=5)]}), {"a_1": (30, 0, 20, 20)}),
    ("a grid's gap applies both ways", page("row", box("a"), box("b"), box("c"), columns=2, gap=4), {"b": (162, 0, 158, 118), "c": (0, 122, 158, 118)}),
    ("wrap's gap applies across lines", page("row", box("a", 200, 20), box("b", 200, 20), wrap=True, gap=8), {"b": (0, 28, 200, 20)}),
    ("a sized grid child sits centred in its cell", page("row", box("a", 20, 20), box("b"), columns=2), {"a": (70, 110, 20, 20)}),
    ("justify and align place a sized child in its cell", page("row", box("a", 20, 20), box("b"), columns=2, justify="end", align="start"), {"a": (140, 0, 20, 20)}),
    ("a grid in a col with no height hugs its rows", page("col", {"type": "row", "id": "g", "columns": 2, "gap": 4, "children": [box("a", None, 30), box("b", None, 50), box("c", None, 10)]}),
     {"g": (0, 0, 320, 64), "c": (0, 54, 158, 10)}),
    ("min-width on a stretched grid child does nothing", page("row", box("a", min_width=300), box("b"), columns=2), {"a": (0, 0, 160, 240)}),
    ("a % on a grid child is of the grid", page("row", box("a", "50%", 20), box("b"), columns=2), {"a": (0, 110, 160, 20)}),
    ("a span that does not fit leaves a hole", page("row", box("a", span=2), box("b", span=2), box("c"), columns=3), {"b": (0, 120, 214, 120), "c": (214, 120, 106, 120)}),
    ("an unsized spacer is an empty cell", page("row", box("a"), GROW, box("c"), columns=3), {"c": (214, 0, 106, 240)}),
    ("a label with no size in a col hugs, a row stretches", page("col", {"type": "label", "id": "l", "text": "Hi"}, {"type": "row", "id": "r", "height": 20}), {"l": (151, 0, 17, 20), "r": (0, 20, 320, 20)}),
    ("hug never stretches", page("col", {"type": "row", "id": "r", "width": "hug", "children": [box("a", 40, 20)]}), {"r": (0, 0, 40, 20)}),
    ("a root that states no size hugs, its stretching child 0 wide", {"type": "col", "id": "root", "gap": 0, "children": [box("a", None, 20)]}, {"root": (0, 0, 0, 20)}),
    ("grow replaces a stated main size", page("row", box("a", 10, 20, grow=1), box("b", 100, 20, grow=1), box("c", 40, 20)), {"a": (0, 0, 140, 20), "b": (140, 0, 140, 20)}),
    ("grow alone is a share", page("row", box("a", None, 20, grow=1), box("b", None, 20, grow=3)), {"a": (0, 0, 80, 20), "b": (80, 0, 240, 20)}),
    ("grow 0 on a fill hugs", page("row", box("a", "fill", 20, grow=0), box("b", "fill", 20)), {"a": (0, 0, 0, 20), "b": (0, 0, 320, 20)}),
    ("a max's cut goes to the siblings", page("row", box("a", "fill", 20, max_width=30), box("b", "fill", 20)), {"b": (30, 0, 290, 20)}),
    ("a min's take comes from the siblings", page("row", box("a", "fill", 20, min_width=200), box("b", "fill", 20), box("c", "fill", 20)), {"b": (200, 0, 60, 20)}),
    ("min wins over max", page("row", box("a", 40, 20, min_width=60, max_width=50)), {"a": (0, 0, 60, 20)}),
    ("a cross-axis fill takes its hugging parent's size", page("col", {"type": "row", "id": "r", "gap": 0, "children": [box("a", 40, "fill"), box("b", 40, 30)]}), {"a": (0, 0, 40, 30), "r": (0, 0, 320, 30)}),
    ("a bar, slider and arc with no size are 0 wide", page("col", {"type": "bar", "id": "b", "value": 1}, {"type": "slider", "id": "l", "value": 1}, {"type": "arc", "id": "c", "value": 1}, align="start"),
     {"b": (0, 0, 0, 14), "l": (0, 14, 0, 14), "c": (0, 28, 0, 0)}),
    ("a toggle, line, polygon and input default", page("col", {"type": "toggle", "id": "t", "value": 1}, {"type": "line", "id": "l", "points": [[0, 0], [100, 100]]},
                                                       {"type": "polygon", "id": "p", "points": [[0, 0], [100, 0], [50, 100]]}, {"type": "input", "id": "i"}, align="start"),
     {"t": (None, None, 52, 28), "l": (None, None, 24, 24), "p": (None, None, 24, 24), "i": (None, None, 263, 60)}),
    ("a row with no width inside a row hugs and starves its fill", page("row", {"type": "row", "id": "r", "gap": 0, "children": [box("a", "fill", 20), box("b", 30, 20)]}, box("c", "fill", 20)),
     {"r": (0, None, 30, None), "a": (0, None, 0, 20), "c": (30, None, 290, 20)}),
    ("two 50% and a gap overflow", page("row", box("a", "50%", 20), box("b", "50%", 20), gap=10), {"b": (170, 0, 160, 20)}),
    ("a % takes hundredths, rounded to a pixel", page("row", box("a", "33.33%", 20), box("b", "33.33%", 20), box("c", "33.33%", 20), box("d", "0.5%", 20)), {"a": (0, 0, 107, 20), "c": (214, 0, 107, 20), "d": (321, 0, 2, 20)}),
    ("a % is of the content box", page("row", box("a", "50%", 20), padding=10), {"a": (10, 10, 150, 20)}),
    ("two 50% alone in a hugging col are 0 high", page("col", {"type": "col", "id": "c", "gap": 0, "children": [box("a", 20, "50%"), box("b", 20, "50%")]}), {"c": (0, 0, 320, 0), "a": (0, 0, 20, 0)}),
    ("beside a 100 px sibling they are 50", page("col", {"type": "col", "id": "c", "gap": 0, "children": [box("x", 20, 100), box("a", 20, "50%"), box("b", 20, "50%")]}), {"c": (0, 0, 320, 100), "a": (0, 100, 20, 50)}),
    ("a hug label pushes its sibling out, a fill label does not", page("col", {"type": "row", "id": "a", "gap": 0, "children": [{"type": "label", "id": "l", "text": "x" * 80}, box("b", 40, 20)]},
                                                                  {"type": "row", "id": "c", "gap": 0, "children": [{"type": "label", "id": "m", "text": "x" * 80, "width": "fill"}, box("d", 40, 20)]}),
     {"m": (0, None, 280, None), "d": (280, None, 40, 20)}),
    ("a gap, facing margins and a side beating margin add", page("row", box("a", 40, 20, margin_right=10), box("b", 40, 20, margin=2, margin_left=6), gap=4, align="start"), {"b": (60, 2, 40, 20)}),
    ("along a col too", page("col", box("a", 40, 20, margin_bottom=10), box("b", 40, 20, margin_top=6), box("c", 40, 20), gap=4, align="start"), {"b": (0, 40, 40, 20), "c": (0, 64, 40, 20)}),
    ("a margin sits inside the padding", page("row", box("a", 40, 20, margin_left=10), padding=5), {"a": (15, 5, 40, 20)}),
    ("a free share leaves a neighbour's margin", page("row", box("a", 40, 20, margin_right=10), box("b", "fill", 20)), {"b": (50, 0, 270, 20)}),
    ("a stretch stops at the margin", page("col", {"type": "row", "id": "r", "height": 20, "margin-left": 10}, box("f", "fill", 20, margin_right=10)), {"r": (10, 0, 310, 20), "f": (0, 20, 310, 20)}),
    ("a margin counts in a hugging parent", page("row", {"type": "col", "id": "c", "gap": 0, "align": "start", "children": [box("a", 40, 20, margin_left=7, margin_bottom=9)]}), {"c": (0, 0, 47, 240), "a": (7, 0, 40, 20)}),
    ("a list measures its items with the margin", {**page("col", {"type": "row", "id": "it", "height": 30, "margin-bottom": 10}, scroll="y"), "each": {"$": "items"}}, {"it_1": (0, 40, 303, 30)}),
    ("a margin in a class", page("row", {**box("a", 40, 20), "class": "pushed"}), {"a": (12, 0, 40, 20)}),
    ("a margin in a style", page("row", {**box("a", 40, 20), "style": {"margin-left": 12}}), {"a": (12, 0, 40, 20)}),
    ("a margin in when", page("row", {**box("a", 40, 20), "margin-left": 2, "when": {"compact": {"margin-left": 9}}}), {"a": (9, 0, 40, 20)}),
    ("a margin does not turn with the axes", page("row", box("a", 40, 20, margin_left=10), align="start", when={"compact": {"type": "col"}}), {"a": (10, 0, 40, 20)}),
    ("an unsized spacer grows, its other axis 1 px", page("row", box("a", 40, 20), GROW, box("b", 40, 20)), {"s": (40, 9, 240, 1), "b": (280, 0, 40, 20)}),
    ("a min in % is of the content box", page("col", box("a", 20, 20, min_width="50%"), box("b", 20, 20, min_height="25%"), padding=10, align="start"), {"a": (10, 10, 150, 20), "b": (10, 30, 20, 55)}),
    ("a max in % is of the content box", page("row", box("a", "fill", 20, max_width="50%"), box("b", 20, "fill", max_height="10%"), padding=10, align="start", gap=0), {"a": (10, 10, 150, 20), "b": (160, 10, 20, 22)}),
    ("a max caps a spacer", page("row", box("a", 40, 20), {**GROW, "max-width": 30}, box("b", 40, 20)), {"s": (40, 9, 30, 1)}),
    ("a sized spacer does not grow and keeps its margin", page("row", box("a", 40, 20), {**GROW, "width": 30, "margin-left": 6, "margin-right": 4}, box("b", 40, 20), gap=2), {"s": (48, 9, 30, 1), "b": (84, 0, 40, 20)}),
    ("along a col too, a spacer", page("col", box("a", 40, 20), {**GROW, "height": 30, "margin-top": 6}, box("b", 40, 20), align="start", gap=2), {"s": (0, 28, 1, 30), "b": (0, 60, 40, 20)}),
    ("a cross size leaves a spacer growing", page("row", box("a", 40, 20), {**GROW, "height": 30}, box("b", 40, 20)), {"s": (40, 0, 240, 30)}),
    ("two spacers centre what is between them", page("row", dict(GROW, id="s1"), box("a", 40, 20), dict(GROW, id="s2")), {"a": (140, 0, 40, 20)}),
    ("a spacer in a hugging row takes nothing", page("col", {"type": "row", "id": "r", "gap": 0, "width": "hug", "children": [box("a", 40, 20), GROW, box("b", 40, 20)]}, align="start"), {"s": (40, 9, 0, 1), "r": (0, 0, 80, 20)}),
    ("no align: items centre in a track as thick as the thickest", page("col", {"type": "label", "id": "l", "text": "Hi"}, box("b", 40, 20)), {"l": (11, 0, 17, 20), "b": (0, 20, 40, 20)}),
    ("no align: in a row of definite height, children sit at the top", page("row", box("a", 40, 20), box("b", 40, 60)), {"a": (0, 20, 40, 20), "b": (40, 0, 40, 60)}),
    ("align cannot move a stretched child; its own justify does", page("col", {"type": "row", "id": "r", "height": 20, "justify": "end", "children": [box("a", 40, 20)]}, align="end"), {"r": (0, 0, 320, 20), "a": (280, 0, 40, 20)}),
    ("text-align moves nothing in a label that hugs", page("col", {"type": "label", "id": "l", "text": "Hi", "text-align": "end"}), {"l": (0, 0, 17, 20)}),
    ("center overflows both ways", page("row", box("a", 400, 20), justify="center"), {"a": (-40, 0, 400, 20)}),
    ("end overflows from the end", page("row", box("a", 400, 20), justify="end"), {"a": (-80, 0, 400, 20)}),
    ("space-between overflows from the start", page("row", box("a", 200, 20), box("b", 200, 20), justify="space-between"), {"a": (0, 0, 200, 20)}),
    ("a fill leaves justify nothing", page("row", box("a", "fill", 20), box("b", 40, 20), justify="end"), {"a": (0, 0, 280, 20)}),
    ("space-between with one child is start", page("row", box("a", 40, 20), justify="space-between"), {"a": (0, 0, 40, 20)}),
    ("at is of the content box", {"type": "box", "id": "root", **FILLED, "padding": 40, "children": [box("a", 20, 20, at=[0, 0]), box("b", 20, 20, at=[100, 100])]}, {"a": (30, 30, 20, 20), "b": (270, 190, 20, 20)}),
    ("at sizes as in a box", {"type": "box", "id": "root", **FILLED, "children": [box("a", "fill", "50%", at=[50, 50])]}, {"a": (0, 60, 320, 120)}),
    ("a scroller that hugs grows and is cut", page("col", {"type": "col", "id": "c", "gap": 0, "scroll": "y", "children": [box("a", 40, 400)]}), {"c": (0, 0, 320, 400)}),
    ("the lane is 2.5 mm, short content or not", page("col", {"type": "row", "id": "r", "height": 100}, scroll="y"), {"r": (0, 0, 303, 100)}),
    ("a scroll x lane is at the bottom", page("row", box("a", 400, "fill"), box("b", 400, 20), scroll="x"), {"a": (0, 0, 400, 223)}),
    ("a fill in a scroller shares the viewport", page("col", box("a", 40, "fill"), box("b", 40, 100), scroll="y"), {"a": (0, 0, 40, 140)}),
    ("a scrolling grid takes content rows", page("row", box("a", None, 100), box("b", None, 100), box("c", None, 100), box("d", None, 100), box("e", None, 100), box("f", None, 100), columns=2, gap=4, scroll="y"), {"c": (0, 104, 150, 100)}),
]


def section():
    text = (HERE / "SPEC.md").read_text(encoding="utf-8")
    return text[text.index("## 3. Layout"):text.index("## 4. Size classes")]


def render(root, name, directory, png=False):
    """The dump of `root` at the bench, as {id: node}; None with the failure recorded."""
    doc = Path(directory) / f"{name}.lumi.json"
    node = {key: value for key, value in root.items() if value is not None}
    doc.write_text(json.dumps({"lumilang": 1, "id": "t", "classes": {"pushed": {"margin-left": 12}}, "root": node}), encoding="utf-8")
    state, dump, out = Path(directory) / "state.json", Path(directory) / f"{name}.json", Path(directory) / f"{name}.png"
    state.write_text(json.dumps({**STATE, "items": [{"n": 1}, {"n": 2}, {"n": 3}]}), encoding="utf-8")
    run = subprocess.run([str(BIN), "--doc", str(doc), "--size", "320x240", "--dpi", "167", "--shape", "rect",
                          "--state", str(state), "--out", str(out), "--dump", str(dump)], capture_output=True, text=True)
    if run.returncode:
        FAILS.append(f"{name}: the render exited {run.returncode}: {run.stderr[-300:]}")
        return None
    for line in (run.stdout + run.stderr).splitlines():
        if line.startswith("W (lumilang)"):
            FAILS.append(f"{name}: the panel warned: {line}")
    return {entry["name"]: entry for entry in json.loads(dump.read_text())["nodes"] if entry["name"]}


def checked(name, directory):
    """The checker's verdict on a document render() just wrote."""
    run = subprocess.run([str(CHECK), str(Path(directory) / f"{name}.lumi.json"), "--manifest", str(HERE / "manifest.example.json")],
                         capture_output=True, text=True)
    if run.returncode:
        FAILS.append(f"{name}: lumilangcheck refused it:\n{run.stdout}")


def compare(what, nodes, want):
    for name, place in want.items():
        got = nodes.get(name)
        if got is None:
            FAILS.append(f"{what}: no node {name}")
            continue
        seen = tuple(got[field] for field in ("x", "y", "w", "h"))
        if any(expected is not None and expected != actual for expected, actual in zip(place, seen)):
            FAILS.append(f"{what}: {name} is at {seen}, the text says {place}")


def examples():
    return [json.loads(block) for block in re.findall(r"```json\n(.*?)```", section(), re.S)]


def check_examples(directory):
    seen = set()
    for number, node in enumerate(examples()):
        name, want = node["id"], WORKED.get(node["id"])
        seen.add(name)
        if want is None:
            FAILS.append(f"the example {name} in SPEC.md section 3 has no entry in WORKED")
            continue
        wrapped = {"type": "col", "id": "page", "gap": 0, "align": "start", **FILLED, "children": [node]}
        nodes = render(wrapped, f"ex{number}", directory)
        checked(f"ex{number}", directory)
        if nodes:
            compare(f"example {name}", nodes, want)
    FAILS.extend(f"WORKED names {name}, which is no example of SPEC.md section 3" for name in WORKED.keys() - seen)


def check_rules(directory):
    for number, (rule, root, want) in enumerate(RULES):
        nodes = render(root, f"rule{number}", directory)
        if nodes:
            compare(rule, nodes, want)


def scroll_ends(directory):
    """A trailing margin counts: 400 of content, 30 of margin, 240 of viewport."""
    nodes = render(page("col", box("a", 40, 200), box("b", 40, 200, margin_bottom=30), scroll="y"), "ends", directory)
    if nodes and nodes["root"].get("scroll_y_max") != 190:
        FAILS.append(f"a trailing margin: scroll ends at {nodes['root'].get('scroll_y_max')}, not 190")


def write_png(path, width, height, rows):
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    raw = b"".join(b"\0" + row for row in rows)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
                     + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


TINTS = {"padding": (80, 200, 120), "gap": (170, 110, 240), "margin": (250, 160, 60), "spacer": (80, 160, 250)}


def spacing_tints(nodes, names):
    """The rectangles to tint, (colour, x1, y1, x2, y2), read off the dump of the `spacing` row."""
    row = nodes["spacing"]
    pad = 14
    left, top, right, bottom = row["x"], row["y"], row["x"] + row["w"], row["y"] + row["h"]
    rects = [("padding", left, top, right, top + pad), ("padding", left, bottom - pad, right, bottom),
             ("padding", left, top + pad, left + pad, bottom - pad), ("padding", right - pad, top + pad, right, bottom - pad)]
    edge = left + pad
    for name in names:
        node = nodes[name]
        if edge != left + pad:
            rects.append(("gap", edge, top + pad, edge + 7, bottom - pad))
            edge += 7
        if node["x"] > edge:
            rects.append(("margin", edge, top + pad, node["x"], bottom - pad))
        edge = node["x"] + node["w"]
        if name == "push":
            rects.append(("spacer", node["x"], top + pad, edge, bottom - pad))
    return rects, bottom


def picture(directory):
    node = next(example for example in examples() if example["id"] == "spacing")
    nodes = render({"type": "col", "id": "page", "gap": 0, "align": "start", **FILLED, "children": [node]}, "spacing", directory)
    width, _, rows = read_png(Path(directory) / "spacing.png")
    rects, bottom = spacing_tints(nodes, ["back", "name", "push", "power"])
    out = []
    for y in range(bottom):
        row = bytearray(rows[y])
        for tint, x1, y1, x2, y2 in rects:
            if y1 <= y < y2:
                for x in range(x1, x2):
                    for channel in range(3):
                        row[3 * x + channel] = (row[3 * x + channel] + TINTS[tint][channel]) // 2
        doubled = bytes(byte for x in range(width) for byte in (row[3 * x:3 * x + 3] * 2))
        out += [doubled, doubled]
    write_png(PICTURE, width * 2, bottom * 2, out)


def main():
    with tempfile.TemporaryDirectory() as directory:
        if "--picture" in sys.argv:
            picture(directory)
            return 0
        check_examples(directory)
        check_rules(directory)
        scroll_ends(directory)
    for line in FAILS:
        print("FAIL " + line)
    print(f"spec layout: {len(examples())} examples, {len(RULES)} rules, {len(FAILS)} failure(s)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
