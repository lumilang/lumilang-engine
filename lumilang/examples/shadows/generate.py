#!/usr/bin/env python3
"""Generate shadows.lumi.json - nine tiles, each a node that casts its own shadow (UI-137): a card, a disc, a pill, a glow, a hard
offset, a button, a two-point line, a needle and a polygon hand. The shadow is drawn by LumiLang's kernel from the node's own
shape; no stack of offset copies. See NOTES.md."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

COLUMNS = 3
PAGE, SURFACE, INK, LIT = "#cfd3dc", "#f6f8fc", "#1c2433", "#ffb84a"

CARD = {"background_color": SURFACE, "border_radius": 5, "shadow_y": 4, "shadow_blur": 8, "shadow_opacity": 40, "shadow_color": INK}
DISC = {"background_color": SURFACE, "border_radius": 17, "shadow_x": 3, "shadow_y": 3, "shadow_blur": 5, "shadow_opacity": 45, "shadow_color": INK}
PILL = {"background_color": SURFACE, "border_radius": 9, "shadow_y": 2, "shadow_blur": 3, "shadow_opacity": 55, "shadow_color": INK}
# a glow is a shadow with no offset: its own colour, a spread, a wide soft edge
LAMP = {"background_color": LIT, "border_radius": 12, "shadow_blur": 12, "shadow_spread": 2, "shadow_opacity": 90, "shadow_color": LIT}
# blur 0 is a hard edge, the print of a flat offset
HARD = {"background_color": SURFACE, "border_radius": 3, "shadow_x": 4, "shadow_y": 4, "shadow_opacity": 100, "shadow_color": INK}
KEY = {"background_color": "#3a5fcd", "border_radius": 7, "shadow_y": 3, "shadow_blur": 6, "shadow_opacity": 50, "shadow_color": INK}
HAND_STYLE = {"fill_color": SURFACE, "shadow_x": 4, "shadow_y": 5, "shadow_blur": 5, "shadow_opacity": 60, "shadow_color": INK}
CLASSES = {  # the line and the needle share one stroke and one shadow
    "stroke": {"stroke_color": SURFACE, "stroke_width": 5, "shadow_x": 3, "shadow_y": 4, "shadow_blur": 4, "shadow_opacity": 60, "shadow_color": INK},
}

# the arrow's points are percentages of the group's box, drawn turned about its centre
HAND = [[56, 72], [57, 46], [50, 8], [43, 46], [44, 72]]


def tile(name, node):
    ground = {"background_color": "#151822", "border_radius": 6} if name == "glow" else None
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
    grid = {"type": "row", "width": "fill", "height": "fill", "columns": COLUMNS, "gap": 4, "padding": 4, "style": {"background_color": PAGE},
            "children": tiles}
    return {"lumilang": 1, "id": "shadows", "classes": CLASSES, "root": grid}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
