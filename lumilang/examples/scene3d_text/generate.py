#!/usr/bin/env python3
"""Generate scene3d_text.lumi.json - a sign lying flat on a house wall, sheared into the wall's own plane (UI-135).

A `label` child of the house's `cuboid`, `on-face` the front wall and `lie: true`: its quad is that face's own 4
corners, read from the solid's geometry, not written points. The camera is turned both ways (`angle` 35, `pitch`
25) so the wall shows at a real angle - face-on would never reveal whether the glyphs are sheared to match it.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

ANGLE, PITCH = 35, 25          # degrees: about z, and above the ground - both non-zero, so no face is face-on
SIZE = [8, 6, 4]               # the house: width (x), depth (y), height (z), world units
SCALE, AT = [7.2, 9.6], [50, 62]
LIGHT = [-0.4, 0.5, 0.75]
LEVELS = [0.45]


def scene():
    house = {"type": "cuboid", "id": "walls", "class": "wall", "position": [0, 0, 0], "size": SIZE, "children": [
        {"type": "label", "on-face": 1, "lie": True, "text": "HAUS LINDENHOF", "style": {"color": "#2a2420"}}]}
    camera = {"angle": ANGLE, "pitch": PITCH, "scale": SCALE, "at": AT, "light": LIGHT, "levels": LEVELS}
    return {"type": "shapes", "id": "scene", "width": "100%", "height": "100%", "camera": camera, "children": [house]}


def build_doc():
    return {"lumilang": 1, "id": "scene3d_text", "classes": {
        "wall0": {"fill-color": "#d8cdb8"}, "wall1": {"fill-color": "#efe6d4"}},
        "root": {"type": "box", "width": "fill", "height": "fill",
                 "style": {"background-color": "bg"}, "children": [scene()]}}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
