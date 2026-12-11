#!/usr/bin/env python3
# @req FMT-22
"""lumilang/fixtures/colour_sweep.lumi.json: every colour token under every key that admits one.

    python3 lumilang/fixtures/colour_sweep.py          write the fixture
    python3 lumilang/fixtures/colour_sweep.py --check  exit 1 unless the committed fixture is what the schema generates

The colour keys share one vocabulary, so a pair (key, token) is the same acceptance twenty times over; a
document that names each one is cheaper than a hand-written case per pair. Each token gets a class naming it
under every style colour key, named by an image and by an arc, a scale and a line that read the keys an image does
not (FMT-24), an image whose tint is a condition choosing it (`then`, `else`), and a `while` repeating entry that
fades from and to it (`from`, `to`). A token added to the schema adds a row here when this is run, and
tools/keywordcheck.py fails until it is.
"""
import json
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent.parent / "tools"))
import keywordcheck  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parents[2] / "tools"))
from lumilangvalues import pick, read  # noqa: E402

OUT = HERE / "colour_sweep.lumi.json"
WHILE_ENTRIES = 16   # `while`'s own maxItems; lumilangcheck refuses more
CLASSES_PER_NODE = 8   # the classes a node may name
READERS = [{"type": "arc", "width": "8mm", "height": "8mm", "value": 50},   # arc-color, track-color
           {"type": "scale", "width": "8mm", "height": "8mm"},              # scale-color
           {"type": "line", "width": "8mm", "height": "4mm", "points": [[0, 0], [100, 100]]}]   # stroke-color


def document():
    vocabulary = keywordcheck.closed_vocabularies()
    tokens = sorted(vocabulary["color"])
    colour_keys = sorted(key for key, words in vocabulary.items() if words == vocabulary["color"])
    classes = {"c_" + token.replace("-", "_"): {key: token for key in colour_keys} for token in tokens}
    images = [{"type": "image", "src": "play", "alt": token, "class": "c_" + token.replace("-", "_"),
               "tint": pick(read("on", gt=0), token, token)} for token in tokens]
    fades = [{"state": read("f_" + token.replace("-", "_")), "repeat": 2, "background-color": {"from": token, "to": token}} for token in tokens]
    names = ["c_" + token.replace("-", "_") for token in tokens]
    readers = [{**reader, "class": names[start:start + CLASSES_PER_NODE]}
               for start in range(0, len(names), CLASSES_PER_NODE) for reader in READERS]
    boxes = [{"type": "box", "id": "fade%d" % number, "width": "fill", "height": "4mm",
              "while": fades[start:start + WHILE_ENTRIES]}
             for number, start in enumerate(range(0, len(fades), WHILE_ENTRIES))]
    return {"lumilang": 1, "id": "fx_colour_sweep", "classes": classes,
            "root": {"type": "col", "gap": "1mm",
                     "children": [{"type": "row", "gap": "1mm", "children": images},
                                  {"type": "row", "gap": "1mm", "children": readers}] + boxes}}


def main():
    text = json.dumps(document(), indent=1) + "\n"
    if "--check" in sys.argv:
        stale = not OUT.is_file() or OUT.read_text() != text
        print("colour_sweep: %s" % ("stale: run python3 lumilang/fixtures/colour_sweep.py" if stale else "ok"))
        return 1 if stale else 0
    OUT.write_text(text)
    print("colour_sweep: wrote %s" % OUT.name)
    return 0


if __name__ == "__main__":
    sys.exit(main())
