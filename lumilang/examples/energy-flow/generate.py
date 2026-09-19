#!/usr/bin/env python3
"""Generate energy-flow.lumi.json - three sources feeding a house.

The worked example for `route` (UI-37) and `flow` (UI-36) together. Every
link is a `line` with a `route`, so the document names no coordinate and
the same file draws at any panel size; each carries a `flow` whose speed is
the wattage it is bound to, and no duration.

The three strokes are deliberately of different weights: `route_gap` is
kept between PAINTED edges, so the daylight reads the same between a thick
link and a thin one, and the flow dots are wider than any of the strokes.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402


# (id, label, binding, peak watts, stroke weight)
SOURCES = [("solar", "Solar", "solar_w", 4000, "1.2mm"),
           ("mains", "Grid", "mains_w", 7000, "1.8mm"),
           ("batt", "Battery", "batt_w", 2000, "0.8mm")]


def source(id_, label, binding):
    return {"t": "col", "id": id_, "s": "node", "grow": 1, "gap": "1mm",
            "align": "center",
            "children": [{"t": "label", "s": "cap", "text": label},
                         {"t": "label", "s": "num", "text": {"$": binding}}]}


def link(id_, binding, peak):
    """One source's link into the house. The connector is listed before both
    of the elements it joins - it paints under them - and its own class
    carries the stroke weight for the load that path can carry."""
    return {"t": "line", "id": f"{id_}_link", "s": f"link_{id_}",
            "route": {"from": f"{id_}.s", "to": "house.n"},
            "motion": {"kind": "flow", "count": 3,
                       "value": {"$": binding, "min": 0, "max": peak}}}


def build_doc():
    styles = {
        # route_gap is set ONCE, on the container that hosts the routes;
        # everything inside it inherits the clearance.
        "sheet": {"route_gap": "2.5mm", "pad": "3mm", "gap": "3mm"},
        "node": {"bg": "surface2", "radius": "3mm", "pad": "2mm"},
        "house": {"bg": "surface3", "radius": "3mm", "pad": "2mm"},
        "cap": {"color": "muted", "font": "caption"},
        "num": {"color": "fg", "font": "title"},
    }
    for id_, _, _, _, width in SOURCES:
        styles[f"link_{id_}"] = {"line_color": "accent", "line_w": width}
    links = [link(id_, binding, peak) for id_, _, binding, peak, _ in SOURCES]
    return {
        "lumilang": 1, "id": "energy_flow", "styles": styles,
        "root": {
            "t": "col", "s": "sheet", "w": "fill", "h": "fill",
            "justify": "between", "align": "center",
            "children": links + [
                # A row of cards inside a column that fills the screen: the row states
                # its own height, because a container whose height is its content
                # and whose children fill it has nothing to measure.
                {"t": "row", "w": "fill", "h": "14mm", "gap": "2mm",
                 "children": [source(i, label, b) for i, label, b, _, _ in SOURCES]},
                {"t": "col", "id": "house", "s": "house", "w": "40mm",
                 "align": "center", "gap": "1mm",
                 "children": [{"t": "label", "s": "cap", "text": "House"},
                              {"t": "label", "s": "num", "text": {"$": "house_w"}}]},
            ],
        },
    }


STATE = {"solar_w": "2.4 kW", "mains_w": "0.9 kW", "batt_w": "0.3 kW",
         "house_w": "3.6 kW"}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
