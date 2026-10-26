#!/usr/bin/env python3
"""Generate procedural-fills.lumi.json - fourteen tiles, each ONE `box` whose fill LumiLang's kernel paints from its
place in the box (UI-134): a dithered ramp, a radial glow, a conic sweep, grain, the marks `lines`, `grid`,
`streaks`, `rings`, `spokes`, `dots` and `dither`, a true `fill_glow` halo and a `fill_blur` soft edge. No `repeat`,
no stack of shapes. See NOTES.md."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

COLUMNS = 3
TILES = [
    ("ramp", {"background_color": "#141b2b", "gradient_to": "#7c93c4", "gradient_direction": "to_bottom", "fill_dither": True}),
    ("glow", {"background_color": "#8a5d1c", "gradient_to": "#12141f", "gradient_shape": "radial", "border_radius": "2mm"}),
    ("sweep", {"background_color": "#d63a3a", "gradient_via": "#e8d84a", "gradient_to": "#3a4fd6", "gradient_shape": "conic",
               "fill_grain": 4, "fill_seed": 2}),
    ("grain", {"background_color": "#5a6070", "fill_grain": 14, "fill_seed": 3}),
    ("lines", {"background_color": "#1a2230", "fill_pattern": "lines", "fill_color": "#9fb0d0", "fill_pitch": 5, "fill_level": 30,
               "fill_angle": 45, "fill_jitter": 25}),
    ("grid", {"background_color": "#1a2230", "fill_pattern": "grid", "fill_color": "#9fb0d0", "fill_pitch": 8, "fill_level": 12,
              "fill_angle": 0}),
    # brushed metal: a ramp, streaks of a hashed intensity per row, a little grain
    ("metal", {"background_color": "#8a8e92", "gradient_to": "#c4c8cc", "fill_pattern": "streaks", "fill_color": "#ffffff",
               "fill_pitch": 2, "fill_level": 55, "fill_angle": 0, "fill_seed": 7, "fill_grain": 3}),
    ("rings", {"background_color": "#2a3446", "gradient_to": "#10141c", "gradient_shape": "radial", "fill_pattern": "rings",
               "fill_color": "#dfe8f5", "fill_pitch": 6, "fill_level": 18, "fill_alpha": 70, "fill_jitter": 15}),
    ("spokes", {"background_color": "#181a26", "fill_pattern": "spokes", "fill_color": "#f2c14e", "fill_count": 20, "fill_level": 35}),
    ("dots", {"background_color": "#1b3a30", "fill_pattern": "dots", "fill_color": "#bfe8d0", "fill_pitch": 7, "fill_level": 35}),
    ("dither", {"background_color": "#101010", "fill_pattern": "dither", "fill_color": "#e8e8e8", "fill_level": 40}),
    # a true fill_glow: a radial alpha halo, fading to whatever lies under the box - not a colour ramp
    ("halo", {"background_color": "#8a5d1c", "fill_glow": 85}),
    # the same rings as above, fill_blur softening their edge: the cheap stand-in for a real per-pixel blur
    ("soft_rings", {"background_color": "#2a3446", "gradient_to": "#10141c", "gradient_shape": "radial", "fill_pattern": "rings",
                     "fill_color": "#dfe8f5", "fill_pitch": 6, "fill_level": 18, "fill_alpha": 70, "fill_blur": 70}),
    # translucent and rounded: the paint takes the corner and the opacity, and the ground shows through
    ("rounded", {"background_color": "#d63a3a", "gradient_to": "#3a4fd6", "gradient_shape": "conic", "background_opacity": 55,
                 "border_radius": "4mm", "border_width": 2, "border_color": "#ffffff"}),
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
