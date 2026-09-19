#!/usr/bin/env python3
"""Generate line-gauge.lumi.json - a tank gauge: a bar over a tick axis.

`line`'s first worked example (issue #333), deliberately the composite case
rather than a bare `line` document - a bare-line fixture belongs in
lumilang/fixtures/. The scale is `components.py`'s `axis()`.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from components import axis  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402


def build_doc():
    """The document, as a JSON-compatible dict. A literal `value`, not a `$`
    binding - render_harness renders a document with no state at all, the
    same reason bar-progress/generate.py gives."""
    return {
        "lumilang": 1,
        "id": "line_gauge",
        "styles": {
            "card": {"bg": "surface", "radius": "1.5mm", "pad": "1.2mm"},
            "title": {"font": "lg", "color": "fg"},
            "tick": {"line_color": "outline", "line_w": 1},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill", "pad": "1.5mm", "gap": "1mm",
            "children": [
                {"t": "label", "id": "title", "s": "title", "text": "Tank level"},
                {
                    "t": "col", "s": "card", "w": "fill", "gap": "0.8mm",
                    "children": [
                        {"t": "bar", "id": "level", "w": "fill", "h": 12,
                         "value": 68},
                        axis(9, tick_len="3mm", style="tick"),
                    ],
                },
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
