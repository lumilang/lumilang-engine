#!/usr/bin/env python3
"""Generate room_scene.lumi.json - a living room drawn in shapes, each fixture its entity's control.

The room is drawn by two `shapes` widgets on the panel's own box, placed in
percent so it scales to any panel; each fixture's control is a transparent
box over its drawing, at least 7 mm and 2 mm from the next. A compact panel
drops the TV and the dimmer, a disc the lamp's target too (its drawing
stays): fewer targets, not smaller ones. The contract (ids,
keys, verbs, sample states) is _room.py's, shared with the other room examples.
"""
import pathlib
import sys

sys.path.append(str(pathlib.Path(__file__).resolve().parent.parent))
import _common  # noqa: E402
import _room  # noqa: E402
from _room import BLIND, BRIGHTNESS, CEILING, DAYLIGHT, LAMP, ON, PAINT, POSITION, SET, TV, VERB  # noqa: E402

FLOOR = 76                 # the skirting's line, percent of the panel's height
WX, WY = 23, 41            # the window's centre
PX, PY = 63, 25            # the pendant's shade
LX = 81                    # the floor lamp
EASE = {"duration": 600}   # a blind moved elsewhere glides; under a finger it lands at once (SPEC 9)
OPEN = {"open": {"$": POSITION, "ease": EASE}}   # the blind's position as the drawing reads it
FINGER = {"min_width": "7mm", "min_height": "7mm"}
COMPACT_HIDES, ROUND_HIDES = _room.hides("compact"), _room.hides("round")
BEAM = {"background_color": PAINT["lit"], "gradient_to": PAINT["floor"], "gradient_direction": "to_bottom",
        "background_opacity": 22}
# linen: the sky shows through it, so a drawn blind is lighter by day than by night
FABRIC = {"background_color": PAINT["fabric"], "gradient_to": "surface_3", "gradient_direction": "to_bottom",
          "background_opacity": 70}
# the sun and moon: millimetres, so round on any glass, larger where the window is
ORB = {"border_radius": 256, "width": "2mm", "height": "2mm",
       "when": {"regular": {"width": "3mm", "height": "3mm"}, "wide": {"width": "5mm", "height": "5mm"}}}

CLASSES = {
    "hit": _room.HIT,
    "glow": {"background_color": PAINT["lit"], "background_opacity": 9, "border_width": 0, "border_radius": 256},
    "lit": {"fill_color": PAINT["lit"], "background_color": PAINT["lit"]},
    "unlit": {"fill_color": PAINT["wood"], "background_color": PAINT["wood"], "stroke_color": "outline", "stroke_width": 1},
    "sofa": {"background_color": PAINT["sofa"], "border_radius": "1mm"},
    "wood": {"background_color": PAINT["wood"], "border_radius": "0.5mm"},
    "wire": {"stroke_color": "outline", "stroke_width": "0.4mm"},
    "seam": {"stroke_color": "surface_3", "stroke_width": 1},
    "frame": {"stroke_color": "surface_3", "stroke_width": "0.6mm"},
    "day": {"background_color": PAINT["sky_day"], "gradient_to": "water", "gradient_direction": "to_bottom"},
    "night": {"background_color": PAINT["sky_night"], "gradient_to": "surface_2", "gradient_direction": "to_bottom"},
    "sun": {"background_color": PAINT["lit"], **ORB},
    "moon": {"background_color": "muted", **ORB},
}


def num(v):
    """A coordinate: a plain number when it is one the schema takes (0 to 100, two decimals), else an expression."""
    return (int(v) if float(v).is_integer() else v) if 0 <= v <= 100 and round(v, 2) == v else {"expr": f"{v:g}"}


def shape(kind, cls, kw, **geometry):
    return {"type": kind, **geometry, **({"class": cls} if cls else {}), **kw}


def rect(x0, y0, x1, y1, cls=None, **kw):
    """A shape box by its corners, in percent of its group."""
    return shape("box", cls, kw, at=[num((x0 + x1) / 2), num((y0 + y1) / 2)], width=f"{x1 - x0}%", height=f"{y1 - y0}%")


def poly(pts, cls=None, kind="polygon", **kw):
    return shape(kind, cls, kw, points=[list(p) for p in pts])


def line(pts, cls, **kw):
    return poly(pts, cls, "line", **kw)


def sized(x, y, w, h, **kw):
    """A box whose place `y` and height `h` are expressions: it follows what they read."""
    return {"type": "box", "at": [x, {"expr": y}], "width": w, "height": {"expr": h}, **kw}


def lit(key):
    """The class pair a fixture's glass switches between with its entity."""
    return {"$": key, "eq": 1, "then": "lit", "else": "unlit"}


def canvas(children, **kw):
    """A `shapes` widget over the whole of its parent."""
    return {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": children, **kw}


def glow(cx, cy, off, **size):
    """A pool of light: a translucent ellipse, gone while `off` holds."""
    return {"type": "box", "class": "glow", "at": [cx, cy], **size, "hidden": {"expr": off}}


def halo(cx, cy, d, off):
    """A ring of light round a fixture, `d` percent of the panel's height across; round on a disc too."""
    return glow(cx, cy, off, style={"width": f"{round(d * 0.66)}%", "height": f"{d}%", "when": {"round": {"width": f"{d}%"}}})


def target(id_, cx, cy, w, h, **kw):
    """A transparent control over the drawing beneath it: at least a finger's width (TOUCH.md 1)."""
    return {"type": "box", "id": id_, "class": "hit", "at": [cx, cy], "width": f"{w}%", "height": f"{h}%", **FINGER, **kw}


def room():
    """Ceiling, floor, furniture, the fixtures and the light they throw: one widget, nothing here takes a finger."""
    k = "(0.55 + 0.45 * b / 100)"   # the pendant's pool grows with its brightness
    ceiling_off, lamp_off = f"{ON[CEILING]} == 0", f"{ON[LAMP]} == 0"
    boards = [line([(x, 0), (round(50 + (x - 50) * 1.9), 100)], "seam", width="100%", height=f"{100 - FLOOR}%",
                   at=[50, (100 + FLOOR) // 2]) for x in (26, 42, 58, 74)]
    return canvas([
        rect(0, 0, 100, 5, style={"background_color": PAINT["ceiling"]}),
        rect(0, FLOOR, 100, 100, style={"background_color": PAINT["floor"]}),
        *boards,
        rect(0, FLOOR - 1, 100, FLOOR + 1, "wood"),
        # the sun through the blind, as deep as the blind is open, by day only
        sized(WX, f"{FLOOR + 1} + open * 0.08", "26%", "open * 0.16%", style=BEAM,
              hidden={"expr": f"min({DAYLIGHT}, open - 3) <= 0"}),
        rect(WX - 15, 60, WX + 15, 63, "wood"),
        rect(PX - 19, 86, PX + 19, 97, style={"background_color": "surface_3", "border_radius": 256}),
        rect(46, 57, 74, 70, "sofa"),
        rect(44, 67, 76, 76, "sofa"),
        rect(42, 62, 47, 76, "sofa"),
        rect(73, 62, 78, 76, "sofa"),
        line([(60, 58), (60, 67)], "wire"),
        rect(PX - 8, 80, PX + 8, 82, "wood"),
        line([(PX - 6, 82), (PX - 6, 89)], "wire"),
        line([(PX + 6, 82), (PX + 6, 89)], "wire"),
        glow(PX, 90, ceiling_off, width={"expr": f"38% * {k}"}, height="10%"),
        # brighter is more rings: a ring for each third of the range
        *(halo(PX, PY + 2, d, f"min({ON[CEILING]}, b - {t}) <= 0") for d, t in ((66, 67), (46, 34), (28, 0))),
        *(halo(LX, 46, d, lamp_off) for d in (40, 24)),
        glow(LX + 2, 77, lamp_off, width="12%", height="4%"),
        # the pendant: canopy, cord, shade, bulb
        rect(PX - 3, 5, PX + 3, 7, "wood"),
        line([(PX, 7), (PX, 18)], "wire"),
        poly([(PX - 3, 18), (PX + 3, 18), (PX + 6, 28), (PX - 6, 28)], lit(ON[CEILING])),
        {"type": "box", "class": lit(ON[CEILING]), "at": [PX, 29], "width": "1.6mm", "height": "1.6mm",
         "style": {"border_radius": 256}},
        # the floor lamp: shade, pole, base
        line([(LX, 50), (LX, 76)], "wire"),
        rect(LX - 3, 75, LX + 3, 77, "wood"),
        poly([(LX - 3, 41), (LX + 3, 41), (LX + 5, 51), (LX - 5, 51)], lit(ON[LAMP])),
    ], binding={"b": {"$": BRIGHTNESS, "ease": {}}, **OPEN})


def window():
    """The window and its blind, drawn; the rail follows `blind.position`, eased when the server moves it."""
    edge = "8 + (100 - open) * 0.82"   # the rail's y in the frame, 8 (open) to 90 (closed)
    seam = line([(0, 50), (100, 50)], "seam", width="84%", height="4%", at=[50, {"expr": "8 + (i + 1) * 82 / 9"}],
                hidden={"expr": f"8 + (i + 1) * 82 / 9 > {edge} - 3"})
    seams = dict(type="repeat", count=8, children=[seam])
    return {"type": "shapes", "id": "window", "at": [WX, WY], "width": "26%", "height": "38%", "children": [
        rect(0, 0, 100, 100, "wood"),
        rect(8, 8, 92, 90, {"$": DAYLIGHT, "eq": 1, "then": "day", "else": "night"}),
        {"type": "box", "class": {"$": DAYLIGHT, "eq": 1, "then": "sun", "else": "moon"}, "at": [72, 40]},
        line([(50, 8), (50, 90)], "frame"),
        line([(8, 49), (92, 49)], "frame"),
        sized(50, "8 + (100 - open) * 0.41", "84%", "(100 - open) * 0.82%", style=FABRIC),
        seams,
        rect(4, 3, 96, 10, "wood"),
        {"type": "box", "class": "wood", "at": [50, {"expr": edge}], "width": "88%", "height": "3%"},
    ], "binding": OPEN}


def controls():
    """The targets, over what they operate: a drag on the glass moves the blind's edge as far as the finger (the drag
    is as tall as the rail's travel) and a hold toggles it; the pendant toggles and the light under it dims."""
    # relative: a hold's release below the slop moves and reports nothing, so the hold sends its toggle alone
    glass = {"type": "box", "id": BLIND, "class": "hit", "at": [WX, WY], "width": "22%", "height": "31%", **FINGER,
             "drag": {"mode": "relative", "y": {"set": POSITION, "min": 0, "max": 100, "step": 1, "direction": "to_top"}},
             "on": {"drag_end": SET[POSITION], "hold": VERB[BLIND]}}
    dimmer = {"type": "box", "id": "dimmer", "at": [PX, 50], "width": "14%", "height": "18%", **FINGER,
              "when": COMPACT_HIDES,
              "drag": {"mode": "relative", "y": {"set": BRIGHTNESS, "min": 1, "max": 100, "step": 1,
                                                 "direction": "to_top", "travel": "20mm"}},
              "on": {"drag_end": SET[BRIGHTNESS]}}
    lights = [target(key, x, y, w, h, checked={"$": ON[key], "eq": 1}, on={"tap": VERB[key]}, **more)
              for key, x, y, w, h, more in ((CEILING, PX, PY, 16, 18, {}), (LAMP, LX, 60, 8, 38, {"when": ROUND_HIDES}))]
    return [glass, dimmer, *lights]


def television():
    """Wall-mounted over its console; the screen shows a picture while playing, a play mark while not."""
    stopped = {"$": ON[TV], "eq": 0}
    body = canvas([
        rect(0, 0, 100, 46, style={"background_color": "bg", "border_radius": "0.8mm", "border_width": 1,
                                  "border_color": "outline"}),
        rect(5, 6, 95, 40, style={"background_color": "accent", "gradient_to": "accent_container",
                                 "gradient_direction": "to_bottom"}, hidden=stopped),
        poly([(10, 40), (38, 18), (62, 40)], style={"fill_color": "accent_container"}, hidden=stopped),
        poly([(40, 40), (68, 14), (92, 40)], style={"fill_color": "on_accent_container"}, hidden=stopped),
        poly([(41, 18), (61, 23), (41, 28)], style={"fill_color": "muted"}, hidden={"$": ON[TV], "eq": 1}),
        rect(46, 46, 54, 62, "wood"),
        rect(0, 62, 100, 100, "wood"),
        line([(50, 66), (50, 96)], "seam"),
    ])
    return target(TV, 94, 57, 10, 38, checked={"$": ON[TV], "eq": 1}, on={"tap": VERB[TV]}, when=COMPACT_HIDES,
                  children=[body])


def build_doc():
    title = {"type": "label", "at": [12, 11], "text": "Living room", "when": ROUND_HIDES,
             "style": {"font": "caption", "color": "muted"}}
    root = {"type": "box", "width": "fill", "height": "fill", "style": {"background_color": PAINT["wall"], "padding": 0},
            "children": [room(), window(), *controls(), television(), title]}
    return {"lumilang": 1, "id": "room_scene", "classes": CLASSES, "root": root}


if __name__ == "__main__":
    SAMPLES = _room.extra("room_scene")   # day, night, all_off, all_on beside the default, the lit evening
    sys.exit(_common.main(__file__, build_doc, _room.SCENES["night"], extra=SAMPLES))
