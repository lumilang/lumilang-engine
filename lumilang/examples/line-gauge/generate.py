#!/usr/bin/env python3
"""Generate line-gauge.lumi.json - a tank gauge: a bar over a tick axis.

`line`'s first worked example (issue #333), deliberately the composite case
rather than a bare `line` document - a bare-line fixture belongs in
lumilang/fixtures/. The scale is `components.py`'s `axis()`.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parents[2]))
from components import axis  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402


def build_doc():
    """The document, as a JSON-compatible dict. A literal `value`, not a `$`
    binding - render_harness renders a document with no state at all, the
    same reason bar-progress/generate.py gives."""
    return {
        "lumilang": 1,
        "id": "line_gauge",
        "classes": {
            "tick": {"stroke-color": "outline", "stroke-width": 1},
        },
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1mm",
            "children": [
                {"type": "label", "id": "title", "style": {"font": "title", "color": "fg"},
                 "text": "Tank level"},
                {
                    "type": "col", "width": "fill", "gap": "0.8mm",
                    "style": {"background-color": "surface-1", "border-radius": "1.5mm", "padding": "1.2mm"},
                    "children": [
                        {"type": "bar", "id": "level", "width": "fill", "height": 12,
                         "value": 68},
                        axis(9, tick_len="3mm", style="tick"),
                    ],
                },
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
