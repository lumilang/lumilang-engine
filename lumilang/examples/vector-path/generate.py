#!/usr/bin/env python3
"""Generate vector-path.lumi.json - a shapes group of `path` children: three Material Design outlines on their
24-unit `view` at three sizes, a ring whose hole comes from its winding (`non-zero`) beside one that comes from
`even-odd`, and a star of cubics, all filled by covered area (UI-59).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

VIEW = [0, 0, 24, 24]   # the grid Material Design Icons are drawn on
RING = ("M12 2 C6.48 2 2 6.48 2 12 C2 17.52 6.48 22 12 22 C17.52 22 22 17.52 22 12 C22 6.48 17.52 2 12 2 Z "
        "M12 4 C16.42 4 20 7.58 20 12 C20 16.42 16.42 20 12 20 C7.58 20 4 16.42 4 12 C4 7.58 7.58 4 12 4 Z")
SAME_WAY = ("M12 2 C6.48 2 2 6.48 2 12 C2 17.52 6.48 22 12 22 C17.52 22 22 17.52 22 12 C22 6.48 17.52 2 12 2 Z "
            "M12 6 C15.31 6 18 8.69 18 12 C18 15.31 15.31 18 12 18 C8.69 18 6 15.31 6 12 C6 8.69 8.69 6 12 6 Z")
HOME = "M10 20 L14 20 L14 14 L10 14 Z M4 12 L12 4 L20 12 L18 12 L18 20 L16 20 L16 12 L8 12 L8 20 L6 20 L6 12 Z"
HEART = ("M12 21.35 L10.55 20.03 C5.4 15.36 2 12.28 2 8.5 C2 5.42 4.42 3 7.5 3 C9.24 3 10.91 3.81 12 5.09 "
         "C13.09 3.81 14.76 3 16.5 3 C19.58 3 22 5.42 22 8.5 C22 12.28 18.6 15.36 13.45 20.04 L12 21.35 Z")
STAR = "M50 0 C60 40 60 40 100 50 C60 60 60 60 50 100 C40 60 40 60 0 50 C40 40 40 40 50 0 Z"


def icon(outline, size, at, **extra):
    """One outline on the 24-unit grid, `size` mm a side, centred at `at` percent of the group."""
    return {"type": "path", "class": "ink", "width": size, "height": size, "at": at, "view": VIEW, "d": outline, **extra}


def build_doc():
    return {
        "lumilang": 1,
        "id": "vector_path",
        "classes": {"ink": {"fill-color": "accent"}, "warm": {"fill-color": "warn", "opacity": 70}},
        "root": {"type": "col", "width": "fill", "height": "fill", "align": "center", "justify": "center", "gap": "2mm", "children": [
            {"type": "shapes", "width": "fill", "height": "40mm", "children": [
                icon(HOME, "6mm", [7, 50]),
                icon(HOME, "12mm", [18, 50]),
                icon(HOME, "20mm", [34, 50]),
                icon(RING, "12mm", [53, 50], **{"fill-rule": "non-zero"}),   # the hole runs the other way
                {"type": "path", "class": "warm", "width": "12mm", "height": "12mm", "at": [69, 50], "view": VIEW,
                 "fill-rule": "even-odd", "d": SAME_WAY},                     # both contours run the same way
                {"type": "path", "class": "warm", "width": "18mm", "height": "18mm", "at": [87, 50], "d": STAR},
                icon(HEART, "9mm", [87, 50])]},
            {"type": "label", "style": {"font": "caption", "color": "muted"}, "text": "paths: one outline at three sizes, two rings, a star"}]},
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
