#!/usr/bin/env python3
# @req UI-100
"""A knob through real LVGL: what a turn and a press change and report, beside what a finger reports on the same control.

    python3 lumilang/test_focus_knob.py

SPEC section 12, "Keys": a turn changes the control focus was handed to, by its `step`, and reports it once the knob
rests 0.6 s; a press lets go of it, and turning then walks the stops. Needs `python3 lumilang/render_harness/build.py`;
LUMILANG_RENDER_HARNESS names another binary.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import read  # noqa: E402

HERE = Path(__file__).absolute().parent
BIN = Path(os.environ.get("LUMILANG_RENDER_HARNESS", HERE / "render_harness" / "build" / "render_harness"))
ANGLE = {"angle": {"set": "sp", "min": 16, "max": 30, "step": 0.5, "gesture": "circle", "min-angle": 135, "max-angle": 45}}
RING = {"type": "box", "id": "ring", "width": "30mm", "height": "30mm", "drag": ANGLE, "on": {"drag-end": "sp.set"},
        "children": [{"type": "arc", "width": "fill", "height": "fill", "value": {"$": "sp", "min": 16, "max": 30}}]}
BOUND = {"type": "slider", "id": "bound", "width": "30mm", "bind": {"$": "sp", "min": 16, "max": 30, "step": 0.5}}
VALUE = {"type": "slider", "id": "value", "width": "30mm", "value": {"$": "sp", "min": 0, "max": 100}, "on": {"change": "sp.set"}}
LABEL = {"type": "label", "id": "says", "text": {"$": "sp", "min": 16, "max": 30, "step": 0.5}}
PAIR = {"type": "box", "id": "pair", "width": "20mm", "height": "20mm", "drag": {"x": {"set": "a"}, "y": {"set": "b"}}}


def button(name):
    return {"type": "button", "id": name, "text": name, "on": {"tap": f"{name}.tap"}}


def run(folder, children, start, *options, tick=3000, layers=None):
    """What the document reported, and the nodes by id at the end; `start`: `sp`, or the whole state, or its steps (`state` in --key)."""
    doc, state, dump = (Path(folder) / name for name in ("doc.json", "state.json", "dump.json"))
    doc.write_text(json.dumps({"lumilang": 1, "id": "knob", "root": {"type": "col", "width": "fill", "height": "fill", "children": children},
                               **({"layers": layers} if layers else {})}))
    state.write_text(json.dumps(start if isinstance(start, (dict, list)) else {"sp": start}))
    done = subprocess.run([str(BIN), "--size", "360x360", "--doc", str(doc), "--state", str(state), *options, "--events", "--tick", str(tick),
                           "--out", str(Path(folder) / "frame.png"), "--dump", str(dump)], capture_output=True, text=True, check=True)
    nodes = {node["name"]: node for node in json.loads(dump.read_text())["nodes"] if node["name"]}
    return re.findall(r"@@EVENT (.+)", done.stderr), nodes


def main():
    if not BIN.exists():
        sys.exit(f"{BIN} is not built: python3 lumilang/render_harness/build.py")
    fails = []

    def check(name, got, want):
        print(f"ok    {name}" if got == want else f"FAIL  {name}: got {got}, want {want}")
        if got != want:
            fails.append(name)

    with tempfile.TemporaryDirectory() as folder:
        def events(children, start, *options, **more):
            return run(folder, children, start, *options, **more)[0]

        def says(children, start, *options, **more):
            return run(folder, [*children, LABEL], start, *options, **more)[1]["says"].get("text")

        sent = events([RING], 21, "--key", "turn+3@100")
        check("three clicks are three of the document's steps, one report", sent, ["value sp.set sp 22.5"])
        check("a finger on the same ring reports a value in the same words", [line.rsplit(" ", 1)[0] for line in
              events([RING], 21, "--down", "60:160@100", "--move", "90:25@200,170:60@300", "--up", "170:60@400")], ["value sp.set sp"])
        check("clicks before the rest are one report", events([RING], 21, "--key", "turn+1@100,turn+1@300,turn-3@500"), ["value sp.set sp 20.5"])
        check("a rest between them, two", events([RING], 21, "--key", "turn+1@100,turn+1@1000"), ["value sp.set sp 21.5", "value sp.set sp 22"])
        check("nothing is sent before the rest", events([RING], 21, "--key", "turn+1@100", tick=600), [])
        check("but the glass shows it", says([RING], 21, "--key", "turn+1@100", tick=300), "21.5")
        check("the top is reached and held", events([RING], 29, "--key", "turn+9@100"), ["value sp.set sp 30"])
        check("turned there and back sends nothing", events([RING], 21, "--key", "turn+1@100,turn-1@200"), [])
        check("a bound slider shows each click and reports nothing, as under a finger", events([BOUND], 21, "--key", "turn+2@100"), [])
        check("its label follows", says([BOUND], 21, "--key", "turn+2@100", tick=300), "22.0")
        check("a slider with a value reports at the rest", events([VALUE], 50, "--key", "turn+1@100"), ["value sp.set value 55"])
        check("a second button does not take the turn", events([RING, button("more")], 21, "--key", "turn+1@100"), ["value sp.set sp 21.5"])
        check("a press lets go, a turn goes to the button, a press taps it",
              events([RING, button("more")], 21, "--key", "turn+1@100,act@200,turn+1@900,act@1000"), ["value sp.set sp 21.5", "verb more.tap more"])
        check("back on the ring a press takes it again",
              events([RING, button("more")], 21, "--key", "act@100,turn+1@200,turn+1@300,act@400,turn+2@500"), ["value sp.set sp 22"])
        check("one ring alone is let go by no press", events([RING], 21, "--key", "act@100,turn+1@200"), ["value sp.set sp 21.5"])
        check("a slider walked to waits for its press", events([button("one"), VALUE], 50, "--key", "turn+1@100,turn+1@200"), [])
        check("with a button first a turn walks", events([button("one"), button("two")], 21, "--key", "turn+1@100,act@200"), ["verb two.tap two"])
        check("holding goes back at once, the turned value sent", events([RING, button("more")], 21, "--key", "turn+1@100,back@200"),
              ["value sp.set sp 21.5", "app back"])
        check("a finger ends the turn, its value sent first", events([RING, button("more")], 21, "--key", "turn+1@100", "--tap", "more@200"),
              ["value sp.set sp 21.5", "verb more.tap more"])
        check("a two-part drag is no stop", events([PAIR, button("one")], 21, "--key", "act@100"), ["verb one.tap one"])
        edit_ring = run(folder, [VALUE], 21, "--key", "turn+1@100")[1]["value"]["ring"]
        radius = {"radius": {"set": "a", "min": 0, "max": 9}}
        for what, drag in (("two parts", PAIR["drag"]), ("a radius", radius), ("a release that puts it back", {**ANGLE, "release": "restore"})):
            tapped = {**PAIR, "drag": drag, "on": {"tap": "pair.tap"}}
            got, nodes = run(folder, [tapped], 21, "--key", "turn+1@100,act@200")
            check(f"a drag of {what} with a tap is tapped by a press and wears no edit ring", (got, nodes["pair"].get("ring", 0) < edit_ring), (["verb pair.tap pair"], True))
        sheet = [{"id": "sheet", "anchor": "center", "hidden": read("open", eq=0), "root": {"type": "col", "children": [button("in")]}}]
        opens = [{"sp": 21, "open": 0}, {"sp": 21, "open": 1}]
        check("a sheet that opens after the rest takes the turn and the first press",
              events([RING], opens, "--key", "turn+1@100,state@1000,turn+1@1200,act@1300", layers=sheet), ["value sp.set sp 21.5", "verb in.tap in"])
        check("before the rest too, the turned value sent",
              events([RING], opens, "--key", "turn+1@100,state@300,turn+1@400,act@500", layers=sheet), ["value sp.set sp 21.5", "verb in.tap in"])
        gate = {**VALUE, "hidden": read("gone", eq=1)}
        check("a control the state hides is turned no more",
              events([gate, button("more")], [{"sp": 50, "gone": 0}, {"sp": 50, "gone": 1}], "--key", "turn+1@100,state@1000,turn+3@1200"), ["value sp.set value 55"])
        moved = [{"sp": 50}, {"sp": 80}]
        check("what the host sets after the rest is not reported as the person's",
              events([VALUE, button("more")], moved, "--key", "turn+1@100,state@1000", "--tap", "more@1500"), ["value sp.set value 55", "verb more.tap more"])
        check("nor in an edit a press entered",
              events([button("one"), VALUE], moved, "--key", "turn+1@100,act@200,turn+1@300,state@1500,act@2500"), ["value sp.set value 55"])
        check("nor does the glass going dark put the older one back",
              events([VALUE], moved, "--key", "turn+1@100,state@1000,turn+1@1500", "--focus", "off@1200"), ["value sp.set value 55", "value sp.set value 85"])
        check("a state that comes before the rest leaves the turned value, which is sent",
              events([VALUE], [{"sp": 50, "x": 0}, {"sp": 50, "x": 1}], "--key", "turn+1@100,state@300"), ["value sp.set value 55"])
        check("turned there and back while the host moved it, it is sent: the glass and the host agree",
              events([VALUE], moved, "--key", "turn+1@100,state@300,turn-1@400"), ["value sp.set value 50"])
        check("a ring alike", events([RING], [{"sp": 21}, {"sp": 28}], "--key", "turn+1@100,state@300,turn-1@400"), ["value sp.set sp 21"])
        check("another key's state is no such move",
              [events([child], [{"sp": 21, "x": 0}, {"sp": 21, "x": 1}], "--key", "turn+1@100,state@300,turn-1@400") for child in (VALUE, RING)], [[], []])
        check("the next click goes on from the host's value",
              events([VALUE], moved, "--key", "turn+1@100,state@1000,turn+1@1500"), ["value sp.set value 55", "value sp.set value 85"])
        check("a slider turned just before the screen is built again is reported",
              events([VALUE], 50, "--key", "turn+1@100", "--rebuild-at", "200@300"), ["value sp.set value 55"])

        def page(child):   # a page is read when it shows and its records go when it hides (UI-15)
            return {"type": "box", "id": "page", "width": "35mm", "height": "35mm", "hidden": read("page", eq=0), "children": [child]}

        pages = [{"a": 28, "sp": 21, "page": 0}, {"a": 28, "sp": 21, "page": 1}, {"a": 28, "sp": 21, "page": 0}]
        check("and before its records go",
              events([page({**VALUE, "value": {"$": "a", "min": 0, "max": 100}})], pages, "--key", "state@100,act@200,turn+1@300,state@400"), ["value sp.set value 33"])
        first = {**RING, "id": "first", "drag": {"angle": {**ANGLE["angle"], "set": "a"}}, "on": {"drag-end": "a.set"}}
        check("a ring whose records go leaves the next one its own value",
              events([page(first), RING], pages, "--key", "state@100,act@150,turn+1@200,act@250,turn+1@300,state@350,act@500,act@550,turn+1@600"),
              ["value a.set a 28.5", "value sp.set sp 21.5"])
        again = [*opens, *opens]
        check("a sheet shown again, patched and not built, takes them too",
              events([RING], again, "--key", "state@100,state@200,turn+1@1000,state@1200,turn+1@1900,act@2000", layers=sheet), ["value sp.set sp 21.5", "verb in.tap in"])
        flung = {**RING, "drag": {"x": {"set": "sp", "min": 0, "max": 100, "step": 1}, "release": "fling"}}
        after = events([flung], 20, "--down", "20:60@100", "--move", "40:60@120,60:60@140", "--up", "60:60@150", "--key", "turn+1@170")
        check("a turn while a fling runs stops it where it is, one step on", (len(after), round(float(after[-1].split()[-1]) - float(after[0].split()[-1]), 3) if len(after) > 1 else None), (2, 1.0))
        check("keys alone: a ring is no stop", events([RING, button("one")], 21, "--key", "act@100"), ["verb one.tap one"])
        check("keys alone: an edit stays open under a finger, and says nothing of it",
              events([VALUE, button("more")], 50, "--key", "act@100,next@200", "--tap", "more@1500"), ["verb more.tap more"])
        check("keys alone: act, next, act is a twentieth, one report", events([VALUE], 50, "--key", "act@100,next@200,act@2000"), ["value sp.set value 55"])
    print(f"{len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
