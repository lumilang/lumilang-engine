#!/usr/bin/env python3
"""Generate espresso.lumi.json - an espresso machine's screen.

The motion model's worked example (UI-35). The document contains exactly
two motion words - the `flow` on the pour and the `transition` on the pill
- and no duration. Everything else moves because of what it is: a bound
`arc` and a bound needle sweep because the `value` role says so, and the
same file renders still and readable on an e-paper class.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402


def build_doc():
    return {
        "lumilang": 1, "id": "espresso",
        "styles": {
            "sheet": {"pad": "2.5mm", "gap": "2mm", "route_gap": "1.5mm"},
            "pill": {"bg": "surface3", "color": "fg", "radius": "4mm",
                     "pad": "1.5mm", "font": "caption"},
            "pill_on": {"bg": "accent", "color": "on_accent"},
            "card": {"bg": "surface2", "radius": "3mm", "pad": "2mm", "gap": "1mm"},
            "cap": {"color": "muted", "font": "caption"},
            "num": {"color": "fg", "font": "title"},
            "boiler": {"arc_w": "2mm", "arc_color": "heat", "arc_bg": "surface3",
                       "arc_from": 135, "arc_to": 45},
            "needle": {"line_color": "fg", "line_w": "0.6mm"},
            "dial": {"line_color": "outline", "line_w": 1},
            "pour": {"line_color": "cool", "line_w": "1.2mm"},
            "trace": {"line_color": "accent", "line_w": "0.5mm"},
        },
        "root": {
            "t": "col", "s": "sheet", "w": "fill", "h": "fill", "children": [
                {"t": "row", "w": "fill", "justify": "between", "align": "center",
                 "children": [
                     {"t": "label", "s": "num", "text": "Espresso"},
                     # The one `transition` in the file: the pill takes a
                     # second class when the machine is brewing, and the state
                     # role - not this document - owns how fast that lands.
                     {"t": "label", "id": "state",
                      "s": ["pill", {"$": "brewing", "eq": 1, "then": "pill_on"}],
                      "text": {"$": "phase"},
                      "transition": {"prop": "bg"}},
                 ]},
                {"t": "row", "w": "fill", "grow": 1, "gap": "3mm", "children": [
                    # The boiler: a bound arc. It sweeps to a new temperature
                    # because it is a bound value, not because anything here
                    # asked it to.
                    {"t": "col", "s": "card", "grow": 1, "align": "center",
                     "children": [
                         {"t": "label", "s": "cap", "text": "Boiler"},
                         {"t": "arc", "id": "boiler", "s": "boiler",
                          "w": "11mm", "h": "11mm",
                          "value": {"$": "boiler_c", "min": 20, "max": 130},
                          "children": [{"t": "label", "s": "num",
                                        "text": {"$": "boiler_txt"}}]},
                     ]},
                    # The pressure gauge: a dial of computed ticks and one
                    # needle whose two points come from the bound value.
                    {"t": "col", "s": "card", "grow": 1, "align": "center",
                     "children": [
                         {"t": "label", "s": "cap", "text": "Pressure"},
                         {"t": "box", "w": "11mm", "h": "11mm", "children": [
                             {"t": "line", "s": "dial", "w": "11mm", "h": "11mm",
                              "ticks": {"count": 9, "from": 135, "to": 45,
                                        "inner": 74, "outer": 96}},
                             {"t": "line", "id": "needle", "s": "needle",
                              "w": "11mm", "h": "11mm",
                              "needle": {"value": {"$": "bar", "min": 0, "max": 12},
                                         "from": 135, "to": 45, "length": 66}},
                         ]},
                     ]},
                ]},
                # The pour. `route` gives it its points - water to cup, on any
                # panel - and `flow` is the second and last motion word: the
                # dots travel at the rate the pump reports. It is not on the
                # screen at all unless a shot is pulling.
                {"t": "row", "w": "fill", "grow": 1, "gap": "3mm", "children": [
                    {"t": "line", "id": "pour", "s": "pour",
                     "hidden": {"$": "brewing", "eq": 0},
                     "route": {"from": "water.e", "to": "shot.w"},
                     "motion": {"kind": "flow", "count": 3,
                                "value": {"$": "pump_mlps", "min": 0, "max": 5}}},
                    {"t": "col", "id": "water", "s": "card", "grow": 1,
                     "align": "center", "children": [
                         {"t": "label", "s": "cap", "text": "Water"},
                         {"t": "label", "s": "num", "text": {"$": "tank_txt"}},
                     ]},
                    {"t": "col", "id": "shot", "s": "card", "grow": 1,
                     "children": [
                         # Caption and reading share a row, so the trace below
                         # still has room on a 320 px-tall panel.
                         {"t": "row", "w": "fill", "justify": "between",
                          "align": "center", "children": [
                              {"t": "label", "s": "cap", "text": "Shot"},
                              {"t": "label", "s": "num", "text": {"$": "shot_txt"}}]},
                         {"t": "bar", "id": "shot_ml", "w": "fill",
                          "value": {"$": "shot_ml", "min": 0, "max": 60}},
                         # The third thing that moves, and the third that says
                         # nothing about time: the device keeps the last 16
                         # readings of the same value the bar shows.
                         {"t": "line", "id": "shot_trace", "s": "trace",
                          "w": "fill", "h": "5mm",
                          "trend": {"value": {"$": "shot_ml"}, "count": 16,
                                    "min": 0, "max": 60}},
                     ]},
                ]},
                {"t": "button", "id": "brew", "w": "fill", "text": "Brew",
                 "on": {"tap": {"emit": "brew"}}},
            ],
        },
    }


STATE = {"phase": "Brewing", "brewing": 1, "boiler_c": 93, "boiler_txt": "93°",
         "bar": 9, "pump_mlps": 2, "tank_txt": "1.4 L", "shot_ml": 22,
         "shot_txt": "22 ml"}

# A pour, as the device would receive it: one reading after another, ending at
# the state above. This is what renders the committed pictures, each reading
# applied in turn through the ordinary patch path - so the trace is one that
# actually happened rather than one reading repeated sixteen times.
POUR = [dict(STATE, boiler_c=c, bar=b, shot_ml=ml, shot_txt=f"{ml} ml")
        for c, b, ml in ((88, 0, 0), (90, 3, 1), (92, 7, 3), (93, 9, 6),
                         (94, 9, 10), (94, 9, 14), (93, 9, 18), (93, 9, 22))]


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, POUR))
