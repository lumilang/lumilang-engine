#!/usr/bin/env python3
"""Generate margin.lumi.json - room beside one node: a `gap` spaces every child alike, `margin` gives
one child more, on the sides it names, without a node of its own.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402


def button(ident, text, background, color, **extra):
    return {"type": "row", "id": ident, "height": "10mm", "justify": "center", "align": "center",
            "style": {"background-color": background, "border-radius": "2mm",
                      "while": [{"state": "pressed", "background-color": "outline", "duration": 0}]}, "on": {"tap": {"emit": ident}},
            "children": [{"type": "label", "text": text, "style": {"color": color}}], **extra}


def build_doc():
    return {
        "lumilang": 1,
        "id": "margin",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "gap": 0, "align": "start", "justify": "center",
            "children": [{
                "type": "col", "width": "50mm", "padding": "3mm", "gap": 0, "align": "start", "margin": "2mm",
                "style": {"background-color": "surface-1", "border-radius": "3mm"},
                "children": [
                    {"type": "label", "text": "Hall light", "style": {"font": "title"}, "margin-bottom": "1mm"},
                    {"type": "row", "align": "center", "gap": 0, "children": [
                        {"type": "box", "width": "2mm", "height": "2mm", "margin-right": "1mm",
                         "style": {"background-color": "accent", "border-radius": "1mm"}},
                        {"type": "label", "text": "On since 18:40"},
                    ]},
                    {"type": "row", "width": "fill", "gap": 0, "margin-top": "3mm", "children": [
                        button("on", "On", "accent", "on-accent", width="fill"),
                        button("off", "Off", "surface-3", "fg", width="21mm", **{"margin-left": "2mm"}),
                    ]},
                    {"type": "label", "text": "Turns off by itself at midnight", "style": {"font": "caption"},
                     "margin-top": "2mm"},
                ],
            }],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
