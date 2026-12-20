#!/usr/bin/env python3
# @req UI-54 @req UI-66
"""A class's interaction-state looks - `while` entries under `state` - reach the pixels.

    python3 lumilang/test_states.py [--keep DIR]

Each held or disabled render draws the frame of a twin whose base carries the
look's values, so the look is exactly its body and nothing else;
a pressed body beats a later class's base; a release eases back over press_up
and is settled by 200 ms. DIFFERENT checks keep SAME from passing on a renderer
that ignores the looks. Entries layer in list order: checked, pressed, disabled
here, so disabled wins over pressed and pressed over checked. A class picked by
state is patched into a fresh build's picture, beside a look too.
Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
BIN = HERE / "render_harness" / "build" / "render_harness"
FAILS = []
PRESSED = {"background-color": "accent", "color": "on-accent", "border-color": "ok"}
CHECKED = {"background-color": "accent-container", "color": "on-accent-container"}
DISABLED = {"background-color": "surface-1", "background-opacity": 40, "color": "muted", "border-color": "outline"}


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def doc(key, extra=None, node=None):
    """One tappable row styled `key` (plus `extra` classes), a label inside."""
    classes = {"key": key, "danger": {"background-color": "danger"}}
    row = {"type": "row", "id": "k", "class": ["key", *(extra or [])], "width": "30mm", "height": "10mm",
           "on": {"tap": "k.go"}, "children": [{"type": "label", "text": "Press"}], **(node or {})}
    return {"lumilang": 1, "id": "states", "classes": classes,
            "root": {"type": "col", "padding": "2mm", "children": [row]}}


BASE = {"background-color": "surface-2", "color": "fg", "border-color": "outline", "border-width": 2,
        "border-radius": "1mm"}
STYLED = {**BASE, "while": [{"state": "checked", **CHECKED}, {"state": "pressed", **PRESSED},
                            {"state": "disabled", **DISABLED}]}


def render(tmp, name, document, *argv):
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document))
    png = tmp / f"{name}.png"
    r = subprocess.run([str(BIN), "--doc", str(src), "--size", "320x240", "--dpi", "150",
                        "--out", str(png), *argv], capture_output=True, text=True)
    if r.returncode or not png.exists():
        fail(f"{name}: render_harness refused it: {r.stderr.strip()}")
        return name
    return hashlib.sha256(png.read_bytes()).hexdigest()


def same(a, b, what):
    if a != b:
        fail(what)


def differ(a, b, what):
    if a == b:
        fail(what)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--keep", metavar="DIR", help="leave the PNGs in DIR")
    args = ap.parse_args()
    if not BIN.exists():
        print(f"test_states: {BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    tmp = Path(args.keep or tempfile.mkdtemp())
    tmp.mkdir(parents=True, exist_ok=True)

    (tmp / "on.json").write_text('{"on": 1}')
    (tmp / "off.json").write_text('{"on": 0}')
    rest = render(tmp, "rest", doc(STYLED))
    same(rest, render(tmp, "plain", doc(BASE)), "a resting node draws its base: the looks add nothing")
    held = render(tmp, "held", doc(STYLED), "--press", "k")
    same(held, render(tmp, "held-twin", doc({**BASE, **PRESSED})), "held, the node draws its pressed body")
    differ(held, rest, "held differs from rest")
    same(render(tmp, "held-0", doc(STYLED), "--press", "k", "--tick", "0"), held,
         "the pressed look is there on the first frame (press_down is 0 ms)")
    same(render(tmp, "held-danger", doc(STYLED, ["danger"]), "--press", "k"), held,
         "a pressed body beats a later class's base value")
    same(render(tmp, "held-bare", doc(BASE), "--press", "k"), rest, "a node with no pressed body does not change when held")

    off = render(tmp, "off", doc(STYLED, node={"disabled": True}))
    same(off, render(tmp, "off-twin", doc({**BASE, **DISABLED}, node={"disabled": True})),
         "disabled, the node draws its disabled body")
    differ(off, rest, "disabled differs from rest")
    same(render(tmp, "off-held", doc(STYLED, node={"disabled": True}), "--press", "k"), off,
         "disabled beats pressed, property by property (it comes later in the list)")

    inline = doc({}, node={"class": None, "style": STYLED})
    del inline["root"]["children"][0]["class"]
    same(render(tmp, "inline-held", inline, "--press", "k"), held, "an inline style's looks draw as a class's")

    # @req UI-56
    on = render(tmp, "checked", doc(STYLED, node={"checked": {"$": "on"}}), "--state", str(tmp / "on.json"))
    same(on, render(tmp, "checked-twin", doc({**BASE, **CHECKED})), "checked by state, the node draws its checked body")
    same(render(tmp, "unchecked", doc(STYLED, node={"checked": {"$": "on"}}), "--state", str(tmp / "off.json")), rest,
         "unchecked, the node draws its base")
    same(render(tmp, "checked-held", doc(STYLED, node={"checked": True}), "--press", "k"), held,
         "pressed beats checked (it comes later in the list)")

    faded = {**BASE, "background-opacity": 30}
    same(render(tmp, "faded-danger", doc(faded, ["danger"])),
         render(tmp, "faded-twin", doc({**faded, "background-color": "danger"})),
         "a later class's background-color keeps an earlier background-opacity")
    same(render(tmp, "faded-held", doc({**faded, "while": [{"state": "pressed", "background-color": "accent"}]}), "--press", "k"),
         render(tmp, "faded-held-twin", doc({**faded, "background-color": "accent"})),
         "a pressed background-color keeps the base's fill opacity")

    mid = render(tmp, "mid", doc(STYLED), "--press", "k", "--release", "500", "--tick", "560")
    differ(mid, held, "60 ms after the release the colour is still easing (not the pressed frame)")
    differ(mid, rest, "... and not yet at rest")
    same(render(tmp, "after", doc(STYLED), "--press", "k", "--release", "500", "--tick", "700"), rest,
         "200 ms after the release the node is at rest (press_up is 120 ms)")

    # A class picked by state is read whole: a fill another class stated before does not stay.
    fills = {"ramp": {"gradient-shape": "linear", "background-color": "accent", "gradient-to": "danger", "gradient-angle": 90},
             "lit": {"gradient-shape": "linear", "background-color": "accent"}, "flat": {"background-color": "success"}}
    picked = {"lumilang": 1, "id": "fills", "classes": fills, "root": {"type": "col", "padding": "2mm", "children": [
        {"type": "box", "class": "{on == 1 ? 'ramp' : on == 2 ? 'lit' : 'flat'}", "width": "30mm", "height": "15mm"}]}}
    for to, what in ((0, "a class with no fill"), (2, "a fill class without gradient-to")):
        (tmp / f"fill-{to}.json").write_text(json.dumps([{"on": 1}, {"on": to}]))
        (tmp / f"fill-{to}-fresh.json").write_text(json.dumps({"on": to}))
        same(render(tmp, f"fill-{to}", picked, "--state", str(tmp / f"fill-{to}.json")),
             render(tmp, f"fill-{to}-fresh", picked, "--state", str(tmp / f"fill-{to}-fresh.json")),
             f"a state that picks {what} after a ramp draws as a fresh build of it")

    # A colour only the picked class states takes the full re-read, here beside another class's look.
    base = {"background-color": "surface-2", "while": [{"state": "pressed", "background-color": "surface-3"}]}
    looked = doc(base, node={"class": ["key", "{on == 1 ? 'lit' : ''}"]})
    looked["classes"]["lit"] = {"background-color": "accent", "color": "on-accent"}
    for on in (0, 1):
        (tmp / f"pick-to-{on}.json").write_text(json.dumps([{"on": 1 - on}, {"on": on}]))
    for touch, argv in (("at rest", ()), ("held", ("--press", "k")), ("after a release", ("--press", "k", "--release", "100"))):
        fresh = {}
        for on in (0, 1):
            name = f"pick {touch} {on}".replace(" ", "-")
            fresh[on] = render(tmp, f"{name}-fresh", looked, "--state", str(tmp / f"{'on' if on else 'off'}.json"), *argv)
            same(render(tmp, name, looked, "--state", str(tmp / f"pick-to-{on}.json"), "--step-ms", "300", *argv), fresh[on],
                 f"{touch}, a state that turns the pick to {on} beside a look draws as a fresh build of it")
        differ(fresh[0], fresh[1], f"{touch}, the picked class changes the picture")

    # An on.change entry's `$` is the value it watches: read, never counted as a key no look reads.
    watched = doc(BASE, node={"on": {"tap": "k.go", "change": {"$": "on", "background-color": "danger", "duration": 200}}})
    src = tmp / "watched.lumi.json"
    src.write_text(json.dumps(watched))
    r = subprocess.run([str(BIN), "--doc", str(src), "--size", "320x240", "--out", str(tmp / "watched.png"), "--verdict"],
                       capture_output=True, text=True)
    said = r.stdout + r.stderr
    if r.returncode != 0 or '@@VERDICT {"result":"ESP_OK","parsed":true' not in said or '"ignored_props":0' not in said or "not a look" in said:
        fail(f"an on.change entry's watched `$` is counted as an unread key: {r.stderr.strip()[-200:]}")

    print(f"test_states: {'FAIL' if FAILS else 'ok'} ({len(FAILS)} failure(s))")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
