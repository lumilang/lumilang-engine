#!/usr/bin/env python3
# @req FMT-29 @req UI-57
"""A colour computed from the state (`mix()`, `ramp()`) follows a patch in everything that paints.

    python3 lumilang/test_computed_colour.py

A document whose classes compute every paint key, on a box, a label, an arc, a shapes group and a 3D scene, is drawn
afresh at each hour, then drawn once and patched from hour to hour: both must be the same picture. A component's own class
reads the component's parameter, each instance its own, and a group's label takes a picked class's colour. Needs
`python3 lumilang/render_harness/build.py`.
"""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent))
import test_shapes as shapes_test  # noqa: E402  (its check() and BIN are this file's too)

HOURS = (0, 3, 9.3, 12)
DAY = "ramp(hour, 0, #081021, 6, #e8a05a, 12, #6fb4e8)"
CLASSES = {
    "sky": {"background-color": f"{{{DAY}}}", "gradient-via": "{mix(#ff0000, #00ff00, hour / 12)}", "gradient-to": "{mix('accent', #ffffff, hour / 12)}",
            "gradient-direction": "to-bottom"},
    "framed": {"background-color": f"{{{DAY}}}", "border-color": "{mix(#ffffff, #000000, hour / 12)}", "border-width": 4},
    "ink": {"color": "{mix(#ffffff, #000000, hour / 12)}"},
    "leaf": {"fill-color": "{mix(#102831, #94926b, share)}"},
    "cell": {"background-color": "{mix(#102831, #ffd36b, (i + hour) / 18)}"},
    "edge": {"stroke-color": "{mix(#102831, #ff926b, share)}", "stroke-width": 4},
    "wall": {"fill-color": "{ramp(share, 0, #fff0df, 0.5, #cdac9d, 1, #23375b)}"},
    "ring": {"arc-color": "{mix(#102831, #ff926b, hour / 12)}", "track-color": "{mix(#ffffff, #22926b, hour / 12)}"},
    "early": {"color": "#ffffff"}, "late": {"color": "#ff0000"},
    "leaf0": {"fill-color": "#ff0000"}, "leaf1": {"fill-color": "#00ff00"}, "leaf2": {"fill-color": "#0000ff"},
    "lit": {"border-color": "#ff00ff", "border-width": 6},
    "tinted": {"tint": "{mix(#ff0000, #0000ff, hour / 12)}"},
    "lifted": {"background-color": "#ffffff", "shadow-color": "{mix(#000000, #ff0000, hour / 12)}", "shadow-blur": 8, "shadow-spread": 4, "shadow-opacity": 100},
    "soft": {"background-color": "{mix(#000000, #ffffff, eased / 12)}"},
    "children": {"background-color": "{mix(#000000, #ffffff, hour / 12)}"},
    "sized": {"color": "#ffffff", "font": "{hour > 5 ? 'title' : 'caption'}"},
}
SHARE = {"binding": {"share": "{hour / 12}"}}


def group(node_id, at, children, **more):
    return {"type": "shapes", "id": node_id, "width": 150, "height": 150, "at": at, **{**SHARE, **more}, "children": children}


CHILDREN = {
    "box": [{"type": "box", "class": "sky", "width": "50%", "height": "100%", "at": [25, 50]}, {"type": "box", "class": "framed", "width": 90, "height": 60, "at": [70, 15]}],
    "label": [{"type": "label", "class": "ink", "text": "Hour", "at": [50, 50]}],
    "arc": [{"type": "arc", "class": "ring", "width": 80, "height": 80, "at": [50, 50], "value": 60}],
    "group": [group("group", [50, 50], [
        {"type": "path", "class": "leaf", "d": "M0 0L100 0L50 100Z", "width": 60, "height": 60, "at": [20, 30]},
        {"type": "polygon", "class": "leaf", "points": [[50, 20], [90, 20], [70, 45]]}, {"type": "line", "class": "edge", "points": [[10, 60], [90, 70]]},
        {"type": "label", "class": "ink", "text": "group", "at": [50, 50]},
        {"type": "repeat", "count": 5, "children": [{"type": "box", "class": "cell", "width": 20, "height": 20, "at": ["{10 + i * 20}", 85]}]}])],
    "group label picked": [group("picked", [50, 50], [{"type": "label", "class": "{hour > 5 ? 'late' : 'early'}", "text": "picked", "at": [50, 50]}])],
    "path picked while hidden": [group("hidden", [50, 50], [{"type": "repeat", "count": 2, "children": [
        {"type": "path", "class": "{'leaf{tone}'}", "d": "M0 0L100 0L50 100Z", "width": 60, "height": 60, "at": ["{30 + i * 40}", 50], "hidden": f"{{hour == {hour}}}"}
        for hour in HOURS]}], binding={"tone": "{floor(hour / 5)}"})],
    "scene": [group("scene", [50, 50], [{"type": "cuboid", "class": "wall", "position": [0, 0, 0], "size": [3, 3, 3], "cast": True, "children": [
        {"type": "face", "style": {"fill-color": "{mix(#000000, #ffffff, share)}"}, "on-face": 1, "points": [[-1, 1.5, 1], [1, 1.5, 1], [1, 1.5, 2], [-1, 1.5, 2]]}]}],
        camera={"angle": 30, "pitch": 25, "scale": [10, 10], "at": [50, 70], "light": [0.3, 0.3, 0.9], "shadow": 0.5})],
    "class named children": [{"type": "box", "class": "children", "width": 90, "height": 60, "at": [50, 50]}],
    "class picks none": [{"type": "box", "class": ["sky", "{hour > 100 ? 'lit' : ''}"], "width": 90, "height": 60, "at": [50, 50]}],
    "class picked, then none": [{"type": "box", "class": ["sky", "{hour < 5 ? 'lit' : ''}"], "width": 90, "height": 60, "at": [50, 50]}],
    "tint and shadow": [{"type": "image", "src": "play", "class": "tinted", "width": 40, "height": 40, "at": [25, 50]},
                        {"type": "box", "class": "lifted", "width": 50, "height": 40, "at": [75, 50]}],
    "eased value": [group("eased", [50, 50], [{"type": "box", "class": "soft", "width": 90, "height": 60, "at": [50, 50]}],
                          binding={"eased": {"$": "hour", "ease": {"timing-function": "linear", "duration": 100}}})],
    "scene label and box": [group("scene2", [50, 50], [{"type": "cuboid", "class": "wall", "position": [0, 0, 0], "size": [3, 3, 3], "children": [
        {"type": "label", "on-face": 1, "lie": True, "text": "HOUR", "class": "ink"}]},
        {"type": "box", "position": [0, 0, 4], "width": 30, "height": 20, "class": "framed"}],
        camera={"angle": 30, "pitch": 25, "scale": [10, 10], "at": [50, 70], "light": [0.3, 0.3, 0.9]})],
    "font value": [{"type": "label", "class": "sized", "text": "Hour", "at": [50, 50]}],
    "component": [{"type": "patch", "id": "one", "from": 0, "at": [25, 50]}, {"type": "patch", "id": "two", "from": 6, "at": [75, 50]}],
}
PATCH = {"params": {"from": 0}, "classes": {"own": {"background-color": "{mix(#000000, #ffffff, abs(/hour - from) / 12)}"}},
         "root": {"type": "box", "class": "own", "width": 60, "height": 60}}


def document(children):
    """`children` with only the classes and components they name, so each case marks the document's colours as values itself."""
    text = json.dumps(children)
    classes = {name: body for name, body in CLASSES.items() if name.rstrip("012") in re.sub(r'"children": ', "", text)}
    return {"lumilang": 1, "id": "hours", "classes": classes, "components": {"patch": PATCH} if '"patch"' in text else {},
            "root": {"type": "box", "width": "fill", "height": "fill", "children": children}}


def shots(folder, name, children):
    """The pictures of `children` at every hour drawn afresh, and those of one load patched through them."""
    source = folder / "hours.lumi.json"
    source.write_text(json.dumps(document(children)))
    steps, states = [], [json.dumps({"hour": hour}, separators=(",", ":")) for hour in HOURS]
    for index, state in enumerate(states):
        steps += ["unload", f"load {source} {state}", "wait 200", f"shot {folder}/fresh{index}.png"]
    steps += ["unload", f"load {source} {states[-1]}", "wait 200"]
    for index, state in enumerate(states):
        steps += [f"patch {state}", "wait 200", f"shot {folder}/patched{index}.png"]
    script = folder / "steps"
    script.write_text("\n".join(steps) + "\n")
    shown = subprocess.run([str(shapes_test.BIN), "--cycle", "1", "--script", str(script), "--size", "240x160", "--dpi", "150"], capture_output=True, text=True)
    shapes_test.check(shown.returncode == 0 and "does not compile" not in shown.stderr, f"{name}: {shown.stderr[-400:]}")
    return [[(folder / f"{how}{index}.png").read_bytes() for index in range(len(HOURS))] for how in ("fresh", "patched")] if shown.returncode == 0 else [[], []]


def main():
    if not shapes_test.BIN.exists():
        print(f"test_computed_colour: {shapes_test.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    folder = Path(tempfile.mkdtemp())
    for name, children in CHILDREN.items():
        fresh, patched = shots(folder, name, children)
        if name == "font value":   # a font is no colour: a patch never draws it into the box of another (#124: not read as a value)
            shapes_test.check(fresh == patched, f"{name}: a patch draws a font into the box of another")
            continue
        shapes_test.check(len(set(fresh)) == {"group label picked": 2, "path picked while hidden": 3}.get(name, len(HOURS)), f"{name}: the colour does not follow the hour")
        shapes_test.check(fresh == patched, f"{name}: a patch draws another picture than a load at the same hour")
    print(f"test_computed_colour: {len(shapes_test.FAILS)} failure(s)" if shapes_test.FAILS else "test_computed_colour: ok")
    return 1 if shapes_test.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
