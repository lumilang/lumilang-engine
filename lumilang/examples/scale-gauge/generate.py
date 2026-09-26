#!/usr/bin/env python3
"""Generate scale-gauge.lumi.json - a linear `scale`, no needles.

The `scale` kind's other half (issue #363, UI-31): `horizontal_bottom`
tick graduations, where the shipped clock face is round and needle-bound.
A linear scale's value is a `bar` composed beside it - LVGL's needle call
is a no-op off the round modes.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402


def build_doc():
    """The document, as a JSON-compatible dict. Literal values only - see
    bar-progress/generate.py's own docstring for why: render_harness renders
    a document with no state at all."""
    level = 68
    return {
        "lumilang": 1,
        "id": "scale_gauge",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1mm",
            "children": [
                {"type": "label", "id": "title", "style": {"font": "title", "color": "fg"},
                 "text": "Tank level"},
                {
                    "type": "col", "width": "fill", "gap": "0.6mm",
                    "style": {"background_color": "surface_1", "border_radius": "1.5mm", "padding": "1.2mm"},
                    "children": [
                        {"type": "bar", "id": "level", "width": "fill", "height": 12,
                         "value": level},
                        {
                            "type": "scale", "id": "ticks",
                            "style": {"scale_color": "outline", "scale_width": "0.6mm",
                                      "scale_tick_length": "1.4mm"},
                            "width": "fill", "height": 18,
                            "scale_mode": "horizontal_bottom",
                            "min": 0, "max": 100,
                            "scale_ticks": 11, "scale_major_every": 5,
                        },
                        {"type": "label", "id": "level_txt",
                         "style": {"font": "label", "color": "muted"},
                         "text": f"{level}%"},
                    ],
                },
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
