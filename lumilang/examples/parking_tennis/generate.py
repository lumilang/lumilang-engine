#!/usr/bin/env python3
"""Generate parking_tennis.lumi.json - a garage parking aid as the tennis ball on a string: the car rolls in under a
bare bulb until its windscreen meets the ball, and the sign on the ceiling rod turns to say what to do.

One state key, `d`, the distance to the stop line in cm (above 0 still to go, below 0 past it), pushed by a finger or
sent by the server. All geometry is px of the 800x480 stage at true scale, SCALE px a cm, written out in percent of
its group, so the picture scales whole; smaller boards crop it from the left.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import tidy  # noqa: E402
from _parking import parking  # noqa: E402

W, H = 800, 480
SCALE = 1.5                         # px of the stage per cm of `d`
TOUCH = 10                          # cm: the windscreen meets the ball
NEAREST, FARTHEST = -40, 493        # cm: the boxes against the wall; the bay empty. The stage is 533 cm wide: a finger moves the car as far as itself
HOOK = (478, 22)                    # where the string hangs
STRING = 200                        # px, hook to ball centre
BALL = 40                           # px, the ball's radius
RAKE = 52                           # degrees, the windscreen off level
BULB = (396, 70)
GROUND = 446                        # px, where the tyres stand
WHEEL = 42                          # px, a tyre's radius
ROLL = 900                          # ms a value from the server takes to roll in


def n(value, digits=2):
    value = round(float(value), digits)
    return int(value) if value == int(value) else value


# ---- paint: a class per distinct look, one node's own look in its `style` ------------------------------------
PAINTS = {}


def paint(**keys):
    keys = {key.replace("_", "-"): value for key, value in keys.items()}
    for name, held in PAINTS.items():
        if held == keys:
            return name
    PAINTS["p%d" % len(PAINTS)] = keys
    return "p%d" % (len(PAINTS) - 1)


def ink(colour, opacity=100):
    return paint(fill_color=colour, **({} if opacity == 100 else {"opacity": opacity}))


def flat(colour, opacity=100, **more):
    return paint(background_color=colour, **({} if opacity == 100 else {"opacity": opacity}), **more)


def light(colour, opacity):
    return paint(background_color=colour, fill_glow=100, opacity=opacity)


ROUND = "60mm"


# ---- outlines ------------------------------------------------------------------------------------------------
KAPPA = 0.5523


def num(value):
    return ("%.1f" % value).rstrip("0").rstrip(".") if abs(value) >= 0.05 else "0"


def path(*commands):
    """`M`/`L`/`C`/`Z` commands from (letter, x, y, ...) tuples."""
    return " ".join(c[0] + " ".join(num(v) for v in c[1:]) for c in commands)


def oval(cx, cy, rx, ry, hole=False):
    kx, ky = rx * KAPPA, ry * KAPPA
    s = -1 if hole else 1
    return path(("M", cx, cy - ry), ("C", cx + s * kx, cy - ry, cx + s * rx, cy - ky, cx + s * rx, cy),
                ("C", cx + s * rx, cy + ky, cx + s * kx, cy + ry, cx, cy + ry),
                ("C", cx - s * kx, cy + ry, cx - s * rx, cy + ky, cx - s * rx, cy),
                ("C", cx - s * rx, cy - ky, cx - s * kx, cy - ry, cx, cy - ry), ("Z",))


def clockwise(*commands):
    """`path`, wound as every other solid contour here, so overlapping ones join (`non-zero`)."""
    ends = [c[-2:] for c in commands if len(c) > 1]
    if sum(x0 * y1 - x1 * y0 for (x0, y0), (x1, y1) in zip(ends, ends[1:] + ends[:1])) >= 0:
        return path(*commands)
    curves, at = [("M", *ends[-1])], ends[-1]
    for before, command in zip(reversed([ends[-1]] + ends[:-1]), reversed(commands[:-1])):
        if command[0] == "C":
            curves.append(("C", *command[3:5], *command[1:3], *before))
        elif command[0] == "L":
            curves.append(("L", *before))
    return path(*curves, ("Z",))


def outline(points):
    return clockwise(("M", *points[0]), *[("L", *p) for p in points[1:]], ("Z",))


def soft(points, radius):
    """A polygon whose corners are rounded by `radius` px (one number, or one a corner)."""
    commands, count = [], len(points)
    for index, (x, y) in enumerate(points):
        r = radius[index] if isinstance(radius, (list, tuple)) else radius
        (ax, ay), (bx, by) = points[index - 1], points[(index + 1) % count]
        la, lb = math.hypot(ax - x, ay - y), math.hypot(bx - x, by - y)
        ra, rb = min(r, la / 2), min(r, lb / 2)
        start = (x + (ax - x) / la * ra, y + (ay - y) / la * ra)
        end = (x + (bx - x) / lb * rb, y + (by - y) / lb * rb)
        commands.append(("L" if commands else "M", *start))
        commands.append(("C", start[0] + (x - start[0]) * KAPPA, start[1] + (y - start[1]) * KAPPA,
                         end[0] + (x - end[0]) * KAPPA, end[1] + (y - end[1]) * KAPPA, *end))
    return path(*commands, ("Z",))


def through(points, closed=False):
    """Cubics through `points` (Catmull-Rom), without the first `M`."""
    out, count = [], len(points)
    for i in range(count if closed else count - 1):
        p1, p2 = points[i], points[(i + 1) % count]
        p0 = points[i - 1] if i or closed else p1
        p3 = points[(i + 2) % count] if i + 2 < count or closed else p2
        out.append(("C", p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6,
                    p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6, *p2))
    return out


def band(centre, width):
    """A thick curve with square ends about the points `centre`."""
    left, right = [], []
    for i, (x, y) in enumerate(centre):
        (ax, ay), (bx, by) = centre[max(i - 1, 0)], centre[min(i + 1, len(centre) - 1)]
        length = math.hypot(bx - ax, by - ay)
        nx, ny = -(by - ay) / length * width / 2, (bx - ax) / length * width / 2
        left.append((x + nx, y + ny))
        right.append((x - nx, y - ny))
    right.reverse()
    return clockwise(("M", *left[0]), *through(left), ("L", *right[0]), *through(right), ("Z",))


def arc(cx, cy, rx, ry, start, end, step=22.5):
    count = max(2, int(abs(end - start) / step + 1.5))
    return [(cx + rx * math.cos(math.radians(start + (end - start) * i / (count - 1))),
             cy + ry * math.sin(math.radians(start + (end - start) * i / (count - 1)))) for i in range(count)]


# ---- lettering: road-sign block capitals, cap height 100, stroke 18 --------------------------------------------
def pill(x0, y0, x1, y1, hole=False):
    """A stadium, clockwise, or counter-clockwise as a counter."""
    r = (x1 - x0) / 2.0
    k, cx = r * KAPPA, (x0 + x1) / 2.0
    if y1 - y0 <= 2 * r + 0.01:
        return oval(cx, (y0 + y1) / 2.0, r, (y1 - y0) / 2.0, hole)
    top, low = y0 + r, y1 - r
    if hole:
        return path(("M", cx, y0), ("C", cx - k, y0, x0, top - k, x0, top), ("L", x0, low),
                    ("C", x0, low + k, cx - k, y1, cx, y1), ("C", cx + k, y1, x1, low + k, x1, low), ("L", x1, top),
                    ("C", x1, top - k, cx + k, y0, cx, y0), ("Z",))
    return path(("M", cx, y0), ("C", cx + k, y0, x1, top - k, x1, top), ("L", x1, low),
                ("C", x1, low + k, cx + k, y1, cx, y1), ("C", cx - k, y1, x0, low + k, x0, low), ("L", x0, top),
                ("C", x0, top - k, cx - k, y0, cx, y0), ("Z",))


def plate(x0, y0, x1, y1):
    return path(("M", x0, y0), ("L", x1, y0), ("L", x1, y1), ("L", x0, y1), ("Z",))


ST = 18.0
GLYPHS = {
    "S": (57, [band(arc(28.5, 28.75, 19.5, 19.75, 352, 90) + arc(28.5, 71.25, 19.5, 19.75, 270, 532)[1:], ST)]),
    "T": (54, [outline([(0, 0), (54, 0), (54, ST), (36, ST), (36, 100), (18, 100), (18, ST), (0, ST)])]),
    "O": (58, [pill(0, 0, 58, 100), pill(ST, ST, 58 - ST, 100 - ST, True)]),
    "P": (56, [path(("M", 0, 0), ("L", 28, 0), ("C", 46, 0, 56, 12, 56, 28.5), ("C", 56, 45, 46, 57, 28, 57), ("L", 18, 57),
                    ("L", 18, 100), ("L", 0, 100), ("Z",)),
               path(("M", 18, 17), ("L", 18, 40), ("L", 27, 40), ("C", 34, 40, 38, 36, 38, 28.5), ("C", 38, 21, 34, 17, 27, 17), ("Z",))]),
    "0": (56, [pill(0, 0, 56, 100), pill(ST, ST, 56 - ST, 100 - ST, True)]),
    "1": (38, [outline([(38, 0), (38, 100), (20, 100), (20, 27), (6, 36), (0, 22), (24, 0)])]),
    "2": (56, [band(arc(28, 28.5, 19, 19.5, 180, 382) + [(36, 51), (24, 68), (11, 86)], ST), plate(0, 82, 56, 100)]),
    "3": (56, [band(arc(27, 28, 18, 19, 195, 450), ST), band(arc(28, 71, 19, 20, 270, 525), ST), plate(17, 41, 28, 56)]),
    "4": (58, [plate(35, 0, 53, 100), outline([(29, 0), (48, 0), (17, 72), (0, 72), (0, 62)]), plate(0, 62, 58, 79)]),
    "5": (56, [plate(6, 0, 52, 18), outline([(6, 0), (24, 0), (21, 58), (4, 58)]), band(arc(27, 69, 20, 22, 215, 505), ST)]),
    "6": (56, [oval(28, 68, 28, 32), oval(28, 68, 10, 14.5, True), outline([(27, 0), (47, 0), (20, 58), (0.6, 64), (4, 50)])]),
    "7": (54, [plate(0, 0, 54, 18), outline([(35, 0), (54, 0), (54, 18), (29, 100), (10, 100)])]),
    "?": (54, [band(arc(27, 28, 18, 19, 180, 395) + [(29, 50), (27, 68)], ST), plate(18, 82, 36, 100)]),
    "8": (56, [oval(28, 28.5, 25.5, 28.5), oval(28, 28.5, 8.5, 11.5, True), oval(28, 71, 28, 29), oval(28, 71, 10, 12.5, True)]),
}
GLYPHS["c"] = (48, [band(arc(25, 65, 17, 26, 318, 42), 17)])
GLYPHS["m"] = (78, [plate(0, 32, 16, 100), band([(8, 60), (10, 47), (23, 40), (36, 47), (39, 60), (39, 100)], 16), band([(39, 60), (41, 47), (54, 40), (67, 47), (70, 60), (70, 100)], 16)])
GLYPHS["9"] = (56, None)


def half_turn(d, width):
    out = []
    for piece in d.replace("M", " M ").replace("L", " L ").replace("C", " C ").replace("Z", " Z ").split():
        out.append(piece)
    text, axis = [], 0
    for piece in out:
        if piece in "MLCZ":
            text.append(piece)
            axis = 0
        else:
            text.append(num((width if axis % 2 == 0 else 100) - float(piece)))
            axis += 1
    return " ".join(text)


GLYPHS["9"] = (56, [half_turn(d, 56) for d in GLYPHS["6"][1]])


def shifted(d, scale, dx, dy):
    text, axis = [], 0
    for piece in d.replace("M", " M ").replace("L", " L ").replace("C", " C ").replace("Z", " Z ").split():
        if piece in "MLCZ":
            text.append(piece)
            axis = 0
        else:
            text.append(num(float(piece) * scale + (dx if axis % 2 == 0 else dy)))
            axis += 1
    return " ".join(text).replace("M ", "M").replace("L ", "L").replace("C ", "C")


def lettering(text, cx, top, cap, gap):
    """`text` as one outline, centred on cx, `cap` px high."""
    k = cap / 100.0
    width = sum(GLYPHS[ch][0] * k for ch in text) + gap * (len(text) - 1)
    x, out = cx - width / 2.0, []
    for ch in text:
        out += [shifted(d, k, x, top) for d in GLYPHS[ch][1]]
        x += GLYPHS[ch][0] * k + gap
    return " ".join(out)


# ---- a group: everything in px of the stage, `x0, y0` its corner -------------------------------------------------
def pct(px, whole):
    share = n(max(px / whole * 100, 0.01))
    return "%s%%" % share if share <= 100 else "{%s * 1%%}" % share     # a written percent stops at 100


class Group:
    def __init__(self, x0, y0, w, h, binding=None):
        self.x0, self.y0, self.w, self.h, self.binding, self.items = x0, y0, w, h, binding, []

    def at(self, x, y):
        return [n((x - self.x0) / self.w * 100), n((y - self.y0) / self.h * 100)]

    def fx(self, x, moving="0"):
        """An `at` coordinate: x px of the stage, plus an expression in px."""
        return "{%s + (%s) / %s}" % (n((x - self.x0) / self.w * 100, 3), moving, n(self.w / 100.0, 3))

    def fy(self, y, moving="0"):
        return "{%s + (%s) / %s}" % (n((y - self.y0) / self.h * 100, 3), moving, n(self.h / 100.0, 3))

    def add(self, **node):
        self.items.append(node)
        return node

    def path(self, d, look, **more):
        """An outline in px of the stage, over the whole group, so every turned one turns about one point."""
        return self.add(type="path", **{"class": look}, view=[n(self.x0), n(self.y0), self.w, self.h], d=d, **more)

    def own(self, cx, cy, size, d, look, at=None, **more):
        """An outline about (0, 0) in its own square of `size` px, centred at (cx, cy)."""
        return self.add(type="path", **{"class": look}, at=at or self.at(cx, cy), width="%s%%" % n(size / self.w * 100),
                        height="%s%%" % n(size / self.h * 100), view=[-size / 2, -size / 2, size, size], d=d, **more)

    def box(self, x0, y0, x1, y1, look, at=None, **more):
        return self.add(type="box", **{"class": look}, at=at or self.at((x0 + x1) / 2.0, (y0 + y1) / 2.0),
                        width=pct(abs(x1 - x0), self.w),
                        height=pct(abs(y1 - y0), self.h), **more)

    def disc(self, cx, cy, r, look, at=None, **more):
        return self.box(cx - r, cy - r, cx + r, cy + r, look, at, **more)

    def line(self, points, look, **more):
        return self.add(type="line", **{"class": look}, points=[self.at(x, y) if not isinstance(x, str) else [x, y] for x, y in points], **more)

    def node(self, **more):
        for item in self.items:                               # a path that moves or resizes with no `rotate` repaints its edges alone
            if item["type"] == "path" and ("width" in item or isinstance(item.get("at"), dict)):
                item.setdefault("rotate", 0)
        node = {"type": "shapes", "at": self.at_stage(), "width": "%s%%" % n(self.w / W * 100),
                "height": "%s%%" % n(self.h / H * 100), "children": self.items}
        if self.binding:
            node["binding"] = self.binding
        node.update(more)
        return node

    def at_stage(self):
        return [n((self.x0 + self.w / 2.0) / W * 100), n((self.y0 + self.h / 2.0) / H * 100)]


# ---- what moves, said once -----------------------------------------------------------------------------------------
# A group that reads `g.uptime` runs its eases under a finger too; anywhere else a finger's write lands at once. The car
# itself must do both, follow the finger and roll in for the server, so each group keeps `d` twice: `m`, on the
# `overshoot` curve, which a finger moves at once everywhere, only tells who moves the car; `r` carries the roll.
CLAMPED = "clamp(d, %d, %d)" % (NEAREST, FARTHEST)


def eased(expression, duration, curve="linear", unread=0):
    """`unread` is what it says while there is no reading: `min`, which an entry whose key is missing takes."""
    return {"expr": expression, "min": unread, "ease": {"timing-function": curve, "duration": duration}}


def place(duration, curve="linear"):
    return eased(CLAMPED, duration, curve, FARTHEST)          # no reading, no car


LIVE = {
    "c": {"expr": CLAMPED + " + 0 * g.uptime", "min": FARTHEST + 1},      # one past the farthest: no reading
    "m": place(ROLL + 200, "overshoot"),
    "r": place(ROLL, "ease-out"),
}
X = "(m == c ? m : r)"                                        # the car as drawn, cm to the stop line
SIN, COS = math.sin(math.radians(RAKE)), math.cos(math.radians(RAKE))
# Degrees the ball hangs off plumb, away from the car. The glass holds it from the touch on; `g`, where the car was, is
# the speed it was hit or left with and dies away; `t` runs 0..1 since the touch, 1..0 since the glass let go.
HELD = "%d + asin(max(%s - %s * %s, -1))" % (90 - RAKE, n(-COS + SIN * SCALE / STRING * TOUCH, 4), n(SIN * SCALE / STRING, 5), X)
SWINGS = "clamp((g - %s) * 0.2, -14, 0) * sin((1 - t) * 620) * t * clamp(%s / 25 - 0.4, 0, 1)" % (X, X)
KICKED = "abs(sin(t * 620)) * (1 - t) * clamp((g - %s) * 0.5, 0, 20) * clamp(0.83 - %s / 12, 0, 1)" % (X, X)

# ================================================================================================ the car
# Nobody's model. Drawn where it stands at the touch, in its own px (the stage's, CAR to the right); it rides on `x`.
CAR = 22
PETROL = {"deep": "#0b2732", "low": "#124150", "side": "#1a6275", "body": "#22798d", "lit": "#3a9cae", "edge": "#8fd8dc",
          "warm": "#ffe2ac"}
LAMP = "(%s + %s * %s)" % (n(BULB[0] + CAR - TOUCH * SCALE), X, SCALE)      # the bulb, as the car sees it
MOVED = "(%d - %s) * %s" % (TOUCH, X, SCALE)                      # px the car stands right of the touch


def roof(x):
    return 171.0 + ((x - 292) / 130.0) ** 2 * 6.0


def car():
    c = Group(42, 150, 680, 380, {
        **LIVE,
        "l": place(ROLL + 60),                       # memories of the place, long to short: their differences are the push
        "v": place(360),                             # and the brake, and cancel out while the car rolls evenly
        "u": place(90),
        "f": eased("d < -24", 1500, "ease-in-out"),            # the paint tin has gone over
    })
    # degrees the body pitches, nose up as it sets off, nose down as it stops
    turn = {"rotate": "{clamp(m == c ? 0.04 * (v - c) - 0.16 * (u - c) : 0.055 * (l - r) - 0.05 * (r - v), -1.7, 1.7)}"}

    # the shadow under it, thrown away from the bulb
    for grow, dark in ((26, 26), (8, 34), (-12, 40)):
        c.add(type="path", **{"class": ink("#07040a", dark)}, at={"x": c.fx(362, "clamp((362 - %s) * 0.05, -14, 14)" % LAMP), "y": n((GROUND - 150) / 3.8)},
              width="%s%%" % n((590 + grow * 2) / 6.8), height="%s%%" % n((18 + grow * 0.3) / 3.8), d=oval(50, 50, 50, 50))

    c.path(plate(196, 404, 552, 440), ink("#0a0508", 60))      # no light gets under it
    body = path(("M", 92, 408), ("C", 70, 408, 57, 398, 56, 378), ("L", 56, 318), ("C", 56, 286, 61, 256, 71, 232),
                ("C", 85, 199, 108, 178, 150, 176.5), *through([(150, 176.5)] + [(x, roof(x)) for x in (220, 292, 350, 392)]),
                ("C", 404, 175.5, 413, 177, 419.6, 184), ("L", 498, 284), ("C", 505, 289, 512, 289, 522, 289),
                ("C", 566, 290, 600, 294, 626, 305), ("C", 650, 316, 661, 332, 661, 354), ("L", 661, 382),
                ("C", 661, 398, 650, 408, 632, 408), ("Z",))
    c.path(body, ink(PETROL["body"]), **turn)
    # the flank below its crease falls into shade, the sill deeper still
    c.path(path(("M", 56.4, 344), ("C", 200, 338, 470, 338, 660.6, 346), ("L", 661, 382), ("C", 661, 398, 650, 408, 632, 408),
                ("L", 92, 408), ("C", 70, 408, 57, 398, 56, 378), ("Z",)), ink(PETROL["side"]), **turn)
    c.path(path(("M", 56.2, 368), ("C", 200, 372, 470, 372, 661, 366), ("L", 661, 382), ("C", 661, 398, 650, 408, 632, 408),
                ("L", 92, 408), ("C", 70, 408, 57, 398, 56, 378), ("Z",)), ink(PETROL["low"]), **turn)
    c.path(path(("M", 86, 398), ("L", 646, 398), ("C", 642, 404, 638, 408, 632, 408), ("L", 92, 408), ("C", 88, 408, 84, 404, 80, 398), ("Z",)),
           ink(PETROL["deep"]), **turn)
    # the shoulder catches the ceiling light along its whole length
    c.path(path(("M", 58, 293), ("C", 200, 287, 480, 288, 520, 291), ("C", 566, 292, 600, 297, 622, 306), ("C", 634, 311, 642, 318, 646, 325),
                ("C", 600, 312, 540, 306, 500, 306), ("C", 380, 303, 200, 303, 56.2, 311), ("L", 58, 293), ("Z",)),
           ink(PETROL["lit"]), **turn)
    # glass, and the cabin behind it: the far windows lit by the wall, seats, wheel, a racket on the back seat
    front = [(312, 284), (314, 190), (404, 190), (477, 284)]
    rear = [(298, 284), (300, 190), (150, 190), (104, 206), (88, 284)]
    c.path(soft(front, [5, 8, 9, 6]), ink("#0c222c"), **turn)
    c.path(soft(rear, [5, 8, 26, 34, 14]), ink("#0c222c"), **turn)
    c.path(soft([(322, 268), (324, 202), (396, 202), (447, 268)], 7), ink("#6b4a3c"), **turn)
    c.path(soft([(288, 268), (290, 202), (156, 202), (116, 216), (106, 268)], [7, 7, 20, 26, 10]), ink("#6b4a3c"), **turn)
    seat = "#08161d"
    c.path(path(("M", 322, 284), ("C", 322, 262, 326, 238, 332, 226), ("C", 336, 217, 352, 217, 354, 227), ("C", 357, 244, 352, 256, 362, 266), ("L", 392, 270), ("L", 394, 284), ("Z",)), ink(seat), **turn)
    c.path(path(("M", 140, 284), ("C", 146, 262, 154, 244, 164, 235), ("C", 170, 230, 182, 231, 183, 239), ("C", 185, 252, 182, 262, 190, 269), ("L", 284, 272), ("L", 284, 284), ("Z",)), ink(seat), **turn)
    c.path(band([(438, 246), (446, 258), (450, 274)], 5), ink(seat), **turn)
    c.path(oval(238, 232, 17, 23) + " " + oval(238, 232, 13, 19, True), ink(seat), **turn)
    c.path(" ".join([plate(x, 232 - h, x + 1.4, 232 + h) for x, h in ((230, 17), (237.4, 20), (244.8, 17))] + [plate(238 - w, y, 238 + w, y + 1.4) for y, w in ((223, 13), (231, 14), (239, 13))]), ink(seat, 80), **turn)
    c.path(outline([(234, 253), (242, 253), (240.6, 284), (235.4, 284)]), ink(seat), **turn)
    # what the panes mirror
    c.path(outline([(344, 190), (366, 190), (432, 284), (410, 284)]) + " " + outline([(374, 190), (380, 190), (446, 284), (440, 284)]), ink("#bfe9ee", 20), **turn)
    c.path(outline([(212, 191), (238, 190.5), (200, 284), (174, 284)]), ink("#bfe9ee", 16), **turn)
    # the windscreen, edge on: the ball meets this line
    c.path(outline([(419.6, 184), (498, 284), (490, 284), (412, 184)]), ink("#a9dfe6"), **turn)
    c.path(soft([(470, 284), (456, 266), (478, 264), (490, 279), (488, 286)], 5), ink(PETROL["side"]), **turn)      # the mirror
    # seams, handle, lamps, bumpers
    seam = paint(stroke_color=PETROL["low"], stroke_width=2)
    c.line([(305, 288), (305, 386), (318, 396)], seam, **turn)
    c.line([(492, 292), (490, 372), (482, 396)], seam, **turn)
    c.path(soft([(318, 316), (346, 316), (346, 322), (318, 322)], 3), ink(PETROL["edge"]), **turn)
    for x0, x1 in ((48, 112), (606, 670)):
        c.path(soft([(x0, 376), (x1, 376), (x1, 390), (x0, 390)], 7), ink("#c9d3d2"), **turn)
        c.path(soft([(x0 + 1, 384), (x1 - 1, 384), (x1 - 2, 390), (x0 + 2, 390)], 3), ink("#6d8086"), **turn)
    for look, off in (("#8e1c1a", "{d <= 100}"), ("#ff4a2c", "{d > 100}")):
        c.path(soft([(56, 312), (66, 309), (66, 344), (56, 345)], 4), ink(look), hidden=off, **turn)
    c.path(oval(645, 338, 13, 15), ink("#c9d3d2"), **turn)
    c.path(oval(646, 338, 10, 12), ink("#fff0c0"), **turn)
    c.path(oval(647, 336, 5, 6), ink("#fffdf4"), **turn)
    # a finger on the car switches its lamps on
    c.path(oval(646, 338, 10, 12), ink("#fffdf4"), hidden="{held != 1}", **turn)
    c.disc(660, 338, 60, light("#fff0c0", 100), hidden="{held != 1}")

    # lamplight on the metal stays under the bulb while the car passes below it
    marks = (-1, -0.6, -0.2, 0.2, 0.6, 1)
    for reach, thick, strong in ((90, 6.5, 38), (50, 5, 100)):
        look = ink(PETROL["warm"], strong)
        for x0, x1, height in ((176, 398, "22.6 + pow((%s - 292) / 130, 2) * 6"), (518, 622, "140.6 + pow(max(%s - 540, 0) / 76, 2) * 11")):
            edge = []
            for side, along in ((0, marks), (1, marks[-2:0:-1])):
                for m in along:
                    x = "clamp(%s + %s, %d, %d)" % (LAMP, n(m * reach), x0, x1)
                    lamp = BULB[0] + CAR - TOUCH * SCALE + m * reach
                    depth = " + clamp(min(%s * 1.5 + %s, %s - %s * 1.5) * 0.2, 0, %s)" % (X, n(lamp - x0), n(x1 - lamp), X, n(thick * (1 - m * m))) if side else ""
                    edge.append(["{(%s - 42) / 6.8}" % x, "{(%s%s) / 3.8}" % (height % x, depth)])
            c.add(type="polygon", points=edge, **{"class": look}, **turn)
        edge = []
        for side, along in ((0, (-1, 0, 1)), (1, (0,))):       # down the edge of the windscreen
            for m in along:
                t = "clamp((%s + %s - 420) / 78, 0.03, 0.97)" % (LAMP, n(m * reach * 0.6))
                edge.append(["{(%s + 78.4 * %s) / 6.8}" % (n(376.5 - side * thick * 1.5), t), "{(34.5 + 100 * %s) / 3.8}" % t])
        c.add(type="polygon", points=edge, **{"class": look}, **turn)
    # past the mark the tin's paint runs down the wing
    spill = path(("M", -21, 0), ("C", -8, -4, 12, -2, 21, 2), ("C", 22, 8, 17, 10, 15, 14), ("C", 14, 22, 15, 30, 11, 31), ("C", 7, 31, 8, 20, 6, 15),
                 ("C", 4, 11, 0, 12, -1, 17), ("C", -2, 28, 0, 46, -5, 47), ("C", -10, 46, -7, 28, -9, 17), ("C", -11, 12, -17, 12, -21, 0), ("Z",))
    run = "clamp(f * 5 - 4, 0, 1)"
    c.add(type="path", **{"class": ink("#f6efdc")}, d=spill, view=[-22, -4, 44, 52], width="6.47%", height="{max(%s * 13.7, 0.1) * 1%%}" % run,
          at={"x": n((582 - 42) / 6.8), "y": "{%s + %s * 6.85}" % (n((289 - 150) / 3.8), run)}, hidden="{f <= 0.8}", **turn)

    # wheels stand on the floor and turn by the distance rolled
    for wx in (182, 566):
        c.path(path(("M", wx - 54, 409), ("C", wx - 54, 372, wx - 30, 350, wx, 350), ("C", wx + 30, 350, wx + 54, 372, wx + 54, 409), ("Z",)), ink("#071219"), **turn)
        c.disc(wx, GROUND - WHEEL, WHEEL, flat("#15120f", border_radius=ROUND))
        c.disc(wx, GROUND - WHEEL, 29, flat("#2b2724", border_radius=ROUND))
        c.disc(wx, GROUND - WHEEL, 26, flat("#b9c4c4", border_radius=ROUND))
        holes = " ".join(oval(16.2 * math.cos(math.radians(a)), 16.2 * math.sin(math.radians(a)), 4.6, 4.6) for a in range(0, 360, 60))
        c.own(wx, GROUND - WHEEL, 60, holes, ink("#26313a"), rotate="{wrap(%s * (%d - %s), 360)}" % (n(SCALE / WHEEL * 180 / math.pi, 4), TOUCH, X))
        c.own(wx, GROUND - WHEEL, 60, band(arc(0, 0, 23.5, 23.5, 200, 310), 3), ink("#f6fbfa"))      # its rim faces the bulb
        c.disc(wx, GROUND - WHEEL, 7, flat("#e8eeec", border_radius=ROUND))
    return riding(c.node(at={"x": rides(42 + 340 - CAR), "y": 50}, width="100%", height="100%"), 340, 680, 380)


LANE = 2400                                                   # px, wide enough that no place on it is below 0 %


def rides(px):
    """A place on the lane that rides with the car, `px` where it stands at the touch."""
    return {"expr": "%s + (%d - %s) * %s" % (n((px + (LANE - W) / 2) / LANE * 100, 3), TOUCH, CLAMPED, n(SCALE / LANE * 100, 5)), "ease": LIVE["r"]["ease"]}


def riding(node, y, w, h):
    """`node`, w by h px about height y, on a lane past both edges of the stage: `at` stops at 0 and 100 %."""
    node.update(width=pct(w, LANE), height=n(h))
    return {"type": "box", "at": [50, n(y / 4.8)], "width": pct(LANE, W), "height": pct(h, H), "padding": 0, "hidden": "{!has(d)}", "children": [dict(node, height="100%")]}


# ================================================================================================ the ball
def crescent(r, dx, dy, r2):
    """What a disc of `r` keeps outside a disc of `r2` centred (dx, dy) from it, as one outline."""
    away = math.hypot(dx, dy)
    along = (away * away + r * r - r2 * r2) / (2 * away)
    half = math.degrees(math.acos(along / r))
    toward = math.degrees(math.atan2(dy, dx))
    inner = math.degrees(math.asin(math.sin(math.radians(half)) * r / r2))
    if along < away:                                          # the lens closes on the near side of the second disc
        inner = 180 - inner
    outer = arc(0, 0, r, r, toward + half, toward + 360 - half, 20)
    back = arc(dx, dy, r2, r2, toward + 360 - inner, toward + inner, 20)
    return path(("M", *outer[0]), *through(outer), *through(back), ("Z",))


def blackout(g):
    """The light fails the moment the reading is lost or found, and comes back while the sign turns: the car leaves and arrives in the dark."""
    dark = "(c > %d ? z + 1 : 0 - z)" % FARTHEST
    for layer in range(10):
        g.box(0, 0, W, H, flat("#0b0509", 24), hidden="{%s <= %s}" % (dark, n(layer * 0.095)))


def front():
    """The ball on its string and the paint tin. All of the ball turns about the hook: its boxes are centred there."""
    b = Group(0, 0, W, H, {
        **LIVE,
        "g": place(1600),
        "t": eased("d < %d" % TOUCH, 2000),
        "f": eased("d < -24", 1500, "ease-out"),
        "z": eased(ZONE, 700, "ease-in-out", -1),            # not `overshoot`: a finger would swap the plate at once
        "b": eased("max(-15 - d, 0) * %s" % SCALE, 1100, "ease-in-out"),
    })
    crates(b)
    angle = "max(%s, %s) + %s" % (HELD, SWINGS, KICKED)
    tall = STRING + BALL + 4

    def hung(d, look, dx=0, dy=0):
        """An outline about the ball's middle, moved (dx, dy)."""
        b.add(type="path", **{"class": look}, at=b.at(*HOOK), width=pct(BALL * 2 + 8, W), height=pct(tall * 2, H),
              view=[-BALL - 4 - dx, -tall - STRING - dy, BALL * 2 + 8, tall * 2], d=d, rotate="{0 - (%s)}" % angle)

    # its shadow on the bricks and the bonnet, away from the bulb
    b.disc(0, 0, 62, light("#1c080c", 74), at={"x": "{%s + 0.436 * (%s)}" % (n((HOOK[0] + 26) / 8, 2), angle), "y": n((HOOK[1] + STRING + 38) / 4.8)})
    hung(plate(-1, -STRING + 5, 1, -BALL + 2), ink("#e8d3a6"))
    hung(oval(0, 0, BALL + 2, BALL + 2), ink("#b9cf30", 40))      # the nap at its edge
    hung(oval(0, 0, BALL, BALL), ink("#d2e437"))

    def lit(dx, dy, r, colour, strong):                       # what the light paints stays on the bulb's side as it swings
        b.disc(0, 0, r, light(colour, strong), at={"x": "{%s + 0.436 * (%s)}" % (n((HOOK[0] + dx) / 8, 2), angle),
                                                   "y": "{%s - 0.0063 * pow(%s, 2)}" % (n((HOOK[1] + STRING + dy) / 4.8, 2), angle)})

    lit(-7, -8, 32, "#faff8e", 80)
    for off, grow in ((8, 0), (15, 1), (23, 3), (31, 6)):         # it turns away from the bulb
        hung(crescent(BALL, -off * 0.5, -off * 0.87, BALL + grow), ink("#5c7d12", 26))
    seams = " ".join(band(arc(63 * math.cos(math.radians(side)), 63 * math.sin(math.radians(side)), 47, 47, side + 180 - 36, side + 180 + 36, 12), 4.4) for side in (205, 25))
    hung(seams, ink("#fbfdf0"))
    hung(crescent(BALL, -11, -19, BALL + 1), ink("#3d5a0c", 26))
    lit(-15, -21, 13, "#ffffff", 80)

    # the paint tin: its box tips, a beat, then it turns over once and lies on the bonnet
    fall = "clamp(f * 2.6 - 1.1, 0, 1)"
    slid = "%s * 0.8" % SHOVE
    hop = "(26 + 44 * clamp((-15 - %s) / 10, 0, 1))" % X      # on its way home it stays below the sign
    at = {"x": "{(%d + %s + (%d + %s - %s) * %s) / 8}" % (TIN[0], slid, 628 - TIN[0], SHOVE, slid, fall),
          "y": "{(%d - 35 * %s - %s * sin(%s * 180)) / 4.8}" % (TIN[1], fall, hop, fall)}
    turn = "{%s * -0.26 * (1 - %s) - 446 * %s}" % (SHOVE, fall, fall)
    for d, colour in ((soft([(-15, -14), (15, -14), (15, 15), (-15, 15)], 2), "#d8d2c0"), (plate(-15, -5, 15, 8), "#2f7f78"),
                      (soft([(-17, -17), (17, -17), (17, -11), (-17, -11)], 2), "#f6efdc"), (plate(-12, -11, -8, 15), "#ffffff")):
        b.own(0, 0, 56, d, ink(colour), at=at, rotate=turn)
    blackout(b)
    sign(b)
    return b.node()


# ================================================================================================ the room
BRICK_H, BRICK_W = 24.25, 66.0


def room():
    """Everything that never moves, drawn once into the stage's own copy."""
    g = Group(0, 0, W, H)
    nodes = []

    def glow(cx, cy, size, colour, strong):
        g.disc(cx, cy, size / 2.0, light(colour, strong))

    glow(BULB[0], BULB[1] + 30, 1240, "#8c3a26", 92)
    glow(BULB[0], BULB[1] + 10, 640, "#d2693a", 74)
    glow(BULB[0], BULB[1], 300, "#ffb766", 66)
    # bricks: the joints, then a few that were fired darker or paler
    joint = flat("#2a0f12", 34)
    odd = [(3, 1), (5, 3), (9, 2), (2, 5), (7, 4), (4, 7), (8, 6), (10, 5), (1, 8), (6, 9), (3, 11), (9, 9), (5, 12), (10, 12), (7, 13), (2, 14), (6, 1), (11, 8), (1, 3)]
    for index, (column, row) in enumerate(odd):
        x0 = 34 + (column - 1) * BRICK_W + (row % 2) * BRICK_W / 2
        g.box(x0, 22 + row * BRICK_H, x0 + BRICK_W, 22 + (row + 1) * BRICK_H, flat("#2a0f12", 26) if index % 3 else flat("#ffb070", 12))
    g.add(type="repeat", count=15, children=[{"type": "box", "class": joint, "width": "100%", "height": "0.42%", "at": {"x": 50, "y": "{%s + (i + 1) * %s}" % (n(22 / 4.8), n(BRICK_H / 4.8, 4))}}])
    g.add(type="repeat", count=192, children=[{"type": "box", "class": joint, "width": "0.25%", "height": "%s%%" % n(BRICK_H / 4.8), "at": {
        "x": "{%s + wrap(i, 12) * %s + wrap(floor(i / 12), 2) * %s}" % (n(34 / 8.0), n(BRICK_W / 8, 4), n(BRICK_W / 16, 4)),
        "y": "{%s + floor(i / 12) * %s}" % (n((22 + BRICK_H / 2) / 4.8, 3), n(BRICK_H / 4.8, 4))}}])

    # shelf and tools, hidden behind the parked car
    dark, wood, edge = ink("#2b1216"), ink("#6b3a24"), ink("#c98548")
    g.path(plate(92, 118, 292, 126), wood)
    g.path(plate(92, 118, 292, 120), edge)
    g.path(outline([(110, 126), (118, 126), (110, 146)]) + " " + outline([(266, 126), (274, 126), (266, 146)]), dark)
    g.path(soft([(112, 84), (146, 84), (146, 118), (112, 118)], 3), ink("#4d7a78"))
    g.path(plate(112, 95, 146, 107), ink("#e0c491"))
    g.path(soft([(109, 80), (149, 80), (149, 87), (109, 87)], 2), ink("#8fb0a4"))
    g.path(soft([(158, 96), (184, 96), (184, 118), (158, 118)], 3), ink("#b8502f"))
    g.path(soft([(155, 92), (187, 92), (187, 98), (155, 98)], 2), ink("#e08a56"))
    g.path(soft([(204, 76), (216, 76), (216, 88), (224, 96), (224, 118), (196, 118), (196, 96), (204, 88)], 3), ink("#5a3340"))
    g.path(plate(196, 102, 224, 112), ink("#d8b98a"))
    # one light: every lit side faces the bulb
    lit = ink("#ffcf8a", 60)
    g.path(plate(143, 87, 146, 118) + " " + plate(181, 98, 184, 118) + " " + plate(221, 97, 224, 118), lit)
    for x in (128, 170, 214, 254):
        g.path(oval(x, 150, 2.5, 2.5), dark)
    g.path(soft([(113, 152), (143, 152), (149, 170), (137, 174), (134, 164), (122, 164), (118, 174), (108, 170)], 4), ink("#4a211c"))   # a saw
    g.path(outline([(118, 174), (138, 174), (128, 252), (122, 252)]), ink("#8d6a60"))
    g.path(soft([(166, 152), (174, 152), (175, 246), (165, 246)], 3), ink("#6b3a24"))                                                  # a hammer
    g.path(soft([(152, 154), (184, 154), (184, 168), (166, 168), (152, 160)], 3), ink("#8d6a60"))
    g.path(oval(214, 158, 12, 12) + " " + oval(214, 158, 5.5, 5.5, True) + " " + plate(210, 168, 218, 236) + " " + soft([(204, 232), (210, 232), (210, 243), (218, 243), (218, 232), (224, 232), (223, 252), (205, 252)], 3), ink("#8d6a60"))
    g.path(oval(254, 180, 22, 28) + " " + oval(254, 180, 15, 21, True), ink("#4a211c"))                                                # a coil of hose
    g.path(oval(258, 184, 22, 28) + " " + oval(258, 184, 15, 21, True), ink("#6d3326"))

    # floor: a pool under the bulb, the painted line where the bumper stops
    nodes.append(None)
    g2 = Group(0, 0, W, H)
    g2.box(6, 398, 794, 500, light("#e87a3c", 62))
    g2.box(BULB[0] - 250, 414, BULB[0] + 270, 480, light("#ffb066", 40))
    g2.path(outline([(655, 412), (665, 412), (673, 480), (660, 480)]), ink("#f3d9a0", 62))
    g2.path(plate(0, 410, W, 412), ink("#1a0c10"))
    # the open door, and the night outside
    g2.path(plate(26, 22, 38, 410), ink("#4a1f1d"))
    g2.path(plate(36, 22, 38, 410), ink("#e08a56", 70))
    nodes[nodes.index(None):] = []
    floor = {"type": "box", "at": [50, n(445 / 4.8)], "width": "100%", "height": "14.58%",
             "class": paint(background_color="#4a2a2a", gradient_to="#24141a", gradient_direction="to-bottom", fill_dither=True)}
    night = {"type": "box", "at": [n(13 / 8.0), 50], "width": "3.25%", "height": "100%",
             "class": paint(background_color="#101a3c", gradient_to="#33406e", gradient_direction="to-bottom", fill_dither=True)}
    return {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "cache": True,
            "class": paint(background_color="#371619"), "children": nodes + [g.node(), floor, night, g2.node()]}


def ceiling(g2):
    """The joist, the door's drum and the bulb, over the light they throw."""
    # joist, door drum, the bulb
    g2.box(0, 0, W, 22, flat("#200d10"))
    g2.box(0, 20, W, 22, flat("#c0733f", 70))
    g2.path(soft([(-8, 22), (54, 22), (54, 58), (44, 66), (-8, 66)], 5), ink("#30161a"))
    g2.path(plate(52, 24, 54, 57), ink("#e08a56", 80))
    g2.path(plate(0, 66, 24, 74) + " " + plate(0, 76, 24, 84), ink("#4a5a86"))
    g2.path(outline([(474, 22), (482, 22), (482, 29), (478, 33), (474, 29)]), ink("#200d10"))
    g2.box(BULB[0] - 1, 22, BULB[0] + 1, 40, flat("#200d10"))
    g2.path(soft([(BULB[0] - 8, 38), (BULB[0] + 8, 38), (BULB[0] + 7, 54), (BULB[0] - 7, 54)], 3), ink("#4a2a1c"))
    g2.box(BULB[0] - 7, 51, BULB[0] + 7, 54, flat("#e8a860"))
    g2.disc(BULB[0], BULB[1], 65, light("#fff0c4", 90))
    g2.disc(BULB[0], BULB[1], 16, flat("#ffdf8e", border_radius=ROUND))
    g2.disc(BULB[0], BULB[1], 17, light("#ffffff", 100))


# ================================================================================================ light and shade that answer
def lamplight(g):
    """On the mark the room warms, by as much as the car is on it."""
    k = "(clamp((24 - %s) / 20, 0, 1) * clamp((%s + 30) / 20, 0, 1))" % (X, X)
    for cx, cy, size, colour, strong in ((BULB[0], BULB[1], 860, "#ff8a34", 38), (BULB[0], BULB[1], 300, "#ffdc96", 60)):
        g.add(type="box", at=g.at(cx, cy), width="{%s * %s%%}" % (k, n(size / 8.0)), height="{%s * %s%%}" % (k, n(size / 4.8)), hidden="{%s == 0}" % k, **{"class": light(colour, strong)})


def brakes(g):
    """The brake lamp's light, behind the car: only the night, the jamb and the floor take it."""
    lit = "clamp((115 - %s) / 20, 0, 1)" % X
    for dx, y, wide, high, colour, strong in ((-6, 335, 150, 130, "#ff3a1e", 72), (-16, 436, 180, 27, "#ff5a30", 66)):
        g.add(type="box", at={"x": "{max(%s + %s, 0) / 8}" % (62 - CAR + dx, MOVED), "y": n(y / 4.8)}, width="{%s * %s%%}" % (lit, n(wide / 8)),
              height="{%s * %s%%}" % (lit, n(high / 4.8)), hidden="{%s > 114}" % X, **{"class": light(colour, strong)})


# ================================================================================================ the sign
SIGN = (690, 150)


ZONE = "(d <= 100) + (d <= 15) + (d < -15)"
LOST = "c > %d" % FARTHEST                  # the plate turns blank until it says so
TURNED = "max(abs(cos(z * 180)), 0.03)"     # 1 face on, 0 edge on


def sign(g):
    """A plate on a ceiling rod: it turns about the rod, edge on between two faces."""
    cx, cy = SIGN
    white, black, red, amber, blue = "#fbf3e2", "#1a1214", "#cf2a22", "#f6a81c", "#1f5cab"
    g.box(cx - 2, 20, cx + 2, cy, flat("#200d10"))
    g.box(cx + 1, 20, cx + 2, cy, flat("#c0733f", 60))

    def on(d, look, hidden, dx=0, dy=0):
        g.add(type="path", **{"class": look}, at=g.at(cx + dx, cy + dy), width="{%s * 27.5%%}" % TURNED, height=pct(220, H),
              view=[cx - 110, cy - 110, 220, 220], d=d, hidden=hidden)

    def face(index, layers, words=()):
        for d, colour, strong, dx, dy in layers:
            on(d, ink(colour, strong), "{round(z) != %d}" % index, dx, dy)
        for d, colour in words:
            on(d, ink(colour), "{round(z) != %d || %s}" % (index, LOST))
        d = layers[1][0]
        for below, dark in ((0.9, 14), (0.6, 18), (0.35, 24)):   # it darkens as it turns from the bulb
            on(d, ink("#12060a", dark), "{round(z) != %d || %s > %s}" % (index, TURNED, below))

    def right(sx, ox, k, down=0):                                       # an arrow, pointing right (sx 1) or left (-1)
        pts = [(-56, -13), (6, -13), (6, -42), (58, 0), (6, 42), (6, 13), (-56, 13)]
        return soft([(ox + sx * x * k, cy + down + y * k) for x, y in pts], [2, 3, 5, 5, 5, 3, 2])

    disc = oval(cx, cy, 92, 92)
    grey = "#7d8791"
    face(-1, [(disc, "#12060a", 42, 12, 14), (disc, white, 100, 0, 0), (oval(cx, cy, 83, 83), grey, 100, 0, 0), (lettering("?", cx, cy - 46, 92.0, 0), white, 100, 0, 0)])
    face(0, [(disc, "#12060a", 42, 12, 14), (disc, white, 100, 0, 0), (oval(cx, cy, 83, 83), blue, 100, 0, 0)],
         [(right(1, cx, 0.66, -40), white), (plate(cx - 24.5, cy + 41.5, cx - 15.5, cy + 50.5) + " " + lettering("m", cx + 42, cy + 11.5, 39.0, 0), white)])

    def rhomb(half, r):
        return soft([(cx, cy - half), (cx + half, cy), (cx, cy + half), (cx - half, cy)], r)

    face(1, [(rhomb(102, 13), "#12060a", 42, 12, 14), (rhomb(102, 13), amber, 100, 0, 0), (rhomb(92, 10), black, 100, 0, 0), (rhomb(84, 8), amber, 100, 0, 0)],
         [(lettering("cm", cx, cy + 19, 29.0, 3.5), black)])
    # the distance as drawn: metres and tenths under the arrow, whole centimetres from 100 down; one set of digits for both
    far = "(z < 0.5)"
    reading = "(%s ? clamp(round(%s / 10), 10, 49) : clamp(round(%s), 15, 100))" % (far, X, X)
    cap, gap = 62.0, 7.5
    slot = 56 * cap / 100
    ink_of = "{z < 0.5 ? '%s' : '%s'}" % (ink(white), ink(black))

    def digit(d, hidden, side):
        g.add(type="path", **{"class": ink_of}, at={"x": "{%s + (%d * %s - 2.45 * %s) * %s}" % (n(cx / 8), side, far, far, TURNED), "y": "{%s + 7.7 * %s}" % (n((cy - 11) / 4.8, 2), far)},
              width="{%s * (25.5 - 4 * %s) * 1%%}" % (TURNED, far), height="{(42.5 - 6.67 * %s) * 1%%}" % far, view=[cx - 110, cy - 110, 220, 220], d=d, hidden=hidden)

    for number in range(10):
        for side, value in ((-1, "floor(%s / 10)" % reading), (1, "wrap(%s, 10)" % reading)):
            digit(lettering(str(number), cx + side * (slot + gap) / 2, cy - cap / 2, cap, 0), "{z < -0.5 || z >= 1.5 || %s != %d || %s > 99 || %s}" % (value, number, reading, LOST), side)
    on(lettering("100", cx, cy - 33, 46.0, 5.0), ink(black), "{round(z) != 1 || %s < 100 || %s}" % (reading, LOST))

    def octagon(half, r):
        t = half * math.tan(math.radians(22.5))
        return soft([(cx + x, cy + y) for x, y in ((t, -half), (half, -t), (half, t), (t, half), (-t, half), (-half, t), (-half, -t), (-t, -half))], r)

    face(2, [(octagon(96, 5), "#12060a", 42, 12, 14), (octagon(96, 5), white, 100, 0, 0), (octagon(88, 4), red, 100, 0, 0),
             (lettering("STOP", cx, cy - 31, 62.0, 6.5), white, 100, 0, 0)])

    def board(w, h, r):
        return soft([(cx - w, cy - h), (cx + w, cy - h), (cx + w, cy + h), (cx - w, cy + h)], r)

    face(3, [(board(93, 63, 14), "#12060a", 42, 12, 14), (board(93, 63, 14), red, 100, 0, 0), (board(80, 50, 6), white, 100, 0, 0),
             (right(-1, cx, 0.95), black, 100, 0, 0)])

# ================================================================================================ what the bumper meets
# The bumper drives the boxes; `b` remembers how far, so that they come home by themselves once it lets go.
SHOVE = "max(max(-15 - %s, 0) * %s, (c < -15 ? 0 : b))" % (X, SCALE)
CRATE = 687                                                   # px, the lower box's near side


def crates(g):
    def slab(x0, y0, x1, y1, colour, strong=100):
        g.box(x0, y0, x1, y1, flat(colour, strong), at={"x": g.fx((x0 + x1) / 2.0, SHOVE), "y": n(((y0 + y1) / 2.0 - g.y0) / g.h * 100)})

    x0, x1 = CRATE, CRATE + 82
    slab(x0 - 4, 442, x1 + 16, 450, "#0b0508", 50)
    slab(x0, 382, x1, 446, "#a9683a")
    slab(x0, 382, x1, 386, "#e0a062")
    slab(x0, 386, x0 + 3, 446, "#d08d52")
    slab(x0, 424, x1, 446, "#6b3a26", 55)
    slab(x0 + 34, 382, x0 + 48, 446, "#e6bd84", 75)
    slab(x0 + 10, 398, x0 + 26, 410, "#f1dcb4", 80)
    # the upper one tips toward the bonnet as the lower is driven from under it
    px, py = x0 + 8, 382
    tip = "{%s * -0.26}" % SHOVE
    where = {"x": g.fx(px, "%s * 0.8" % SHOVE), "y": n((py - g.y0) / g.h * 100)}
    for d, colour, strong in ((plate(0, -46, 62, 0), "#b87642", 100), (plate(0, -46, 62, -42), "#eeb274", 100), (plate(0, -42, 3, 0), "#dc9a5e", 100),
                              (plate(0, -14, 62, 0), "#6b3a26", 45), (plate(25, -46, 36, 0), "#e6bd84", 75)):
        g.own(px, py, 150, d, ink(colour, strong), at=where, rotate=tip)


TIN = (724, 320)                                              # px, its middle on the upper box


def back():
    g = Group(0, 0, W, H, {
        **LIVE,
    })
    lamplight(g)
    ceiling(g)
    brakes(g)
    return g.node()


def tight(node):
    """A long value written without its spaces: the panel reads 255 bytes of one."""
    if isinstance(node, dict):
        return {key: tight(value) for key, value in node.items()}
    if isinstance(node, list):
        return [tight(value) for value in node]
    return node.replace(" ", "") if isinstance(node, str) and node.startswith("{") and len(node) > 150 else node


def build_doc():
    PAINTS.clear()
    stage = tight([room(), back(), car(), front()])
    return tidy({
        "lumilang": 1,
        "id": "parking_tennis",
        "root": {"type": "row", "width": "fill", "height": "fill", "gap": 0, "padding": 0, "justify": "end", "align": "center", "style": {"background-color": "#200d10"},
                 "children": [{"type": "box", "id": "bay", "width": W, "height": H, "padding": 0, "children": stage,
                               "drag": {"mode": "relative", "start": "press", "release": "fling", "pressed": "held",
                                        "x": {"set": "d", "min": NEAREST, "max": FARTHEST, "step": 1, "direction": "to-left"}},
                               "on": {"drag-end": "car.push"}}]},
        "classes": dict(PAINTS),
    })


if __name__ == "__main__":
    sys.exit(parking(__file__, build_doc, held=0))
