#!/usr/bin/env python3
"""Generate line-opacity.lumi.json - a dial and a trend whose lines fade by `opacity`.

The reference example for a line's `opacity` (UI-29): a ghost needle at the last reading, shadowed
ticks, faint gridlines under a trend, and a flow line, each faded by `opacity` and nothing pre-mixed.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

SWEEP = {"from": 135, "to": 45}
TICKS = dict(SWEEP, count=11, inner=38, outer=46)


def needle(key, length):
    return dict(SWEEP, value={"$": key, "min": 0, "max": 100}, length=length)


def gridline(height_percent):
    return {"type": "line", "width": "100%", "height": "100%", "class": "grid",
            "at": [50, 50], "points": [[0, height_percent], [100, height_percent]]}


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "line_opacity",
        "classes": {"grid": {"stroke-color": "fg", "stroke-width": 1, "opacity": 25}},
        "root": {
            "type": "col", "width": "fill", "height": "fill", "gap": "1mm", "padding": "1.5mm",
            "children": [
                {"type": "label", "id": "heading", "text": "Line opacity",
                 "style": {"font": "title", "color": "fg"}},
                {"type": "row", "width": "fill", "height": "fill", "gap": "1.5mm", "children": [
                    {"type": "box", "id": "dial", "width": 150, "height": 150,
                     "style": {"background-color": "surface-1", "border-radius": 75},
                     "children": [
                         {"type": "line", "width": "100%", "height": "100%", "at": [50.6, 51],
                          "ticks": TICKS, "style": {"stroke-color": "bg", "stroke-width": 3, "opacity": 45}},
                         {"type": "line", "width": "100%", "height": "100%", "at": [50, 50],
                          "ticks": TICKS, "style": {"stroke-color": "fg", "stroke-width": 3}},
                         {"type": "line", "id": "ghost", "width": "100%", "height": "100%", "at": [50, 50],
                          "needle": needle("previous", 34),
                          "style": {"stroke-color": "accent", "stroke-width": 5, "opacity": 30}},
                         {"type": "line", "id": "hand", "width": "100%", "height": "100%", "at": [50, 50],
                          "needle": needle("reading", 34),
                          "style": {"stroke-color": "accent", "stroke-width": 5}},
                     ]},
                    {"type": "col", "width": "fill", "height": "fill", "gap": "1mm", "children": [
                        {"type": "box", "id": "chart", "width": "fill", "height": "fill",
                         "style": {"background-color": "surface-1", "border-radius": "1mm"},
                         "children": [
                             gridline(25), gridline(50), gridline(75),
                             {"type": "line", "id": "history", "width": "100%", "height": "100%",
                              "at": [50, 50], "style": {"stroke-color": "accent", "stroke-width": 2},
                              "points": [[0, 70], [20, 55], [40, 62], [60, 35], [80, 42], [100, 20]]},
                         ]},
                        {"type": "line", "id": "feed", "width": "fill", "height": 12,
                         "style": {"stroke-color": "ok", "stroke-width": 4, "opacity": 60},
                         "points": [[0, 50], [100, 50]],
                         "motion": {"kind": "flow", "count": 3, "value": {"$": "power", "min": 0, "max": 100}}},
                    ]},
                ]},
            ],
        },
    }


STATE = {"reading": 72, "previous": 48, "power": 70}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
