#!/usr/bin/env python3
"""Generate std-instrument.lumi.json - cookbook face I1 (a thermostat) written on the `std` library.

std-instrument-copy.lumi.json is the face as the cookbook saved it, its two caption colours lightened to
APCA Lc 60 on the dial (#ff6a2b and #8b9097 read 47 and 42); the two render identically (test_identical.py).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main, tidy  # noqa: E402
from _values import calc, pick, read  # noqa: E402

SETPOINT = {"$": "sp", "min": 10, "max": 30}
SWEEP = {"from": 135, "to": 45}
BATONS = {"count": 11, **SWEEP, "inner": 37.5, "outer": 41.6}
LANCE = {"value": SETPOINT, "length": 43, **SWEEP}
CENTRE = {"width": "100%", "height": "100%", "at": [50, 50]}
# The cookbook's hex art, passed to std's colour params: std's defaults are theme tokens.
BEZEL = {"steel_top": "#dfe2e6", "steel_bottom": "#24272b", "bevel_top": "#2c2f34", "bevel_bottom": "#c9cdd2",
         "gap": "#08090a", "dial_top": "#2b2e33", "dial_bottom": "#131517", "shine": "#ffffff", "shade": "#000000"}
DOME = {"shade": "#000000", "steel_top": "#dfe2e6", "steel_bottom": "#24272b",
        "face_top": "#40444a", "face_bottom": "#16181b", "rings": "#ece8df"}


def ramp(top, bottom):
    return {"background-color": top, "gradient-to": bottom, "gradient-direction": "to-bottom"}


def ring_box(size, style, at=None):
    box = {"type": "box", "class": "ring"}
    if size:
        box.update(width=size, height=size)
    if at:
        box["at"] = at
    return {**box, "style": style}


def copied_bezel():
    """Recipe 6 as the cookbook wrote it: case and knurl."""
    wedge = {"type": "polygon", "class": "sb", "points": [[50, 50], [49.4, 3.4], [50.6, 3.4]],
             "rotate": calc("(k*16+i)*11.25")}
    case = {"type": "shapes", "id": "case", **CENTRE, "children": [
        ring_box(None, ramp(BEZEL["steel_top"], BEZEL["steel_bottom"])),
        ring_box("97%", ramp(BEZEL["bevel_top"], BEZEL["bevel_bottom"])),
        ring_box("95%", {"background-color": BEZEL["gap"]}),
        ring_box("94%", ramp(BEZEL["dial_top"], BEZEL["dial_bottom"])),
        {"type": "repeat", "count": 2, "as": "k", "children": [{"type": "repeat", "count": 16, "children": [wedge]}]},
        ring_box("94%", {"border-color": "#000000", "border-width": "1.2mm", "opacity": 30}),
        ring_box("94%", {"border-color": "#000000", "border-width": "0.6mm", "opacity": 35}),
        {"type": "polygon", "points": [[9, 40], [22, 18], [42, 7], [64, 7], [40, 16], [24, 30], [12, 52]],
         "style": {"fill-color": "#ffffff", "opacity": 7}},
    ]}
    rim_ticks = {"type": "scale", "id": "knurl", **CENTRE, "scale-mode": "round-inner", "min": 0, "max": 120,
             "scale-ticks": 121, "scale-major-every": 1, "scale-labels": False, "from": 270, "to": 270,
             "style": {"scale-color": "#000000", "scale-width": 1, "scale-tick-length": "0.5mm", "opacity": 40}}
    return [case, rim_ticks]


def copied_line(node_id, at, shape, color, width, opacity=None):
    style = {"stroke-color": color, "stroke-width": width}
    if opacity is not None:
        style["opacity"] = opacity
    return {"type": "line", "id": node_id, "width": "100%", "height": "100%", "at": at, **shape, "style": style}


def copied_dome():
    """Recipe 8 as the cookbook wrote it."""
    rings = ring_box(calc("(34 - i * 4) * 1%"), {"border-color": DOME["rings"], "border-width": 1, "opacity": 5})
    return {"type": "shapes", "id": "dome", **CENTRE, "children": [
        ring_box("39%", {"background-color": "#000000", "opacity": 45}, [50.4, 51.6]),
        ring_box("38%", ramp(DOME["steel_top"], DOME["steel_bottom"])),
        ring_box("37%", ramp(DOME["face_top"], DOME["face_bottom"])),
        {"type": "repeat", "count": 8, "children": [rings]},
    ]}


def face(bezel, batons, lance, dome):
    """I1's root: the parts std does not cover are written once, here."""
    arc = {"type": "arc", "id": "demand", "width": "88%", "height": "88%", "at": [50, 50], "value": SETPOINT,
           "style": {"arc-color": "#7a3418", "track-color": "#000000", "arc-width": "0.3mm", **SWEEP, "arc-knob": False}}
    minor = {"type": "scale", "id": "minor", "width": "83%", "height": "83%", "at": [50, 50],
             "scale-mode": "round-inner", "min": 10, "max": 30, "scale-ticks": 41, "scale-major-every": 2,
             "scale-labels": False, **SWEEP,
             "style": {"scale-color": "#8b9097", "scale-width": 1, "scale-tick-length": 6}}
    numbers = [{"type": "label", "class": "num", "at": {"radius": 33.5, "angle": angle}, "text": text}
               for angle, text in ((45, "30"), (351, "26"), (297, "22"), (243, "18"), (189, "14"), (135, "10"))]
    dial = {"type": "box", "id": "dial", **CENTRE,
            "drag": {"mode": "relative", "slop": "1mm", "zone": {"ring": {"inner": "5mm"}},
                     "angle": {"set": "sp", "min": 10, "max": 30, "step": 0.5, "min-angle": 135, "max-angle": 45}},
            "on": {"drag-end": "climate.setpoint"}}
    pip = {"type": "box", "id": "now_pip", "width": "0.9mm", "height": "0.9mm",
           "at": {"radius": 46.6, "angle": calc("135 + clamp(cur - 10, 0, 20) * 13.5")},
           "style": {"background-color": "#ece8df", "border-radius": "60mm"}}
    hero = {"type": "col", "id": "hero", "width": "36%", "height": "36%", "at": [50, 50],
            "align": "center", "justify": "center", "gap": 0,
            "on": {"tap": {"set": {"mode": calc("1 - mode")}, "emit": "climate.mode"}},
            "style": {"border-radius": "60mm", "while": [{"state": "pressed", "background-color": "#2b2e33"}]},
            "children": [
                {"type": "label", "id": "mode_txt", "style": {"font": "caption", "color": "#ff9a6b", "text-align": "center"},
                 "text": pick(read("mode", eq=1), "ECO", "HEATING")},
                {"type": "label", "id": "sp_txt", "style": {"font": "numeral", "color": "#ece8df", "text-align": "center"},
                 "text": {**SETPOINT, "step": 0.5}},
                {"type": "label", "id": "cur_txt", "class": "cap", "text": read("cur_txt")},
            ]}
    room = {"type": "label", "id": "room", "at": [50, 90], "class": "cap", "text": "LIVING ROOM"}
    children = [*bezel, arc, minor, *batons, *lance, *numbers, dial, pip, dome, hero, room]
    return {"type": "box", "width": "fill", "height": "fill", "style": {"background-color": "#111315"},
            "children": children}


def document(root, use=None):
    doc = {"lumilang": 1, "id": "atelier_thermostat", **({"use": use} if use else {}),
           "classes": {"num": {"font": "label", "color": "#ece8df", "text-align": "center"},
                       "cap": {"font": "caption", "color": "#b0b4ba", "text-align": "center"},
                       "sb": {"fill-color": "#ffffff", "opacity": 3},
                       "ring": {"border-radius": "60mm"}},
           "root": root}
    return tidy(doc)


def build_copy():
    batons = [copied_line("bat_sh", [50.6, 51], {"ticks": BATONS}, "#000000", 3, 45),
              copied_line("bat", [50, 50], {"ticks": BATONS}, "#f4f1ea", 3)]
    lance = [copied_line("lance_sh", [50.7, 51.1], {"needle": LANCE}, "#000000", 5, 40),
             copied_line("lance", [50, 50], {"needle": LANCE}, "#ff6a2b", 5)]
    return document(face(copied_bezel(), batons, lance, copied_dome()))


def build_doc():
    bezel = [{"type": "ui.bezel", "id": "case", **CENTRE, **BEZEL}]
    batons = [{"type": "ui.shadowed_ticks", "id": "bat", **CENTRE, "ticks": BATONS, "color": "#f4f1ea",
               "shade": "#000000"}]
    lance = [{"type": "ui.shadowed_needle", "id": "lance", **CENTRE, "needle": LANCE, "color": "#ff6a2b",
              "shade": "#000000"}]
    dome = {"type": "ui.dome", "id": "dome", **CENTRE, **DOME}
    return document(face(bezel, batons, lance, dome), use={"ui": "std@2"})


STATE = {"sp": 21.5, "cur": 19.8, "cur_txt": "NOW 19.8°", "mode": 0}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, state=STATE, docs={"copy": build_copy}))
