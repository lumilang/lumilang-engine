#!/usr/bin/env python3
"""Generate procedural-fills.lumi.json - fourteen tiles, each ONE `box` whose fill LumiLang's kernel paints from its
place in the box (UI-134): a dithered ramp, a radial glow, a conic sweep, grain, the marks `lines`, `grid`,
`streaks`, `rings`, `spokes`, `dots` and `dither`, a true `fill-glow` halo and a `fill-blur` soft edge. No `repeat`,
no stack of shapes. See NOTES.md."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

COLUMNS = 3
TILES = [
    ("ramp", {"background-color": "#141b2b", "gradient-to": "#7c93c4", "gradient-direction": "to-bottom", "fill-dither": True}),
    ("glow", {"background-color": "#8a5d1c", "gradient-to": "#12141f", "gradient-shape": "radial", "border-radius": "2mm"}),
    ("sweep", {"background-color": "#d63a3a", "gradient-via": "#e8d84a", "gradient-to": "#3a4fd6", "gradient-shape": "conic",
               "fill-grain": 4, "fill-seed": 2}),
    ("grain", {"background-color": "#5a6070", "fill-grain": 14, "fill-seed": 3}),
    ("lines", {"background-color": "#1a2230", "fill-pattern": "lines", "fill-color": "#9fb0d0", "fill-pitch": 5, "fill-level": 30,
               "fill-angle": 45, "fill-jitter": 25}),
    ("grid", {"background-color": "#1a2230", "fill-pattern": "grid", "fill-color": "#9fb0d0", "fill-pitch": 8, "fill-level": 12,
              "fill-angle": 0}),
    # brushed metal: a ramp, streaks of a hashed intensity per row, a little grain
    ("metal", {"background-color": "#8a8e92", "gradient-to": "#c4c8cc", "fill-pattern": "streaks", "fill-color": "#ffffff",
               "fill-pitch": 2, "fill-level": 55, "fill-angle": 0, "fill-seed": 7, "fill-grain": 3}),
    ("rings", {"background-color": "#2a3446", "gradient-to": "#10141c", "gradient-shape": "radial", "fill-pattern": "rings",
               "fill-color": "#dfe8f5", "fill-pitch": 6, "fill-level": 18, "fill-alpha": 70, "fill-jitter": 15}),
    ("spokes", {"background-color": "#181a26", "fill-pattern": "spokes", "fill-color": "#f2c14e", "fill-count": 20, "fill-level": 35}),
    ("dots", {"background-color": "#1b3a30", "fill-pattern": "dots", "fill-color": "#bfe8d0", "fill-pitch": 7, "fill-level": 35}),
    ("dither", {"background-color": "#101010", "fill-pattern": "dither", "fill-color": "#e8e8e8", "fill-level": 40}),
    # a true fill-glow: a radial alpha halo, fading to whatever lies under the box - not a colour ramp
    ("halo", {"background-color": "#8a5d1c", "fill-glow": 85}),
    # the same rings as above, fill-blur softening their edge: the cheap stand-in for a real per-pixel blur
    ("soft_rings", {"background-color": "#2a3446", "gradient-to": "#10141c", "gradient-shape": "radial", "fill-pattern": "rings",
                     "fill-color": "#dfe8f5", "fill-pitch": 6, "fill-level": 18, "fill-alpha": 70, "fill-blur": 70}),
    # translucent and rounded: the paint takes the corner and the opacity, and the ground shows through
    ("rounded", {"background-color": "#d63a3a", "gradient-to": "#3a4fd6", "gradient-shape": "conic", "background-opacity": 55,
                 "border-radius": "4mm", "border-width": 2, "border-color": "#ffffff"}),
]


def tile(name, style):
    caption = {"type": "label", "text": name, "at": [50, 82], "style": {"font": "caption", "color": "#ffffff"}}
    return {"type": "box", "id": f"fill_{name}", "width": "fill", "height": "fill", "style": style, "children": [caption]}


def build_doc():
    grid = {"type": "row", "width": "fill", "height": "fill", "columns": COLUMNS, "gap": 4, "padding": 4,
            "children": [tile(*entry) for entry in TILES]}
    return {"lumilang": 1, "id": "procedural_fills", "root": grid}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc))
