#!/usr/bin/env python3
"""Generate coalesce.lumi.json - `||` and `&&` in an `expr`: a value or its fallback, and an or / and of two flags.

`level` is 0 until the server has a reading; 0 and an absent key are both false, so `level || 50` shows half.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, pick  # noqa: E402


def chip(name, text, test):
    """A pill that is lit when `test` is non-zero and dim otherwise."""
    return {"type": "row", "id": name, "class": ["chip", pick(calc(test), "lit", "dim")],
            "children": [{"type": "label", "text": text}]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "coalesce",
        "classes": {
            "chip": {"padding": "1.5mm", "border-radius": "2mm", "font": "label"},
            "lit": {"background-color": "accent", "color": "on-accent"},
            "dim": {"background-color": "surface-2", "color": "muted"},
        },
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "6mm", "gap": "2.5mm",
            "align": "center", "justify": "center",
            "children": [
                {"type": "label", "id": "title", "style": {"font": "label", "color": "muted"},
                 # level 0 means no reading: the fallback is half
                 "reserve": "Level (default)", "text-align": "center", "text": pick(calc("level"), "Level", "Level (default)")},
                {"type": "row", "id": "track", "width": "fill", "height": "4mm",
                 "style": {"background-color": "surface-2", "border-radius": "2mm"},
                 "children": [
                     {"type": "box", "id": "fill", "height": "fill", "width": calc("(level || 50) * 1%"),
                      "style": {"background-color": "accent", "border-radius": "2mm"}}]},
                chip("open_any", "Door or window open", "door || window"),
                chip("open_both", "Door and window open", "door && window"),
            ],
        },
    }


STATE = {"level": 0, "door": 1, "window": 0}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
