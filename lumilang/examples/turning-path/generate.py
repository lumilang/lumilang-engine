#!/usr/bin/env python3
"""Generate turning-path.lumi.json - a dial whose needle is a `path` turned by a bound, eased `rotate`, and a gear
`path` with a hole turned the same way: curves turn as polygons do, about the centre of their box (UI-206).
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

# a tapered needle with a rounded tail, pointing up from the centre of its 100-unit view
NEEDLE = "M48 50 L49.4 10 C49.6 8 50.4 8 50.6 10 L52 50 C52 60 48 60 48 50 Z"


def gear(teeth=10, outer=46, inner=38, hole=14):
    """A gear of `teeth` square teeth and a round hole of four cubics, filled by even-odd."""
    points = []
    for tooth in range(teeth):
        for share, radius in ((0.0, inner), (0.1, outer), (0.4, outer), (0.5, inner)):
            angle = 2 * math.pi * (tooth + share) / teeth
            points.append((50 + radius * math.sin(angle), 50 - radius * math.cos(angle)))
    rim = "M" + " L".join("%.3f %.3f" % point for point in points) + " Z"
    handle = hole * 0.5523   # a quarter circle's cubic handle
    circle = (f"M50 {50 - hole} C{50 + handle:.3f} {50 - hole} {50 + hole} {50 - handle:.3f} {50 + hole} 50 "
              f"C{50 + hole} {50 + handle:.3f} {50 + handle:.3f} {50 + hole} 50 {50 + hole} "
              f"C{50 - handle:.3f} {50 + hole} {50 - hole} {50 + handle:.3f} {50 - hole} 50 "
              f"C{50 - hole} {50 - handle:.3f} {50 - handle:.3f} {50 - hole} 50 {50 - hole} Z")
    return rim + " " + circle


def build_doc():
    tick = {"type": "line", "style": {"stroke-color": "muted", "stroke-width": "0.5mm"}, "width": "100%", "height": "100%", "points": [[50, 4], [50, 10]],
            "rotate": "{i * 24 - 120}"}
    return {
        "lumilang": 1,
        "id": "turning_path",
                "root": {"type": "row", "width": "fill", "height": "fill", "align": "center", "justify": "space-between", "padding": "6mm", "children": [
            {"type": "shapes", "id": "dial", "width": "40mm", "height": "40mm", "children": [
                {"type": "repeat", "count": 11, "children": [tick]},
                {"type": "path", "style": {"fill-color": "accent"}, "width": "100%", "height": "100%", "d": NEEDLE,
                 "rotate": {"expr": "speed * 2.4 - 120", "ease": {"duration": 400}}}]},
            {"type": "shapes", "id": "gearbox", "width": "30mm", "height": "30mm", "children": [
                {"type": "path", "style": {"fill-color": "warn"}, "width": "100%", "height": "100%", "fill-rule": "even-odd", "d": gear(),
                 "rotate": {"$": "spin", "ease": {"duration": 400}}}]}]},
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, state={"speed": 62, "spin": 9}))
