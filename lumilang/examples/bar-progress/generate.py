#!/usr/bin/env python3
"""Generate bar-progress.lumi.json - a `bar` in a card with a label.

The worked example for issue #332: a node kind that already ships, so the
generate.py / --check / render.sh / NOTES.md convention is proven against
something real. A literal `value` and no state file, because render_harness
renders a document with no state at all.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402


def build_doc():
    """The document, as a JSON-compatible dict. Literal values only - see
    the module docstring for why this example carries no `$` binding."""
    return {
        "lumilang": 1,
        "id": "bar_progress",
        "styles": {
            "card": {"bg": "surface", "radius": "1.5mm", "pad": "1.2mm"},
            "title": {"font": "lg", "color": "fg"},
            "muted": {"font": "sm", "color": "muted"},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill", "pad": "1.5mm", "gap": "1mm",
            "children": [
                {"t": "label", "id": "title", "s": "title", "text": "Download"},
                {
                    "t": "col", "s": "card", "w": "fill", "gap": "0.6mm",
                    "children": [
                        {"t": "bar", "id": "progress", "w": "fill", "h": 12,
                         "value": 62},
                        {"t": "label", "id": "progress_txt", "s": "muted",
                         "text": "62%"},
                    ],
                },
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
