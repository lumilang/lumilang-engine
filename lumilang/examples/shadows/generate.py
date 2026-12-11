#!/usr/bin/env python3
"""Generate shadows.lumi.json - nine tiles, each a node that casts its own shadow (UI-137): a card, a disc, a pill, a glow, a hard
offset, a button, a two-point line, a needle and a polygon hand. The shadow is drawn by LumiLang's kernel from the node's own
shape; no stack of offset copies. See NOTES.md."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

COLUMNS = 3
PAGE, SURFACE, INK, LIT = "#cfd3dc", "#f6f8fc", "#1c2433", "#ffb84a"

CARD = {"background-color": SURFACE, "border-radius": 5, "shadow-y": 4, "shadow-blur": 8, "shadow-opacity": 40, "shadow-color": INK}
DISC = {"background-color": SURFACE, "border-radius": 17, "shadow-x": 3, "shadow-y": 3, "shadow-blur": 5, "shadow-opacity": 45, "shadow-color": INK}
PILL = {"background-color": SURFACE, "border-radius": 9, "shadow-y": 2, "shadow-blur": 3, "shadow-opacity": 55, "shadow-color": INK}
# a glow is a shadow with no offset: its own colour, a spread, a wide soft edge
LAMP = {"background-color": LIT, "border-radius": 12, "shadow-blur": 12, "shadow-spread": 2, "shadow-opacity": 90, "shadow-color": LIT}
# blur 0 is a hard edge, the print of a flat offset
HARD = {"background-color": SURFACE, "border-radius": 3, "shadow-x": 4, "shadow-y": 4, "shadow-opacity": 100, "shadow-color": INK}
KEY = {"background-color": "#3a5fcd", "border-radius": 7, "shadow-y": 3, "shadow-blur": 6, "shadow-opacity": 50, "shadow-color": INK}
HAND_STYLE = {"fill-color": SURFACE, "shadow-x": 4, "shadow-y": 5, "shadow-blur": 5, "shadow-opacity": 60, "shadow-color": INK}
CLASSES = {  # the line and the needle share one stroke and one shadow
    "stroke": {"stroke-color": SURFACE, "stroke-width": 5, "shadow-x": 3, "shadow-y": 4, "shadow-blur": 4, "shadow-opacity": 60, "shadow-color": INK},
}

# the arrow's points are percentages of the group's box, drawn turned about its centre
HAND = [[56, 72], [57, 46], [50, 8], [43, 46], [44, 72]]


def tile(name, node):
    ground = {"background-color": "#151822", "border-radius": 6} if name == "glow" else None
    return {"type": "box", "id": f"tile_{name}", "width": "fill", "height": "fill", **({"style": ground} if ground else {}), "children": [node]}


def build_doc():
    centre = {"at": [50, 50]}
    tiles = [
        tile("card", {"type": "box", "style": CARD, "width": 34, "height": 34, **centre}),
        tile("disc", {"type": "box", "style": DISC, "width": 34, "height": 34, **centre}),
        tile("pill", {"type": "box", "style": PILL, "width": 46, "height": 18, **centre}),
        tile("glow", {"type": "box", "style": LAMP, "width": 24, "height": 24, **centre}),
        tile("hard", {"type": "box", "style": HARD, "width": 34, "height": 34, **centre}),
        tile("button", {"type": "button", "style": KEY, "text": "OK", "width": 44, "height": 24, **centre}),
        tile("line", {"type": "line", "class": "stroke", "width": 48, "height": 48, "points": [[8, 78], [92, 22]], **centre}),
        tile("needle", {"type": "line", "class": "stroke", "width": 56, "height": 56, "needle": {"length": 44, "value": 60}, **centre}),
        tile("hand", {"type": "shapes", "width": 64, "height": 64, **centre, "children": [
            {"type": "polygon", "style": HAND_STYLE, "width": "100%", "height": "100%", "rotate": 40, "points": HAND}]}),
    ]
    grid = {"type": "row", "width": "fill", "height": "fill", "columns": COLUMNS, "gap": 4, "padding": 4, "style": {"background-color": PAGE},
            "children": tiles}
    return {"lumilang": 1, "id": "shadows", "classes": CLASSES, "root": grid}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
