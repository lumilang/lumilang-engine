#!/usr/bin/env python3
"""Generate instrument_ais.lumi.json - a chart-plotter view of AIS targets
around the own boat: range rings, a coastline, every vessel a triangle turned
to its course with a six-minute speed vector, and the selected target's CPA
beside the chart.

Targets arrive as arrays of bearing and range from the own boat, course, speed
and kind (an HA template or the Signal K bridge works them out of each
vessel's position); `range` zooms and `up` (the heading, or 0) switches
head-up to north-up, both by patching one key. A vessel's triangle and vector
are written in the group's own frame, in units of its shorter side
(`min(vh,vw)`), because an `at` position cannot be kept round on a
rectangular panel.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402
from _instrument import M, ring, polar, inline_single_use  # noqa: E402

R = 46                      # the outer ring's radius, in units of the shorter side
N = 12                      # vessel slots
UP = "up"                   # degrees the chart turns: the heading head-up, 0 north-up
COAST_NM = [(-9, -9), (-1.9, -9), (-1.7, -2.4), (-1.1, -1.6), (-1.4, -0.4), (-0.9, 0.7), (-1.6, 1.9),
            (-2.3, 2.6), (-2.0, 4.0), (-3.2, 9), (-9, 9)]


def vessel_pt(d, turn):
    """The vessel's position (bearing b, range r) plus d units along its course turned by `turn` degrees."""
    def ax(f):
        return {"expr": f"50 + (r / range * {R}*{f}(b - 90 - {UP}) + {d}*{f}(c - 90 - {UP} + {turn}))*{M}"}
    return {"x": ax("cos"), "y": ax("sin")}


KIND = {"expr": "k == 0", "then": "cargo", "else": {"expr": "k == 1", "then": "tanker", "else": {
    "expr": "k == 2", "then": "passenger", "else": {"expr": "k == 3", "then": "pleasure", "else": "other"}}}}


def build_doc():
    sea = {"type": "box", "class": "sea"}
    land = {"_doc": "Coastline in nautical miles from the boat: scaled by range, turned for head-up.",
            "type": "polygon", "class": "land", "rotate": {"expr": f"-{UP}"},
            "points": [{"x": {"expr": f"50 + {x} / range * {R}*{M}"}, "y": {"expr": f"50 + {y} / range * {R}*{M}"}}
                       for x, y in COAST_NM]}
    rings = [s for k in (1, 2) for s in ring(R * k / 3, "ring")] + ring(R, "ring", 3)
    marks = {"type": "repeat", "count": 12, "children": [
        {"type": "line", "class": "ring", "points": [polar(R, -90), polar(R - 2, -90)],
         "rotate": {"expr": f"i * 30 - {UP}"}}]}
    north = {"type": "polygon", "class": "north", "rotate": {"expr": f"-{UP}"},
             "points": [polar(R + 3.5, -90), polar(R, -92.5), polar(R, -87.5)]}
    heading = {"type": "line", "class": "heading", "points": [[50, 50], polar(R, -90)],
               "rotate": {"expr": "hdg - " + UP}}
    gone = {"expr": "abs(r - range * 0.5) > range * 0.5"}   # an empty slot (r < 0) or off the chart
    binding = {"b": {"$": "ais_brg"}, "r": {"$": "ais_rng"}, "c": {"$": "ais_cog"}, "s": {"$": "ais_sog"},
               "k": {"$": "ais_kind"}}
    vectors = {"_doc": "Where the vessel will be in six minutes: speed in knots / 10 nautical miles ahead.",
               "type": "repeat", "count": N, "binding": binding, "children": [
                   {"type": "line", "class": "vector", "hidden": {"expr": "max(abs(r - range * 0.5) - range * 0.5, 0.3 - s) > 0"},
                    "points": [vessel_pt(0, 0), vessel_pt(f"s / 10 / range * {R}", 0)]}]}
    vessels = {"type": "repeat", "count": N, "binding": binding, "children": [
        {"type": "polygon", "hidden": gone, "class": [KIND, {"expr": "i == sel", "then": "selected", "else": "plain"}],
         "points": [vessel_pt(2.8, 0), vessel_pt(2, 140), vessel_pt(2, -140)]}]}
    own = {"type": "polygon", "class": "own", "rotate": {"expr": "hdg - " + UP},
           "points": [{"x": {"expr": f"50 + {x}*{M}"}, "y": {"expr": f"50 + {y}*{M}"}}
                      for x, y in ((0, -3.6), (1.5, -0.8), (1.5, 2.6), (-1.5, 2.6), (-1.5, -0.8))]}
    chart = {"type": "shapes", "id": "chart", "width": "fill", "height": "fill",
             "children": [sea, land, *rings, marks, north, heading, vectors, vessels, own]}

    def cap(text):
        return {"type": "label", "class": "cap", "text": text}

    nearest = {"type": "repeat", "count": 3, "binding": {"line": {"$": "near_txt"}}, "children": [
        {"type": "label", "class": "cap", "text": {"$": "line"}}]}
    side = {"type": "col", "id": "side", "width": "38%", "height": "fill", "gap": "1.5mm", "padding": "3mm",
            "align": "start",
            "when": {"portrait": {"width": "fill", "height": "hug"}, "round": {"hidden": True}},
            "children": [
                {"type": "label", "style": {"font": "label"}, "text": {"$": "mode_txt"}},
                cap({"$": "range_txt"}),
                {"type": "label", "style": {"font": "title"}, "text": {"$": "sel_name"}},
                cap({"$": "sel_type"}),
                {"type": "label", "style": {"font": "label"}, "text": {"$": "sel_motion"}},
                {"type": "label", "style": {"font": "label"},
                 "class": {"$": "sel_danger", "eq": 1, "then": "alert", "else": "calm"}, "text": {"$": "sel_cpa"}},
                cap("Nearest"), nearest]}
    overlay = {"type": "label", "id": "overlay", "class": "cap", "text": {"$": "range_txt"}, "at": [50, 90],
               "hidden": True, "when": {"round": {"hidden": False}}}
    return inline_single_use({
        "lumilang": 1,
        "id": "instrument_ais",
        "classes": {
            "sea": {"background-color": "#0e2a40"},
            "land": {"fill-color": "#3a3a2a"},
            "ring": {"stroke-color": "#3d6a8a", "stroke-width": 1},
            "north": {"fill-color": "danger"},
            "heading": {"stroke-color": "#9fc4dd", "stroke-width": 1},
            "vector": {"stroke-color": "#cfe3f0", "stroke-width": "0.25mm"},
            "cargo": {"fill-color": "grass"},
            "tanker": {"fill-color": "danger"},
            "passenger": {"fill-color": "cool"},
            "pleasure": {"fill-color": "#d36bd8"},
            "other": {"fill-color": "heat"},
            "selected": {"stroke-color": "#ffffff", "stroke-width": "0.4mm"},
            "plain": {},
            "own": {"fill-color": "warn"},
            "cap": {"font": "caption", "color": "muted"},
            "alert": {"color": "danger"},
            "calm": {"color": "fg"},
        },
        "root": {"type": "row", "width": "fill", "height": "fill", "gap": 0,
                 "when": {"portrait": {"type": "col"}},
                 "children": [{"type": "box", "width": "fill", "height": "fill", "children": [chart, overlay]}, side]},
    })


def pad(xs, fill):
    return xs + [fill] * (N - len(xs))


# Own boat leaving Kiel Fjord at 6.2 kn, heading 015; head-up, 3 NM range.
FLEET = [  # name, kind, bearing, range NM, COG, SOG kn
    ("NORDIC STAR", 2, 20, 1.4, 200, 17.5), ("BALTIC TRADER", 0, 65, 2.3, 280, 11.2), ("AURORA", 1, 110, 2.8, 300, 9.8),
    ("SEESCHWALBE", 3, 160, 0.6, 30, 5.4), ("MIRA", 3, 215, 1.1, 350, 4.8), ("SK 21", 4, 250, 1.9, 90, 3.1),
    ("LOTTE", 3, 300, 0.9, 120, 6.5), ("KIEL EXPRESS", 0, 330, 2.6, 160, 12.0), ("MARGRETHE", 0, 85, 1.6, 0, 0)]
STATE = {
    "hdg": 15, "up": 15, "range": 3, "sel": 0, "sel_danger": 1,
    "mode_txt": "Head-up", "range_txt": "3 NM · rings 1 NM",
    "ais_brg": pad([v[2] for v in FLEET], 0), "ais_rng": pad([v[3] for v in FLEET], -1),
    "ais_cog": pad([v[4] for v in FLEET], 0), "ais_sog": pad([v[5] for v in FLEET], 0),
    "ais_kind": pad([v[1] for v in FLEET], 0),
    "sel_name": "NORDIC STAR", "sel_type": "Passenger · 1.4 NM, 020°",
    "sel_motion": "17.5 kn · COG 200°", "sel_cpa": "CPA 0.2 NM in 4 min",
    "near_txt": ["SEESCHWALBE 0.6 NM", "LOTTE 0.9 NM", "MIRA 1.1 NM"],
}
# Zoomed in to 1.5 NM: one key moves every vessel, vector, ring label and the coast.
ZOOM = dict(STATE, range=1.5, range_txt="1.5 NM · rings 0.5 NM")
# North-up: the chart stops turning with the boat.
NORTH = dict(STATE, up=0, mode_txt="North-up")

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE,
                  extra={"instrument_ais-zoom.state.json": ZOOM, "instrument_ais-north.state.json": NORTH}))
