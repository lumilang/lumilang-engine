#!/usr/bin/env python3
# @req FMT-16 @req UI-57
"""Every value of one tap's `set` reads the state from before the tap; an `emit` beside it reports what was written.

    python3 lumilang/test_set_snapshot.py

The lumilang AI challenge's PIN pad (2026-10-21): a key set `n` before `pin`, and `pin`'s expression read the new
`n`, so 190 reached the server where 1907 was typed. Key order means nothing now: two keys that read each other swap,
the PIN pad gives 1907 whichever key comes first, and the emit reports each number from its key after both are
written. Needs `python3 lumilang/render_harness/build.py`.
"""
import json
import re
import sys
import tempfile

import test_while as while_test
from test_while import Run, fail
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc, read  # noqa: E402

DIGIT = {"n": calc("n + 1"), "pin": calc("n < 4 ? pin * 10 + 7 : pin")}
SWAP = {"a": calc("b"), "b": calc("a")}


def keypad(order):
    """A digit key whose `set` lists its keys in `order`, a swap key, and a label per key."""
    digit = {name: DIGIT[name] for name in order}
    labels = [{"type": "label", "id": f"show_{name}", "text": read(name)} for name in ("n", "pin", "a", "b")]
    keys = [{"type": "button", "id": "seven", "text": "7", "width": "12mm", "height": "10mm",
             "on": {"tap": {"set": digit, "emit": "alarm.code"}}},
            {"type": "button", "id": "swap", "text": "swap", "width": "12mm", "height": "10mm",
             "on": {"tap": {"set": SWAP}}}]
    return {"lumilang": 1, "id": "pin", "root": {"type": "col", "width": "fill", "height": "fill", "padding": "1mm",
                                              "children": [{"type": "row", "gap": "2mm", "children": keys}, *labels]}}


def shown(run, doc, state, taps):
    """The labels' text after `taps`, and the events the taps reported."""
    dump = run.tmp / "tree.json"
    run.png(doc, "--state", state, "--tap", taps, "--tick", 600, "--dump", dump)
    nodes = json.loads(dump.read_text())["nodes"] if dump.exists() else []
    texts = {node["name"][len("show_"):]: node["text"] for node in nodes if node["name"].startswith("show_")}
    events = [json.loads(line) for line in re.findall(r"@@FEV (\{.*\})", run.log)]
    return texts, events


def main():
    if not while_test.BIN.exists():
        print(f"test_set_snapshot: {while_test.BIN} is not built - run python3 lumilang/render_harness/build.py")
        return 1
    with tempfile.TemporaryDirectory() as scratch:
        run = Run(scratch)
        state = run.state("pin", {"n": 3, "pin": 190, "a": 1, "b": 2})
        for order in (("n", "pin"), ("pin", "n")):
            texts, events = shown(run, keypad(order), state, "seven@100")
            reported = {event.get("from"): event.get("value") for event in events if event.get("verb") == "alarm.code"}
            print(f"set in order {order}: shows {texts}, reports {reported}")
            if texts.get("pin") != "1907" or texts.get("n") != "4":
                fail(f"set in order {order}: pin {texts.get('pin')}, n {texts.get('n')}; want 1907 and 4")
            if reported.get("pin") != 1907 or reported.get("n") != 4:
                fail(f"set in order {order}: the emit reported {reported}; want pin 1907 and n 4")
        texts, _ = shown(run, keypad(("n", "pin")), state, "swap@100")
        print(f"swap: shows a {texts.get('a')}, b {texts.get('b')}")
        if (texts.get("a"), texts.get("b")) != ("2", "1"):
            fail(f"two keys that read each other: a {texts.get('a')}, b {texts.get('b')}; want them swapped, 2 and 1")
    print(f"set snapshot: {len(while_test.FAILS)} failure(s)")
    return 1 if while_test.FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
