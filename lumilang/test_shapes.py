#!/usr/bin/env python3
# @req UI-59 @req UI-104 @req UI-58 @req UI-206
"""A `shapes` group draws what its children draw as ordinary widgets.

    python3 lumilang/test_shapes.py [--keep DIR]

SAME: each group draws the framebuffer of its twin, a `box` holding the same
children as widgets, in colour and mono - LED cells lit and dimmed by a
conditional class, a bordered, rounded, gradient and faded box, rotated
polygon petals with a stroked line, and labels: classed, bound, faded, turned by `at` and hidden. DIFFERENT: a state that relights cells
changes the frame, so SAME cannot pass on a group that ignores its state.
MOVING: a level read from `tick`, and one eased between two states, each
draws at a given tick what a fixed level draws. KEYS: random state sequences
patched in, each moving a few keys (read ones and one nothing reads), draw
what a fresh build of the last state draws, over the ways a shape reads state:
`expr`, `$`, a conditional class (one whose branches read a key its points read too, #1648), `hidden`, a label's text, a repeat's `i` and `binding` array,
the group's eased `binding`, a component's scoped keys and a `/` key (#1608). NESTED: fixtures/shapes_nested_grid
draws what its grid written out draws, colour, `at` and `hidden` from both indexes. INREPEAT: a group inside a repeat of cells, hidden by
the repeat's own binding, draws what its box twin draws, built fresh and patched. HUGGED: a group with an `expr` share
in a hugging box whose other child a `$` hides, the box built again by the patch and laid out before the patch commits
its state, draws what a fresh build of the new state draws, not the old state's picks (#3091). AS: an `as` repeat of 100
instances holding three children (one a repeat) draws its 500 shapes written out, which the 255 entries of a group's repeat
table allow only if each instance's children find their instance's entry, and two such repeats of one name and count in a group do the same.
POINTS: a repeat of lines and polygons whose points are literals and expressions of the repeat's index, of state, of the box and of
`tick`, in polar form, over eight points, refused and nested, draws what its instances written out draw, built fresh and patched (UI-43).
PARAMS: a component's parameter holding a g.uptime expression moves a 2D group and a scene.
SCENE: each value of a scene that takes an expression, its `binding` names included, draws what its number draws, read
from g.uptime and from a patched key.
VALUES: a bar's, an arc's, a slider's and a flow's value worked out of state or a parameter draws what its key draws.
SCENE: a camera group (a solid with a decal and a cast shadow, a box with a box of its own, a polyline) draws as a fresh build
what random state sequences patch it to; a tap reaches the `hit-items` target of the item it lands on, its decals and boxes
of its own included, and no target on a polyline, a cast shadow or off the scene; the 17th shade ramp draws flat and is logged (UI-104).
NAMES: in a component, a group's `binding` name is its own only to what is built in the group: a flag the enclosing component passes in and a label built after the group read the state key of that name.
TURNED: a path's `rotate` draws as its outline written turned, eased with no pixel left (turned_paths()).
COPIES: copy i of a repeat of instances reads its own `i` in a param inside its group's runs (a run's `hidden`, a label run's
text, a derived param in points) and draws what the instances written with each copy's value draw.
Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import copy
import hashlib
import json
import random
import re
import subprocess
import sys
import tempfile
from pathlib import Path
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[1])
sys.path.insert(0, str(ROOT / "tools"))
import lumilangvalues as fv  # noqa: E402

HERE = Path(__file__).absolute().parent
BIN = HERE / "render_harness" / "build" / "render_harness"
FAILS = []

CLASSES = {
    "lit": {"background-color": "ok", "border-radius": "0.3mm"},
    "dim": {"background-color": "ok", "background-opacity": 25, "border-radius": "0.3mm"},
    "card": {"background-color": "surface-2", "border-width": 2, "border-color": "accent",
             "border-radius": "2mm"},
    "ramp": {"background-color": "heat", "gradient-to": "cool", "gradient-direction": "to-bottom"},
    "faint": {"background-color": "danger", "opacity": 40},
    "petal": {"fill-color": "accent"},
    "rim": {"stroke-color": "fg", "stroke-width": "0.5mm"},
    "tag": {"font": "caption", "color": "accent"},
    "ghost": {"font": "title", "color": "danger", "opacity": 40},
}

CELL = {"type": "box", "width": "2.2mm", "height": "1.2mm",
        "at": {"x": 50, "y": fv.calc("100 - (i + 0.5) * 100 / 14")},
        "class": fv.pick(fv.calc("lvl > i"), "lit", "dim")}
PETAL = {"type": "polygon", "class": "petal", "width": "100%", "height": "100%",
         "points": [{"radius": 20, "angle": -8}, {"radius": 45, "angle": -10},
                    {"radius": 45, "angle": 10}, {"radius": 20, "angle": 8}],
         "rotate": fv.calc("i * 45 + spin")}
PANELS = [
    ("cells", {"type": "repeat", "count": 14, "children": [CELL]}),
    ("boxes", [{"type": "box", "class": "card", "width": "60%", "height": "25%", "at": [50, 20]},
               {"type": "box", "class": "ramp", "width": "40%", "height": "30%", "at": [30, 60]},
               {"type": "box", "class": "faint", "width": "40%", "height": "30%", "at": [65, 70]}]),
    ("petals", [{"type": "repeat", "count": 8, "children": [PETAL]},
                {"type": "line", "class": "rim", "width": "100%", "height": "100%",
                 "points": [[10, 90], [50, 10], [90, 90]]}]),
    ("texts", [{"type": "box", "class": "card", "width": "80%", "height": "20%", "at": [50, 15]},
               {"type": "label", "class": "tag", "text": "Kitchen", "at": [50, 15]},
               {"type": "label", "text": fv.read("word"), "at": [40, 40]},
               {"type": "repeat", "count": 3, "children": [
                   {"type": "label", "class": "ghost", "text": "88", "at": {"radius": 30, "angle": fv.calc("i * 120 + spin")}}]},
               {"type": "label", "text": "shown", "hidden": fv.calc("lvl < 5"), "at": [50, 90]}]),
]


KEY_CLASSES = {"lit": {"background-color": "ok"}, "dim": {"background-color": "surface-3"},
               "p": {"fill-color": "accent"}, "s": {"stroke-color": "fg", "stroke-width": 2}, "q": {"fill-color": "danger"},
               "hot": {"color": "danger", "font": "title"}, "cold": {"color": "accent"}}
DIAL = {"root": {"type": "shapes", "width": 60, "height": 60, "binding": {"turn": fv.calc("v * 10")}, "children": [
    {"type": "box", "width": 8, "height": 8, "class": fv.pick(fv.calc("turn > 50"), "lit", "dim"),
     "at": {"x": fv.calc("turn / 4"), "y": fv.calc("/g * 10")}},
    {"type": "polygon", "class": "p", "width": "100%", "height": "100%", "hidden": fv.calc("v > 8"),
     "points": [[10, 10], [50, fv.calc("10 + v * 4")], [90, 10]]}]}}
MIXED = {"lumilang": 1, "id": "keys", "classes": KEY_CLASSES, "components": {"dial": DIAL},
         "root": {"type": "box", "width": "fill", "height": "fill", "children": [
             {"type": "shapes", "width": 200, "height": 120, "at": [35, 40],
              "binding": {"spin": {"$": "s", "ease": {"duration": 200}}}, "children": [
                 {"type": "repeat", "count": 6, "binding": {"h": {"$": "hs"}}, "children": [
                     {"type": "box", "width": 10, "height": fv.calc("h * 3 + 2"), "at": {"x": fv.calc("10 + i * 15"), "y": 50},
                      "class": fv.pick(fv.calc("a > i"), "lit", "dim")}]},
                 {"type": "polygon", "class": "p", "width": "100%", "height": "100%", "rotate": fv.calc("spin"),
                  "hidden": fv.read("hb", eq=1), "points": [[60, 20], [80, fv.calc("20 + b * 5")], [100, 20]]},
                 {"type": "line", "class": "s", "width": "100%", "height": "100%",
                  "points": [[fv.calc("c * 5"), 90], [fv.calc("c * 5 + 30"), 100]]},
                 {"type": "label", "text": fv.read("a"), "hidden": fv.read("hb", eq=1),
                  "class": fv.pick(fv.calc("c > 10"), "hot", "cold"), "at": {"x": fv.calc("a * 10 + 20"), "y": 30}},
                 {"type": "polygon", "width": "100%", "height": "100%",
                  "class": ["p", fv.pick(fv.calc("a > 3"), "q"), fv.pick(fv.calc("c > 10"), "s")],
                  "points": [[fv.calc("c * 4"), 60], [fv.calc("c * 4 + 20"), 60], [fv.calc("c * 4 + 10"), 75]]}]},
             {"type": "dial", "id": "d1", "at": [80, 25]},
             {"type": "dial", "id": "d2", "at": [80, 75]}]}}
GRID = {"lumilang": 1, "id": "grid", "classes": KEY_CLASSES, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
    {"type": "shapes", "width": 160, "height": 160, "at": [50, 50], "children": [
        {"type": "repeat", "count": 64, "children": [
            {"type": "box", "width": 2, "height": 40, "at": {"x": fv.calc("1 + i * 1.5"), "y": 50},
             "class": fv.pick(fv.calc("cell == i"), "lit", "dim")}]}]}]}}

KEYS = {
    "keys": {"a": lambda r: r.randint(0, 6), "b": lambda r: r.randint(0, 8), "c": lambda r: r.randint(0, 20),
             "s": lambda r: r.choice([0, 30, 90]), "hs": lambda r: [r.randint(0, 9) for _ in range(6)],
             "hb": lambda r: r.randint(0, 1), "g": lambda r: r.randint(0, 5), "d1.v": lambda r: r.randint(0, 10),
             "d2.v": lambda r: r.randint(0, 10), "o": lambda r: r.randint(0, 99)},
    "grid": {"cell": lambda r: r.randint(0, 63), "o": lambda r: r.randint(0, 99)},
}
DOCS = {"keys": MIXED, "grid": GRID}


def doc(group):
    """Three panels side by side; `group` draws each as a `shapes`, else a `box` of widgets."""
    cols = []
    for name, kids in PANELS:
        kids = copy.deepcopy(kids if isinstance(kids, list) else [kids])
        cols.append({"type": "shapes" if group else "box", "id": name, "width": "30%", "height": "90%",
                     "children": kids})
    return {"lumilang": 1, "id": "shapes_twin", "classes": CLASSES,
            "root": {"type": "row", "width": "fill", "height": "fill", "justify": "space-between",
                     "align": "center", "padding": "1mm", "children": cols}}


def meter(level):
    """One group of 14 cells lit below its `level` binding."""
    return {"lumilang": 1, "id": "meter", "classes": CLASSES,
            "root": {"type": "box", "width": "fill", "height": "fill", "children": [
                {"type": "shapes", "width": "10mm", "height": "40mm", "binding": {"level": level},
                 "children": [{"type": "repeat", "count": 14, "children": [
                     dict(CELL, **{"class": fv.pick(fv.calc("level > i"), "lit", "dim")})]}]}]}}


def render(tmp, name, document, state, display, extra=()):
    src, st, png = tmp / f"{name}.lumi.json", tmp / f"{name}.state.json", tmp / f"{name}-{display}.png"
    src.write_text(json.dumps(document))
    st.write_text(json.dumps(state))
    r = subprocess.run([str(BIN), "--doc", str(src), "--state", str(st), "--size", "480x320",
                        "--dpi", "150", "--display", display, "--out", str(png), *extra],
                       capture_output=True, text=True)
    if r.returncode or not png.exists():
        FAILS.append(f"{name}: render_harness refused it: {r.stderr.strip()}")
        print(f"FAIL  {FAILS[-1]}")
        return None
    return hashlib.sha256(png.read_bytes()).hexdigest()


def cells(tmp, n):
    """How many of n unit squares, laid 32 to a row over the group, a group of n polygons paints."""
    kids = [{"type": "polygon", "class": "petal", "points": [[x + dx, y + dy] for dx, dy in ((-1, -1), (1, -1), (1, 1), (-1, 1))]}
            for x, y in ((i % 32 * 3 + 1.5, i // 32 * 3 + 1.5) for i in range(n))]
    document = {"lumilang": 1, "id": "cap", "classes": CLASSES,
                "root": {"type": "box", "width": "fill", "height": "fill", "children": [
                    {"type": "shapes", "width": "fill", "height": "fill", "children": kids}]}}
    png = tmp / f"cap{n}.png"
    src = tmp / f"cap{n}.lumi.json"
    src.write_text(json.dumps(document))
    r = subprocess.run([str(BIN), "--doc", str(src), "--size", "640x640", "--out", str(png)], capture_output=True, text=True)
    if r.returncode or not png.exists():
        return -1
    from displaysim import read_png
    _, _, rows = read_png(png)
    px = lambda x, y: bytes(rows[int(y * 6.4)][3 * int(x * 6.4):3 * int(x * 6.4) + 3])
    bg = px(0, 0)
    return sum(px(x, y) != bg
               for x, y in ((i % 32 * 3 + 1.5, i // 32 * 3 + 1.5) for i in range(n)))


def sequence(rng, keys, steps):
    state = {k: f(rng) for k, f in keys.items()}
    seq = [dict(state)]
    for _ in range(steps):
        for k in rng.sample(sorted(keys), rng.randint(1, min(3, len(keys)))):
            state[k] = keys[k](rng)
        seq.append(dict(state))
    return seq


def keyed(tmp, rng, runs=12):
    """KEYS: each document's patched sequences draw the fresh build of their last state, and the states differ."""
    for name, document in DOCS.items():
        same, frames = 0, set()
        for run in range(runs):
            seq = sequence(rng, KEYS[name], 6)
            patched = render(tmp, f"{name}-{run}-p", document, seq, "colour")
            fresh = render(tmp, f"{name}-{run}-f", document, seq[-1], "colour")
            same += patched is not None and patched == fresh
            frames.add(fresh)
        check(same == runs, f"{name}: {runs - same} of {runs} patched sequences draw other than the fresh build")
        check(len(frames) > 1, f"{name}: every state drew one frame")
def written_out(document):
    """`document` with every repeat in its one group expanded, each index a literal in the expressions it reads."""
    def put(v, names):
        if isinstance(v, str) and "{" in v:   # a value: each index a literal where its braces read it
            return re.sub(r"\{[^{}]*\}", lambda braces: re.sub(
                r"\b[a-z_]+\b", lambda m: str(names.get(m.group(), m.group())), braces.group()), v)
        if isinstance(v, dict):
            return {k: put(x, names) for k, x in v.items()}
        return [put(x, names) for x in v] if isinstance(v, list) else v

    def expand(kids, names):
        out = []
        for k in kids:
            if k.get("type") != "repeat":
                out.append(put(k, names))
                continue
            for n in range(k["count"]):
                inner = dict(names, i=n, total=k["count"])
                if "as" in k:
                    inner.update({k["as"]: n, k["as"] + "_total": k["count"]})
                out += expand(k["children"], inner)
        return out

    document = copy.deepcopy(document)
    group = document["root"]["children"][0]
    group["children"] = expand(group["children"], {})
    return document


def nested_grid(tmp):
    """UI-59: a repeat nested in a repeat draws its grid written out, here and after `lvl` hides cells."""
    grid = json.loads((HERE / "fixtures" / "shapes_nested_grid.lumi.json").read_text())
    flat = written_out(grid)
    check(not json.dumps(flat).count('"repeat"') and len(flat["root"]["children"][0]["children"]) == 36, "the grid did not write out to 36 boxes")
    for display in ("colour", "mono"):
        nested = [render(tmp, f"nested-{n}", grid, {"lvl": n}, display) for n in (36, 20)]
        check(None not in nested and nested == [render(tmp, f"written-{n}", flat, {"lvl": n}, display) for n in (36, 20)],
              f"{display}: a nested grid draws other than its grid written out")
        check(nested[0] != nested[1], f"{display}: hiding grid cells by state changed nothing")


def in_repeat(tmp):
    """UI-59: a group per cell of a repeat, each shape hidden by the cell's `code`, draws its box twin, fresh and patched."""
    def mk(group):
        disc = {"type": "box", "class": "lit", "at": [50, 50], "width": "60%", "height": "60%"}
        petal = {"type": "polygon", "class": "petal", "width": "100%", "height": "100%", "points": [[50, 10], [90, 90], [10, 90]]}
        dots = {"type": "repeat", "count": 3, "children": [
            {"type": "box", "class": "lit", "at": {"x": fv.calc("20 + 30*i"), "y": 50}, "width": "16%", "height": "16%"}]}
        gates = [(2, [disc]), (3, [petal]), (4, [dots])]
        kids = [{"type": group, "width": "100%", "height": "100%", "hidden": fv.calc(f"code != {c}"), "children": k}
                for c, k in copy.deepcopy(gates)]
        return {"lumilang": 1, "id": "in_repeat", "classes": CLASSES,
                "root": {"type": "row", "width": "fill", "height": "30mm", "children": [
                    {"type": "repeat", "count": 4, "binding": {"code": {"$": "codes"}}, "children": [
                        {"type": "box", "width": "fill", "height": "100%", "children": kids}]}]}}
    first, last = {"codes": [2, 3, 4, 1]}, {"codes": [4, 2, 3, 3]}
    for display in ("colour", "mono"):
        twin = [render(tmp, f"twin-{n}", mk("box"), st, display) for n, st in enumerate((first, last))]
        group = [render(tmp, f"rep-{n}", mk("shapes"), st, display) for n, st in enumerate((first, last))]
        check(None not in group and group == twin, f"{display}: a group inside a repeat draws other than its box twin")
        check(group[0] != group[1], f"{display}: a group inside a repeat ignored the repeat's binding")
        patched = render(tmp, "rep-patched", mk("shapes"), [first, last], display, ("--step-ms", "100", "--tick", "800"))
        check(patched is not None and patched == group[1], f"{display}: a patched group inside a repeat draws other than a fresh build")


def as_repeat(directory):
    """AS: instance b of an `as` repeat holds a line, a repeat of three lines and a line; its entry in the group's repeat
    table (255 at most) is found by the children after the first, so 100 instances draw 500 shapes, as written out do."""
    def tick(x, y0, y1, at=None):
        return dict({"type": "line", "class": "rim", "points": [[fv.calc(x), y0], [fv.calc(x), y1]]}, **({"at": at} if at else {}))
    def instance(base):
        return [tick(f"b + {base + 0.5}", 5, 30), {"type": "repeat", "count": 3, "children": [tick(f"b + {base + 0.2}", 35, 60, {"x": fv.calc("i * 0.2"), "y": 0})]},
                tick(f"b + {base + 0.1}", 65, 95)]
    def document_of(siblings):
        kids = [{"type": "repeat", "count": 100 // siblings, "as": "b", "children": instance(100 // siblings * sibling)}
                for sibling in range(siblings)]
        return {"lumilang": 1, "id": "as_repeat", "classes": CLASSES, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
            {"type": "shapes", "width": "fill", "height": "fill", "children": kids}]}}
    for siblings in (1, 2):
        grouped = document_of(siblings)
        flat = written_out(grouped)
        check(len(flat["root"]["children"][0]["children"]) == 500, "the `as` repeats did not write out to 500 lines")
        for display in ("colour", "mono"):
            drawn = render(directory, f"as-{siblings}", grouped, {}, display)
            check(drawn is not None and drawn == render(directory, f"as-{siblings}-written", flat, {}, display),
                  f"{display}: {siblings} `as` repeat(s) of three children draw other than their lines written out")


def as_points(directory):
    """POINTS: one `as` repeat of every kind of line a repeat's first instance can leave a template for, and some it cannot, draws its
    instances written out; with `tick` read once, and without it patched from one state to another as a fresh build of that state."""
    def line(points, kind="line", **more):
        return dict({"type": kind, "class": "rim" if kind == "line" else "petal", "points": points}, **more)
    def lines(with_tick):
        kids = [line([[fv.calc("b * 8 + 2"), 90], [fv.calc("30 + (wrap(b * 7, 5) - 2) * 6 + v"), 10]]),
                line([[fv.calc("b * 8 + 4"), 80], [fv.calc("b * 8 + 6"), 20]]),
                line([[fv.calc("b * 8"), 20], [fv.calc("b * 8 + 6"), fv.calc("20 + vw / 10")], [fv.calc("b * 8 + 3"), 40]], "polygon"),
                line([{"radius": 20, "angle": fv.calc("b * 30")}, {"radius": fv.calc("15 + b"), "angle": 100}, {"radius": 25, "angle": 200}], "polygon"),
                line([[fv.calc(f"b * 8 + {step}"), 5 + 8 * step] if step % 3 else [step * 9, 50] for step in range(10)]),
                line([[fv.calc("b +"), 10], [50, 20]]),
                {"type": "repeat", "count": 2, "children": [line([[fv.calc("b * 8 + 1"), fv.calc("10 + b")], [fv.calc("b * 8 + 3"), 30]])]}]
        if with_tick:
            kids.append(line([[fv.calc("b * 8 + tick / 1000"), 60], [fv.calc("b * 8 + 5"), 70]]))
        return kids
    def document_of(with_tick, count=12):
        return {"lumilang": 1, "id": "as_points", "classes": CLASSES, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
            {"type": "shapes", "width": "fill", "height": "fill", "children": [
                {"type": "repeat", "count": count, "as": "b", "children": lines(with_tick)}]}]}}
    for display in ("colour", "mono"):
        ticked, still = document_of(True), document_of(False)
        at = ("--tick", "650")
        drawn = render(directory, "points-tick", ticked, {"v": 25}, display, at)
        check(drawn is not None and drawn == render(directory, "points-tick-written", written_out(ticked), {"v": 25}, display, at),
              f"{display}: a repeat of lines with point expressions draws other than its instances written out")
        fresh = render(directory, "points", still, {"v": 25}, display)
        check(fresh is not None and fresh == render(directory, "points-written", written_out(still), {"v": 25}, display),
              f"{display}: a repeat of lines with point expressions draws other than its instances written out, with no tick")
        patched = render(directory, "points-patched", still, [{"v": 0}, {"v": 25}], display, ("--step-ms", "100", "--tick", "800"))
        check(patched is not None and patched == fresh, f"{display}: a patched repeat of lines draws other than a fresh build of the state")
        check(fresh != render(directory, "points-v0", still, {"v": 0}, display), f"{display}: a repeat's lines ignored the state their tips read")


def hugged(tmp):
    """HUGGED (#3091): a hugging box holding a gate `a` hides and a group whose share is an `expr` is built again by the
    patch and laid out inside it; the group's `$` pick and `hidden` read the patched state, as a fresh build does."""
    group = {"type": "shapes", "width": "100%", "height": fv.calc("50%"), "at": [50, 75], "children": [
        {"type": "box", "width": "40%", "height": "40%", "at": [30, 50], "class": fv.pick(fv.read("a", eq=1), "lit", "dim")},
        {"type": "box", "width": "20%", "height": "40%", "at": [75, 50], "class": "lit", "hidden": fv.read("a", eq=0)}]}
    document = {"lumilang": 1, "id": "hugged", "classes": CLASSES, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
        {"type": "box", "width": "hug", "height": "hug", "at": [50, 50], "children": [
            {"type": "box", "width": 300, "height": 200},
            {"type": "box", "class": "lit", "width": "100%", "height": "40%", "at": [50, 20], "hidden": fv.read("a", eq=0)},
            group]}]}}
    for was, now in ((1, 0), (0, 1)):
        fresh = render(tmp, f"hugged-{now}", document, {"a": now}, "colour")
        patched = render(tmp, f"hugged-{was}-{now}", document, [{"a": was}, {"a": now}], "colour")
        check(fresh is not None and fresh != render(tmp, f"hugged-{was}", document, {"a": was}, "colour"),
              f"hugged: a = {was} and a = {now} drew one frame")
        check(patched is not None and patched == fresh, f"hugged: a patch from a = {was} to {now} draws other than a fresh build")

SCENE_CLASSES = {"slab0": {"fill-color": "#305030"}, "slab1": {"fill-color": "#60c060"}, "dim0": {"fill-color": "#503030"},
                 "dim1": {"fill-color": "#c06060"}, "sign": {"background-color": "#c02020"}, "tag": {"background-color": "#2040d0"},
                 "wire": {"stroke-color": "#f0f000", "stroke-width": "0.6mm"}, "decal": {"fill-color": "#ffffff"}, "shade": {"fill-color": "#ff8000"}}
SCENE_KEYS = {"yaw": lambda dice: dice.choice([0, 20, 45, 90, 135]), "slide": lambda dice: dice.choice([-2, 0, 1, 2.5]),
              "rise": lambda dice: dice.choice([0, 1, 3]), "gone": lambda dice: dice.randint(0, 1), "lit": lambda dice: dice.randint(0, 1)}
SCENE_STATE = {"yaw": 20, "slide": 1, "rise": 1, "gone": 0, "lit": 1}


def scene_doc(targets=()):
    """One camera group, and a full-size `hit-items` box over it for each of `targets`, each tapping `<item>.tap`."""
    stage = {"type": "shapes", "id": "stage", "width": "100%", "height": "100%",
             "camera": {"angle": fv.calc("yaw"), "pitch": 30, "scale": [3, 4], "at": [50, 60], "light": [-0.3, 0.55, 0.78], "levels": [0.3], "shadow": 0.5},
             "children": [
                 {"type": "cuboid", "id": "ghost", "class": "shade", "cast": True, "position": [-6, -2, 0], "size": [2, 2, 3]},
                 {"type": "cuboid", "id": "slab", "class": fv.pick(fv.calc("lit == 1"), "slab", "dim"), "position": [0, 0, 0],
                  "size": [8, 6, 2], "children": [
                      {"type": "face", "id": "mark", "class": "decal", "on-face": 4,
                       "points": [[-2, -1, 2], [2, -1, 2], [2, 1, 2], [-2, 1, 2]]}]},
                 {"type": "box", "id": "sign", "class": "sign", "position": [fv.calc("slide"), 0, 4], "width": "8mm", "height": "5mm",
                  "hidden": fv.calc("gone == 1"), "children": [
                      {"type": "box", "id": "tag", "class": "tag", "position": [fv.calc("slide"), 0, 5], "width": "3mm", "height": "3mm"}]},
                 {"type": "polyline", "id": "path", "class": "wire",
                  "points": [[-4, -3, 0], [fv.calc("slide"), 2, fv.calc("rise")], [4, 3, 0]]}]}
    over = [{"type": "box", "id": f"hit_{name}", "hit-items": name, "at": [50, 50], "width": "100%", "height": "100%",
             "on": {"tap": f"{name}.tap"}} for name in targets]
    return {"lumilang": 1, "id": "scene_twin", "classes": SCENE_CLASSES,
            "root": {"type": "box", "width": "fill", "height": "fill", "children": [stage, *over]}}


def scene_spot(png, colour, slack=24):
    """The pixel nearest the middle of those within `slack` of `colour`; one with four such neighbours 3 px off when it has them."""
    from displaysim import read_png
    width, height, rows = read_png(png)
    near = lambda x, y: all(abs(rows[y][3 * x + channel] - colour[channel]) < slack for channel in range(3))
    hits = [(x, y) for y in range(3, height - 3) for x in range(3, width - 3) if near(x, y)]
    inside = [at for at in hits if all(near(at[0] + step_x, at[1] + step_y) for step_x, step_y in ((3, 0), (-3, 0), (0, 3), (0, -3)))]
    pool = inside or hits
    if not pool:
        return None
    middle = (sum(at[0] for at in pool) / len(pool), sum(at[1] for at in pool) / len(pool))
    return min(pool, key=lambda at: (at[0] - middle[0]) ** 2 + (at[1] - middle[1]) ** 2)


def scene_patched(directory, generator, runs=12):
    """SCENE: each random sequence of states, patched in, draws the fresh build of its last state, and the states differ."""
    document, same, frames = scene_doc(), 0, set()
    for run in range(runs):
        steps = sequence(generator, SCENE_KEYS, 6)
        patched = render(directory, f"scene-{run}-p", document, steps, "colour", ("--step-ms", "100", "--tick", "800"))
        fresh = render(directory, f"scene-{run}-f", document, steps[-1], "colour")
        same += patched is not None and patched == fresh
        frames.add(fresh)
    check(same == runs, f"scene: {runs - same} of {runs} patched sequences draw other than the fresh build")
    check(len(frames) > 1, "scene: every state drew one frame")


def scene_log(argv, what):
    """What render_harness printed for `argv`; a refusal is a failure, not an empty log."""
    run = subprocess.run([str(BIN), *map(str, argv)], capture_output=True, text=True)
    check(run.returncode == 0, f"scene: render_harness refused {what}: {run.stderr.strip()[-200:]}")
    return run.stdout + run.stderr


def scene_press(directory):
    """SCENE: what a tap on each part of the scene reaches, one `hit-items` target at a time."""
    render(directory, "scene-bare", scene_doc(), SCENE_STATE, "colour")
    bare = directory / "scene-bare-colour.png"
    spots = {"sign": scene_spot(bare, (192, 32, 32)), "tag": scene_spot(bare, (32, 64, 208)), "mark": scene_spot(bare, (255, 255, 255)),
             "slab": scene_spot(bare, (96, 192, 96), 60), "path": scene_spot(bare, (240, 240, 0), 40), "shadow": scene_spot(bare, (255, 128, 0)), "floor": (5, 5)}
    check(all(spots.values()), f"scene: no pixel found for {[name for name, at in spots.items() if not at]}")
    reaches = {"slab": {"slab", "mark", "path"}, "sign": {"sign", "tag"}, "tag": {"tag"}, "mark": {"mark"}, "path": set(), "ghost": set()}
    for target, wanted in reaches.items():
        source, state_file = directory / f"scene-{target}.lumi.json", directory / "scene-press.state.json"
        source.write_text(json.dumps(scene_doc([target])))
        state_file.write_text(json.dumps(SCENE_STATE))
        for part, at in spots.items():
            if at:
                log = scene_log(["--doc", source, "--state", state_file, "--size", "480x320", "--dpi", "150", "--tick", "600",
                                 "--tap", f"{at[0]}:{at[1]}@100", "--out", directory / "scene-tap.png"], f"a tap on {part} over {target}")
                check((f"{target}.tap" in log) == (part in wanted),
                      f"scene: a tap on {part} {'misses' if part in wanted else 'reaches'} the {target} target")


def scene_ramps(directory):
    """SCENE: 17 solids each of a class with its own shade ramp: the 16 ramps are used, and the 17th, past them, draws its flat class fill."""
    classes, solids = {}, []
    for number, letter in enumerate("abcdefghijklmnopq"):
        classes.update({f"{letter}ramp0": {"fill-color": "#203020"}, f"{letter}ramp1": {"fill-color": "#80c080"},
                        f"{letter}ramp": {"fill-color": "#ff00ff"}})
        solids.append({"type": "cuboid", "class": f"{letter}ramp", "size": [2, 2, 1], "position": [number % 6 * 3 - 7, number // 6 * 3 - 3, 0]})
    document = {"lumilang": 1, "id": "scene_ramps", "classes": classes, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
        {"type": "shapes", "width": "100%", "height": "100%", "children": solids,
         "camera": {"angle": 0, "pitch": 60, "scale": [6, 8], "at": [50, 50], "light": [0, 0.3, 0.9], "levels": [0.3]}}]}}
    (directory / "scene-ramps.lumi.json").write_text(json.dumps(document))
    log = scene_log(["--doc", directory / "scene-ramps.lumi.json", "--size", "480x320", "--dpi", "150", "--out", directory / "scene-ramps.png"],
                    "17 shade ramps")
    check("more than 16 shade ramps" in log, "scene: a 17th shade ramp was not logged")
    from displaysim import read_png
    width, height, rows = read_png(directory / "scene-ramps.png")
    flat = [(x, y) for y in range(height) for x in range(width) if rows[y][3 * x] > 200 and rows[y][3 * x + 1] < 60 and rows[y][3 * x + 2] > 200]
    reach = [max(at[axis] for at in flat) - min(at[axis] for at in flat) for axis in (0, 1)] if flat else [width, height]
    check(max(reach) < 70, f"scene: the solids drawn flat spread over {reach} px, not the 17th's one 58 px square")


def scene_reading(case, level, read):
    """A scene whose one value `case` is worked from `level`: the number itself, or `read(text of level)` where it is given."""
    def value(case_name, text, number):
        if case_name != case:
            return number(0)
        return number(level) if read is None else fv.calc(text.format(level=read))

    camera = {"angle": value("angle", "30 + 20 * {level}", lambda held: 30 + 20 * held),
              "pitch": value("pitch", "30 + 10 * {level}", lambda held: 30 + 10 * held),
              "scale": [value("scale", "3 + {level}", lambda held: 3 + held), 4], "at": [value("at", "50 + 8 * {level}", lambda held: 50 + 8 * held), 60],
              "position": [0, 0, value("shift", "{level}", lambda held: held)],
              "light": [value("light", "-0.3 + 0.9 * {level}", lambda held: -0.3 + 0.9 * held), 0.55, 0.78],
              "levels": [value("levels", "0.3 + 0.4 * {level}", lambda held: 0.3 + 0.4 * held)],
              "ramps": {"dim": [value("ramps", "0.2 + 0.7 * {level}", lambda held: 0.2 + 0.7 * held)]},
              "shadow": value("shadow", "0.5 + {level}", lambda held: 0.5 + held)}
    mark = {"type": "face", "class": "decal", "on-face": value("on-face", "4 - 3 * {level}", lambda held: 4 - 3 * held),
            "points": [[-2, -1, 2], [2, -1, 2], [2, 1, 2], [-2, 1, 2]]}
    slab = {"type": "cuboid", "class": value("class", "{level} == 0 ? 'slab' : 'dim'", lambda held: "slab" if held == 0 else "dim"),
            "position": [value("solid-position", "2 * {level}", lambda held: 2 * held), 0, 0],
            "size": [4, value("solid-size", "4 + 2 * {level}", lambda held: 4 + 2 * held), 2],
            "open": [value("open", "5 - {level}", lambda held: 5 - held)], "children": [mark]}
    slab["children"].append({"type": "label", "lie": True, "on-face": value("label-on-face", "{level}", lambda held: held) if case == "label-on-face" else 1,
                             "text": value("text", "{level}", lambda held: str(held))})
    shade = {"type": "cuboid", "cast": True, "position": [-3, 4, 0], "size": [1, 1, 3]}
    block = {"type": "cuboid", "class": "dim", "cast": value("cast", "{level} == 1", lambda held: held == 1),
             "position": [-5, 2, 0], "size": [2, 2, 3]}
    roof = {"type": "prism", "class": "slab", "position": [6, 2, value("prism", "{level}", lambda held: held)], "size": [3, 2, 1, 2]}
    beam = {"type": "extrusion", "class": "dim", "position": [3, -5, 0], "size": [2],
            "points": [[0, 0], [2, 0], [0, value("profile", "1 + 2 * {level}", lambda held: 1 + 2 * held)]]}
    flag = {"type": "face", "class": "shade", "points": [[-6, -3, 0], [-4, -3, 0], [-4, -3, value("point", "1 + 2 * {level}", lambda held: 1 + 2 * held)]]}
    sign = {"type": "box", "class": "sign", "position": [value("box-position", "-3 + 2 * {level}", lambda held: -3 + 2 * held), 3, 3],
            "width": value("box-width", "30 + 30 * {level}", lambda held: 30 + 30 * held), "height": 20,
            "hidden": value("hidden", "{level} == 1", lambda held: held == 1)}
    wire = {"type": "polyline", "class": "wire", "points": [[-4, -4, 0], [value("wire", "4 * {level}", lambda held: 4 * held), -4, 1], [5, -4, 0]],
            "lead": [[x, value("lead", "20 + 40 * {level}", lambda held: 20 + 40 * held)] for x in (10, 90)]}
    stage = {"type": "shapes", "width": "100%", "height": "100%", "camera": camera,
             "children": [slab, block, roof, beam, flag, sign, wire, shade]}
    return {"lumilang": 1, "id": "scene_reading", "classes": SCENE_CLASSES,
            "root": {"type": "box", "width": "fill", "height": "fill", "children": [stage]}}


SCENE_READ = ("angle", "pitch", "scale", "at", "shift", "light", "levels", "ramps", "shadow", "solid-position", "solid-size",
              "open", "cast", "prism", "profile", "on-face", "label-on-face", "point", "wire", "lead",
              "box-position", "box-width", "hidden", "class", "text")


def scene_values(directory):
    """SCENE: each value of a scene that takes an expression follows g.uptime in a running panel, and a state key as patched."""
    clock = "floor(g.uptime / 400)"   # steps 400 ms apart: the frame at 650 ms has settled, its edges drawn whole
    for case in SCENE_READ:
        before, after = (render(directory, f"scene-{case}-{level}", scene_reading(case, level, None), {}, "colour") for level in (0, 1))
        check(before != after, f"scene {case}: the two numbers draw one frame")
        live = render(directory, f"scene-{case}-t", scene_reading(case, 0, clock), {}, "colour", ("--tick", "650"))
        check(live == after, f"scene {case}: reading g.uptime, {'never redrawn' if live == before else 'draws other than its number'}")
        patched = render(directory, f"scene-{case}-s", scene_reading(case, 0, "level"), [{"level": 0}, {"level": 1}], "colour",
                         ("--step-ms", "400", "--tick", "650"))
        check(patched == after, f"scene {case}: reading a patched key, {'never redrawn' if patched == before else 'draws other than its number'}")
    # a scene shown again frames again; one that frames still reads a patched key
    shown = scene_reading("angle", 0, clock)
    shown["root"]["children"][0]["hidden"] = fv.calc("off == 1")
    again = render(directory, "scene-shown", shown, [{"off": 1}, {"off": 0}], "colour", ("--step-ms", "400", "--tick", "1050"))
    check(again == render(directory, "scene-shown-2", scene_reading("angle", 2, None), {}, "colour"),
          "scene: hidden and shown again, reading g.uptime draws other than its number")
    both = scene_reading("angle", 0, clock)
    both["root"]["children"][0]["children"][4]["points"][2][2] = fv.calc("1 + 2 * lift")
    raised = scene_reading("angle", 1, None)
    raised["root"]["children"][0]["children"][4]["points"][2][2] = 3
    mixed = render(directory, "scene-both", both, [{"lift": 0}, {"lift": 1}], "colour", ("--step-ms", "200", "--tick", "650"))
    check(mixed == render(directory, "scene-both-f", raised, {}, "colour"), "scene: reading g.uptime and a patched key draws other than their numbers")


def scene_names(directory):
    """SCENE: a camera group's `binding` names are read as a 2D group's are, `w` and `h` the group's size, alone or in an
    expression; they follow g.uptime and a patched key."""
    def named(angle, binding):
        document = scene_reading("none", 0, None)
        stage = document["root"]["children"][0]
        stage["camera"]["angle"] = angle
        stage["children"][0]["size"][2] = fv.calc("tall") if binding else 3
        if binding:
            stage["binding"] = binding
        return document
    for read in (fv.read, lambda name: fv.calc(f"{name} + 0")):
        for level, held in ((0, 30), (1, 50)):
            want = named(held, None)
            names = {"turn": fv.calc(f"30 + 20 * {level}"), "tall": fv.calc("w / 160")}   # 480 px wide: 3
            check(render(directory, "names", named(read("turn"), names), {}, "colour") == render(directory, "names-n", want, {}, "colour"),
                  f"scene: a `binding` read as {read('turn')} at {held} degrees draws other than its numbers")
        want = render(directory, "names-n", named(50, None), {}, "colour")
        clock = named(read("turn"), {"turn": fv.calc("30 + 20 * floor(g.uptime / 400)"), "tall": fv.calc("w / 160")})
        check(render(directory, "names-t", clock, {}, "colour", ("--tick", "650")) == want, "scene: a `binding` reading g.uptime is not redrawn")
        state = named(read("turn"), {"turn": fv.calc("30 + 20 * level"), "tall": fv.calc("w / 160")})
        check(render(directory, "names-s", state, [{"level": 0}, {"level": 1}], "colour", ("--step-ms", "400", "--tick", "650")) == want,
              "scene: a `binding` reading a patched key is not redrawn")


def parameter_clock(directory):
    """PARAMS: a component's parameter holding a g.uptime expression, read by `{"param"}` or by name (a second parameter
    deriving from it too), moves a 2D group and a scene as the clock written out does (UI-58, UI-89)."""
    clock = fv.calc("30 + 20 * floor(g.uptime / 400)")

    def two(value):
        return {"type": "shapes", "width": "100%", "height": "100%", "children": [
            {"type": "box", "class": "sign", "width": "20%", "height": "20%", "at": [value, 50]},
            {"type": "line", "class": "wire", "points": [[0, 0], [value, 90]]}]}

    def scene(value):
        stage = copy.deepcopy(scene_reading("none", 0, None)["root"]["children"][0])
        stage["camera"]["angle"] = value
        return stage

    def document(host, read, given, derived=None):
        params = {"turn": 0, **({"half": derived} if derived else {})}
        return {"lumilang": 1, "id": "param_clock", "classes": SCENE_CLASSES,
                "components": {"k": {"params": params, "root": {"type": "box", "width": "fill", "height": "fill", "children": [host(read)]}}},
                "root": {"type": "k", "id": "one", "width": "fill", "height": "fill", "turn": given}}

    at = ("--tick", "650")
    for kind, host in (("2d", two), ("scene", scene)):
        want = render(directory, f"param-{kind}-n", document(host, fv.calc("turn + 0"), 50), {}, "colour", at)
        check(want is not None and want != render(directory, f"param-{kind}-0", document(host, fv.calc("turn + 0"), 30), {}, "colour", at),
              f"params {kind}: the two numbers draw one frame")
        reads = {"name": (fv.calc("turn + 0"), None), "derived": (fv.calc("half * 2"), fv.calc("turn / 2"))}
        if kind == "scene":
            reads["param"] = ({"param": "turn"}, None)   # a 2D box's `at` takes no {"param"}, with a number either
        for label, (read, derived) in reads.items():
            live = render(directory, f"param-{kind}-{label}", document(host, read, clock, derived), {}, "colour", at)
            check(live == want, f"params {kind}: a clock parameter read by {label} draws other than its number")
        default = document(host, fv.calc("turn + 0"), clock)
        default["components"]["k"]["params"]["turn"] = default["root"].pop("turn")
        outer = document(host, fv.calc("turn + 0"), fv.calc("wide + 0"))
        outer["components"]["j"] = {"params": {"wide": 0}, "root": {"type": "box", "width": "fill", "height": "fill", "children": [outer["root"]]}}
        outer["root"] = {"type": "j", "id": "two", "width": "fill", "height": "fill", "wide": clock}
        for label, held in (("default", default), ("outer", outer)):
            check(render(directory, f"param-{kind}-{label}", held, {}, "colour", at) == want, f"params {kind}: a clock parameter by {label} draws other than its number")


def shown_clock(directory):
    """SHOWN: a flat group and a scene reading g.uptime that a patch first shows, three groups after it, move as one built
    shown."""
    def group(left, **more):
        return dict({"type": "shapes", "width": "100%", "height": "20%", "children": [
            {"type": "box", "class": "sign", "width": "20%", "height": "40%", "at": [left, 50]}]}, **more)

    clock = fv.calc("30 + 20 * floor(g.uptime / 400)")
    stage = copy.deepcopy(scene_reading("none", 0, None)["root"]["children"][0])
    stage["camera"]["angle"] = clock
    at = ("--step-ms", "400", "--tick", "1450")
    for kind, first in (("2d", group(clock)), ("scene", dict(stage, width="100%", height="20%"))):
        document = {"lumilang": 1, "id": "shown_clock", "classes": SCENE_CLASSES, "root": {"type": "col", "width": "fill", "height": "fill", "children": [
            dict(first, hidden=fv.calc("off == 1")), group(60), group(65), group(70)]}}
        shown = render(directory, f"shown-{kind}", document, [{"off": 1}, {"off": 0}], "colour", at)
        built = render(directory, f"shown-{kind}-built", document, [{"off": 0}], "colour", at)
        check(shown is not None and shown == built, f"shown {kind}: a group a patch first shows does not follow g.uptime")


def worked_readings(directory):
    """VALUES: a bar's, an arc's, a slider's and a flow's value worked out of state or a parameter, in 2D and in a scene,
    draws what the key holding that number draws, built fresh and patched (UI-36, FMT-29)."""
    def line(value):
        return {"type": "line", "class": "wire", "width": "90%", "height": 40, "points": [[0, 50], [100, 50]], "motion": {"kind": "flow", "value": value}}

    def pipe(value):
        stage = copy.deepcopy(scene_reading("none", 0, None)["root"]["children"][0])
        stage["children"] = [{"type": "polyline", "class": "wire", "points": [[-6, 0, 0], [6, 0, 0]], "motion": {"kind": "flow", "value": value}}]
        return stage

    def gauge(kind, value):
        return {"type": kind, "width": 200, "height": 120 if kind == "arc" else 20, "value": value}

    hosts = {"bar": lambda value: gauge("bar", value), "arc": lambda value: gauge("arc", value), "slider": lambda value: gauge("slider", value),
             "flow": line, "pipe": pipe}

    def document(host, value, parameter=None):
        screen = {"type": "col", "width": "fill", "height": "fill", "children": [host(value)]}
        out = {"lumilang": 1, "id": "worked", "classes": SCENE_CLASSES, "root": screen}
        if parameter is not None:
            out["components"] = {"k": {"params": {"level": 0}, "root": screen}}
            out["root"] = {"type": "k", "id": "one", "width": "fill", "height": "fill", "level": parameter}
        return out

    forms = {"string": (fv.calc("abs(power)"), fv.read("held"), 1),
             "object": ({"expr": "abs(power) * 20", "min": 0, "max": 2000}, {"$": "held", "min": 0, "max": 2000}, 20),
             "param": (fv.calc("level * 1"), fv.read("held"), 1)}
    at = ("--step-ms", "400", "--tick", "650")
    for kind, host in hosts.items():
        for form, (worked, keyed_read, scale) in forms.items():
            if kind == "pipe" and form == "param":
                continue
            read = document(host, worked, fv.calc("abs(/power)") if form == "param" else None)
            key = document(host, keyed_read)
            states = [{"power": -power, "held": power * scale} for power in (0, 80)]
            for label, sequence in (("fresh", states[1:]), ("patched", states), ("back", [states[1], states[0]])):
                got = render(directory, f"worked-{kind}-{form}-{label}", read, sequence, "colour", at)
                want = render(directory, f"worked-{kind}-{form}-{label}-key", key, sequence, "colour", at)
                check(got is not None and got == want, f"values {kind}: {form} {label} draws other than its key")
            still = [render(directory, f"worked-{kind}-{form}-{power}", key, [state], "colour", at) for power, state in enumerate(states)]
            check(still[0] != still[1], f"values {kind}: {form}: the two numbers draw one frame")


def copy_index(directory):
    """COPIES: a gauge's runs read its param `v` (a run's hidden, a label run's text, a derived `st` in points); copies of a
    repeat of three instances passing `8 + i * 3` draw what instances passing 8, 11 and 14 draw (UI-58)."""
    def ray(x, y, **extra):
        return dict({"type": "line", "style": {"stroke-color": "fg", "stroke-width": 2}, "points": [[50, 50], [fv.calc(x), fv.calc(y)]]}, **extra)
    gauge = {"params": {"v": 0, "st": fv.calc("360 / (v - 1)")}, "root": {"type": "shapes", "width": 80, "height": 80, "children": [
        {"type": "repeat", "count": 5, "as": "k", "children": [ray("50 + 40 * cos(k * st)", "50 + 40 * sin(k * st)")]},
        {"type": "repeat", "count": 20, "as": "k", "children": [ray("50 + 30 * cos(k * 18)", "50 + 30 * sin(k * 18)", hidden=fv.calc("k >= v - 1"))]},
        {"type": "repeat", "count": 3, "children": [{"type": "label", "text": fv.calc("i * v"), "at": [50, fv.calc("20 + i * 30")]}]}]}}

    def gauges(values):
        kids = ([{"type": "repeat", "count": 3, "children": [{"type": "gauge", "id": "g", "v": fv.calc("8 + i * 3")}]}] if values is None
                else [{"type": "gauge", "id": f"g_{n}", "v": v} for n, v in enumerate(values)])
        return {"lumilang": 1, "id": "copies", "classes": CLASSES, "components": {"gauge": gauge}, "root": {"type": "row", "children": kids}}
    copies = render(directory, "copies", gauges(None), {}, "colour")
    check(copies is not None and copies == render(directory, "copies-written", gauges([8, 11, 14]), {}, "colour"),
          "copies of a repeat of instances drew other than the instances written with each copy's `v`")
    check(copies != render(directory, "copies-first", gauges([8, 8, 8]), {}, "colour"), "three gauges of different `v` drew alike")


def group_names(directory):
    """NAMES: inside a component, a group's binding `level` is read by what is built in the group's own scope, and by nothing built outside it."""
    cell = {"type": "box", "width": 20, "height": 20, "at": [50, 50]}
    group = {"type": "shapes", "width": 40, "height": 40, "binding": {"level": fv.calc("0")}}
    gauge = {"params": {"off": False}, "root": dict(group, children=[dict(cell, **{"class": "lit", "hidden": {"param": "off"}})])}

    def nested(argument):
        """The gauge in a pane: `argument` is read in the pane's scope, while the gauge's group is being built."""
        return {"lumilang": 1, "id": "named", "classes": KEY_CLASSES, "components": {"gauge": gauge, "pane": {"root": {"type": "col", "children": [
                    {"type": "gauge", "id": "g", "off": argument}]}}},
                "root": {"type": "pane", "id": "p"}}

    state = {"p.level": 9, "level": 0}
    shown = render(directory, "named-shown", nested(fv.read("level", eq=0)), state, "colour")
    check(shown is not None and shown == render(directory, "named-visible", nested(False), state, "colour"),
          "a flag read in the pane's scope took the gauge group's binding `level` (0), not the pane's key (9)")
    check(shown != render(directory, "named-hidden", nested(True), state, "colour"), "a shown gauge and a hidden one drew the same frame")
    pane = {"type": "pane", "id": "p"}
    after = {"lumilang": 1, "id": "after", "classes": KEY_CLASSES, "components": {"pane": {"root": {"type": "col", "children": [
                dict(group, children=[dict(cell, **{"class": "lit"})]), {"type": "label", "id": "after", "text": fv.read("level")}]}}},
             "root": pane}
    dump = directory / "after.tree.json"
    render(directory, "after", after, state, "colour", ("--dump", str(dump)))
    texts = [node["text"] for node in json.loads(dump.read_text())["nodes"] if node["name"] == "p.after"]
    check(texts == ["9"], f"a label built after a group read the group's binding `level` and not the pane's key: {texts}")


def paths(tmp):
    """PATH: a vector `path` fills where its polygon twin fills, holes by winding or even-odd, a straight cubic as its chord,
    each instance of a repeat as written out, and a malformed `d` draws nothing and says why (UI-59)."""
    def group(kids):
        return {"lumilang": 1, "id": "path", "classes": CLASSES, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
            {"type": "shapes", "width": 120, "height": 120, "at": [50, 50], "children": kids}]}}

    def shape(kind, outline, **extra):
        return {"type": kind, "class": "petal", "width": "80%", "height": "60%", "at": [45, 55], **outline, **extra}

    def largest_difference(drawn_name, twin_name):
        """The largest channel difference between two renders' pixels."""
        from displaysim import read_png
        rows = [read_png(tmp / f"{name}-colour.png")[2] for name in (drawn_name, twin_name)]
        return max(abs(drawn - twin) for drawn_row, twin_row in zip(*rows) for drawn, twin in zip(drawn_row, twin_row))

    # The triangle's corners land on whole pixels of the 96 x 72 box, where a polygon puts its own.
    square, triangle = [[0, 0], [100, 0], [100, 100], [0, 100]], [[50, 0], [100, 75], [25, 100]]
    path_text = lambda points: "M" + " L".join(f"{x} {y}" for x, y in points) + "Z"
    pairs = [("square", square, {}), ("triangle", triangle, {}), ("triangle in a view", [[x / 4, y / 4] for x, y in triangle], {"view": [0, 0, 25, 25]})]
    for name, points, extra in pairs:
        drawn = render(tmp, f"path-{name}", group([shape("path", {"d": path_text(points)}, **extra)]), {}, "colour")
        twin = render(tmp, f"polygon-{name}", group([shape("polygon", {"points": triangle if "view" in extra else points})]), {}, "colour")
        # one 1/256 px step of a slanted edge may round a pixel's 565 level by one: 8 in a byte
        check(drawn is not None and twin is not None and largest_difference(f"path-{name}", f"polygon-{name}") <= 8,
              f"a path drew other than its polygon twin: {name}")
    ring = "M10 10 L90 10 L90 90 L10 90 Z M30 30 L30 70 L70 70 L70 30 Z"   # the hole runs the other way
    same = "M10 10 L90 10 L90 90 L10 90 Z M30 30 L70 30 L70 70 L30 70 Z"   # the hole runs the same way
    full = render(tmp, "path-full", group([shape("path", {"d": "M10 10 L90 10 L90 90 L10 90 Z"})]), {}, "colour")
    holed = render(tmp, "path-ring", group([shape("path", {"d": ring})]), {}, "colour")
    check(holed is not None and holed != full, "a contour wound the other way cut no hole")
    check(render(tmp, "path-same", group([shape("path", {"d": same, "fill-rule": "non-zero"})]), {}, "colour") == full,
          "non-zero: a contour wound the same way cut a hole")
    check(render(tmp, "path-even-odd", group([shape("path", {"d": same, "fill-rule": "even-odd"})]), {}, "colour") == holed,
          "even-odd: a contour inside another drew other than the hole")
    after_z = "M10 10 L90 10 L90 90 L10 90 Z L50 20 L50 80"   # drawn on from the start a Z left, closed back to it
    check(render(tmp, "path-after-z", group([shape("path", {"d": after_z, "fill-rule": "even-odd"})]), {}, "colour")
          == render(tmp, "path-after-z-written", group([shape("path", {"d": "M10 10 L90 10 L90 90 L10 90 Z M10 10 L50 20 L50 80 Z", "fill-rule": "even-odd"})]), {}, "colour"),
          "a contour drawn after a Z did not close back to its start")
    chord = render(tmp, "path-chord", group([shape("path", {"d": "M0 0 C25 0 75 0 100 0 L100 100 L0 100 Z"})]), {}, "colour")
    check(chord is not None and chord == render(tmp, "path-lines", group([shape("path", {"d": path_text(square)})]), {}, "colour"),
          "a cubic whose controls lie on its chord drew other than the chord")
    star = {"type": "path", "class": "petal", "width": "30%", "height": "30%", "d": "M50 0 C60 40 60 40 100 50 C60 60 60 60 50 100 C40 60 40 60 0 50 C40 40 40 40 50 0 Z"}
    repeated = render(tmp, "path-repeat", group([{"type": "repeat", "count": 3, "children": [{**star, "at": {"x": fv.calc("20 + i * 30"), "y": 50}}]}]), {}, "colour")
    check(repeated is not None and repeated == render(tmp, "path-written", group([{**star, "at": [20 + instance * 30, 50]} for instance in range(3)]), {}, "colour"),
          "a repeat of paths drew other than its instances written out")
    empty = render(tmp, "path-none", group([]), {}, "colour")
    for bad in ("M10 10 Q50 50 90 10 Z", "L10 10 L20 20", "M10 10 L20", "M1e2 0 L0 0 L0 1 Z", "M900 0 L0 0 L0 1 Z"):
        src, png = tmp / "path-bad.lumi.json", tmp / "path-bad.png"
        src.write_text(json.dumps(group([shape("path", {"d": bad})])))
        run = subprocess.run([str(BIN), "--doc", str(src), "--size", "480x320", "--dpi", "150", "--display", "colour", "--out", str(png)],
                             capture_output=True, text=True, check=True)   # a refused d still draws the rest: the run succeeds
        check(png.exists() and hashlib.sha256(png.read_bytes()).hexdigest() == empty, f"a malformed d drew something: {bad}")
        check("a path's d holds" in run.stderr + run.stdout, f"a malformed d was not logged: {bad}")


def turned_paths(directory):
    """TURNED: a path's `rotate` at 0, 45, 90 and 200 draws what the same outline written pre-turned draws, curves, a hole by
    even-odd and all; an eased turn halfway draws the fixed half turn and settles on what a fresh build of the end draws, in
    the board's 40-line bands, so no pixel of a frame between is left; a turn of an outline that leaves its box covers it
    there too, and one turned out past its box is not cut at the box; a repeat's `{i * 30}` turns draw as written out (UI-206)."""
    import math
    from displaysim import read_png
    needle = [("M", [(50, 20)]), ("C", [(58, 20), (60, 40), (60, 50)]), ("C", [(60, 62), (56, 75), (50, 80)]),
              ("C", [(44, 75), (40, 62), (40, 50)]), ("C", [(40, 40), (42, 20), (50, 20)]), ("Z", []),
              ("M", [(50, 45)]), ("L", [(53, 50)]), ("L", [(50, 55)]), ("L", [(47, 50)]), ("Z", [])]

    def outline(degrees, commands=needle):
        """`commands` turned clockwise by `degrees` about the view's centre, as `d`."""
        cos, sin = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
        turn = lambda x, y: (50 + (x - 50) * cos - (y - 50) * sin, 50 + (x - 50) * sin + (y - 50) * cos)
        return " ".join(letter + " ".join("%.4f %.4f" % turn(x, y) for x, y in points) for letter, points in commands)

    def group(kids):
        return {"lumilang": 1, "id": "turned", "classes": CLASSES, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
            {"type": "shapes", "width": 160, "height": 160, "at": [50, 50], "children": kids}]}}

    def path(outline_text, **extra):
        return {"type": "path", "class": "petal", "width": 96, "height": 96, "at": [50, 50], "d": outline_text, "fill-rule": "even-odd", **extra}

    def pixels(name):
        return read_png(directory / f"{name}-colour.png")[2]

    def differences(drawn_name, twin_name):
        """The largest channel difference between two renders, and how many channels differ by more than 8."""
        pairs = [(drawn, twin) for drawn_row, twin_row in zip(pixels(drawn_name), pixels(twin_name)) for drawn, twin in zip(drawn_row, twin_row)]
        return max(abs(drawn - twin) for drawn, twin in pairs), sum(abs(drawn - twin) > 8 for drawn, twin in pairs)

    flat = render(directory, "turned-flat", group([path(outline(0))]), {}, "colour")
    for degrees in (0, 45, 90, 200):
        turned = render(directory, f"turned-{degrees}", group([path(outline(0), rotate=degrees)]), {}, "colour")
        written = render(directory, f"turned-written-{degrees}", group([path(outline(degrees))]), {}, "colour")
        largest, past = differences(f"turned-{degrees}", f"turned-written-{degrees}")
        # a turned point rounds to 1/256 px, a written one to 1/8192 of the view: an edge pixel's coverage may differ a little
        check(turned is not None and written is not None and past <= 12,
              f"a path turned {degrees} degrees drew other than its outline written turned: {past} channels past 8, largest {largest}")
        check(degrees == 0 or turned != flat, f"a path turned {degrees} degrees drew the unturned path")
    eased = group([path(outline(0), rotate={"$": "spin", "ease": {"timing-function": "linear", "duration": 400}})])
    steps = [{"spin": 0}, {"spin": 90}]
    bands = ("--partial", "--step-ms", "400")
    render(directory, "turned-eased", eased, steps, "colour", (*bands, "--tick", "600"))
    render(directory, "turned-fixed-45", group([path(outline(0), rotate=45)]), {}, "colour", ("--partial",))
    largest, past = differences("turned-eased", "turned-fixed-45")
    check(past == 0, f"an eased turn halfway drew other than the fixed 45 degree turn: {past} channels past 8, largest {largest}")
    settled = render(directory, "turned-settled", eased, steps, "colour", (*bands, "--tick", "1200"))
    check(settled is not None and settled == render(directory, "turned-fixed-90", group([path(outline(0), rotate=90)]), {}, "colour", ("--partial",)),
          "an eased turn settled on other than a fresh build of its end: a frame between left pixels")
    wide = [("M", [(-40, 45)]), ("L", [(140, 45)]), ("L", [(140, 55)]), ("L", [(-40, 55)]), ("Z", [])]   # leaves its box both sides
    reach = group([path(outline(0, wide), rotate={"$": "spin", "ease": {"timing-function": "linear", "duration": 400}})])
    swept = render(directory, "turned-wide", reach, [{"spin": 0}, {"spin": 45}], "colour", (*bands, "--tick", "1200"))
    fresh = render(directory, "turned-wide-45", group([path(outline(0, wide), rotate=45)]), {}, "colour", ("--partial",))
    check(swept is not None and swept == fresh, "a turned outline that leaves its box left pixels while it turned")
    # a dot in the box's corner turns out past the box, within the turned box's bounds: the twin is written turned in a box
    # twice the size whose view keeps the scale and the centre, so its clip cuts none of it
    corner = [("M", [(90, 2)]), ("L", [(98, 2)]), ("L", [(98, 10)]), ("L", [(90, 10)]), ("Z", [])]
    render(directory, "turned-corner", group([path(outline(0, corner), rotate=45)]), {}, "colour")
    render(directory, "turned-corner-written", group([path(outline(45, corner), width=192, height=192, view=[-50, -50, 200, 200])]), {}, "colour")
    largest, past = differences("turned-corner", "turned-corner-written")
    check(past <= 4, f"a turned path was cut short of its turned box: {past} channels past 8, largest {largest}")
    unturned = render(directory, "turned-wide-0", group([path(outline(0, wide))]), {}, "colour")
    check(fresh != unturned, "an outline that leaves its box drew the same turned and unturned")
    instances = [{**path(outline(0)), "width": 40, "height": 40, "at": {"x": 20 + 30 * index, "y": 50}} for index in range(3)]
    repeated = render(directory, "turned-repeat", group([{"type": "repeat", "count": 3, "children": [
        {**instances[0], "at": {"x": fv.calc("20 + i * 30"), "y": 50}, "rotate": fv.calc("i * 30")}]}]), {}, "colour")
    written = render(directory, "turned-repeat-written", group([{**instance, "rotate": 30 * index} for index, instance in enumerate(instances)]), {}, "colour")
    check(repeated is not None and repeated == written, "a repeat of turned paths drew other than its instances written out")


def check(ok, msg):
    if not ok:
        FAILS.append(msg)
        print(f"FAIL  {msg}")


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--keep", metavar="DIR", help="leave the PNGs in DIR")
    args = ap.parse_args()
    if not BIN.exists():
        print(f"test_shapes: {BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(args.keep or tempfile.mkdtemp())
    tmp.mkdir(parents=True, exist_ok=True)
    for display in ("colour", "mono"):
        a = render(tmp, "group", doc(True), {"lvl": 9, "spin": 10, "word": "Hallo"}, display)
        b = render(tmp, "widgets", doc(False), {"lvl": 9, "spin": 10, "word": "Hallo"}, display)
        c = render(tmp, "group-relit", doc(True), {"lvl": 4, "spin": 10, "word": "Hallo"}, display)
        check(a is not None and a == b, f"{display}: a group draws other than its widget twin")
        check(a is not None and a != c, f"{display}: relighting the group's cells changed nothing")
    at = ("--tick", "650")
    ticked = render(tmp, "tick", meter(fv.calc("floor(tick / 100) % 14")), {}, "colour", at)
    check(ticked is not None and ticked == render(tmp, "tick-6", meter(fv.calc("6")), {}, "colour", at),
          "a level read from tick draws other than level 6 at 650 ms")
    uptime = render(tmp, "uptime", meter(fv.calc("floor(g.uptime / 100) % 14")), {}, "colour", at)
    check(uptime is not None and uptime == ticked, "a level read from g.uptime draws other than one read from tick")
    eased = meter({"$": "lvl", "ease": {"timing-function": "linear", "duration": 400}})
    steps = [{"lvl": 0}, {"lvl": 14}]
    mid = render(tmp, "eased", eased, steps, "colour", ("--step-ms", "400", "--tick", "600"))
    check(mid is not None and mid == render(tmp, "eased-7", meter(fv.calc("7")), {}, "colour", ("--tick", "600")),
          "an eased level halfway through its sweep draws other than level 7")
    end = render(tmp, "eased-end", eased, steps, "colour", ("--step-ms", "400", "--tick", "1200"))
    check(end is not None and end != mid, "an eased level drew the same frame mid-sweep and settled")
    def dial(read):
        """A group whose pointer, box and flag read its `binding` through `read(name)`: a `$` or an `expr`."""
        pointer = {"points": [[50, 50], [50, 5]], "rotate": read("turn"), "type": "line", "class": "rim"}
        slider = {"at": {"x": read("x"), "y": 70}, "type": "box", "class": "card", "width": "20%", "height": "20%"}
        flag = {"hidden": fv.read("turn", gt=10), "at": [20, 20], "type": "box", "class": "faint"}
        names = {"turn": fv.calc("spin * 3"), "x": fv.calc("spin + 20")}
        group = {"binding": names, "children": [pointer, slider, flag], "type": "shapes", "width": "30mm", "height": "30mm"}
        return dict(lumilang=1, id="dial", classes=CLASSES, root={"type": "col", "children": [group]})

    by_expr = render(tmp, "dial-expr", dial(lambda n: fv.calc(n)), {"spin": 10}, "colour")
    check(by_expr != render(tmp, "dial-0", dial(lambda n: fv.calc("0")), {"spin": 10}, "colour"),
          "reading a group binding draws what reading 0 draws")
    check(by_expr == render(tmp, "dial-dollar", dial(lambda n: fv.read(n)), {"spin": 10}, "colour"),
          "a group binding read by `$` draws other than read by `expr` (#1011)")
    # CAP-1: a group sized to its children draws every one, the 100th included; past the ceiling it draws none and says so.
    for n, drawn in ((100, 100), (1024, 1024), (1025, 0)):
        lit = cells(tmp, n)
        check(lit == drawn, f"a group of {n} polygons drew {lit}, expected {drawn}")
    keyed(tmp, random.Random(1608))
    nested_grid(tmp)
    in_repeat(tmp)
    as_repeat(tmp)
    as_points(tmp)
    hugged(tmp)
    group_names(tmp)
    copy_index(tmp)
    scene_patched(tmp, random.Random(104))
    scene_press(tmp)
    scene_ramps(tmp)
    scene_values(tmp)
    scene_names(tmp)
    parameter_clock(tmp)
    shown_clock(tmp)
    worked_readings(tmp)
    paths(tmp)
    turned_paths(tmp)
    print(f"test_shapes: {len(FAILS)} failure(s)" if FAILS else "test_shapes: ok")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
