#!/usr/bin/env python3
"""Generate excavator.lumi.json: a crawler excavator's working screen.

The machine stands in a cut of earth, drawn from the side. Three joint angles in state (`boom_deg`, `arm_deg`,
`bucket_deg`) pose the boom, the arm and the bucket: each part is one drawing in its own box, placed by `at` and
turned by `rotate`, both expressions of the eased angles in the scene's `binding`. A finger turns a part about its
pin; the reach and the depth of the bucket's teeth are measured on the drawing, and the load in the bucket is held
against the rated load at that reach, which falls as the arm goes out.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

# ---- the machine, in metres: x forward from the slew axis, y up from the ground -------------------------------
FOOT = (1.0, 1.6)            # the boom's foot pin
BOOM, ARM, TEETH = 5.0, 2.5, 1.25   # foot to arm pin, arm pin to bucket pin, bucket pin to the teeth
RANGES = {"boom_deg": (-30, 50), "arm_deg": (35, 160), "bucket_deg": (0, 150), "slew_deg": (-180, 180)}
RATED = 24                   # t·m: the rated load at a reach is RATED / reach, at most 6 t
WORLD = (-3.0, 9.9, -4.8, 7.4)   # the scene shows x from, x to, y from, y to
POSE_EASE = {"duration": 900, "timing-function": "ease-in-out"}

TEXT = {
    "en": {"reach": "Reach", "depth": "Depth", "height": "Height", "load": "Load in the bucket", "of": "of",
           "rated": "rated at this reach", "limit": "limit", "slew": "Slew", "left": "to the left", "right": "to the right",
           "fuel": "Fuel", "oil": "Oil", "hours": "Hours", "transport": "Transport position", "transport_short": "Transport",
           "ok": "Within limits", "over": "Overload", "hot": "Hydraulic oil hot", "low": "Fuel low",
           "over_d": "Pull the arm in", "hot_d": "Let the machine idle", "low_d": "Refuel soon",
           "ok_d": "Drag boom, arm or bucket", "machine": "Excavator 14 t"},
    "de": {"reach": "Reichweite", "depth": "Tiefe", "height": "Höhe", "load": "Last in der Schaufel", "of": "von",
           "rated": "zulässig bei dieser Reichweite", "limit": "Grenze", "slew": "Schwenk", "left": "nach links",
           "right": "nach rechts", "fuel": "Tank", "oil": "Öl", "hours": "Stunden",
           "transport": "Transportstellung", "transport_short": "Transport", "ok": "Alles im Rahmen", "over": "Überlast", "hot": "Hydrauliköl heiß",
           "low": "Kraftstoff knapp", "over_d": "Arm einziehen", "hot_d": "Maschine im Leerlauf lassen",
           "low_d": "Bald tanken", "ok_d": "Ausleger, Arm, Schaufel", "machine": "Bagger 14 t"},
}

# ---- colours: one light from the upper left; the machine's amber is the only accent ----------------------------
AMBER, AMBER_LIT, AMBER_SHADE = "#e0a035", "#f3c46c", "#a8711f"
STEEL, STEEL_LIT, RUBBER, CHROME = "#30353c", "#4a525b", "#1b1e22", "#d3d9de"
SKY, SKY_LOW, EARTH, EARTH_LIT, EARTH_DEEP, CUT = "#1a2330", "#33404d", "#5a4634", "#7a6049", "#3e3126", "#141b24"
INK, DIM, PANEL, RED = "#efe8da", "#97a1ab", "#11161c", "#e5483a"


def f(number):
    """A number as the document writes it: at most two decimals (lumilangcheck refuses a third in a coordinate)."""
    text = f"{number:.2f}".rstrip("0").rstrip(".")
    return "0" if text in ("-0", "") else text


class Scene:
    """Metres onto percent of the scene group, laid out at `width` x `height` px."""

    def __init__(self, width, height, view=WORLD):
        x0, x1, y0, y1 = self.view = view
        self.width, self.height = width, height
        self.scale = min(width / (x1 - x0), height / (y1 - y0))   # px a metre
        self.left = (width - (x1 - x0) * self.scale) / 2 - x0 * self.scale
        self.top = (height - (y1 - y0) * self.scale) / 2 + y1 * self.scale

    def x(self, metres):
        return (self.left + metres * self.scale) / self.width * 100

    def y(self, metres):
        return (self.top - metres * self.scale) / self.height * 100

    def at(self, x, y):
        return [round(self.x(x), 2), round(self.y(y), 2)]

    def ex(self, terms, constant=0.0):
        """A coordinate of x as a value: `terms` are (metres, trig) pairs, e.g. (5, 'cos(b)')."""
        return self._expr(self.x(constant), self.scale / self.width * 100, terms)

    def ey(self, terms, constant=0.0):
        return self._expr(self.y(constant), -self.scale / self.height * 100, terms)

    @staticmethod
    def _expr(base, per_metre, terms):
        out = f(base)
        for metres, trig in terms:
            k = metres * per_metre
            out += f"{'+' if k >= 0 else '-'}{f(abs(k))}*{trig}"
        return "{" + out + "}"

    def wide(self, metres):
        return f"{f(metres * self.scale / self.width * 100)}%"

    def tall(self, metres):
        return f"{f(metres * self.scale / self.height * 100)}%"


# The arm's chain in metres, written over the scene binding's eased angles b, a and c, or outside the scene (the drags,
# the readings) over the state keys themselves. A binding entry may not read another, so each place writes its chain out.
EASED = {"b": "b", "a": "a", "c": "c"}
STATE = {"b": "boom_deg", "a": "arm_deg", "c": "bucket_deg"}


def term(metres, trig):
    return "" if metres == 0 else f"{'+' if metres > 0 else '-'}{f(abs(metres))}*{trig}"


def frame_angle(frame, names):
    """Each frame's world angle, counter-clockwise, and the sign that turns b+a into b+a-180."""
    b, a, c = names["b"], names["a"], names["c"]
    return {"boom": (1, b), "arm": (-1, f"{b}+{a}"), "bucket": (-1, f"{b}+{a}-{c}")}[frame]


def pin(frame, names=EASED):
    """The pin a frame turns about, in metres."""
    b, a = names["b"], names["a"]
    x, y = f(FOOT[0]) + term(BOOM, f"cos({b})"), f(FOOT[1]) + term(BOOM, f"sin({b})")
    if frame == "boom":
        return f(FOOT[0]), f(FOOT[1])
    if frame == "arm":
        return x, y
    return x + term(-ARM, f"cos({b}+{a})"), y + term(-ARM, f"sin({b}+{a})")


def point(frame, u, v, names=EASED):
    """A point fixed to `frame` at (u along it, v across it) metres from its pin, in metres."""
    sign, angle = frame_angle(frame, names)
    x, y = pin(frame, names)
    return (x + term(sign * u, f"cos({angle})") + term(-sign * v, f"sin({angle})"),
            y + term(sign * u, f"sin({angle})") + term(sign * v, f"cos({angle})"))


def binding():
    """The scene's eased angles: a pose the server sends, or the transport tap, sweeps the arm round its pins."""
    return {"b": {"$": "boom_deg", "ease": POSE_EASE}, "a": {"$": "arm_deg", "ease": POSE_EASE},
            "c": {"$": "bucket_deg", "ease": POSE_EASE}}


def tip():
    """The teeth, in metres."""
    return point("bucket", TEETH + 0.1, 0)


def place(scene, x, y):
    """Metres, fixed or as expressions, onto the scene's percent."""
    if isinstance(x, (int, float)):
        return scene.at(x, y)
    kx, ky = scene.scale / scene.width * 100, scene.scale / scene.height * 100
    return ["{" + f"{f(scene.x(0))}+{f(kx)}*({x})" + "}", "{" + f"{f(scene.y(0))}-{f(ky)}*({y})" + "}"]


def at_point(scene, frame, u, v):
    x, y = place(scene, *point(frame, u, v))
    return {"x": x, "y": y}


def part(scene, frame, side, centre, outline, look):
    """A rigid part: `outline` in metres of its own frame, drawn in a square box `side` metres wide whose centre sits
    at `centre` (u, v) of the frame and turns with it."""
    def local(u, v):
        return [f(50 + (u - centre[0]) / side * 100), f(50 - (v - centre[1]) / side * 100)]
    turn = "{-b}" if frame == "boom" else ("{180-b-a}" if frame == "arm" else "{180-b-a+c}")
    node = {"type": "path", "class": look, "width": scene.wide(side), "height": scene.tall(side),
            "at": at_point(scene, frame, *centre), "rotate": turn}
    node["d"] = " ".join(cmd if isinstance(cmd, str) else " ".join(local(*cmd)) for cmd in outline)
    return node


def spot(frame_point):
    """(frame, u, v) or a fixed (x, y), in metres."""
    return point(*frame_point) if len(frame_point) == 3 else frame_point


CYLINDERS = [   # base, rod end, barrel length (m), barrel look, rod look: the boom's, the arm's and the bucket's
    ((1.36, 1.12), ("boom", 2.1, 0.06), 1.45, "barrel", "rod"),
    (("boom", 2.45, 1.12), ("arm", -0.56, 0.35), 1.25, "barrel", "rod"),
    (("arm", 0.15, 0.38), ("bucket", -0.16, -0.12), 1.05, "barrel_thin", "rod_thin"),
]


def spot(frame_point):
    """(frame, u, v) or a fixed (x, y), in metres."""
    return point(*frame_point) if len(frame_point) == 3 else tuple(f(v) for v in frame_point)


def cylinder(scene, n):
    """The chrome rod from the base to the rod's end, and over it a barrel of fixed length turned towards that end."""
    base, rod_end, length, barrel, rod = CYLINDERS[n]
    (bx, by), (ex, ey) = spot(base), spot(rod_end)
    turn = "{" + f"-atan2({ey}-({by}),{ex}-({bx}))" + "}"
    reach = round(50 + length / (2 * length + 0.4) * 100, 2)
    centre = place(scene, bx, by)
    return [{"type": "line", "class": rod, "points": [centre, place(scene, ex, ey)]},
            {"type": "line", "class": barrel, "width": scene.wide(2 * length + 0.4), "height": scene.tall(2 * length + 0.4),
             "at": {"x": centre[0], "y": centre[1]}, "rotate": turn, "points": [[50, 50], [reach, 50]]}]


def rect(scene, look, x0, y0, x1, y1):
    """A box between two corners in metres, cut to the scene."""
    left, right = max(0.0, scene.x(x0)), min(100.0, scene.x(x1))
    top, bottom = max(0.0, scene.y(y1)), min(100.0, scene.y(y0))
    return {"type": "box", "class": look, "at": [round((left + right) / 2, 2), round((top + bottom) / 2, 2)],
            "width": f"{f(right - left)}%", "height": f"{f(bottom - top)}%"}


def poly(scene, look, points):
    return {"type": "polygon", "class": look, "points": [scene.at(x, y) for x, y in points]}


def path(scene, look, commands):
    """A fixed path in metres, in a box the size of the scene."""
    return {"type": "path", "class": look, "d": " ".join(
        cmd if isinstance(cmd, str) else " ".join(f(v) for v in scene.at(*cmd)) for cmd in commands)}


# ---- the drawings of the moving parts, in metres of their own frames -------------------------------------------
BOOM_OUTLINE = ["M", (-0.32, -0.12), "C", (0.6, -0.3), (1.9, 0.05), (2.5, 0.28), "C", (3.3, 0.1), (4.4, -0.22), (5.16, -0.2),
                "L", (5.2, 0.24), "C", (4.4, 0.32), (3.4, 0.62), (2.55, 0.92), "C", (1.7, 0.7), (0.5, 0.32), (-0.3, 0.26), "Z"]
ARM_OUTLINE = ["M", (-0.62, 0.34), "L", (-0.2, 0.42), "C", (0.6, 0.3), (1.8, 0.16), (2.62, 0.12), "L", (2.62, -0.14),
               "C", (1.8, -0.2), (0.6, -0.26), (-0.12, -0.24), "L", (-0.66, 0.1), "Z"]
ARM_LIT = ["M", (-0.62, 0.34), "L", (-0.2, 0.42), "C", (0.6, 0.3), (1.8, 0.16), (2.62, 0.12), "L", (2.62, 0.04),
           "C", (1.8, 0.07), (0.6, 0.2), (-0.2, 0.31), "L", (-0.6, 0.24), "Z"]
BUCKET_OUTLINE = ["M", (-0.2, -0.16), "L", (0.16, -0.22), "L", (1.2, -0.06), "L", (1.22, 0.08),
                  "C", (1.12, 0.5), (0.82, 0.86), (0.36, 0.86), "C", (0.02, 0.84), (-0.26, 0.5), (-0.2, -0.16), "Z"]
BUCKET_SHADE = ["M", (1.22, 0.08), "C", (1.12, 0.5), (0.82, 0.86), (0.36, 0.86), "C", (0.02, 0.84), (-0.26, 0.5), (-0.24, 0.2),
                "C", (-0.12, 0.56), (0.12, 0.7), (0.4, 0.7), "C", (0.78, 0.7), (1.0, 0.44), (1.08, 0.08), "Z"]
BUCKET_EDGE = ["M", (0.16, -0.22), "L", (1.2, -0.06), "L", (1.18, 0.02), "L", (0.18, -0.12), "Z"]
TEETH_OUTLINE = ["M", (1.08, -0.06), "L", (1.36, -0.02), "L", (1.36, 0.02), "L", (1.1, 0.08), "Z",
                 "M", (0.82, -0.1), "L", (1.08, -0.08), "L", (1.06, -0.02), "L", (0.84, -0.04), "Z"]


def heavy(outline, k=1.3):
    """The same outline, deeper across the part: the pin line (v = 0) stays."""
    return [cmd if isinstance(cmd, str) else (cmd[0], round(cmd[1] * k, 3)) for cmd in outline]


BOOM_OUTLINE = heavy(BOOM_OUTLINE)   # one fill: each shading path the boom sweeps costs about 0.6 M instructions a drag frame
ARM_OUTLINE, ARM_LIT = heavy(ARM_OUTLINE, 1.25), heavy(ARM_LIT, 1.25)


def machine(scene):
    """The undercarriage and the upper structure: still in the side view."""
    out = [
        {"type": "box", "class": "shadow", "at": scene.at(0.1, 0.0), "width": scene.wide(5.2), "height": scene.tall(0.36)},
        rect(scene, "track", -2.1, 0.0, 2.2, 0.88),
        rect(scene, "frame", -1.6, 0.22, 1.72, 0.64),
        rect(scene, "frame_lit", -1.5, 0.56, 1.62, 0.64),
        rect(scene, "wheel", -2.0, 0.08, -1.2, 0.84),
        rect(scene, "wheel", 1.32, 0.1, 2.08, 0.86),
        rect(scene, "hub", -1.72, 0.34, -1.48, 0.58),
        rect(scene, "hub", 1.58, 0.36, 1.82, 0.6),
        {"type": "repeat", "count": 5, "as": "r", "children": [
            {"type": "box", "class": "roller", "at": {"x": "{" + f"{f(scene.x(-0.9))}+r*{f(scene.x(0.62) - scene.x(0))}" + "}",
                                                    "y": round(scene.y(0.17), 2)},
             "width": scene.wide(0.24), "height": scene.tall(0.24)}]},
        {"type": "repeat", "count": 22, "as": "g", "children": [
            {"type": "box", "class": "grouser", "at": {"x": "{" + f"{f(scene.x(-1.7))}+g*{f(scene.x(0.164) - scene.x(0))}" + "}",
                                                     "y": round(scene.y(0.02), 2)},
             "width": scene.wide(0.07), "height": scene.tall(0.07)}]},
        rect(scene, "ring", -0.9, 0.86, 0.9, 1.0),
        # the upper structure: deck, counterweight, hood, exhaust
        rect(scene, "steel", -2.7, 0.98, 1.6, 1.3),
        path(scene, "weight", ["M", (-2.95, 1.02), "L", (-1.55, 1.02), "L", (-1.55, 1.98), "L", (-2.7, 1.98),
                               "C", (-2.9, 1.9), (-3.0, 1.6), (-2.95, 1.02), "Z"]),
        rect(scene, "weight_lit", -2.72, 1.9, -1.55, 1.98),
        poly(scene, "body", [(-1.6, 1.28), (0.3, 1.28), (0.3, 1.9), (-1.48, 2.0), (-1.6, 1.95)]),
        poly(scene, "body_lit", [(-1.6, 1.95), (-1.48, 2.0), (0.3, 1.9), (0.3, 1.84), (-1.48, 1.92)]),
        poly(scene, "body_shade", [(-1.6, 1.28), (0.3, 1.28), (0.3, 1.38), (-1.6, 1.38)]),
        rect(scene, "steel", -0.98, 1.98, -0.84, 2.36),
        *(rect(scene, "louvre", -1.3, y, -0.2, y + 0.05) for y in (1.48, 1.6, 1.72)),
    ]
    return out


def cab(scene):
    """The cab stands on the near side, before the boom's foot."""
    return [
        poly(scene, "body", [(-0.3, 1.28), (1.28, 1.28), (1.3, 2.1), (0.98, 3.02), (-0.24, 3.02), (-0.3, 2.9)]),
        poly(scene, "body_shade", [(1.1, 1.28), (1.28, 1.28), (1.3, 2.1), (0.98, 3.02), (0.86, 3.02), (1.14, 2.1)]),
        poly(scene, "glass", [(-0.16, 1.92), (1.12, 1.92), (0.86, 2.86), (-0.12, 2.86)]),
        poly(scene, "glint", [(0.36, 1.92), (0.6, 1.92), (0.36, 2.86), (0.12, 2.86)]),
        rect(scene, "steel", 0.42, 1.92, 0.5, 2.86),
        rect(scene, "roof", -0.3, 2.98, 1.02, 3.08),
    ]


def ground(scene, lang):
    """Sky, earth with its layers, the cut the bucket digs in, and the depth lines."""
    x0, x1, y0, y1 = scene.view
    left, right = -scene.left / scene.scale, (scene.width - scene.left) / scene.scale   # the glass's edges, in metres
    cut = [(2.6, 0.0), (3.8, -3.6), (8.2, -3.9), (right, -3.9 + (right - 8.2) * 1.6), (right, 0.0)]
    out = [
        rect(scene, "sky", left - 1, -0.1, right + 1, y1 + 2),
        path(scene, "hill", ["M", (left - 1, 0), "C", (-1, 1.3), (2, 0.6), (4, 1.1), "C", (6, 1.6), (8, 0.7), (right + 1, 1.2),
                             "L", (right + 1, 0), "Z"]),
        rect(scene, "earth", left - 1, y0 - 2, right + 1, 0.0),
        rect(scene, "earth_lit", left - 1, -0.16, right + 1, 0.0),
        rect(scene, "layer", left - 1, -2.1, right + 1, -1.7),
        rect(scene, "deep", left - 1, y0 - 2, right + 1, -3.6),   # a box: a curve the width of the glass costs every frame a drag redraws
        poly(scene, "cut", cut),
        poly(scene, "cut_wall", [(2.6, 0.0), (3.8, -3.6), (4.1, -3.62), (2.94, 0.0)]),
    ]
    for depth in (1, 2, 3):
        out.append({"type": "line", "class": "grid", "points": [scene.at(2.6, -depth), scene.at(right, -depth)]})
        out.append({"type": "label", "class": "grid_text", "text": f"-{depth} m", "at": scene.at(2.0, -depth)})
    return out


def measures(scene, lang, square):
    """The reach and the depth of the teeth, measured on the drawing, and the reach at which the load is too heavy."""
    words = TEXT[lang]
    teeth_x, teeth_y = tip()
    teeth = place(scene, teeth_x, teeth_y)
    floor = round(scene.y(scene.view[2] + 0.45), 2)   # the reach is measured along the scene's floor
    axis = round(scene.x(0), 2)
    limit = "{" + f"{f(scene.x(0))}+{f(scene.scale / scene.width * 100)}*min({RATED}/max(load_t,0.1),{f(scene.view[1] + 1)})" + "}"
    top, bottom = scene.y(0.3), scene.y(scene.view[2] + 0.9)
    dash = (bottom - top) / 22
    middle_x = "{" + f"({teeth[0][1:-1]}+{f(axis)})/2" + "}"
    middle_y = "{" + f"({teeth[1][1:-1]}+{f(scene.y(0))})/2" + "}"
    label_w = "17%" if not square else "19%"
    limit_at = {"x": "{" + f"min({limit[1:-1]},{f(100 - 9 * 100 / scene.width * 6)})" + "}", "y": round(scene.y(scene.view[2] + 1.05), 2)}
    depth_x = "{" + f"min({teeth[0][1:-1]},{90 if not square else 89})" + "}"   # the label stays on the glass at full reach
    return [
        # the load's limit: a dashed line standing at the reach where the rated load equals the load
        {"type": "repeat", "count": 22, "as": "q", "children": [
            {"type": "line", "class": "limit", "points": [
                [limit, "{" + f"{f(top)}+q*{f(dash)}" + "}"], [limit, "{" + f"{f(top + dash / 2)}+q*{f(dash)}" + "}"]]}]},
        {"type": "box", "class": "measure_box", "at": limit_at, "width": label_w, "height": scene.tall(0.55)},
        {"type": "label", "class": "limit_text", "text": f"{words['limit']} {{fixed(min({RATED}/max(load_t,0.1),99),1)}} m", "at": limit_at},
        # reach: from the slew axis to the teeth, along the floor
        {"type": "line", "class": "witness", "points": [scene.at(0, 0.0), [axis, floor]]},
        {"type": "line", "class": "witness", "points": [teeth, [teeth[0], floor]]},
        {"type": "line", "class": "measure", "points": [[axis, floor], [teeth[0], floor]]},
        {"type": "box", "class": "measure_box", "at": {"x": middle_x, "y": floor}, "width": label_w, "height": scene.tall(0.66)},
        {"type": "label", "class": "measure_text", "at": {"x": middle_x, "y": floor},
         "text": f"{words['reach']} {{fixed({teeth_x},2)}} m"},
        # depth: from the ground down to the teeth, or the height up to them
        {"type": "line", "class": "measure", "points": [[teeth[0], round(scene.y(0), 2)], teeth]},
        {"type": "box", "class": "measure_box", "at": {"x": depth_x, "y": middle_y}, "width": label_w, "height": scene.tall(0.66)},
        {"type": "label", "class": "measure_text", "at": {"x": depth_x, "y": middle_y},
         "text": f"{{{teeth_y} < 0 ? '{words['depth']}' : '{words['height']}'}} {{fixed(abs({teeth_y}),2)}} m"},
    ]


def equipment(scene):
    """Boom, arm and bucket with their cylinders; each part a drawing turned about its pin."""
    return [
        *cylinder(scene, 0),
        part(scene, "boom", 5.9, (2.45, 0.39), BOOM_OUTLINE, "body"),
        part(scene, "arm", 3.4, (1.0, 0.05), ARM_OUTLINE, "body"),
        part(scene, "arm", 3.4, (1.0, 0.05), ARM_LIT, "body_lit"),
        *cylinder(scene, 1),
        part(scene, "bucket", 1.7, (0.56, 0.25), BUCKET_OUTLINE, "body"),
        part(scene, "bucket", 1.7, (0.56, 0.25), BUCKET_SHADE, "body_shade"),
        part(scene, "bucket", 1.7, (0.56, 0.25), BUCKET_EDGE, "edge"),
        part(scene, "bucket", 1.7, (0.56, 0.25), TEETH_OUTLINE, "teeth"),
        *cylinder(scene, 2),
        *({"type": "box", "class": "pin", "at": at_point(scene, frame, u, v), "width": scene.wide(0.2), "height": scene.tall(0.2)}
          for frame, u, v in (("boom", 0, 0), ("arm", 0, 0), ("bucket", 0, 0))),
    ]


# ---- touch -----------------------------------------------------------------------------------------------------
GRIP_MM = 8
DRAGS = [   # key, frame of the part, where on the part the grip rides (u, v), direction, verb
    ("boom_deg", "boom", (3.3, 0.52), "counter-clockwise", "boom.set"),
    ("arm_deg", "arm", (1.55, 0.05), "counter-clockwise", "arm.set"),
    ("bucket_deg", "bucket", (0.62, 0.3), "clockwise", "bucket.set"),
]
def drags(scene):
    """Each part turns under the finger about its own pin: a box far wider than the panel, centred on the pin, whose
    relative angle drag reads the finger's turn about it, one degree for one degree. Its own hit is a corner off the
    glass; the grip riding the part takes the press."""
    size = 300   # % of the scene's width; the same px tall
    out = []
    for n, (key, frame, (u, v), direction, verb) in enumerate(DRAGS):
        low, high = RANGES[key]
        x, y = pin(frame, STATE)
        centre = scene.at(*FOOT) if frame == "boom" else {"x": place(scene, x, y)[0], "y": place(scene, x, y)[1]}
        sign, angle = frame_angle(frame, STATE)
        box_w = box_h = scene.width * size / 100
        # the grip in percent of the drag box: its offset from the pin, scaled into the box
        kx, ky = scene.scale / box_w * 100, scene.scale / box_h * 100
        grip_x = "{50" + term(kx * sign * u, f"cos({angle})") + term(-kx * sign * v, f"sin({angle})") + "}"
        grip_y = "{50" + term(-ky * sign * u, f"sin({angle})") + term(-ky * sign * v, f"cos({angle})") + "}"
        out.append({
            "type": "box", "id": "turn_" + frame, "width": f"{{{size}%}}", "height": f"{{{f(box_h / scene.height * 100)}%}}",
            "at": centre, "hit": {"shape": "poly", "points": [[0, 0], [4, 0], [0, 4]]},
            "drag": {"mode": "relative", "slop": "1.5mm", "min-radius": 0.5,
                     "angle": {"set": key, "min": low, "max": high, "step": 1, "direction": direction,
                               "min-angle": 0, "max-angle": high - low}},
            "on": {"drag-end": verb},
            "children": [{"type": "box", "id": "grip_" + frame, "class": "grip", "width": f"{GRIP_MM}mm", "height": f"{GRIP_MM}mm",
                          "at": {"x": grip_x, "y": grip_y}, "on": {"tap": {"set": {"part": n + 1}}}}],
        })
    return out


def grip_marks(scene):
    """Where a finger takes each part: a ring on its steel that turns with it."""
    return [{"type": "box", "class": ["grip_ring", f"{{part == {n + 1} ? 'grip_on' : ''}}"], "at": at_point(scene, frame, u, v),
             "width": "6mm", "height": "6mm"} for n, (_, frame, (u, v), _, _) in enumerate(DRAGS)]


# ---- the readings beside the scene -------------------------------------------------------------------------------
def reach_m():
    return point("bucket", TEETH + 0.1, 0.0, STATE)[0]


def share():
    """The load as a share of the rated load at this reach."""
    return f"load_t*max({reach_m()},{RATED / 6})/{RATED}"


def bad():
    """Any warning: overload, hot oil, low fuel."""
    return f"{share()} > 1 || hyd_oil_c > 95 || fuel_pct < 10"


def pick(lang, words):
    """One text of four, the first warning that holds winning."""
    w = TEXT[lang]
    return (f"{{{share()} > 1 ? '{w[words[0]]}' : (hyd_oil_c > 95 ? '{w[words[1]]}' : "
            f"(fuel_pct < 10 ? '{w[words[2]]}' : '{w[words[3]]}'))}}")


def status(lang, width_mm, tall_mm):
    """A quiet line that turns into a red, striped plate with a warning triangle: colour, pattern, sign and words."""
    icon = 100 * (2.5 + 3) / width_mm   # the sign's centre, 2.5 mm in, in percent of the plate
    sign_w, sign_h = f"{6}mm", f"{6}mm"
    plate = {"type": "shapes", "width": "100%", "height": "100%", "binding": {"bad": "{" + bad() + "}"}, "children": [
        {"type": "box", "class": "{bad ? 'plate_bad' : 'plate'}", "width": "100%", "height": "100%"},
        {"type": "repeat", "count": 8, "as": "s", "children": [
            {"type": "polygon", "class": "stripe", "hidden": "{!bad}",
             "points": [["{s*12}", 100], ["{s*12+5}", 100], ["{s*12+11}", 0], ["{s*12+6}", 0]]}]},
        {"type": "polygon", "class": "sign", "hidden": "{!bad}", "width": sign_w, "height": sign_h, "at": [round(icon, 2), 50],
         "points": [[50, 4], [97, 92], [3, 92]]},
        {"type": "label", "class": "sign_mark", "hidden": "{!bad}", "text": "!", "at": [round(icon, 2), 55]},
        {"type": "box", "class": "ok_ring", "hidden": "{bad}", "width": "5.4mm", "height": "5.4mm", "at": [round(icon, 2), 50]},
        {"type": "line", "class": "ok_tick", "hidden": "{bad}", "width": sign_w, "height": sign_h, "at": [round(icon, 2), 50],
         "points": [[30, 52], [45, 66], [72, 38]]}]}
    words = {"type": "col", "width": "fill", "height": "fill", "gap": 0, "justify": "center", "padding": "1mm", "children": [
        {"type": "label", "class": "status_word", "text": pick(lang, ("over", "hot", "low", "ok")), "width": "fill", "max-lines": 1},
        {"type": "label", "class": "status_hint", "text": pick(lang, ("over_d", "hot_d", "low_d", "ok_d")), "width": "fill", "max-lines": 1}]}
    return {"type": "box", "id": "status", "width": "fill", "height": f"{tall_mm}mm", "class": "plate_round", "children": [
        plate, {"type": "row", "width": "fill", "height": "fill", "gap": 0, "children": [
            {"type": "box", "width": "11mm", "height": "fill"}, words]}]}


def load_block(lang, square):
    w = TEXT[lang]
    return {"type": "col", "width": "fill", "gap": "0.5mm" if square else "1mm", "align": "start", "children": [
        {"type": "label", "class": "caption", "text": w["load"]},
        {"type": "row", "gap": "1.5mm", "align": "end", "children": [
            {"type": "label", "class": ["mid" if square else "big", "{" + f"{share()} > 1 ? 'big_bad' : ''" + "}"],
             "text": {"$": "load_t", "min": 0, "max": 9.9, "step": 0.1}},
            {"type": "label", "class": "unit", "text": "t"},
            {"type": "label", "class": "small", "text": f"{w['of']} {{fixed({RATED}/max({reach_m()},{RATED / 6}),1)}} t"}]},
        {"type": "shapes", "width": "fill", "height": "5mm", "binding": {"q": "{" + f"min({share()},1.25)" + "}"}, "children": [
            {"type": "box", "class": "bar_back", "width": "100%", "height": "56%", "at": [50, 50]},
            {"type": "box", "class": "{q > 1 ? 'bar_bad' : (q > 0.9 ? 'bar_near' : 'bar')}",
             "width": "{q*80%}", "height": "56%", "at": {"x": "{q*40}", "y": 50}},
            {"type": "box", "class": "bar_mark", "width": "0.6mm", "height": "100%", "at": [80, 50]}]},
        *([] if square else [{"type": "label", "class": "small", "text": w["rated"]}])]}


def slew_dial(lang, mm, under=False):
    """The machine from above: the tracks stay, the upper structure turns by `slew_deg`; a turn of the finger slews."""
    w = TEXT[lang]
    turn = {"$": "slew_deg", "ease": POSE_EASE}
    upper = [("body", [[35, 50], [65, 50], [65, 76], [35, 76]]), ("weight", [[36, 74], [64, 74], [62, 80], [38, 80]]),
             ("body", [[46, 52], [54, 52], [53, 12], [47, 12]]), ("glass", [[36, 51], [44, 51], [44, 61], [36, 61]])]
    dial = {"type": "box", "id": "slew", "width": f"{mm}mm", "height": f"{mm}mm",
            "drag": {"mode": "relative", "slop": "1.5mm", "angle": {"set": "slew_deg", "min": -180, "max": 180, "step": 1, "cyclic": True,
                                                                   "min-angle": 0, "max-angle": 360}, "zone": {"pad": "1.5mm"}},
            "on": {"drag-end": "slew.set"},
            "children": [{"type": "shapes", "width": "100%", "height": "100%", "children": [
                {"type": "box", "class": "dial", "width": "100%", "height": "100%"},
                {"type": "repeat", "count": 8, "as": "t", "children": [
                    {"type": "line", "class": "dial_tick", "points": [{"radius": 43, "angle": "{t*45}"}, {"radius": 49, "angle": "{t*45}"}]}]},
                {"type": "box", "class": "track_top", "width": "13%", "height": "62%", "at": [31, 50]},
                {"type": "box", "class": "track_top", "width": "13%", "height": "62%", "at": [69, 50]},
                *({"type": "polygon", "class": look, "width": "100%", "height": "100%", "rotate": turn, "points": points}
                  for look, points in upper),
                # a ring at the boom's end, as on the arm's grips: here a finger turns it
                {"type": "line", "class": "dial_ring", "width": "100%", "height": "100%", "rotate": turn, "points": [[59.0, 17.0], [57.79, 21.5], [54.5, 24.79], [50.0, 26.0], [45.5, 24.79], [42.21, 21.5], [41.0, 17.0], [42.21, 12.5], [45.5, 9.21], [50.0, 8.0], [54.5, 9.21], [57.79, 12.5], [59.0, 17.0]]}]}]}
    words = [{"type": "row", "gap": "1mm", "align": "end", "children": [
                {"type": "label", "class": "mid", "text": "{abs(round(slew_deg))}", "reserve": "188"},
                {"type": "label", "class": "unit", "text": "°"}]},
             {"type": "label", "class": "small", "text": f"{{abs(slew_deg) < 0.5 ? '' : (slew_deg < 0 ? '{w['left']}' : '{w['right']}')}}"}]
    if under:
        return {"type": "col", "gap": "0.5mm", "align": "center", "children": [dial, {"type": "row", "gap": "1mm", "align": "end", "children": [
            {"type": "label", "class": "small", "text": "{abs(round(slew_deg))}°", "reserve": "188°"},
            {"type": "label", "class": "small", "text": f"{{abs(slew_deg) < 0.5 ? '' : (slew_deg < 0 ? '{w['left']}' : '{w['right']}')}}"}]}]}
    return {"type": "row", "gap": "2.5mm", "align": "center", "children": [
        dial, {"type": "col", "gap": 0, "children": [{"type": "label", "class": "caption", "text": w["slew"]}, *words]}]}


def reading(caption, value, unit, look=None, widest="888"):
    return {"type": "col", "gap": 0, "width": "fill", "children": [
        {"type": "label", "class": "caption", "text": caption},
        {"type": "row", "gap": "1mm", "align": "end", "children": [
            {"type": "label", "class": look or "mid", "text": value, "reserve": widest},
            {"type": "label", "class": "unit", "text": unit}]}]}


def readings(lang):
    w = TEXT[lang]
    return [
        reading(w["fuel"], "{round(fuel_pct)}", "%", ["mid", "{fuel_pct < 10 ? 'mid_bad' : ''}"]),
        reading(w["oil"], "{round(hyd_oil_c)}", "°C", ["mid", "{hyd_oil_c > 95 ? 'mid_bad' : ''}"]),
        reading(w["hours"], "{round(hours)}", "h", widest="88888")]


def transport(lang, short=False):
    return {"type": "button", "id": "transport", "class": "action", "width": "fill", "height": "10mm",
            "text": TEXT[lang]["transport_short" if short else "transport"],
            "on": {"tap": {"set": {"boom_deg": 5, "arm_deg": 36, "bucket_deg": 145, "slew_deg": 0}, "emit": "pose.transport"}}}


CLASSES = {
    "sky": {"background-color": SKY},
    "hill": {"fill-color": "#26313d"},
    "earth": {"background-color": EARTH},
    "earth_lit": {"background-color": EARTH_LIT},
    "layer": {"background-color": "#4d3c2d"},
    "deep": {"background-color": EARTH_DEEP},
    "cut": {"fill-color": CUT},
    "cut_wall": {"fill-color": "#2a2620"},
    "grid": {"stroke-color": "#4e5a66", "stroke-width": 1},
    "grid_text": {"color": "#b6bdc3", "font": "caption"},
    "shadow": {"background-color": "#000000", "opacity": 45, "border-radius": 512},
    "track": {"background-color": RUBBER, "border-radius": 512},
    "frame": {"background-color": STEEL, "border-radius": 6},
    "frame_lit": {"background-color": STEEL_LIT},
    "wheel": {"background-color": "#3b4149", "border-radius": 512},
    "hub": {"background-color": "#59616b", "border-radius": 512},
    "roller": {"background-color": "#4a525b", "border-radius": 512},
    "grouser": {"background-color": "#3a3f46"},
    "ring": {"background-color": "#15181b"},
    "steel": {"background-color": STEEL},
    "weight": {"fill-color": "#3a4048"},
    "weight_lit": {"background-color": "#59626c"},
    "body": {"fill-color": AMBER},
    "body_lit": {"fill-color": AMBER_LIT},
    "body_shade": {"fill-color": AMBER_SHADE},
    "louvre": {"background-color": AMBER_SHADE},
    "glass": {"fill-color": "#3e5868"},
    "glint": {"fill-color": "#5d7e90"},
    "roof": {"background-color": "#2a2e33", "border-radius": 3},
    "teeth": {"fill-color": "#5d646c"},
    "edge": {"fill-color": "#7d858d"},
    "barrel": {"stroke-color": "#3d444c", "stroke-width": "2.4mm"},
    "rod": {"stroke-color": CHROME, "stroke-width": "1.3mm"},
    "dial_ring": {"stroke-color": "#b9b4aa", "stroke-width": 2},
    "barrel_thin": {"stroke-color": "#3d444c", "stroke-width": "1.9mm"},
    "rod_thin": {"stroke-color": CHROME, "stroke-width": "1mm"},
    "pin": {"background-color": "#2b3036", "border-radius": 512, "border-width": 1, "border-color": "#c9b07a"},
    "grip_ring": {"background-color": INK, "background-opacity": 14, "border-width": 3, "border-color": INK, "border-radius": 512, "opacity": 85},
    "witness": {"stroke-color": "#7f8a95", "stroke-width": 1},
    "measure": {"stroke-color": INK, "stroke-width": 2},
    "measure_box": {"background-color": "#0e1318", "opacity": 82, "border-radius": 4},
    "measure_text": {"color": INK, "font": "label"},
    "limit": {"stroke-color": RED, "stroke-width": 2},
    "limit_text": {"color": "#ff9d90", "font": "caption"},
    "grip": {"border-radius": 512, "while": [{"state": "pressed", "background-color": INK, "background-opacity": 18}]},
    "grip_on": {"border-width": 3, "opacity": 100},
    "plate_round": {"border-radius": 8},
    "plate": {"background-color": "#1c242c", "border-radius": 8},
    "plate_bad": {"background-color": "#a9271d", "border-radius": 8},
    "stripe": {"fill-color": "#c6382b"},
    "sign": {"fill-color": "#ffd34d"},
    "sign_mark": {"color": "#1a1a1a", "font": "label"},
    "ok_ring": {"background-opacity": 0, "border-width": 2, "border-color": "#8fc79a", "border-radius": 512},
    "ok_tick": {"stroke-color": "#8fc79a", "stroke-width": 2},
    "status_word": {"color": "#f6f2ea", "font": "label"},
    "status_hint": {"color": "#f4f2f0", "font": "caption"},
    "caption": {"color": DIM, "font": "caption"},
    "big": {"color": INK, "font": "numeral"},
    "big_bad": {"color": "#ff8a7c"},
    "mid": {"color": INK, "font": "title"},
    "mid_bad": {"color": "#ff8a7c"},
    "unit": {"color": DIM, "font": "label"},
    "small": {"color": DIM, "font": "caption"},
    "bar_back": {"background-color": "#262e37", "border-radius": 512},
    "bar": {"background-color": AMBER, "border-radius": 512},
    "bar_near": {"background-color": "#f08a3c", "border-radius": 512},
    "bar_bad": {"background-color": RED, "border-radius": 512},
    "bar_mark": {"background-color": INK},
    "dial": {"background-color": "#1c242c", "border-radius": 512},
    "dial_tick": {"stroke-color": "#56616c", "stroke-width": 1},
    "track_top": {"background-color": "#3b4149", "border-radius": 3},
    "action": {"background-color": "#232c35", "color": INK, "font": "label", "border-radius": 8,
               "while": [{"state": "pressed", "background-color": "#34404c"}]},
    "screen": {"background-color": PANEL},
}


def scene_group(scene, lang, square):
    binding = {"b": {"$": "boom_deg", "ease": POSE_EASE}, "a": {"$": "arm_deg", "ease": POSE_EASE},
               "c": {"$": "bucket_deg", "ease": POSE_EASE}}
    back = {"type": "shapes", "id": "ground", "width": "100%", "height": "100%", "children": ground(scene, lang)}
    still = {"type": "shapes", "id": "machine", "width": "100%", "height": "100%", "children": machine(scene)}
    moving = {"type": "shapes", "id": "arm", "width": "100%", "height": "100%", "binding": binding,
              "children": equipment(scene) + cab(scene) + grip_marks(scene) + measures(scene, lang, square)}
    return [back, still, moving, *drags(scene)]


def build(lang="en", square=False):
    if square:
        scene = Scene(480, 288, (-3.0, 9.9, -4.3, 5.6))   # the top of the highest pose leaves the glass
        panel = {"type": "col", "width": "fill", "height": "fill", "padding": "2mm", "gap": "1.5mm", "children": [
            status(lang, 480 / 170 * 25.4 - 4, 10),
            {"type": "row", "width": "fill", "gap": "3mm", "align": "center", "children": [
                load_block(lang, True), slew_dial(lang, 11, under=True),
                {"type": "box", "width": "26%", "height": "hug", "children": [transport(lang, short=True)]}]}]}
        root = {"type": "col", "class": "screen", "width": "fill", "height": "fill", "gap": 0, "children": [
            {"type": "box", "width": "fill", "height": "60%", "children": scene_group(scene, lang, True)}, panel]}
    else:
        scene = Scene(544, 480, (-3.0, 9.5, -4.0, 6.6))   # the deepest and highest poses leave the glass a little
        panel = {"type": "col", "width": "fill", "height": "fill", "padding": "3.5mm", "gap": "3mm", "children": [
            status(lang, (800 * 0.32) / 134 * 25.4 - 7, 13), load_block(lang, False), slew_dial(lang, 14),
            {"type": "row", "width": "fill", "gap": "2mm", "children": readings(lang)},
            {"type": "box", "width": "fill", "height": "fill"}, transport(lang)]}
        root = {"type": "row", "class": "screen", "width": "fill", "height": "fill", "gap": 0, "children": [
            {"type": "box", "width": "68%", "height": "fill", "children": scene_group(scene, lang, False)}, panel]}
    return single_uses_inline({"lumilang": 1, "id": "excavator", "classes": dict(CLASSES), "root": root})


def single_uses_inline(doc):
    """A class one node alone names becomes that node's `style`, as the examples' check asks."""
    import check_examples   # noqa: E402 - beside this example's folder
    while True:
        lines = check_examples.stray_classes(doc)
        for line in lines:
            if "referenced by no node" in line:   # a look only the other layout draws
                doc["classes"].pop(line.split("'")[1])
        stray = [line.split("'")[1] for line in lines if "used by one node" in line]
        if not stray:
            return doc
        uses, _ = check_examples._class_uses([doc["root"]])
        for name in stray:
            node = uses[name][0]
            names = [n for n in (node["class"] if isinstance(node["class"], list) else [node["class"]]) if n != name]
            node["style"] = {**doc["classes"].pop(name), **node.get("style", {})}
            if names:
                node["class"] = names if len(names) > 1 else names[0]
            else:
                del node["class"]


POSES = {"dig": (-16, 112, 92), "high": (46, 58, 118), "reach": (0, 156, 40), "transport": (5, 36, 145)}


def state(pose="dig", **more):
    boom, arm, bucket = POSES[pose]
    return {"boom_deg": boom, "arm_deg": arm, "bucket_deg": bucket, "slew_deg": -35, "load_t": 3.6,
            "fuel_pct": 64, "hyd_oil_c": 62, "hours": 4812, "part": 0, **more}


if __name__ == "__main__":
    sys.exit(main(__file__, build, state=state(), extra={
        "excavator-high.state.json": state("high"),
        "excavator-reach.state.json": state("reach"),
        "excavator-transport.state.json": state("transport", slew_deg=0),
        "excavator-warn.state.json": state("reach", load_t=3.9, hyd_oil_c=98),
    }, docs={"de": lambda: build("de"), "square": lambda: build("en", True), "square-de": lambda: build("de", True)}))
