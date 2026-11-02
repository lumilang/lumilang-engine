#!/usr/bin/env python3
"""Generate room_glass.lumi.json - room_scene's living room in the Glass look: frosted parts over a soft glow wallpaper.

Three layers, back to front: a cached wall (the glow wallpaper, the floor slab and every part that never changes),
the light (the glows the fixtures throw, the window and blind, the shades and the TV screen: one shapes widget and
three glow images whose looks follow state), then the targets over what they operate. The contract (ids, keys,
verbs, sample states) is _room.py's; the targets, their sizes and what each board drops are room_scene's.
Tokens only and one document for dark and light: the Glass look comes from the `lumen` theme message beside it.
"""
import base64
import pathlib
import sys

sys.path.append(str(pathlib.Path(__file__).resolve().parent.parent))
import _common  # noqa: E402
import _room  # noqa: E402
from _room import BRIGHTNESS, CEILING, DAYLIGHT, FINGER, LAMP, ON, POSITION, TV, VERB, canvas, lit  # noqa: E402

FLOOR = 70                 # the wall meets the floor slab, percent of the panel's height
WX, WY, WW, WH = 23, 38, 26, 40   # the window: centre and size
PX, PY = 63, 22            # the pendant's shade
LX = 81                    # the floor lamp
TX, TW = 93.5, 5.5             # the TV: centre and half its width
EASE = {"duration": 600}   # a blind moved elsewhere glides; under a finger it lands at once (SPEC 9)
COMPACT_HIDES, ROUND_HIDES = _room.hides("compact"), _room.hides("round")
RIM = {"border-width": 1, "border-color": "outline"}   # the glass edge: lighter than the pane in dark, darker in light
# frosted glass: lighter at its top edge in both modes (surface-1 over bg is the lighter in dark and in light)
FROST = {"background-color": "surface-1", "gradient-to": "bg", "gradient-direction": "to-bottom"}


def glow_a8(n=64):
    """A soft disc as one LVGL A8 image: opaque to 15 % of its radius, gone by 75 %, smoothstep between."""
    px = bytearray()
    for y in range(n):
        for x in range(n):
            r = ((x - (n - 1) / 2) ** 2 + (y - (n - 1) / 2) ** 2) ** 0.5 / (n / 2)
            t = min(max((r - 0.15) / 0.6, 0.0), 1.0)
            px.append(round(255 * (1 - t * t * (3 - 2 * t))))
    head = bytes([0x19, 0x0E, 0, 0]) + n.to_bytes(2, "little") * 3 + bytes(2)   # magic, A8, w, h, stride
    return base64.b64encode(head + px).decode()


CLASSES = {
    "hit": _room.HIT,
    "glass": {**FROST, "background-opacity": 55, **RIM, "border-radius": "1.5mm"},
    "tinted": {"background-color": "accent-container", "gradient-to": "bg", "gradient-direction": "to-bottom",
               "background-opacity": 80, **RIM, "border-radius": "2mm"},
    "shadow": {"background-color": "bg", "background-opacity": 45, "border-radius": 256},
    "wire": {"stroke-color": "outline", "stroke-width": "0.5mm"},
    "rim": {"stroke-color": "outline", "stroke-width": 1},
    "leaf": {"fill-color": "grass", "opacity": 85},
    "lit": {"fill-color": "light", "background-color": "light"},
    "unlit": {"fill-color": "surface-3", "background-color": "surface-3", "stroke-color": "outline", "stroke-width": 1},
    "day": {"background-color": "cool", "gradient-to": "water", "gradient-direction": "to-bottom"},
    "night": {"background-color": "bg", "gradient-to": "accent-container", "gradient-direction": "to-bottom"},
    "daylight": {"background-color": "cool", "background-opacity": 7, "border-radius": 256},
    "moonlight": {"background-color": "shade", "background-opacity": 6, "border-radius": 256},
    "pool": {"background-color": "light", "background-opacity": 10, "border-radius": 256},
    "sun": {"background-color": "light", "border-radius": 256, "width": "3mm", "height": "3mm"},
    "moon": {"background-color": "muted", "border-radius": 256, "width": "3mm", "height": "3mm"},
}


def num(v):
    """A coordinate: a plain number when the schema takes it (0 to 100, two decimals), else an expression."""
    return (int(v) if float(v).is_integer() else v) if 0 <= v <= 100 and round(v, 2) == v else {"expr": f"{v:g}"}


def rect(x0, y0, x1, y1, cls=None, **kw):
    """A shape box by its corners, in percent of its group."""
    return {"type": "box", "at": [num((x0 + x1) / 2), num((y0 + y1) / 2)], "width": f"{x1 - x0:g}%",
            "height": f"{y1 - y0:g}%", **({"class": cls} if cls else {}), **kw}


def poly(pts, cls=None, kind="polygon", **kw):
    return {"type": kind, "points": [list(p) for p in pts], **({"class": cls} if cls else {}), **kw}


def line(pts, cls, **kw):
    return poly(pts, cls, "line", **kw)


def glow(id_, tint, x, y, w, h, level):
    """A soft glow image whose `level` (0 to 100) picks one of four looks, rather than rebuilding it."""
    return {"type": "glow", "id": id_, "tint": tint, "at": [x, y], "width": f"{w}%", "height": f"{h}%", "level": level}


COMPONENTS = {"glow": {
    "params": {"tint": None, "level": None},
    "root": {"type": "image", "src": {"data": glow_a8()}, "alt": "glow", "fit": "fill", "tint": {"param": "tint"},
             "style": {"opacity": 0},
             # snapped: a fade repaints the scaled glows every frame it runs, 7x a toggle's cost
             "while": [{"expr": f"level >= {at}", "opacity": op, "duration": 0}
                       for at, op in ((1, 30), (34, 50), (67, 70), (100, 100))]}}}


def shell():
    """Everything that never changes, drawn once into the cache: the floor slab and the furniture on it."""
    return canvas([
        rect(0, FLOOR, 100, 100, "glass", style={"border-radius": 0}),
        line([(0, FLOOR), (100, FLOOR)], "rim"),
        # contact shadows, on the slab and under what stands on it
        rect(0, 76, 8, 80, "shadow"), rect(39, 74, 79, 79, "shadow"), rect(48, 90, 74, 95, "shadow"), rect(LX - 5, 77, LX + 5, 80, "shadow"),
        rect(TX - TW - 1, 74, 100, 78, "shadow"),
        # the sofa: back, seat, arms
        rect(45, 50, 73, 64, "tinted"), rect(43, 61, 75, 74, "tinted"),
        rect(41, 55, 46, 75, "tinted"), rect(72, 55, 77, 75, "tinted"),
        # the coffee table: legs, then the glass top
        line([(52, 84), (52, 92)], "wire"), line([(70, 84), (70, 92)], "wire"),
        rect(49, 81, 73, 85, "glass"),
        # the pendant's canopy and cord
        rect(PX - 3, 0, PX + 3, 3, "glass"),
        line([(PX, 3), (PX, PY - 5)], "wire"),
        # the TV: its console, then the frame the screen sits in
        rect(TX - TW - 1, 62, 100, 76, "glass"),
        line([(TX, 63), (TX, 75)], "rim"),
        rect(TX - TW, 31, TX + TW, 47, "glass", style={"background-color": "bg", "background-opacity": 85}),
    ])


def wall():
    """The wallpaper and the room's shell: an opaque surface nothing inside changes, so the panel keeps a copy."""
    # on the slab and the far wall, at half strength, so the light the room throws (the window's too) stays its own;
    # inside the panel, as every widget is (a disc is transparent past three quarters of its radius)
    paper = [glow("wa", "accent", 20, 86, 40, 28, 50), glow("wb", "shade", 74, 30, 50, 60, 50),
             glow("wc", "water", 62, 86, 76, 28, 50)]
    return {"type": "box", "id": "wall", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "cache": True,
            "style": {"background-color": "accent-container", "gradient-to": "bg", "gradient-direction": "to-bottom"},
            "children": [*paper, shell()]}


def light():
    """What state changes, back to front: the glows the fixtures throw, the window and its blind, the shades,
    the light on the table and the floor, and the TV's screen."""
    open_ = "8 + (100 - open) * 0.84"   # the blind's rail, 8 (open) to 92 (closed), percent of the pane's frame
    x0, x1, y0, y1 = WX - WW / 2, WX + WW / 2, WY - WH / 2, WY + WH / 2
    fy = lambda v: f"{y0} + ({v}) * {WH / 100:g}"   # noqa: E731  a y in the frame's percent, as the panel's
    stopped = {"$": ON[TV], "eq": 0}
    seam = line([(x0 + 2, 0), (x1 - 2, 0)], None, style={"stroke-color": "surface-3", "stroke-width": 1},
                at=[50, {"expr": fy("8 + (i + 1) * 84 / 9")}], height="1%",
                hidden={"expr": f"8 + (i + 1) * 84 / 9 > {open_} - 3"})
    shapes = canvas([
        # the light the window lets in, a ring for each third the blind is open: shapes, not a glow image, because
        # the blind moves under it and a scaled image repaints whole under every frame of that (2.4x the glide)
        *(rect(x0 - d, y0 - 1.5 * d, x1 + d, y1 + 1.5 * d, {"$": DAYLIGHT, "eq": 1, "then": "daylight", "else": "moonlight"},
               hidden={"expr": f"{POSITION} <= {t}"}) for d, t in ((8, 66), (5, 33), (2, 0))),
        # the window: a frosted frame, the sky, sun or moon, the blind over it, the rail
        rect(x0, y0, x1, y1, "glass"),
        rect(x0 + 1.5, y0 + 3, x1 - 1.5, y1 - 3, {"$": DAYLIGHT, "eq": 1, "then": "day", "else": "night"}),
        {"type": "box", "class": {"$": DAYLIGHT, "eq": 1, "then": "sun", "else": "moon"}, "at": [x1 - 7, y0 + 16]},
        line([(WX, y0 + 3), (WX, y1 - 3)], "rim"),
        {"type": "box", "class": "glass", "at": [WX, {"expr": fy("8 + (100 - open) * 0.42")}],
         "width": f"{WW - 3:g}%", "height": {"expr": f"(100 - open) * {0.84 * WH / 100:g}%"},
         "style": {"background-color": "surface-1", "gradient-to": "surface-3", "background-opacity": 88,
                   "border-width": 0, "border-radius": 0}},
        {"type": "repeat", "count": 8, "children": [seam]},
        {"type": "box", "class": "glass", "at": [WX, {"expr": fy(open_)}], "width": f"{WW + 1:g}%", "height": "3%"},
        # in front of that light: a plant in a glass pot, in the corner beside the window
        poly([(2, 56), (4, 68), (0, 68)], "leaf"), poly([(4, 52), (6, 68), (2, 68)], "leaf"),
        poly([(7, 57), (8, 68), (4, 68)], "leaf"),
        rect(1, 67, 7, 78, "glass"),
        # the pendant's shade and bulb, its light on the table top
        rect(PX - 9, 81, PX + 9, 84, style={"background-color": "light", "background-opacity": 28, "border-radius": 256},
             hidden={"expr": f"{ON[CEILING]} == 0"}, width={"expr": "18% * (0.5 + 0.5 * b / 100)"}),
        poly([(PX - 3, PY - 5), (PX + 3, PY - 5), (PX + 7, PY + 5), (PX - 7, PY + 5)], lit(ON[CEILING])),
        {"type": "box", "class": lit(ON[CEILING]), "at": [PX, PY + 6], "width": "1.6mm", "height": "1.6mm",
         "style": {"border-radius": 256}},
        # the floor lamp: its pool on the slab and its reflection, clear of everything in front; then pole, base, shade
        # nested ellipses at a tenth each: a pool whose edge steps off softly, as a halo's rings do
        *(rect(LX - w, 80 - h, LX + w, 80 + h, "pool", hidden={"expr": f"{ON[LAMP]} == 0"})
          for w, h in ((8, 3), (5.5, 2), (3, 1))),
        rect(LX - 1, 82, LX + 1, 94, hidden={"expr": f"{ON[LAMP]} == 0"},
             style={"background-color": "light", "gradient-to": "surface-1", "gradient-direction": "to-bottom",
                    "background-opacity": 18, "border-radius": 256}),
        line([(LX, 44), (LX, 77)], "wire"),
        rect(LX - 3.5, 76, LX + 3.5, 79, "glass"),
        poly([(LX - 3, 36), (LX + 3, 36), (LX + 5, 45), (LX - 5, 45)], lit(ON[LAMP])),
        # the TV's screen: a picture while playing, a play mark while not
        rect(TX - TW + 0.5, 32, TX + TW - 0.5, 46, hidden=stopped,
             style={"background-color": "accent", "gradient-to": "accent-container", "gradient-direction": "to-bottom"}),
        poly([(TX - 4.5, 46), (TX - 1, 38), (TX + 2.5, 46)], hidden=stopped, style={"fill-color": "accent-container"}),
        poly([(TX, 46), (TX + 2.5, 36), (TX + 5, 46)], hidden=stopped, style={"fill-color": "on-accent-container"}),
        poly([(TX - 1.5, 35), (TX + 2, 39), (TX - 1.5, 43)], hidden={"$": ON[TV], "eq": 1}, style={"fill-color": "muted"}),
    ], binding={"b": {"$": BRIGHTNESS, "ease": {}}, "open": {"$": POSITION, "ease": EASE}})
    glows = [
        glow("gp", "light", PX, PY + 4, 34, 46, {"expr": f"{ON[CEILING]} * {BRIGHTNESS} * 0.7"}),
        glow("gl", "light", LX, 41, 24, 36, {"expr": f"{ON[LAMP]} * 70"}),
        glow("gt", "accent", TX - 2, 38, 16, 40, {"expr": f"{ON[TV]} * 50"}),
    ]
    return [*glows, shapes]


def controls():
    """The targets over what they operate, room_scene's: the window's blind, the light under the pendant, the
    pendant, the lamp and the TV, each at least a finger's width."""
    def target(key, x, y, w, h, **more):
        return {"type": "box", "id": key, "class": "hit", "at": [x, y], "width": f"{w}%", "height": f"{h}%", **FINGER,
                "checked": {"$": ON[key], "eq": 1}, "on": {"tap": VERB[key]}, **more}
    return [_room.blind(WX, WY, f"{WW - 2}%", f"{round(WH * 0.84)}%"), _room.dimmer(PX, 50),
            target(CEILING, PX, PY + 3, 16, 18), target(LAMP, LX, 60, 8, 38, when=ROUND_HIDES),
            target(TV, TX, 50, 10, 50, when=COMPACT_HIDES)]


def build_doc():
    chip = {"type": "box", "at": [16, 7], "when": ROUND_HIDES, "class": "glass",
            "style": {"background-opacity": 75, "border-radius": 256, "padding": "1mm", "width": "hug", "height": "hug"},
            "children": [{"type": "label", "text": "Living room", "style": {"font": "label", "color": "fg"}}]}
    root = {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0},
            "children": [wall(), *light(), *controls(), chip]}
    return {"lumilang": 1, "id": "room_glass", "components": COMPONENTS, "classes": CLASSES, "root": root}


if __name__ == "__main__":
    SAMPLES = _room.extra("room_glass")   # day, night, all_off, all_on beside the default, the lit evening
    sys.exit(_common.main(__file__, build_doc, _room.SCENES["night"], extra=SAMPLES))
