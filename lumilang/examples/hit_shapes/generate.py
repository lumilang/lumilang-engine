#!/usr/bin/env python3
"""Generate hit_shapes.lumi.json - a star and a U whose touch areas are their shapes, not their
boxes (UI-88): `hit` lists the convex pieces each outline was cut into, a tap anywhere in their
union flips the shape's key, and a tap in the U's notch or between the star's arms does nothing.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, pick, read  # noqa: E402


def star():
    """The outline, and the pieces a generator cuts it into: the inner pentagon and one triangle per tip."""
    outer = [(50 + 48 * math.cos(-math.pi / 2 + i * 2 * math.pi / 5), 50 + 48 * math.sin(-math.pi / 2 + i * 2 * math.pi / 5)) for i in range(5)]
    inner = [(50 + 24 * math.cos(-math.pi / 2 + i * 2 * math.pi / 5 + math.pi / 5), 50 + 24 * math.sin(-math.pi / 2 + i * 2 * math.pi / 5 + math.pi / 5)) for i in range(5)]
    r = lambda p: [round(p[0]), round(p[1])]  # noqa: E731
    ring = [r(q) for i in range(5) for q in (outer[i], inner[i])]
    pieces = [{"shape": "poly", "points": [r(q) for q in inner]}]
    pieces += [{"shape": "poly", "points": [r(outer[i]), r(inner[(i + 4) % 5]), r(inner[i])]} for i in range(5)]
    return ring, pieces


# A U: arms 25% wide, a base from 50% down; three rectangles that share their edges.
U_RING = [[0, 0], [25, 0], [25, 50], [75, 50], [75, 0], [100, 0], [100, 100], [0, 100]]
U_PIECES = [{"shape": "poly", "points": p} for p in (
    [[0, 0], [25, 0], [25, 50], [0, 50]], [[0, 50], [100, 50], [100, 100], [0, 100]], [[75, 0], [100, 0], [100, 50], [75, 50]])]


def shape(key, ring, pieces):
    """A box that takes the press in `pieces`, with the outline drawn inside it as a polygon."""
    return {"type": "box", "id": key, "width": "20mm", "height": "20mm", "hit": pieces,
            "on": {"tap": {"set": {key: calc(f"1 - {key}")}}},
            "children": [{"type": "polygon", "class": pick(read(key, eq=1), "lit", "dim"),
                          "width": "100%", "height": "100%", "points": ring,
                          # the press shows on the outline the finger is on (TOUCH.md 6)
                          "while": [{"state": "pressed", "opacity": 70}]}]}


def build_doc():
    ring, pieces = star()
    return {
        "lumilang": 1,
        "id": "hit_shapes",
        "classes": {"lit": {"fill-color": "accent"}, "dim": {"fill-color": "surface-3"}},
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "3mm", "justify": "center",
            "children": [
                {"type": "label", "id": "title", "style": {"font": "title"}, "text": "Touch the shape"},
                {"type": "row", "width": "fill", "gap": "4mm", "justify": "center", "children": [
                    shape("star", ring, pieces), shape("u", U_RING, U_PIECES)]},
                {"type": "label", "id": "hint", "style": {"color": "muted"}, "text": "The notch of the U is not a button"},
            ],
        },
    }


STATE = {"star": 1, "u": 0}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
