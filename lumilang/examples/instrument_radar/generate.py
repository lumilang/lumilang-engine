#!/usr/bin/env python3
"""Generate instrument_radar.lumi.json - a sweep radar scope: range rings, a
beam turning on `g.uptime` with a stepped fading trail, and up to eight blips that
flare as the beam passes and dim until it comes round again.

Every shape is one `shapes` group. A percentage box is not square on a
rectangular panel, so every point is written in units of the box's shorter
side (`min(vh,vw)`, a points-only unit) around its centre: round on any panel,
portrait included. Blips come as bearing and range arrays (an HA template turns
LD2450 x/y, a Bermuda distance or a flight's lat/lon into them): one shape for
every source, though `atan2(y, x)` and `hypot(x, y)` would read an x/y sensor here.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402
from _instrument import M, inline_single_use, polar, ring  # noqa: E402

R = 46                    # the scope's radius, in those units
DEG_MS = 0.09             # beam speed: 360 degrees in 4 s
BEAM = f"g.uptime * {DEG_MS}"  # the beam's compass bearing, unbounded; `wrap(x, 360)` where a phase is needed
N_TRAIL = 12              # trail wedges behind the beam
TRAIL_W = 4               # each wedge's width in degrees
N_BLIPS = 8


def blip_xy(axis, dr, dang):
    """A blip vertex: the blip's centre (bearing b, range r) plus an offset dr at screen angle dang."""
    f = "cos" if axis == "x" else "sin"
    return {"expr": f"50 + (r / range * {R}*{f}(b - 90) + {dr}*{f}({dang}))*{M}"}


def build_doc():
    cover = {"_doc": "The sensor's field of view: an LD2450 sees 120 degrees ahead, a flight feed all round.",
             "type": "polygon", "class": "cover",
             "points": [[50, 50]] + [{"x": {"expr": f"50 + {R}*{M}*cos(-90 - fov + {k}*fov/7)"},
                                      "y": {"expr": f"50 + {R}*{M}*sin(-90 - fov + {k}*fov/7)"}}
                                     for k in range(15)]}
    rings = [shape for k in (1, 2, 3) for shape in ring(R * k / 4, "ring")]
    spokes = {"type": "repeat", "count": 6, "children": [
        {"type": "line", "class": "ring", "points": [polar(R, 0), polar(R, 180)], "rotate": {"expr": "i * 30"}}]}
    trail = {"_doc": "Wedge i trails the beam by i wedges, fading by opacity over the rings and spokes, which then "
                     "stay in the group's cached layer while the beam turns.",
             "type": "repeat", "count": N_TRAIL, "children": [
                 {"type": "polygon", "points": [[50, 50], polar(R, -90 - TRAIL_W), polar(R, -90)],
                  "rotate": {"expr": f"{BEAM} - i * {TRAIL_W}"},
                  "class": {"expr": "i < 2", "then": "trail0", "else": {
                      "expr": "i < 5", "then": "trail1", "else": {"expr": "i < 8", "then": "trail2", "else": "trail3"}}}}]}
    beam = {"type": "line", "class": "beam", "points": [[50, 50], polar(R, -90)], "rotate": {"expr": BEAM}}
    age = f"wrap({BEAM} - b, 360)"   # degrees since the beam last passed this blip
    blips = {"_doc": "A diamond per target; it flares as the beam passes, then dims for the rest of the turn.",
             "type": "repeat", "count": N_BLIPS,
             "binding": {"b": {"$": "tgt_brg"}, "r": {"$": "tgt_rng", "ease": "follow"}},
             "children": [{"type": "polygon",
                           "hidden": {"expr": "abs(r - range * 0.5) > range * 0.5"},
                           "class": {"expr": f"{age} < 30", "then": "blip_hot", "else": {
                               "expr": f"{age} < 200", "then": "blip_warm", "else": "blip_dim"}},
                           "points": [{"x": blip_xy("x", d, a), "y": blip_xy("y", d, a)}
                                      for d, a in ((1.8, -90), (1.8, 0), (1.8, 90), (1.8, 180))]}]}
    marks = {"type": "repeat", "count": 12, "children": [
        {"type": "line", "class": "mark", "points": [polar(R, -90), polar(R + 3, -90)], "rotate": {"expr": "i * 30"}}]}
    scope = {"type": "shapes", "id": "scope", "width": "fill", "height": "fill", "cache": True,
             "children": [cover, *rings, spokes, *ring(R, "rim", 3), marks, trail, beam, blips]}

    def stat(label, key, numeral=False):
        return {"type": "col", "gap": "0.5mm", "align": "start", "children": [
            {"type": "label", "class": "cap", "text": label},
            {"type": "label", "class": "lit", "style": {"font": "numeral" if numeral else "body"}, "text": {"$": key}}]}

    targets = {"type": "repeat", "count": 4, "binding": {"line": {"$": "tgt_txt"}}, "children": [
        {"type": "label", "class": "cap", "text": {"$": "line"}}]}
    side = {"type": "col", "id": "side", "width": "34%", "height": "fill", "gap": "2mm", "padding": "3mm", "align": "start",
            "when": {"portrait": {"width": "fill", "height": "hug"}, "round": {"hidden": True}},
            "children": [{"type": "label", "class": "lit", "style": {"font": "title"}, "text": {"$": "title"}},
                         stat("Tracked", "count_txt", numeral=True),
                         stat("Ring spacing", "ring_txt"), targets]}
    overlay = {"_doc": "On a round panel the side column is gone; the count sits low in the scope.",
               "type": "label", "id": "overlay", "class": "cap", "text": {"$": "count_txt"}, "at": [50, 84],
               "hidden": True, "when": {"round": {"hidden": False}}}
    return inline_single_use({
        "lumilang": 1,
        "id": "instrument_radar",
        "classes": {
            "ring": {"stroke-color": "#2a8a4c", "stroke-width": 1},
            "rim": {"stroke-color": "#2f9a55", "stroke-width": "0.4mm"},
            "mark": {"stroke-color": "#2f9a55", "stroke-width": "0.3mm"},
            "cover": {"fill-color": "#0b2a17"},
            "beam": {"stroke-color": "#9dffbf", "stroke-width": "0.5mm"},
            "trail0": {"fill-color": "#3fd476", "opacity": 70},
            "trail1": {"fill-color": "#3fd476", "opacity": 45},
            "trail2": {"fill-color": "#3fd476", "opacity": 25},
            "trail3": {"fill-color": "#3fd476", "opacity": 12},
            "blip_hot": {"fill-color": "#d9ffe6"},
            "blip_warm": {"fill-color": "#3fd476"},
            "blip_dim": {"fill-color": "#1f6b3a"},
            # the scope is dark in every theme, so its text takes the scope's own colours, not tokens
            "cap": {"font": "caption", "color": "#8fd4a6"},
            "lit": {"color": "#d9ffe6"},
        },
        "root": {"type": "row", "width": "fill", "height": "fill", "gap": 0,
                 "style": {"background-color": "#04140a"},
                 "when": {"portrait": {"type": "col"}},
                 "children": [{"type": "box", "width": "fill", "height": "fill", "children": [scope, overlay]}, side]},
    })


def presence():
    """An LD2450 on the living-room wall, facing into the room: three people, bearings from its axis."""
    brg = [-28, 6, 41, 0, 0, 0, 0, 0]
    rng = [1.9, 3.3, 4.6, -1, -1, -1, -1, -1]
    return {"title": "Living room", "range": 6, "fov": 60, "count_txt": "3 people", "ring_txt": "1.5 m",
            "tgt_brg": brg, "tgt_rng": rng,
            "tgt_txt": ["1 · 1.9 m · 28° left", "2 · 3.3 m · 6° right", "3 · 4.6 m · 41° right", ""]}


STATE = presence()
# A person walks closer: the data patch measured for this example.
MOVED = dict(STATE, tgt_rng=[1.6, 3.3, 4.2, -1, -1, -1, -1, -1],
             tgt_txt=["1 · 1.6 m · 28° left", "2 · 3.3 m · 6° right", "3 · 4.2 m · 41° right", ""])
# Flights around the house from a Flightradar24 or dump1090 feed: 40 km, all round.
FLIGHTS = {"title": "Overhead", "range": 40, "fov": 180, "count_txt": "6 flights", "ring_txt": "10 km",
           "tgt_brg": [12, 75, 141, 199, 262, 318, 0, 0], "tgt_rng": [8.5, 31, 17.2, 36.5, 24, 12.8, -1, -1],
           "tgt_txt": ["DLH4KM 8 km FL120", "RYR81QP 13 km FL340", "EWG7TA 17 km FL80", "KLM67P 24 km FL360"]}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE,
                  extra={"instrument_radar-moved.state.json": MOVED,
                         "instrument_radar-flights.state.json": FLIGHTS}))
