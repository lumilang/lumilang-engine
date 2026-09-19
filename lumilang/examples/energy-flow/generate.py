#!/usr/bin/env python3
"""Generate energy-flow.lumi.json - three sources feeding a house.

The worked example for `route` (UI-37) and `flow` (UI-36) together. Every
link is a `line` with a `route`, so the document names no coordinate and
the same file draws at any panel size; each carries a `flow` whose speed is
the wattage it is bound to, and no duration.

A link carries the colour of what is on the end of it, and the three
strokes are deliberately of different weights: `route_gap` is kept between
PAINTED edges, so the daylight reads the same between a thick link and a
thin one, and a flow's particle is twice its own stroke wide.

The label and the flow read DIFFERENT keys: `solar_txt` is the formatted
string a person reads, `solar_w` is the number the magnitude comes from.
LumiLang has no number formatting - the server owns the screen, so the server
owns the units - and a flow bound to a string is a flow at rest.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402


# (id, label, peak watts, stroke weight, theme token)
SOURCES = [("solar", "Solar", 4000, "0.5mm", "warn"),
           ("mains", "Grid", 7000, "0.7mm", "cool"),
           ("batt", "Battery", 2000, "0.4mm", "ok")]


def source(id_, label):
    return {"t": "col", "id": id_, "s": "node", "grow": 1, "gap": "1mm",
            "align": "center",
            "children": [{"t": "label", "s": "cap", "text": label},
                         {"t": "label", "s": "num",
                          "text": {"$": f"{id_}_txt"}}]}


def link(id_, peak):
    """One source's link into the house. The connector is listed before both
    of the elements it joins - it paints under them - and its own class
    carries the stroke weight for the load that path can carry. `count` is
    the number of particles at the TOP of the bound range, not a fixed
    number of them."""
    return {"t": "line", "id": f"{id_}_link", "s": f"link_{id_}",
            "route": {"from": f"{id_}.s", "to": "house.n"},
            "motion": {"kind": "flow", "count": 3,
                       "value": {"$": f"{id_}_w", "min": 0, "max": peak}}}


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
    for id_, _, _, width, token in SOURCES:
        styles[f"link_{id_}"] = {"line_color": token, "line_w": width}
    links = [link(id_, peak) for id_, _, peak, _, _ in SOURCES]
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
                 "children": [source(i, label) for i, label, _, _, _ in SOURCES]},
                {"t": "col", "id": "house", "s": "house", "w": "40mm",
                 "align": "center", "gap": "1mm",
                 "children": [{"t": "label", "s": "cap", "text": "House"},
                              {"t": "label", "s": "num",
                               "text": {"$": "house_txt"}}]},
            ],
        },
    }


# `batt_w` is 0 on purpose: a dashboard is idle most of the time, so the
# committed render is the resting state - a still track with nothing on it
# and no animation running.
STATE = {"solar_w": 2400, "solar_txt": "2.4 kW",
         "mains_w": 900, "mains_txt": "0.9 kW",
         "batt_w": 0, "batt_txt": "idle",
         "house_txt": "3.3 kW"}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
