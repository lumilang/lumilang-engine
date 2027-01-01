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


def run(folder, children, start, *options, tick=3000):
    """What the document reported, and the nodes by id at the end."""
    doc, state, dump = (Path(folder) / name for name in ("doc.json", "state.json", "dump.json"))
    doc.write_text(json.dumps({"lumilang": 1, "id": "knob", "root": {"type": "col", "width": "fill", "height": "fill", "children": children}}))
    state.write_text(json.dumps({"sp": start}))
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
        check("keys: act, next, act on a ring is its step", events([RING], 21, "--key", "act@100,next@200,act@300"), ["value sp.set sp 21.5"])
        check("keys: back puts the ring's value back", says([RING], 21, "--key", "act@100,next@200,back@300"), "21.0")
        check("keys: and reports nothing", events([RING], 21, "--key", "act@100,next@200,back@300"), [])
    print(f"{len(fails)} failed")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
