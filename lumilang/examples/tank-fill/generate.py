#!/usr/bin/env python3
"""Generate tank-fill.lumi.json - `components.tank()` on its own (issue
#774, UI-43, UI-50): a `polygon` mixing two literal corner points with one
`each`-generated wave, filled via `fill-color` (decoupled from the
outline's `stroke-color`), animating for real off `g.uptime`. Bare, not
espresso's card - the role `line-gauge/` plays for a bar-over-axis
composite.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parents[2]))
from components import tank  # noqa: E402
sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

# A round number, not a real appliance's spec - this document exists to show
# the wave and the fill, not to model a reservoir.
CAPACITY = 1.0

STATE = {"tank_l": CAPACITY * 0.55}


def build_doc():
    body = tank(value="tank_l", capacity=CAPACITY, w="30mm", h="30mm",
                id="tank_wave")
    # The tank's outline: a bordered box, not a separate stroked shape
    # (components.tank()'s own docstring).
    body["style"] = {"border-width": 1, "border-color": "outline", "border-radius": "1mm"}
    # line_color is the meniscus highlight; fill-color the body -
    # decoupled colours, UI-43's own point.
    body["children"][0]["style"] = {"stroke-color": "water", "fill-color": "water"}
    return {
        "lumilang": 1,
        "id": "tank_fill",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1mm",
            "align": "center",
            "children": [
                {"type": "label", "id": "title", "style": {"font": "title", "color": "fg"},
                 "text": "Tank"},
                body,
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
