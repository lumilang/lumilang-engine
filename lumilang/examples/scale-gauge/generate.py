#!/usr/bin/env python3
"""Generate scale-gauge.lumi.json - a linear `scale`, no needles.

The `scale` kind's other half (issue #363, UI-31): `horizontal-bottom`
tick graduations, where the shipped clock face is round and needle-bound.
A linear scale's value is a `bar` composed beside it - LVGL's needle call
is a no-op off the round modes.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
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
                    "style": {"background-color": "surface-1", "border-radius": "1.5mm", "padding": "1.2mm"},
                    "children": [
                        {"type": "bar", "id": "level", "width": "fill", "height": 12,
                         "value": level},
                        {
                            "type": "scale", "id": "ticks",
                            "style": {"scale-color": "outline", "scale-width": "0.6mm",
                                      "scale-tick-length": "1.4mm"},
                            "width": "fill", "height": 18,
                            "scale-mode": "horizontal-bottom",
                            "min": 0, "max": 100,
                            "scale-ticks": 11, "scale-major-every": 5,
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
