#!/usr/bin/env python3
"""Generate tank-fill.lumi.json - `components.tank()` on its own (issue
#774, UI-43): a closed `line` mixing two literal corner points with one
`each`-generated wave, filled via the resolved class's own `fill_color`
(decoupled from the stroke's `line_color`), animating for real off `tick`.
Not espresso's card - a bare document proving the primitive stands alone,
the role `line-gauge/` already plays for a bar-over-axis composite.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from components import tank  # noqa: E402
sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

# A round number, not a real appliance's spec - this document exists to show
# the wave and the fill, not to model a reservoir.
CAPACITY = 1.0

STATE = {"tank_l": CAPACITY * 0.55}


def build_doc():
    return {
        "lumilang": 1,
        "id": "tank_fill",
        "styles": {
            "card": {"bg": "surface", "radius": "1.5mm", "pad": "1.2mm"},
            "title": {"font": "lg", "color": "fg"},
            # The container standing in for the tank's own outline - a
            # separate, ordinary stroked shape in issue #774's own design;
            # a bordered box is the same idea for one fewer widget
            # (`components.tank()`'s own docstring).
            "outline": {"border_w": 1, "border": "outline",
                       "radius": "1mm"},
            # `line_color` is the meniscus highlight; `fill_color` the
            # body - decoupled colours, UI-43's own point (`poc_fill`
            # always painted both with one colour).
            "wave": {"line_color": "cool", "fill_color": "accent"},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill", "pad": "1.5mm", "gap": "1mm",
            "align": "center",
            "children": [
                {"t": "label", "id": "title", "s": "title", "text": "Tank"},
                tank(value="tank_l", capacity=CAPACITY, w="30mm", h="30mm",
                    style="outline", wave_style="wave", id="tank_wave"),
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
