#!/usr/bin/env python3
# @req UI-100
# @req UI-111
"""Keys and a layer: focus is confined to the top layer and returns to its opener; back dismisses only a `tap-outside` one.

    python3 lumilang/test_focus_layers.py

SPEC sections 11 and 12, through real LVGL and the harness's keys. "Back on a layer (UI-111): ... dismisses the topmost layer
shown when its `dismiss` is `tap-outside`, exactly as a tap on its scrim would: `on.dismiss` is reported ... A `button` or
`none` layer is not back's to close; back goes on to the app." "The top shown layer confines focus and gives it back to its
opener." Stops wrap. What a key reached is read from the verb act emits (act on a plain stop presses it).
Needs `python3 lumilang/render_harness/build.py`; LUMILANG_RENDER_HARNESS names another binary.
"""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import read  # noqa: E402

HARNESS = Path(__file__).absolute().parent / "render_harness" / "build" / "render_harness"
BIN = Path(__import__("os").environ.get("LUMILANG_RENDER_HARNESS", HARNESS))
FAILS = []
KNOWN = {}


def button(name, emit, more=None):
    return {"type": "button", "id": name, "text": name, "on": {"tap": {"emit": emit, **(more or {})}}}


DOCUMENT = {"lumilang": 1, "id": "focus_layers", "root": {"type": "col", "width": "fill", "height": "fill", "children": [
    button("first", "first.tap"), button("ask", "ask.tap", {"set": {"asking": 1}}), button("open", "open.tap", {"set": {"sheet_open": 1}})]},
    "layers": [
        {"id": "sheet", "anchor": "bottom", "dismiss": "tap-outside", "hidden": read("sheet_open", eq=0),
         "on": {"dismiss": {"emit": "sheet.close"}},
         "root": {"type": "col", "children": [button("in1", "in1.tap"), button("in2", "in2.tap", {"set": {"asking": 1}}),
                                              button("done", "done.tap", {"set": {"sheet_open": 0}})]}},
        {"id": "confirm", "anchor": "center", "dismiss": "button", "hidden": read("asking", eq=0),
         "root": {"type": "col", "children": [button("yes", "yes.tap", {"set": {"asking": 0}})]}},
        {"id": "notice", "anchor": "center", "dismiss": "none", "hidden": read("notice", eq=0),
         "root": {"type": "col", "children": [{"type": "text", "text": "Pairing code 1234"}]}},
    ]}


def run(folder, state, keys):
    """The names of what the document reported, in order."""
    document_file, state_file = Path(folder) / "doc.json", Path(folder) / "state.json"
    document_file.write_text(json.dumps(DOCUMENT))
    state_file.write_text(json.dumps(state))
    done = subprocess.run([str(BIN), "--size", "320x240", "--doc", str(document_file), "--state", str(state_file), "--key", keys,
                           "--events", "--tick", str(max(800, 100 * (keys.count(",") + 2))), "--out", str(Path(folder) / "frame.png")],
                          capture_output=True, text=True, check=True)
    return [verb or back for verb, back in re.findall(r"@@EVENT (?:verb|value) (\S+)|@@EVENT (app back)", done.stderr)]


def keys(*steps):
    return ",".join(f"{role}@{100 + 100 * index}" for index, role in enumerate(steps))


def check(folder, name, state, key_list, want):
    got = run(folder, state, key_list)
    if name in KNOWN:
        if got == want:
            FAILS.append(name)
            print(f"FAIL  {name}: passes now; take it out of KNOWN")
        else:
            print(f"XFAIL {name}: reported {got}, SPEC says {want} ({KNOWN[name]})")
    elif got == want:
        print(f"ok    {name}")
    else:
        FAILS.append(name)
        print(f"FAIL  {name}: reported {got}, want {want}")


def main():
    if not BIN.exists():
        sys.exit(f"{BIN} is not built: python3 lumilang/render_harness/build.py")
    closed, sheet, both = ({"sheet_open": 0, "asking": 0, "notice": 0}, {"sheet_open": 1, "asking": 0, "notice": 0},
                           {"sheet_open": 1, "asking": 1, "notice": 0})
    with tempfile.TemporaryDirectory() as folder:
        check(folder, "a layer up at load takes focus: act presses its first stop", sheet, keys("act"), ["in1.tap"])
        check(folder, "next stays in the layer", sheet, keys("next", "act"), ["in2.tap"])
        check(folder, "and wraps inside it, never out to the page", sheet, keys("next", "next", "next", "act"), ["in1.tap"])
        check(folder, "previous wraps inside it too", sheet, keys("prev", "act"), ["done.tap"])
        check(folder, "with nothing up the page's stops are the ring", closed, keys("next", "act"), ["ask.tap"])
        check(folder, "a layer opened by a stop takes focus", closed, keys("next", "next", "act", "act"), ["open.tap", "in1.tap"])
        check(folder, "back dismisses a tap-outside layer: its on.dismiss, once", sheet, keys("back"), ["sheet.close"])
        check(folder, "back with nothing up goes on to the app", closed, keys("back"), ["app back"])
        check(folder, "back does not close a `button` layer: it goes on to the app", {**closed, "asking": 1}, keys("back"), ["app back"])
        check(folder, "nor the tap-outside layer beneath it", both, keys("back"), ["app back"])
        check(folder, "the top layer of two holds focus", both, keys("act"), ["yes.tap"])
        check(folder, "and the first key of any kind lands on it", both, keys("next", "act"), ["yes.tap"])
        check(folder, "a layer opened from inside a layer takes focus from it", sheet, keys("next", "act", "act"), ["in2.tap", "yes.tap"])
        check(folder, "closing a layer opened from a layer gives focus back to its opener", sheet, keys("next", "act", "act", "act"),
              ["in2.tap", "yes.tap", "in2.tap"])
        check(folder, "and the sheet beneath, closed after, gives it back to the page's stop that opened it", closed,
              keys("next", "next", "act", "next", "act", "act", "next", "act", "act"), ["open.tap", "in2.tap", "yes.tap", "done.tap", "open.tap"])
        check(folder, "a top layer with no stop leaves the page unreachable", {**closed, "notice": 1}, keys("act"), [])
        check(folder, "closing a layer gives focus back to the stop that opened it",
              closed, keys("next", "act", "act", "act"), ["ask.tap", "yes.tap", "ask.tap"])
        check(folder, "and not to the first stop or the neighbour: the last of the page's, a sheet's own button closes it",
              closed, keys("next", "next", "act", "next", "next", "act", "act"), ["open.tap", "done.tap", "open.tap"])
    print(f"{len(FAILS)} failed")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
