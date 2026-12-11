#!/usr/bin/env python3
"""Generate energy-flow.lumi.json - three sources feeding a house.

The worked example for `route` (UI-37) and `flow` (UI-36) together: every
link is a `line` with a `route`, so the document names no coordinate and
draws at any panel size; each carries a `flow` whose speed is the wattage
it is bound to.

The label and the flow read different keys: `solar_txt` is the formatted
string a person reads, `solar_w` is the number the magnitude comes from -
LumiLang has no number formatting, so the server owns the units.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import read  # noqa: E402


# (id, label, peak watts, stroke weight, theme token)
SOURCES = [("solar", "Solar", 4000, "0.5mm", "warn"),
           ("mains", "Grid", 7000, "0.7mm", "cool"),
           ("batt", "Battery", 2000, "0.4mm", "ok")]


def source(id_, label):
    return {"type": "col", "id": id_, "class": "node", "grow": 1, "gap": "1mm",
            "align": "center",
            "children": [{"type": "label", "class": "cap", "text": label},
                         {"type": "label", "class": "num",
                          "text": read(f"{id_}_txt")}]}


def link(id_, peak, width, token):
    """One source's link into the house, listed before both elements it
    joins so it paints under them. `count` is the particle count at the
    TOP of the bound range, not a fixed number."""
    return {"type": "line", "id": f"{id_}_link", "style": {"stroke-color": token, "stroke-width": width},
            "route": {"from": f"{id_}.s", "to": "house.n"},
            "motion": {"kind": "flow", "count": 3,
                       "value": {"$": f"{id_}_w", "min": 0, "max": peak}}}


def build_doc():
    styles = {
        "node": {"background-color": "surface-2", "border-radius": "3mm", "padding": "2mm"},
        "cap": {"color": "muted", "font": "caption"},
        "num": {"color": "fg", "font": "title"},
    }
    links = [link(id_, peak, width, token) for id_, _, peak, width, token in SOURCES]
    return {
        "lumilang": 1, "id": "energy_flow", "classes": styles,
        "root": {
            # route-gap set once, inherited by everything inside.
            "type": "col", "width": "fill", "height": "fill",
            "style": {"route-gap": "2.5mm", "padding": "3mm", "gap": "3mm"},
            "justify": "space-between", "align": "center",
            "children": links + [
                # The row states its own height: a container whose height
                # is its content and whose children fill it has nothing to
                # measure.
                {"type": "row", "width": "fill", "height": "14mm", "gap": "2mm",
                 "children": [source(i, label) for i, label, _, _, _ in SOURCES]},
                {"type": "col", "id": "house", "width": "40mm",
                 "style": {"background-color": "surface-3", "border-radius": "3mm", "padding": "2mm"},
                 "align": "center", "gap": "1mm",
                 "children": [{"type": "label", "class": "cap", "text": "House"},
                              {"type": "label", "class": "num",
                               "text": read("house_txt")}]},
            ],
        },
    }


# batt_w is 0 on purpose: a dashboard is idle most of the time, so the
# committed render is the resting state.
STATE = {"solar_w": 2400, "solar_txt": "2.4 kW",
         "mains_w": 900, "mains_txt": "0.9 kW",
         "batt_w": 0, "batt_txt": "idle",
         "house_txt": "3.3 kW"}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
