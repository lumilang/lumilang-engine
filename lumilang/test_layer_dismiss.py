#!/usr/bin/env python3
# @req UI-184
"""A layer can be seen as a surface and closed: by a tap outside, back, and a control in it.

    python3 lumilang/test_layer_dismiss.py

DRAW: ha_widgets_tall's blind sheet opens on a tap on the tile, and a tap outside, back or its Done control draws the
page as it was, on a Tab5 and on a square panel. CORPUS: every layer of lumilang/examples paints a ground other than the
scrim's own `bg`, has a way out, and holds a control whose tap writes the key its `hidden` reads. SELF: each corpus rule
fails on a planted layer. Needs `python3 lumilang/render_harness/build.py`; LUMILANG_RENDER_HARNESS names another binary.
"""
import hashlib
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
ROOT = HERE.parent
BIN = Path(os.environ.get("LUMILANG_RENDER_HARNESS", HERE / "render_harness" / "build" / "render_harness"))
FAILS = []
BLIND = "ha_widgets_tall"
SIZES = [("1280x720", "294"), ("480x480", "150")]


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def inlined(path):
    """The document with its `use` inlined, as every renderer reads it."""
    done = subprocess.run([sys.executable, str(HERE / "libdoc.py"), str(path)], capture_output=True, text=True, check=True)
    return done.stdout


def emitted(text):
    """The document with its paint moved onto nodes (lumilangcheck --emit), as render.sh draws it."""
    done = subprocess.run(["node", "--no-warnings", str(ROOT / "node_modules" / ".bin" / "lumilangcheck"), "/dev/stdin", "--emit"],
                          input=text, capture_output=True, text=True, check=True)
    return done.stdout


def frame(document, state, size, dpi, touches):
    """The hash of the frame, 1.5 s on, after `touches` (--tap and --key arguments)."""
    with tempfile.TemporaryDirectory() as folder:
        out = Path(folder) / "frame.png"
        command = [str(BIN), "--doc", str(document), "--state", str(state), "--size", size, "--dpi", dpi, "--tick", "1500",
                   "--out", str(out), *touches]
        done = subprocess.run(command, capture_output=True, text=True)
        if done.returncode:
            sys.exit(f"render_harness failed: {done.stderr[-400:]}")
        return hashlib.sha256(out.read_bytes()).hexdigest()


def check_draw():
    source = HERE / "examples" / BLIND
    with tempfile.TemporaryDirectory() as folder:
        document = Path(folder) / "doc.json"
        document.write_text(emitted(inlined(source / f"{BLIND}.lumi.json")))
        state = source / f"{BLIND}.state.json"
        ways = {"a tap outside": ["--tap", "blind.head@100,5:5@900"],
                "back": ["--tap", "blind.head@100", "--key", "back@900"],
                "its Done control": ["--tap", "blind.head@100", "--key", "prev@900,act@1000"]}
        for size, dpi in SIZES:
            closed = frame(document, state, size, dpi, [])
            if frame(document, state, size, dpi, ["--tap", "blind.head@100"]) == closed:
                fail(f"{size}: a tap on the blind tile opens no sheet")
            for way, touches in ways.items():
                if frame(document, state, size, dpi, touches) != closed:
                    fail(f"{size}: the blind sheet does not close by {way}")


def nodes(document, node, prefix=""):
    """Every node under `node` with the instance prefix its component's keys carry; components expanded."""
    yield node, prefix
    components = document.get("components", {})
    definition = components.get(node.get("type")) or components.get(str(node.get("type")).rpartition(".")[2])
    if definition and isinstance(definition.get("root"), dict):
        yield from nodes(document, definition["root"], f"{prefix}{node['id']}." if node.get("id") else prefix)
    for child in node.get("children", []):
        yield from nodes(document, child, prefix)


def ground(document, root):
    """The background a layer's root paints: its own style, else its class's."""
    style = root.get("style") or {}
    if "background-color" in style:
        return style["background-color"]
    classes = root.get("class") or []
    for name in [classes] if isinstance(classes, str) else classes:
        found = (document.get("classes", {}).get(name) or {}).get("background-color")
        if found:
            return found
    return None


def written(node):
    """The state keys a node's tap writes."""
    tap = (node.get("on") or {}).get("tap")
    return tap.get("set", {}) if isinstance(tap, dict) else {}


def layer_findings(document, layer):
    """What is wrong with one layer, as sentences; empty when it is seen as a surface and can be left."""
    found = []
    if ground(document, layer.get("root", {})) in (None, "bg"):
        found.append("its root paints no ground apart from the scrim's own `bg`")
    dismiss = layer.get("dismiss", "tap-outside")
    action = layer.get("on", {}).get("dismiss")
    if dismiss == "tap-outside" and not (isinstance(action, dict) and ("set" in action or "emit" in action)):
        found.append("a tap outside writes and emits nothing")
    keys = set(re.findall(r"[A-Za-z_][\w.]*", str(layer.get("hidden", ""))))
    closes = any(prefix + name in keys for node, prefix in nodes(document, layer.get("root", {})) for name in written(node))
    if dismiss != "none" and not closes:
        found.append("no control in it writes the key its `hidden` reads")
    return found


def check_corpus():
    layers = 0
    for path in sorted((HERE / "examples").glob("*/*.lumi.json")):
        if not json.loads(path.read_text()).get("layers"):
            continue  # a library adds components and classes, never a layer; inlining starts a process or two a document
        document = json.loads(inlined(path))
        for layer in document["layers"]:
            layers += 1
            for finding in layer_findings(document, layer):
                fail(f"{path.parent.name}: layer '{layer.get('id')}': {finding}")
    if layers < 8:
        fail(f"only {layers} layers found in lumilang/examples: the walk is broken")


def check_self():
    document = {"classes": {}, "components": {}}
    sound = {"id": "s", "dismiss": "tap-outside", "hidden": "{s == 0}", "on": {"dismiss": {"set": {"s": 0}}},
             "root": {"type": "col", "style": {"background-color": "surface-2"},
                      "children": [{"type": "button", "text": "Done", "on": {"tap": {"set": {"s": 0}}}}]}}
    planted = {
        "a ground that is the scrim's own colour": {**sound, "root": {**sound["root"], "style": {"background-color": "bg"}}},
        "a tap outside that does nothing": {**sound, "on": {}},
        "no close control": {**sound, "root": {**sound["root"], "children": []}},
    }
    if layer_findings(document, sound):
        fail(f"a sound layer is refused: {layer_findings(document, sound)}")
    for name, layer in planted.items():
        if not layer_findings(document, layer):
            fail(f"the corpus check misses {name}")


def main():
    if not BIN.exists():
        sys.exit(f"test_layer_dismiss: {BIN} is not built - run: python3 lumilang/render_harness/build.py")
    check_self()
    check_corpus()
    check_draw()
    print("FAIL" if FAILS else "ok - every layer is seen as a surface and can be closed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
