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
            "t": "col", "w": "fill", "h": "fill", "pad": "1.5mm", "gap": "1mm",
            "children": [
                {"t": "label", "id": "title", "style": {"font": "lg", "color": "fg"},
                 "text": "Tank level"},
                {
                    "t": "col", "w": "fill", "gap": "0.6mm",
                    "style": {"bg": "surface", "radius": "1.5mm", "pad": "1.2mm"},
                    "children": [
                        {"t": "bar", "id": "level", "w": "fill", "h": 12,
                         "value": level},
                        {
                            "t": "scale", "id": "ticks",
                            "style": {"scale_color": "outline", "scale_w": "0.6mm",
                                      "scale_tick_len": "1.4mm"},
                            "w": "fill", "h": 18,
                            "scale_mode": "horizontal_bottom",
                            "scale_min": 0, "scale_max": 100,
                            "scale_ticks": 11, "scale_major_every": 5,
                        },
                        {"t": "label", "id": "level_txt",
                         "style": {"font": "sm", "color": "muted"},
                         "text": f"{level}%"},
                    ],
                },
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
