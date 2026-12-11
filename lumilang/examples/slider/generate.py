#!/usr/bin/env python3
"""Generate slider.lumi.json - a volume slider composed from boxes: `drag`
on the track writes `vol` on the device as the finger moves (UI-57), a fill
sized `vol * 1%` of the track and a thumb placed at `vol` follow it with no
round trip, and `on.drag-end` reports the snapped value once.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc  # noqa: E402


def build_doc():
    return {
        "lumilang": 1,
        "id": "slider",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2mm",
            "justify": "center",
            "children": [
                {"type": "row", "width": "fill", "children": [
                    {"type": "label", "id": "title", "style": {"font": "title"}, "text": "Volume"},
                    {"type": "spacer"},
                    {"type": "label", "id": "vol_txt", "style": {"font": "title", "color": "accent"},
                     "text-align": "end", "text": {"$": "vol", "min": 0, "max": 100, "step": 1}},
                ]},
                # padding: the track reads the finger across its content box, so
                # the thumb's centre never leaves the glass at 0 or 100
                {"type": "box", "id": "vol", "width": "fill", "height": "9mm", "padding": "3.5mm",
                 "drag": {"x": {"set": "vol", "min": 0, "max": 100, "step": 1}},
                 "on": {"drag-end": "volume.set"},
                 "children": [
                     {"type": "box", "id": "rail", "width": "fill", "height": "fill",
                      "style": {"background-color": "surface-3", "border-radius": "1mm"}},
                     {"type": "box", "id": "fill", "height": "fill", "width": calc("vol * 1%"),
                      "style": {"background-color": "accent", "border-radius": "1mm"}},
                     {"type": "box", "id": "thumb", "width": "7mm", "height": "7mm",
                      "at": {"x": calc("vol"), "y": 50},
                      "style": {"background-color": "fg", "border-radius": "3.5mm",
                                "while": [{"state": "dragging", "background-color": "accent"}]}},
                 ]},
            ],
        },
    }


STATE = {"vol": 40}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
