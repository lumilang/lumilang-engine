#!/usr/bin/env python3
# @req UI-27 @req UI-57
"""The patch protocol and a tap's state write, through the host render: a stepped state is the picture a fresh build of its last reading draws.

    python3 lumilang/test_patch_steps.py

Each `--state` step reaches the document as a server patch (`--step-ms` apart); a tap's `set` is the finger's own write.
A bound text, size, gate and string follow them, a key the document never reads moves nothing, and a step that names
one key leaves the others. What a defect would break is the picture hash (patched against built from scratch), a node's
text and hidden flag in the dump, and the verbs a tap emitted. Needs `python3 lumilang/render_harness/build.py`.
"""
import sys
from pathlib import Path

import hostscenario

sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc  # noqa: E402

STEPS = ("--step-ms", 100, "--tick", 800)
DOCUMENT = {"lumilang": 1, "id": "patch_steps", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2mm", "children": [
    {"type": "label", "id": "reading", "text": "{n}"},
    {"type": "label", "id": "who", "text": "{name}"},
    {"type": "label", "id": "other", "text": "{extra}"},
    {"type": "box", "id": "meter", "height": "4mm", "width": "{n * 1%}", "style": {"background-color": "accent"}},
    {"type": "label", "id": "high", "text": "high", "hidden": "{n < 50}"},
    {"type": "button", "id": "bump", "text": "+25", "on": {"tap": {"set": {"n": calc("n + 25")}, "emit": "bumped"}}}]}}


def main():
    scenarios = hostscenario.Scenarios()
    check = scenarios.check

    def built(state, *args):
        return hostscenario.render(DOCUMENT, state=state, args=("--tick", 800, *args))

    def stepped(steps):
        return hostscenario.render(DOCUMENT, state=steps, args=STEPS)

    reading = {"n": 10, "name": "Ada", "extra": "x"}
    last = stepped([reading, {**reading, "n": 60}, {**reading, "n": 95, "name": "Bob"}])
    fresh = built({**reading, "n": 95, "name": "Bob"})
    check("three patches draw what a build of the last reading draws", last.digest, fresh.digest)
    check("and none of them built the tree again", last.builds, 1)
    check("a patched number is the bound text", last.node("reading")["text"], "95")
    check("a patched string is replaced whole", (last.node("who")["text"], last.node("other")["text"]), ("Bob", "x"))
    check("a bound width follows the patch", last.node("meter")["w"], built({"n": 95}).node("meter")["w"])

    low = stepped([{"n": 60}, {"n": 10}])
    check("a gate a patch closes hides its subtree again", (low.node("high")["hidden"], stepped([{"n": 10}, {"n": 60}]).node("high")["hidden"]), (True, False))
    check("and the picture is the one built shut", low.digest, built({"n": 10}).digest)

    unread = stepped([{"n": 10}, {"n": 10, "unread": 5}])
    check("a key the document never reads moves no pixel", unread.digest, built({"n": 10}).digest)
    check("and builds nothing again", unread.builds, 1)
    dropped = stepped([{"n": 10, "name": "Ada"}, {"n": 10}])
    check("a reading that drops a key it read patches to the picture built without it", (dropped.builds, dropped.digest), (1, built({"n": 10}).digest))

    tapped = hostscenario.render(DOCUMENT, state={"n": 0}, args=("--tap", "bump@100", "--tap", "bump@300", "--tick", 800))
    check("each tap writes the state it read and reports it", tapped.events, [("bumped", 25.0), ("bumped", 50.0)])
    check("the written state is the picture a build of it draws", tapped.digest, built({"n": 50}).digest)
    switch = {"lumilang": 1, "id": "toggle", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "4mm", "children": [
        {"type": "toggle", "id": "power", "value": "{on}", "on": {"change": "power.set"}}]}}

    def flipped(tick):
        return hostscenario.render(switch, state={"on": 0}, args=("--tap", "power@100", "--tick", tick))

    check("a toggle tapped reports once, and checks", (flipped(900).events, "checked" in flipped(900).node("power")["state"]), ([("power.set",)], True))
    check("it slides, so a frame part-way differs from its end", flipped(120).digest != flipped(900).digest, True)
    check("and the end is the picture a build of it on draws", flipped(900).digest, hostscenario.render(switch, state={"on": 1}, args=("--tick", 900)).digest)
    scenarios.finish()


if __name__ == "__main__":
    main()
