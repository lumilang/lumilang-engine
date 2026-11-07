#!/usr/bin/env python3
"""Generate room_iso.lumi.json - a living room drawn isometric, and the room's controls.

A cut-away corner room in 2:1 isometric projection: slab, floor and two walls
shaded by the way each face points, the furniture as blocks, all polygons in
one `shapes` widget. Everything is world coordinates put through `iso()`
here, never typed by hand. Over the drawing sit transparent targets: tap the
pendant, the floor lamp or the TV to toggle it, drag the pendant up or down
to dim it, drag the blind up or down the window. The drawing reads the same
keys, so a server's `blind.position` moves the blind as a finger does. Keys
and verbs are _room.py's, shared with room_scene and room_pixel.
"""
import os.path
import sys
from math import ceil, cos, floor, radians, sin, sqrt

sys.path.append(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from _room import BLIND, CEILING, LAMP, TV  # noqa: E402
from _room import BRIGHTNESS, DAYLIGHT, ON, POSITION, SET, VERB  # noqa: E402
from _room import HIT, PAINT, SCENES, extra, hides  # noqa: E402
from _common import main  # noqa: E402
from _values import Val, calc, pick, read  # noqa: E402

# World units: the floor is L x L at z = 0, the back corner at the origin; x runs
# down-right on the glass, y down-left, z up. Walls are H high and T thick, on a slab S deep.
L, H, T, S = 10, 7, 0.45, 0.7
ZK = 1.15   # 2:1 dimetric: one unit up is 1.15 of the half-width an x or y unit moves across

WINDOW = (5.2, 8.8, 2.4, 5.8)      # x0, x1, z0, z1 in the back-right wall (y = 0)
SCREEN = (4.9, 8.5, 2.8, 4.8)      # y0, y1, z0, z1 on the back-left wall (x = 0)
PENDANT = (5.5, 4.5, 5.5)          # the shade's rim, over the rug
CORD_Z = PENDANT[2] + 4.2           # the dimmer's bead: 7 mm plus 2 mm above the shade's target on a 3.5" panel
LAMP_AT = (7.6, 9.3)               # the floor lamp's foot, beside the sofa
LAMP_SHADE = (2.8, 0.8, 3.6, 0.48)  # its shade: rim z and radius, top z and radius

# Faces by the way they point: up, +y (lower left on the glass), +x (lower right).
TOP, LEFT, RIGHT = "surface-3", PAINT["wall"], "surface-2"
CUT, WOOD, FABRIC = "outline", PAINT["wood"], PAINT["fabric"]


def iso(x, y, z=0):
    return (x - y, (x + y) / 2 - ZK * z)


# The drawing's extent in projected units: the slab's corners and the walls' cut tops.
U0, U1 = iso(-T, L)[0] - 0.2, iso(L, -T)[0] + 0.2
V0, V1 = iso(-T, -T, H)[1] - 0.2, iso(L, L, -S)[1] + 0.2
ASPECT = (U1 - U0) / (V1 - V0)
SU, SV = 100 / (U1 - U0), 100 / (V1 - V0)     # a projected unit, in the scene's percent


def pt(x, y, z=0):
    """A world point in the scene box, 0-100 each way, unrounded."""
    u, v = iso(x, y, z)
    return ((u - U0) * SU, (v - V0) * SV)


class Frame:
    """A box in the scene, whole percent and even-sided so its centre is whole too.

    A coordinate is a whole percent of its own box, so a small part draws in a frame
    of its own and keeps its shape; faces that share an edge share a frame."""
    x0, y0, w, h = 0, 0, 100, 100      # the whole scene, given no points

    def __init__(self, pts=()):
        if not pts:
            return
        xs, ys = [p[0] for p in pts], [p[1] for p in pts]
        self.x0, self.y0 = floor(min(xs)), floor(min(ys))
        self.w, self.h = ceil(max(xs)) - self.x0, ceil(max(ys)) - self.y0
        self.w += self.w % 2
        self.h += self.h % 2

    def at(self):
        return [self.x0 + self.w // 2, self.y0 + self.h // 2]

    def local(self, p):
        return [round((p[0] - self.x0) * 100 / self.w), round((p[1] - self.y0) * 100 / self.h)]

    def place(self, node):
        if (self.w, self.h) != (100, 100):
            node.update(at=self.at(), width=f"{self.w}%", height=f"{self.h}%")
        return node


# A polygon's edge: where a 1-bit panel's surfaces all become paper, the room is still drawn.
EDGE = {"stroke-color": "outline", "stroke-width": 1}


def shape(kind, points, paint=None, **kw):
    """A polygon (edged, filled with `paint` or by its class) or a line (`style` gives its stroke)."""
    if kind == "polygon":
        kw.setdefault("style", {**EDGE, **({"fill-color": paint} if paint else {})})
    return {"type": kind, "pts": points, **kw}


def part(*shapes, whole=False):
    """Shapes that share one frame: their points made local to it."""
    fr = Frame([] if whole else [p for s in shapes for p in s["pts"]])
    out = []
    for s in shapes:
        node = {k: v for k, v in s.items() if k != "pts"}
        node["points"] = [fr.local(p) for p in s["pts"]]
        out.append(fr.place(node))
    return out


def lit(key, on, off):
    """A class that follows a 0/1 key."""
    return {"class": [pick(read(key, eq=1), on, off)]}


def arc(x, y, z, r, a0, a1, n):
    """n points round (x, y, z) at radius r, from a0 to a1 degrees, both ends drawn."""
    return [pt(x + r * cos(radians(a)), y + r * sin(radians(a)), z)
            for a in (a0 + (a1 - a0) * k / (n - 1) for k in range(n))]


def ring(x, y, z, r, n):
    return arc(x, y, z, r, 0, 360 - 360 / n, n)


def cone(x, y, z0, r0, z1, r1):
    """A lampshade's outline: the near half of its lower rim r0 at z0, the far half of its upper rim r1 at z1.

    A rim's widest points on the glass are at -45 and 135 degrees; 9 + 7 points, a polygon's 16."""
    return arc(x, y, z0, r0, -45, 135, 9) + arc(x, y, z1, r1, 135, 315, 7)


def shade(x, y, z0, r0, z1, r1, key):
    """A lampshade lit while `key` is 1, its opening dark at the top."""
    return [shape("polygon", cone(x, y, z0, r0, z1, r1), **lit(key, "lamp_on", "shade_off")),
            shape("polygon", ring(x, y, z1, r1, 12), CUT)]


def block(x0, x1, y0, y1, z0, z1, top, left=LEFT, right=RIGHT):
    """A solid block as its three visible faces: the +y face, the +x face and the top."""
    return [shape("polygon", [pt(x0, y1, z1), pt(x1, y1, z1), pt(x1, y1, z0), pt(x0, y1, z0)], left),
            shape("polygon", [pt(x1, y0, z1), pt(x1, y1, z1), pt(x1, y1, z0), pt(x1, y0, z0)], right),
            shape("polygon", [pt(x0, y0, z1), pt(x1, y0, z1), pt(x1, y1, z1), pt(x0, y1, z1)], top)]


def room():
    """Slab, walls, floor and the walls' cut tops, back to front, in the whole scene's frame."""
    return part(
        shape("polygon", [pt(-T, L, H), pt(0, L, H), pt(0, L, 0), pt(L, L, 0), pt(L, L, -S), pt(-T, L, -S)], LEFT),
        shape("polygon", [pt(L, -T, H), pt(L, 0, H), pt(L, 0, 0), pt(L, L, 0), pt(L, L, -S), pt(L, -T, -S)], RIGHT),
        shape("polygon", [pt(0, 0, 0), pt(0, 0, H), pt(0, L, H), pt(0, L, 0)], RIGHT),    # back-left wall faces +x
        shape("polygon", [pt(0, 0, 0), pt(0, 0, H), pt(L, 0, H), pt(L, 0, 0)], LEFT),     # back-right wall faces +y
        shape("polygon", [pt(0, 0), pt(L, 0), pt(L, L), pt(0, L)], TOP),
        shape("polygon", [pt(-T, L, H), pt(-T, -T, H), pt(L, -T, H), pt(L, 0, H), pt(0, 0, H), pt(0, L, H)], CUT),
        whole=True)


def glow(c, w, h, key, grow=""):
    """Light falling on a face: a translucent disc (only a box has opacity), `grow` scaling it by the dimmer."""
    return {"type": "box", "at": [round(c[0]), round(c[1])], "hidden": read(key, eq=0),
            "width": calc(f"{w:.1f}{grow} * 1%"), "height": calc(f"{h:.1f}{grow} * 1%"),
            "style": {"background-color": PAINT["lit"], "background-opacity": 11, "border-radius": 256,
                      "border-width": 0}}   # no hairline where a 1-bit panel has no surface ladder


def floor_light(x, y, r, key, grow=""):
    """A 2:1 disc on the floor, radius r round (x, y)."""
    return glow(pt(x, y), 2 * sqrt(2) * r * SU, sqrt(2) * r * SV, key, grow)


def walls_light():
    """The pendant washing both walls: soft circles, three deep, so no edge reads as a shape."""
    x, y, _ = PENDANT
    out = []
    for r in (2.6, 1.8, 1.0):
        for c in (pt(x, 0, 4.4), pt(0, y, 4.4)):
            out.append(glow(c, 2 * r * SU, 2 * r * SV, ON[CEILING], " * dim"))
    return out


def window():
    """Frame, sky and sill in the back-right wall; the blind hangs from the head to `drop`."""
    x0, x1, z0, z1 = WINDOW
    f, xm = 0.18, (x0 + x1) / 2
    glass = [pt(x0, 0, z0), pt(x0, 0, z1), pt(x1, 0, z1), pt(x1, 0, z0)]
    fr = Frame(glass)
    tl, tr = fr.local(glass[1]), fr.local(glass[2])
    hz = ZK * (z1 - z0) * SV * 100 / fr.h / 100       # the blind's drop per point of `drop`, in the frame's percent
    def at(share):      # a line across the blind, `share` of the way from its head to its edge
        return [{"x": p[0], "y": calc(f"{p[1]} + drop * {hz * share:.4f}")} for p in (tr, tl)]
    edge = at(1)
    blind = [fr.place({"type": "polygon", "points": [tl, tr, *edge], "style": {"fill-color": FABRIC}}),
             *(fr.place({"type": "line", "points": at(k / 4), "style": {"stroke-color": "bg", "stroke-width": 1}})
               for k in (1, 2, 3)),     # folds, so a drawn blind never reads as a lit pane
             fr.place({"type": "line", "points": edge, "style": {"stroke-color": "bg", "stroke-width": "0.5mm"}})]
    return part(
        shape("polygon", [pt(x0 - f, 0, z0 - f), pt(x0 - f, 0, z1 + f), pt(x1 + f, 0, z1 + f), pt(x1 + f, 0, z0 - f)], WOOD),
        shape("polygon", glass, **lit(DAYLIGHT, "sky_day", "sky_night")),
        shape("line", [pt(xm, 0, z0), pt(xm, 0, z1)], style={"stroke-color": WOOD, "stroke-width": 2}),
        *block(x0 - 0.3, x1 + 0.3, 0, 0.45, z0 - 0.3, z0 - f, TOP),
    ) + blind + part(*block(x0 - 0.1, x1 + 0.1, 0, 0.3, z1 - 0.05, z1 + 0.25, WOOD))   # the roller the blind hangs from


def tv():
    """A media console, and the screen on the wall above it: lit while `tv.playing`."""
    y0, y1, z0, z1 = SCREEN
    return part(*block(0, 1.2, y0 - 0.3, y1 + 0.3, 0, 1.1, WOOD)) + part(
        *block(0, 0.12, y0 - 0.15, y1 + 0.15, z0 - 0.15, z1 + 0.15, "outline", "outline", "outline"),
        shape("polygon", [pt(0.12, y0, z0), pt(0.12, y0, z1), pt(0.12, y1, z1), pt(0.12, y1, z0)],
              **lit(ON[TV], "screen_on", "screen_off")))


RUG = part(shape("polygon", [pt(3.3, 2.3), pt(7.7, 2.3), pt(7.7, 6.7), pt(3.3, 6.7)], "surface-2"), whole=True)  # namecheck: ok a rug is a whole word


def sofa():
    """A sofa facing the TV: scenery, not a control."""
    seat, x0, x1, y0, y1 = PAINT["sofa"], 8.2, 9.9, 3.8, 8.8
    return part(*block(x0, x1, y0, y0 + 0.5, 0, 1.4, seat),              # far arm
                *block(x0, x1 - 0.6, y0 + 0.5, y1 - 0.5, 0, 0.8, seat),  # seat
                *block(x1 - 0.6, x1, y0 + 0.5, y1 - 0.5, 0, 1.9, seat),  # back
                *block(x0, x1, y1 - 0.5, y1, 0, 1.4, seat))              # near arm


def floor_lamp():
    x, y = LAMP_AT
    return part(shape("polygon", ring(x, y, 0.08, 0.6, 16), WOOD),
                shape("line", [pt(x, y, 0.1), pt(x, y, LAMP_SHADE[0])], style={"stroke-color": CUT, "stroke-width": 2}),
                *shade(x, y, *LAMP_SHADE, ON[LAMP]))


def pendant():
    """The ceiling light: its cord runs off the top of the picture, a bead on it where the dimmer is gripped."""
    x, y, z = PENDANT
    cord_top = (iso(x, y)[1] - V0) / ZK
    return part(shape("line", [pt(x, y, z + 0.9), pt(x, y, cord_top)], style={"stroke-color": CUT, "stroke-width": 1}),
                *shade(x, y, z, 1.2, z + 0.9, 0.35, ON[CEILING])) + part(
                shape("polygon", ring(x, y, CORD_Z, 0.22, 10), None, **lit(ON[CEILING], "lamp_on", "shade_off")))


CLASSES = {
    "hit": HIT,
    "sky_day": {"fill-color": PAINT["sky_day"]}, "sky_night": {"fill-color": PAINT["sky_night"]},
    "lamp_on": {"fill-color": PAINT["lit"]}, "shade_off": {"fill-color": WOOD},
    "screen_on": {"fill-color": "accent"}, "screen_off": {"fill-color": "bg"},
}


def target(pts, node_id, **node):
    """A transparent box over the drawn part, grown round its centre to a finger's width, its press shown."""
    return Frame(pts).place({"type": "box", "id": node_id, "class": "hit", "min-width": "7mm", "min-height": "7mm",
                             **node})


def pull(key, **part):
    """A relative upright drag on a 0-100 `key`: the value moves as far as the finger, up for more."""
    return {"mode": "relative", "y": {"set": key, "step": 1, "min": 0, "max": 100, "direction": "to-top", **part}}


def targets():
    x0, x1, z0, z1 = WINDOW
    y0, y1, s0, s1 = SCREEN
    lx, ly = LAMP_AT
    px, py, pz = PENDANT
    # the window's upright span: a relative drag over it moves the edge as far as the finger (a tap does nothing, a hold toggles)
    cx, cy = pt((x0 + x1) / 2, 0, (z0 + z1) / 2)
    hw, hh = (x1 - x0) / 2 * SU, ZK * (z1 - z0) / 2 * SV
    small = {"when": hides("round")}     # a round face has room for one target 7 mm clear of the rest
    cord = pt(px, py, CORD_Z)
    return [
        target([pt(0.12, y, z) for y in (y0 - 0.15, y1 + 0.15) for z in (s0 - 0.15, s1 + 0.15)], TV,
               checked=read(ON[TV], eq=1), on={"tap": VERB[TV]}, **small),
        target(cone(lx, ly, *LAMP_SHADE), LAMP, checked=read(ON[LAMP], eq=1), on={"tap": VERB[LAMP]},
               **small),
        target([(cx - hw, cy - hh), (cx + hw, cy + hh)], BLIND,
               drag=pull(POSITION),
               on={"drag-end": SET[POSITION], "hold": VERB[BLIND]}, **small),
        target(cone(px, py, pz, 1.2, pz + 0.9, 0.35), CEILING, checked=read(ON[CEILING], eq=1),
               on={"tap": VERB[CEILING]}),
        # the cord above the shade dims it: a hold beside the tap would fire the tap too on release
        target([(cord[0] - 1, cord[1] - 1), (cord[0] + 1, cord[1] + 1)], "cord",
               drag=pull(BRIGHTNESS, travel="20mm"),
               on={"drag-end": SET[BRIGHTNESS]}, when=hides("compact")),
    ]


def readout(name, text):
    if isinstance(text, str) and not isinstance(text, Val):
        text = {"$": text, "step": 1, "min": 0, "max": 100}     # a 0-100 key, read whole
    name = {"type": "label", "text": name, "style": {"font": "caption", "color": "muted"}}
    value = {"type": "label", "text": text, "style": {"font": "label", "text-align": "end"}}
    return {"type": "row", "width": "fill", "gap": "1mm", "children": [name, {"type": "spacer"}, value]}


def side():
    """What the picture shows, in words: the reading a still or 1-bit panel keeps."""
    def onoff(key, on="On"):
        return pick(read(key, eq=1), on, "Off")
    rows = [{"type": "label", "text": "Living room", "style": {"font": "title"}},
            readout("Ceiling", onoff(ON[CEILING])), readout("Brightness", BRIGHTNESS),
            readout("Blind open", POSITION), readout("Lamp", onoff(ON[LAMP])), readout("TV", onoff(ON[TV], "Playing"))]
    return {"type": "col", "width": "fill", "gap": "1.5mm", "children": rows, "when": hides("compact")}


# The panel each size class sizes the scene for: width, height, dpi (the five boards; both round ones are square).
BOARDS = {"regular": (480, 320, 165), "compact": (320, 240, 167), "wide": (800, 480, 133), "round": (240, 240, 188)}
PAD_MM = 1.5


def scene_size(cls):
    """The scene box's share of the root's content box, at the drawing's own aspect (a box has none of its own)."""
    w, h, dpi = BOARDS[cls]
    if cls == "round":
        return "90%", f"{round(90 / ASPECT)}%"     # the room's outline is a hexagon: its corners stay on the disc
    pad = ceil(PAD_MM * dpi / 25.4)
    return f"{round((h - 2 * pad) * ASPECT * 100 / (w - 2 * pad))}%", "100%"


def build_doc():
    pool = [floor_light(*PENDANT[:2], r, ON[CEILING], " * dim") for r in (2.4, 1.7, 1.0)]
    drawing = (room() + walls_light() + RUG + pool + [floor_light(*LAMP_AT, 1.3, ON[LAMP])]
               + window() + tv() + sofa() + floor_lamp() + pendant())
    shapes = {"type": "shapes", "width": "100%", "height": "100%",
              "binding": {"drop": {"expr": f"100 - {POSITION}", "ease": {}},
                          "dim": {"expr": f"(35 + {BRIGHTNESS} * 0.65) / 100", "ease": {}}},
              "children": drawing}
    w, h = scene_size("regular")
    when = {cls: dict(zip(("width", "height"), scene_size(cls))) for cls in ("compact", "wide", "round")}
    scene = {"type": "box", "id": "room", "width": w, "height": h, "padding": 0, "when": when,
             "children": [shapes, *targets()]}
    root = {"type": "row", "width": "fill", "height": "fill", "padding": f"{PAD_MM}mm", "gap": "2mm",
            "align": "center", "justify": "center", "when": {"round": {"padding": 0}},
            "children": [scene, side()]}
    return dict(lumilang=1, id="room_iso", classes=CLASSES, root=root)


if __name__ == "__main__":
    status = main(__file__, build_doc, SCENES["night"], extra=extra("room_iso"))
    sys.exit(status)
