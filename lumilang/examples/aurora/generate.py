#!/usr/bin/env python3
"""Generate aurora.lumi.json - northern lights over a ridge: a curtain of soft lights and a forecast under it.

Each ray is a light: a `box` in a `shapes` group whose class states `fill-glow` 100 draws the soft ellipse inscribed
in its box instead of a flat box, and `fill-glow-at` 82 puts its brightest point near the box's foot, so a tall thin
box is a ray standing on the sky. One `repeat` of rays is one record of the group, whatever its count.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, pick  # noqa: E402

RAYS = 48
STEP = round(94 / RAYS, 4)   # percent of the group across, one ray to the next, inside a 3 % margin each side

# a light is one colour at one opacity: two classes, picked per ray, give the curtain its depth
RAY = {"background-color": "ok", "fill-glow": 100, "fill-glow-at": 82}


HEIGHT = "60 + 70 * rand(i + 5)"   # px; the same expression places the ray's foot below
FOOT = "62 + 5 * sin(i * 17) + 3 * sin(i * 41)"   # percent down the group: the curtain's lower edge, a slow wave


def curtain():
    """The rays: spread across, each its own width and height, standing on the wave (`at` is a box's centre)."""
    return {"type": "repeat", "count": RAYS, "children": [{
        "type": "box",
        "class": pick(calc("rand(i + 7) < 0.45"), "ray_far", "ray_near"),
        "width": calc("6 + 8 * rand(i + 3)"),
        "height": calc(HEIGHT),
        "at": {"x": calc(f"3 + (i + 0.5) * {STEP}"), "y": calc(f"{FOOT} - ({HEIGHT}) / 4.8")},
    }]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "aurora",
        "classes": {
            "ray_far": {**RAY, "opacity": 35},
            "ray_near": {**RAY, "opacity": 60},
        },
        "root": {"type": "box", "width": "fill", "height": "fill", "padding": 0, "style": {"background-color": "bg"}, "children": [
            {"type": "shapes", "width": "100%", "height": "100%", "children": [
                curtain(),
                {"type": "polygon", "style": {"fill-color": "surface-2"},
                 "points": [[0, 76], [18, 71], [34, 77], [52, 72], [70, 78], [86, 73], [100, 76], [100, 100], [0, 100]]},
            ]},
            {"type": "col", "at": [30, 88], "gap": "0.3mm", "align": "start", "children": [
                {"type": "label", "style": {"font": "title", "color": "fg"}, "text": "Aurora tonight"},
                {"type": "label", "style": {"font": "caption", "color": "muted"}, "text": "Kp 6, best after 22:00"},
            ]},
        ]},
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
