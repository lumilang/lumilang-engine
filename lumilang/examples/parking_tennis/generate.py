#!/usr/bin/env python3
"""Generate parking_tennis.lumi.json - a garage parking aid as the tennis ball
on a string: the car rolls in under a workshop lamp until its windscreen meets
the ball, and a road sign on the wall says what to do.

One state key, `d`, the distance to the stop line in cm (above 0 still to go,
below 0 past it). All geometry is stated in px of the 800x480 stage and written
out in percent of the box it lives in, so the picture scales whole; smaller
boards crop it from the left.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import tidy  # noqa: E402
from _parking import ellipse_arc, parking  # noqa: E402

W, H = 800, 480

# ---- the one state key ------------------------------------------------------------------------------------
# d = cm to the stop line. Comparisons are 1 or 0, so a value that differs per zone is a sum of products.
PUSH = "clamp(d-15,-30,0)"                                   # px the glass has pushed the ball, 0 .. -30
ANG = "(acos(0.5736+0.004096*%s)-55)" % PUSH                 # string angle off plumb; the glass leans 55 deg
TAUT_X = "62.5+25*sin%s" % ANG                               # hook at 500 px, string 200 px
TAUT_Y = "4.58+41.67*cos%s" % ANG
SHOVE = "clamp(-d-15,0,20)"                                  # cm past the stop zone, 0 .. 20
ROOF_X = "51.88+0.375*%s" % SHOVE                            # the ball lying on the roof rides with the car
BALL_X = "{(d<-15)*(%s)+(d>=-15)*(%s)}" % (ROOF_X, TAUT_X)
BALL_Y = "{(d<-15)*27.5+(d>=-15)*(%s)}" % TAUT_Y
IN_GO, IN_SLOW, IN_STOP, IN_BACK = "{d <= 100}", "{d > 100 || d <= 15}", "{d > 15 || d < -15}", "{d >= -15}"


def car_x(at_stop_pct):
    """x (percent of the stage) of a point that rides with the car; at_stop_pct is where it is at d = 15."""
    return ("{%s-0.3*clamp(d-15,0,85)-0.075*clamp(d-100,0,300)-0.125*clamp(d-15,-30,0)-0.375*clamp(d+15,-20,0)}"
            % at_stop_pct)


def n(v, nd=2):
    v = round(float(v), nd)
    return int(v) if v == int(v) else v


def pct(v):
    return "%s%%" % n(max(v, 0.01))


def mix(a, b, t):
    """Colour a moved t of the way to colour b."""
    pa = [int(a[i:i + 2], 16) for i in (1, 3, 5)]
    pb = [int(b[i:i + 2], 16) for i in (1, 3, 5)]
    return "#%02x%02x%02x" % tuple(int(round(x + (y - x) * t)) for x, y in zip(pa, pb))


CLASSES = {}


def cls(name, **style):
    CLASSES[name] = {k.replace("_", "-"): v for k, v in style.items()}
    return name


def by(wide, regular=None, compact=None):
    """A `when` for the three stages. An 800x480 board is `regular` and `wide` at once and patches apply in
    the order listed, so `wide` is restated last."""
    out = {}
    if compact is not None:
        out["compact"] = compact
    if regular is not None:
        out["regular"] = regular
        out["wide"] = wide
    return out


K_REG, K_CMP = 2.0 / 3.0, 0.5                      # the stage on 480x320 and on 320x240


def stroke_w(name, colour, w, **more):
    r, c = max(1, int(round(w * K_REG))), max(1, int(round(w * K_CMP)))
    return cls(name, stroke_color=colour, stroke_width=w,
               when=by({"stroke-width": w}, {"stroke-width": r}, {"stroke-width": c}), **more)


def sized_class(name, size, **style):
    r, c = int(round(size * K_REG)), int(round(size * K_CMP))
    return cls(name, width=size, height=size,
               when=by({"width": size, "height": size}, {"width": r, "height": r}, {"width": c, "height": c}),
               **style)


def glow(name, size, colour, opa):
    return sized_class(name, size, background_color=colour, fill_glow=100, background_opacity=opa, border_width=0)


def radius(v):
    return {"border-radius": v, "when": by({"border-radius": v}, {"border-radius": max(1, int(round(v * K_REG)))},
                                           {"border-radius": max(1, int(round(v * K_CMP)))})}


ROUND = "60mm"


class Canvas:
    """Nodes drawn in px of the stage, written in percent of one frame. Plain shapes are gathered into
    `shapes` groups (one widget each); nodes that need a finish (ramp, glow, pattern, loop) stay boxes."""

    def __init__(self, x0, y0, w, h, mirror=None):
        self.x0, self.y0, self.w, self.h, self.mirror = x0, y0, w, h, mirror
        self.items = []      # (plain?, node)

    def X(self, x):
        return self.mirror - x if self.mirror is not None else x

    def P(self, x, y, nd=1):
        return [n((self.X(x) - self.x0) / self.w * 100, nd), n((y - self.y0) / self.h * 100, nd)]

    def _add(self, plain, node):
        self.items.append((plain, node))
        return node

    def poly(self, pts, c, **kw):
        assert 3 <= len(pts) <= 16, (c, len(pts))
        node = {"type": "polygon", "class": c, "points": [self.P(x, y) for x, y in pts]}
        node.update(kw)
        return self._add(True, node)

    def polys(self, list_of_pts, c, **kw):
        for pts in list_of_pts:
            self.poly(pts, c, **kw)

    def spin(self, cx, cy, size, pts, c, rotate, **kw):
        """A polygon in its own square box centred on (cx, cy), so it can turn about that point."""
        h = size / 2.0
        node = {"type": "polygon", "class": c, "at": self.P(cx, cy, 2), "width": pct(size / self.w * 100),
                "height": pct(size / self.h * 100), "rotate": rotate,
                "points": [[n((x - cx + h) / size * 100, 1), n((y - cy + h) / size * 100, 1)] for x, y in pts]}
        node.update(kw)
        return self._add(True, node)

    def line(self, pts, c, **kw):
        node = {"type": "line", "class": c, "points": [self.P(x, y) for x, y in pts]}
        node.update(kw)
        return self._add(True, node)

    def rect(self, x0, y0, x1, y1, c, fancy=False, **kw):
        node = {"type": "box", "class": c, "at": self.P((x0 + x1) / 2.0, (y0 + y1) / 2.0, 2),
                "width": pct((x1 - x0) / self.w * 100), "height": pct((y1 - y0) / self.h * 100)}
        node.update(kw)
        return self._add(not fancy, node)

    def disc(self, cx, cy, r, c, fancy=False, **kw):
        return self.rect(cx - r, cy - r, cx + r, cy + r, c, fancy, **kw)

    def sized(self, cx, cy, c, **kw):
        """A box whose size comes from its class in px (it may be larger than the stage)."""
        node = {"type": "box", "class": c, "at": self.P(cx, cy, 2)}
        node.update(kw)
        return self._add(False, node)

    def raw(self, node, plain=False):
        return self._add(plain, node)

    def children(self):
        out, run = [], []
        for plain, node in self.items:
            if plain:
                for key in ("width", "height"):
                    if node.get(key) == "100%":
                        del node[key]
                run.append(node)
                continue
            if run:
                out.append({"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": run})
                run = []
            if node.get("type") in ("polygon", "line") and "width" not in node:
                node.update({"width": "100%", "height": "100%", "at": [50, 50]})
            out.append(node)
        if run:
            out.append({"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": run})
        return out

    def group(self, at=None, **kw):
        """The canvas as one node placed on the stage: a shapes group when every item is plain, else a box."""
        kids = self.children()
        if at is None:
            at = [n((self.x0 + self.w / 2.0) / W * 100), n((self.y0 + self.h / 2.0) / H * 100)]
        size = {"at": at, "width": pct(self.w / W * 100), "height": pct(self.h / H * 100)}
        if len(kids) == 1 and kids[0]["type"] == "shapes":
            node = kids[0]
            node.update(size)
        else:
            node = {"type": "box", "padding": 0, "children": kids}
            node.update(size)
        node.update(kw)
        return node


# ---- drawing helpers --------------------------------------------------------------------------------------
def arc_pts(cx, cy, rx, ry, a0, a1, step=30.0):
    """Points on an ellipse from a0 to a1 degrees (clockwise on screen from three o'clock), one about every `step`."""
    return ellipse_arc(cx, cy, rx, ry, a0, a1, max(1, int(round(abs(a1 - a0) / step))) + 1)


def stroke(path, w, closed=False, chunk=8):
    """A thick line with mitred joins and square ends as polygons of at most 16 points. Neighbouring pieces
    overlap by one segment, so no seam shows."""
    P = [(float(x), float(y)) for x, y in path]
    cnt = len(P)

    def seg_n(a, b):
        dx, dy = b[0] - a[0], b[1] - a[1]
        ln = math.hypot(dx, dy) or 1.0
        return (-dy / ln, dx / ln)

    offs = []
    for i in range(cnt):
        if closed:
            na, nb = seg_n(P[i - 1], P[i]), seg_n(P[i], P[(i + 1) % cnt])
        else:
            na = seg_n(P[i - 1], P[i]) if i > 0 else None
            nb = seg_n(P[i], P[i + 1]) if i < cnt - 1 else None
            na, nb = na or nb, nb or na
        mx, my = na[0] + nb[0], na[1] + nb[1]
        ln = math.hypot(mx, my)
        if ln < 1e-6:
            m, k = na, 1.0
        else:
            m = (mx / ln, my / ln)
            k = 1.0 / max(0.5, m[0] * na[0] + m[1] * na[1])
        offs.append((m[0] * k * w / 2.0, m[1] * k * w / 2.0))
    seq = list(range(cnt)) + ([0, 1] if closed else [])
    polys, a = [], 0
    while True:
        idx = seq[a:a + chunk]
        if len(idx) < 2:
            break
        left = [(P[i][0] + offs[i][0], P[i][1] + offs[i][1]) for i in idx]
        right = [(P[i][0] - offs[i][0], P[i][1] - offs[i][1]) for i in idx]
        polys.append(left + right[::-1])
        if a + chunk >= len(seq):
            break
        a += chunk - 2
    return polys


def ellipse(cx, cy, rx, ry, k=16, turn=0.0):
    return [(cx + rx * math.cos(math.radians(turn + 360.0 * j / k)), cy + ry * math.sin(math.radians(turn + 360.0 * j / k)))
            for j in range(k)]


def spark(cx, cy, r):
    w = r * 0.2
    return [(cx, cy - r), (cx + w, cy - w), (cx + r, cy), (cx + w, cy + w), (cx, cy + r), (cx - w, cy + w), (cx - r, cy),
            (cx - w, cy - w)]


def move(pts, dx, dy):
    return [(x + dx, y + dy) for x, y in pts]


# ---- the drawn alphabet: road-sign block gothic, cap height 100, stroke 17 ---------------------------------
# A glyph is a list of marks painted in order: a pill (a box with fully round ends), a rect or a polygon, in
# the ink or in the colour of the sign's face (a counter, or a cut that opens a ring). Round bowls are pills,
# so the panel draws true curves; only S and 2 are thick curved strokes.
ST = 17.0


def pill(x0, y0, x1, y1, ink=True):
    return ("pill", x0, y0, x1, y1, ink)


def rect(x0, y0, x1, y1, ink=True):
    return ("rect", x0, y0, x1, y1, ink)


def gp(pts, ink=True):
    return ("poly", pts, ink)


def flip(ops, wd):
    out = []
    for op in ops:
        if op[0] == "poly":
            out.append(("poly", [(wd - x, 100 - y) for x, y in op[1]], op[2]))
        else:
            out.append((op[0], wd - op[3], 100 - op[4], wd - op[1], 100 - op[2], op[5]))
    return out


FINE = 12.0
SIX = [pill(0, 34, 56, 100), pill(17, 51, 39, 83, False), gp([(31, 0), (50, 0), (21, 58), (2, 58)])]
GLYPHS = {
    "S": (56, [gp(p) for p in stroke(arc_pts(28, 29.25, 19.5, 20.75, 368, 90, FINE)
                                     + arc_pts(28, 70.75, 19.5, 20.75, 270, 548, FINE)[1:], ST)]),
    "T": (54, [gp([(0, 0), (54, 0), (54, 17), (35.5, 17), (35.5, 100), (18.5, 100), (18.5, 17), (0, 17)])]),
    "O": (58, [pill(0, 0, 58, 100), pill(17, 17, 41, 83, False)]),
    "P": (56, [pill(0, 0, 56, 55), rect(8, 0, 29, 17), rect(8, 38, 29, 55), pill(8, 17, 39, 38, False),
               rect(0, 0, 17, 100)]),
    "B": (58, [pill(0, 0, 54, 56.5), pill(0, 39.5, 58, 100), rect(8, 0, 28, 17), rect(8, 39.5, 30, 56.5),
               rect(8, 83, 30, 100), pill(8, 17, 37, 39.5, False), pill(8, 56.5, 41, 83, False), rect(0, 0, 17, 100)]),
    "A": (68, [gp([(0, 100), (24.5, 0), (42, 0), (17.5, 100)]), gp([(68, 100), (43.5, 0), (26, 0), (50.5, 100)]),
               gp([(24, 62), (44, 62), (47, 77), (21, 77)])]),
    "C": (56, [pill(0, 0, 56, 100), pill(17, 17, 39, 83, False), rect(32, 36, 58, 64, False)]),
    "K": (60, [rect(0, 0, 17, 100), gp([(39, 0), (60, 0), (17, 64.8), (17, 33.2)]),
               gp([(40, 100), (60, 100), (29.5, 39), (18.1, 56.2)])]),
    "0": (56, [pill(0, 0, 56, 100), pill(17, 17, 39, 83, False)]),
    "1": (38, [gp([(38, 0), (38, 100), (21, 100), (21, 26), (7, 36), (0, 23), (23, 0)])]),
    "2": (56, [gp(p) for p in stroke(arc_pts(28, 29, 19.5, 20.5, 172, 405, 14.6) + [(7.5, 86.5)], ST)]
          + [rect(0, 83, 56, 100)]),
    "3": (56, [pill(2, 0, 54, 58), pill(0, 42, 56, 100), pill(19, 17, 37, 41, False), pill(17, 59, 39, 83, False),
               rect(-2, 26, 22, 74, False)]),
    "4": (58, [rect(36, 0, 53, 100), gp([(30, 0), (50, 0), (15.2, 72), (0, 72), (0, 62)]), rect(0, 62, 58, 79)]),
    "5": (56, [pill(0, 38, 56, 100), pill(17, 55, 39, 83, False), rect(-2, 50, 4, 75, False), rect(-2, 59, 24, 73, False),
               gp([(5, 0), (54, 0), (54, 17), (22, 17), (21, 57), (4, 57)])]),
    "6": (56, SIX),
    "7": (54, [rect(0, 0, 54, 17), gp([(36, 0), (54, 0), (29, 100), (11, 100)])]),
    "8": (56, [pill(2, 0, 54, 57), pill(0, 43, 56, 100), pill(19, 17, 37, 40, False), pill(17, 60, 39, 83, False)]),
    "9": (56, flip(SIX, 56)),
}


def text_width(text, cap, gap):
    return sum(GLYPHS[ch][0] * cap / 100.0 for ch in text) + gap * (len(text) - 1)


def palette(name, ink, face):
    """The six classes one sign's lettering needs."""
    cls(name + "_ip", background_color=ink, border_radius=ROUND)
    cls(name + "_ir", background_color=ink)
    cls(name + "_ig", fill_color=ink)
    cls(name + "_fp", background_color=face, border_radius=ROUND)
    cls(name + "_fr", background_color=face)
    cls(name + "_fg", fill_color=face)
    return name


def write(canvas, text, cx, y_top, cap, pal, gap, **kw):
    """Draw `text` in the alphabet, centred on cx, cap height `cap` px, letter gap `gap` px."""
    k = cap / 100.0
    x = cx - text_width(text, cap, gap) / 2.0
    for ch in text:
        wd, ops = GLYPHS[ch]
        for op in ops:
            tone = "i" if op[-1] else "f"
            if op[0] == "poly":
                canvas.poly([(x + u * k, y_top + v * k) for u, v in op[1]], "%s_%sg" % (pal, tone), **kw)
            else:
                canvas.rect(x + op[1] * k, y_top + op[2] * k, x + op[3] * k, y_top + op[4] * k,
                            "%s_%s%s" % (pal, tone, "p" if op[0] == "pill" else "r"), **kw)
        x += wd * k + gap


# ============================================================================================ the back wall
S = Canvas(0, 0, W, H)
BULB = (430, 62)

glow("glow_a", 900, "#93481a", 48)
glow("glow_b", 460, "#de8232", 50)
glow("glow_c", 230, "#ffcf80", 56)
for g in ("glow_a", "glow_b", "glow_c"):
    S.sized(BULB[0], BULB[1], g)

# block courses: they show in the light and drown in the shade
cls("course", background_color="#0d0703", opacity=34)
S.raw({"type": "repeat", "count": 8, "children": [
    {"type": "box", "class": "course", "at": {"x": 50, "y": "{14.17 + i * 9.58}"}, "height": "0.42%"}]},
    plain=True)
S.raw({"type": "repeat", "count": 64, "children": [
    {"type": "box", "class": "course",
     "at": {"x": "{7.5 + wrap(i, 8) * 13.75 + wrap(floor(i / 8), 2) * 6.88}", "y": "{9.38 + floor(i / 8) * 9.58}"},
     "width": "0.25%", "height": "9.58%"}]}, plain=True)

# the bulb's cone on the wall
cls("cone", fill_color="#ffa858", opacity=6)
S.poly([(408, 78), (452, 78), (745, 410), (115, 410)], "cone")
S.poly([(414, 78), (446, 78), (672, 410), (188, 410)], "cone")
S.poly([(421, 78), (439, 78), (575, 410), (285, 410)], "cone")

# ceiling joist, lit from below
cls("joist", background_color="#0f0804", gradient_to="#34200f", gradient_direction="to-bottom")
cls("joist_lit", background_color="#8a5e30", opacity=60)
cls("iron", fill_color="#0d0703")
S.rect(0, 0, W, 22, "joist", fancy=True)
S.rect(0, 21, W, 23, "joist_lit")
S.poly([(496, 22), (504, 22), (504, 29), (500, 33), (496, 29)], "iron")          # the string's hook

# ---- shelf, pegboard and tools on the far wall, in the shade (stated as on a right wall, then mirrored)
R = Canvas(0, 0, W, H, mirror=806)
DARK = "#120a05"


def sh(c, t=0.64):
    return mix(c, DARK, t)


cls("bracket", fill_color="#0d0703")
cls("board", background_color=sh("#70491f"))
cls("board_lit", background_color=sh("#b98444", 0.4))
cls("can_cream", background_color=sh("#cbb98f"), border_radius=2)
cls("can_lid", background_color=sh("#e6dbbc"), border_radius=2)
cls("can_teal", background_color=sh("#3c7873"))
cls("can_drip", fill_color=sh("#c5562e"))
cls("can_blue", background_color=sh("#3b6a94"), border_radius=2)
cls("can_lid2", background_color=sh("#9fb3c2"), border_radius=2)
cls("can_tag", background_color=sh("#dde5e8"), opacity=85)
cls("jar", background_color=sh("#a9c2b0"), opacity=45, border_radius=3)
cls("jar_fill", background_color="#1c140e", opacity=85, border_radius=2)
cls("jar_lid", background_color=sh("#8a6a3a"), border_radius=1)
cls("oil", fill_color=sh("#8c2f22"))
stroke_w("oil_l", sh("#8c2f22"), 2)
cls("glint", background_color="#ffd9a0", opacity=24)
R.poly([(616, 84), (624, 84), (616, 106)], "bracket")
R.poly([(764, 84), (772, 84), (764, 106)], "bracket")
R.rect(600, 76, 786, 85, "board")
R.rect(600, 76, 786, 78, "board_lit")
R.rect(612, 44, 646, 76, "can_cream")
R.rect(612, 54, 646, 68, "can_teal")
R.rect(610, 41, 648, 46, "can_lid")
R.poly([(630, 46), (640, 46), (640, 58), (638, 63), (636, 58), (636, 52), (630, 50)], "can_drip")
R.rect(613, 46, 616, 76, "glint")
R.rect(654, 54, 678, 76, "can_blue")
R.rect(652, 51, 680, 56, "can_lid2")
R.rect(660, 61, 672, 69, "can_tag")
R.rect(655, 56, 657, 76, "glint")
R.rect(692, 52, 712, 76, "jar")
R.rect(694, 63, 710, 75, "jar_fill")
R.rect(691, 47, 713, 53, "jar_lid")
R.rect(693, 54, 695, 74, "glint")
R.poly([(724, 76), (728, 59), (748, 59), (752, 76)], "oil")
R.poly([(733, 59), (743, 59), (741, 52), (735, 52)], "oil")
R.line([(738, 53), (770, 40)], "oil_l")

# pegboard: the holes are one fill pattern; its shadow is an offset box (no shadow-* key in the document)
cls("peg_sh", background_color="#050302", opacity=45, border_radius=3)
cls("peg", background_color=sh("#6f4e2b", 0.7), gradient_to=sh("#a67c4a", 0.6), gradient_direction="to-right",
    fill_dither=True, fill_pattern="dots", fill_color="#0d0703", fill_pitch=10, fill_level=22, fill_alpha=40,
    border_color=sh("#553a1d", 0.6), border_width=2, border_radius=2,
    when=by({"fill-pitch": 10, "border-width": 2}, {"fill-pitch": 7, "border-width": 1},
            {"fill-pitch": 5, "border-width": 1}))
R.rect(611, 110, 787, 264, "peg_sh")
R.rect(606, 104, 780, 256, "peg", fancy=True)
cls("t_shadow", fill_color="#050302", opacity=40)
cls("t_shadow_b", background_color="#050302", opacity=40, border_radius=3)
cls("t_wood", fill_color=sh("#8f5f30"))
cls("t_wood_b", background_color=sh("#9a6a36"), border_radius=3)
cls("t_steel", fill_color=sh("#6f7c80"))
cls("t_steel_b", background_color=sh("#6f7c80"))
cls("t_steel_d", background_color=sh("#6f7c80"), border_radius=ROUND)
cls("t_hole", background_color=sh("#7a5630", 0.6), border_radius=ROUND)
cls("t_red", background_color=sh("#a3352a"), border_radius=5)
cls("t_lit", fill_color="#ffd9a0", opacity=26)
cls("t_lit_b", background_color="#ffd9a0", opacity=22)

SAW_H = [(620, 120), (650, 116), (654, 144), (640, 150), (624, 148)]
SAW_B = [(628, 148), (652, 144), (648, 242), (641, 244)]
HAMMER = [(676, 118), (708, 118), (708, 116), (716, 116), (716, 138), (708, 138), (708, 136), (676, 136),
          (672, 130), (664, 135), (661, 132), (668, 122)]
JAW = [(724, 216), (746, 216), (748, 230), (742, 240), (739, 240), (739, 228), (731, 228), (731, 240),
       (728, 240), (722, 230)]
TIP = [(759, 226), (765, 226), (763, 236), (761, 236)]
for shape in (SAW_H, SAW_B, HAMMER, JAW, TIP):                      # cast shadows fall away from the bulb
    R.poly(move(shape, 3, 4), "t_shadow")
R.rect(689, 134, 697, 240, "t_shadow_b")
R.rect(734, 140, 742, 218, "t_shadow_b")
R.rect(759, 118, 771, 156, "t_shadow_b")
R.rect(763.5, 156, 766.5, 226, "t_shadow_b")
R.disc(738, 131, 11, "t_shadow_b")
R.poly(SAW_H, "t_wood")
R.disc(637, 132, 5, "t_hole")
R.poly(SAW_B, "t_steel")
R.poly([(628, 148), (631, 147.5), (642.5, 244), (641, 244)], "t_lit")
R.rect(686, 130, 694, 240, "t_wood_b")
R.rect(686, 138, 687.5, 240, "t_lit_b")
R.poly(HAMMER, "t_steel")
R.poly([(661, 132), (668, 122), (676, 118), (677, 120), (670, 124), (664, 133)], "t_lit")
R.disc(735, 127, 11, "t_steel_d")
R.disc(735, 127, 5, "t_hole")
R.rect(731, 136, 739, 218, "t_steel_b")
R.rect(731, 138, 732.5, 216, "t_lit_b")
R.poly(JAW, "t_steel")
R.rect(756, 114, 768, 152, "t_red")
R.rect(756, 118, 757.5, 148, "t_lit_b")
R.rect(759, 152, 765, 158, "t_steel_b")
R.rect(760.5, 158, 763.5, 226, "t_steel_b")
R.poly(TIP, "t_steel")
S.items.extend(R.items)

# ---- floor
cls("floor", background_color="#2b1c11", gradient_to="#0e0805", gradient_direction="to-bottom", fill_dither=True,
    fill_grain=6, fill_seed=3)
cls("pool", fill_color="#ffa258", opacity=5)
cls("stain", fill_color="#070403", opacity=38)
cls("skirt", background_color="#0d0703", opacity=70)
S.rect(0, 410, W, H, "floor", fancy=True)
S.rect(0, 407, W, 411, "skirt")
for rx, ry in ((335, 32), (275, 27), (212, 21), (150, 15), (88, 9)):
    S.poly(ellipse(440, 447, rx, ry), "pool")
S.poly([(548, 455), (566, 451), (592, 452), (611, 456), (604, 462), (580, 464), (556, 461)], "stain")
S.poly([(618, 466), (628, 464), (634, 467), (626, 470)], "stain")

# ---- the bare bulb
stroke_w("flex", "#0d0703", 2)
cls("socket", background_color="#3b2a14", border_radius=2)
cls("socket_lit", background_color="#b98a3c", opacity=70)
cls("bulb_halo", background_color="#fff3cc", fill_glow=100, background_opacity=80, border_width=0)
cls("bulb", background_color="#fffbe8", gradient_to="#ffd070", gradient_shape="radial", fill_dither=True,
    border_radius=ROUND)
S.line([(430, 22), (430, 34)], "flex")
S.rect(423, 32, 437, 47, "socket")
S.rect(423, 44, 437, 47, "socket_lit")
S.disc(BULB[0], BULB[1], 56, "bulb_halo", fancy=True)
S.disc(BULB[0], BULB[1], 15, "bulb", fancy=True)

cls("wall", background_color="#170e07", fill_grain=5, fill_seed=11)
BACKDROP = {"type": "box", "class": "wall", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0,
            "cache": True, "children": S.children()}

# ======================================================================== on the mark: the room lights up
L = Canvas(0, 0, W, H)
glow("flare_a", 1500, "#a8621f", 68)
glow("flare_b", 520, "#f2a04a", 40)
cls("flare_bulb", background_color="#ffe9b0", fill_glow=100, background_opacity=30, border_width=0)
cls("halo", background_color="#ffd98a", fill_glow=100, background_opacity=70, border_width=0)
cls("pool_hot", fill_color="#ffae62", opacity=9)
L.sized(500, 205, "flare_a")
L.sized(500, 215, "flare_b")
L.disc(BULB[0], BULB[1], 100, "flare_bulb", fancy=True)
L.disc(506, 222, 140, "halo", fancy=True)                       # round the ball, behind the car
for rx, ry in ((335, 32), (240, 24), (150, 15)):
    L.poly(ellipse(440, 447, rx, ry), "pool_hot")
cls("bulb_star", fill_color="#fff4d6", opacity=70)
L.poly(spark(BULB[0], BULB[1], 26), "bulb_star")                 # the bulb burns brighter for the moment
L.disc(BULB[0], BULB[1], 16, "bulb", fancy=True)
FLARE = {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "hidden": IN_STOP,
         "children": L.children()}

# brake light on the wall behind the car: a haze at the edge while slowing, a flood from the mark on
glow("haze_s", 460, "#ff3b2a", 52)
glow("haze_l", 600, "#ff2f1f", 58)
HAZE_S = {"type": "box", "class": "haze_s", "at": [0, 54], "hidden": "{d > 100 || d <= 15}"}
cls("brake_floor", fill_color="#ff3b2a", opacity=13)
BRAKE_FLOOR = {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "hidden": "{d > 100}", "children": [
    {"type": "polygon", "class": "brake_floor", "points": [[n(x / 8.0, 1), n(y / 4.8, 1)] for x, y in
                                                            ellipse(0, 452, rx, ry)[12:] + ellipse(0, 452, rx, ry)[:5]]}
    for rx, ry in ((300, 27), (190, 18))]}
HAZE_L = {"type": "box", "class": "haze_l", "at": [8, 68], "hidden": "{d > 15}"}

# ======================================================================================== the sign on the wall
SX, SY = 682, 150                                            # where every sign hangs
FRAME = (560, 20, 240, 262)
ENAMEL_W, ENAMEL_K = "#f7f1e3", "#17130f"
cls("sg_sh", fill_color="#000000", opacity=44)
cls("sg_sh_b", background_color="#000000", opacity=44, **radius(14))
cls("sg_white", fill_color=ENAMEL_W)
cls("sg_white_b", background_color=ENAMEL_W, **radius(14))
cls("sg_black", fill_color=ENAMEL_K)
cls("sg_gloss", fill_color="#ffffff", opacity=9)
cls("sg_shade", fill_color="#000000", opacity=8)
cls("sg_veil", fill_color="#0a0603", opacity=14)
cls("sg_veil_b", background_color="#0a0603", opacity=28, **radius(14))
cls("sg_rust", fill_color="#4a2614")
cls("bolt", background_color="#efe7d2", border_radius=ROUND)
cls("bolt_sh", background_color="#000000", opacity=45, border_radius=ROUND)


def bolt(c, x, y, r=3.5):
    c.disc(x + 1, y + 1.5, r, "bolt_sh")
    c.disc(x, y, r, "bolt")


def ngon(cx, cy, pts, cut=0.0, pull=0.0):
    """A polygon about (cx, cy); with `cut`, every corner becomes a short chamfer (or, with `pull`, a soft
    three-point round)."""
    out, k = [], len(pts)
    for i, (x, y) in enumerate(pts):
        if not cut:
            out.append((cx + x, cy + y))
            continue
        ax, ay = pts[i - 1]
        bx, by = pts[(i + 1) % k]
        la, lb = math.hypot(ax - x, ay - y), math.hypot(bx - x, by - y)
        out.append((cx + x + (ax - x) / la * cut, cy + y + (ay - y) / la * cut))
        if pull:
            lc = math.hypot(x, y)
            out.append((cx + x - x / lc * pull, cy + y - y / lc * pull))
        out.append((cx + x + (bx - x) / lb * cut, cy + y + (by - y) / lb * cut))
    return out


def octagon(half):
    t = half * math.tan(math.radians(22.5))
    return [(t, -half), (half, -t), (half, t), (t, half), (-t, half), (-half, t), (-half, -t), (-t, -half)]


def diamond(half):
    return [(0, -half), (half, 0), (0, half), (-half, 0)]


# ---- keep coming: a blue square plate, white arrow up ("ahead")
cls("go_face", background_color="#1d5fa9", **radius(8))
G = Canvas(*FRAME)
G.rect(SX - 72 + 7, SY - 72 + 10, SX + 72 + 7, SY + 72 + 10, "sg_sh_b")
G.rect(SX - 72, SY - 72, SX + 72, SY + 72, "sg_white_b")
G.rect(SX - 64, SY - 64, SX + 64, SY + 64, "go_face")
G.poly([(SX, SY - 54), (SX + 40, SY - 4), (SX + 14, SY - 4), (SX + 14, SY + 54), (SX - 14, SY + 54), (SX - 14, SY - 4),
        (SX - 40, SY - 4)], "sg_white")
G.poly([(SX - 60, SY - 60), (SX + 26, SY - 60), (SX - 60, SY + 26)], "sg_gloss")
G.poly([(SX + 60, SY + 60), (SX - 26, SY + 60), (SX + 60, SY - 26)], "sg_shade")
bolt(G, SX - 52, SY + 52)
bolt(G, SX + 52, SY - 52)
G.poly([(SX - 73, SY + 52), (SX - 66, SY + 49), (SX - 64, SY + 58), (SX - 70, SY + 62)], "sg_rust")
G.rect(SX - 72, SY - 72, SX + 72, SY + 72, "sg_veil_b")
SIGN_GO = G.group(hidden=IN_GO)

# ---- slow down: an amber diamond, black line border, the distance in black digits
cls("sl_face", fill_color="#f2a61c")
D = Canvas(*FRAME)
D.poly(move(ngon(SX, SY, diamond(96), 9, 3), 7, 10), "sg_sh")
D.poly(ngon(SX, SY, diamond(96), 9, 3), "sl_face")
D.poly(ngon(SX, SY, diamond(85), 7, 2.5), "sg_black")
D.poly(ngon(SX, SY, diamond(77), 5, 2), "sl_face")
palette("ka", ENAMEL_K, "#f2a61c")
bolt(D, SX, SY - 60)
bolt(D, SX, SY + 60)
D.poly([(SX + 60, SY + 37), (SX + 66, SY + 31), (SX + 70, SY + 35), (SX + 63, SY + 42)], "sg_rust")
CAP, GAP = 58.0, 9.0
SLOT = 56 * CAP / 100.0                                      # a digit's slot
for t in range(1, 10):
    write(D, str(t), SX - (SLOT + GAP) / 2.0, SY - CAP / 2.0, CAP, "ka", 0, hidden="{floor(d / 10) != %d}" % t)
for o in range(10):
    write(D, str(o), SX + (SLOT + GAP) / 2.0, SY - CAP / 2.0, CAP, "ka", 0,
          hidden="{wrap(d, 10) != %d || d > 99}" % o)
write(D, "100", SX, SY - 23, 46.0, "ka", 7.0, hidden="{d < 100}")
D.poly([(SX, SY - 73), (SX + 12, SY - 61), (SX - 61, SY + 12), (SX - 73, SY)], "sg_gloss")
D.poly([(SX, SY + 73), (SX - 12, SY + 61), (SX + 61, SY - 12), (SX + 73, SY)], "sg_shade")
D.poly(ngon(SX, SY, diamond(96), 9, 3), "sg_veil")
SIGN_SLOW = D.group(hidden=IN_SLOW)

# ---- stop: the red octagon
cls("st_face", fill_color="#cf2a1f")
O = Canvas(*FRAME)
O.poly(move(ngon(SX, SY, octagon(106), 4), 7, 10), "sg_sh")
O.poly(ngon(SX, SY, octagon(106), 4), "sg_white")
O.poly(ngon(SX, SY, octagon(96), 3), "st_face")
write(O, "STOP", SX, SY - 33, 66.0, palette("wr", ENAMEL_W, "#cf2a1f"), 9.0)
O.poly([(SX - 39, SY - 93), (SX - 10, SY - 93), (SX - 93, SY - 10), (SX - 93, SY - 39)], "sg_gloss")
O.poly([(SX + 39, SY + 93), (SX + 10, SY + 93), (SX + 93, SY + 10), (SX + 93, SY + 39)], "sg_shade")
bolt(O, SX, SY - 72)
bolt(O, SX, SY + 72)
O.poly([(SX + 62, SY + 82), (SX + 70, SY + 74), (SX + 75, SY + 77), (SX + 66, SY + 87)], "sg_rust")
SIGN_STOP = O.group(hidden=IN_STOP)

# ---- back up: a white board, BACK in black, a red rim that throbs
cls("bk_under", background_color="#5a120d", **radius(12))
cls("bk_rim", background_color="#e0271b", **radius(12))
cls("bk_face", background_color=ENAMEL_W, **radius(5))
A = Canvas(*FRAME)
BW, BH = 110, 58
A.rect(SX - BW + 7, SY - BH + 10, SX + BW + 7, SY + BH + 10, "sg_sh_b")
A.rect(SX - BW, SY - BH, SX + BW, SY + BH, "bk_under")
A.rect(SX - BW, SY - BH, SX + BW, SY + BH, "bk_rim", fancy=True,
       **{"while": [{"state": "{d < -15}", "repeat": -1, "duration": 420, "background-opacity": 12}]})
A.rect(SX - BW + 10, SY - BH + 10, SX + BW - 10, SY + BH - 10, "bk_face")
write(A, "BACK", SX, SY - 31, 62.0, palette("kw", ENAMEL_K, ENAMEL_W), 10.0)
bolt(A, SX, SY - BH + 5, 3)
bolt(A, SX, SY + BH - 5, 3)
SIGN_BACK = A.group(hidden=IN_BACK)

# ================================================================================ the cardboard boxes
# The bumper meets the lower box at the end of the stop zone and shoves it; the upper box tips back against
# the nose; the tin leaves it (it is drawn again on the bonnet, with the car).
K = Canvas(620, 250, 180, 190)
cls("card", background_color="#6f5230")
cls("card_lit", background_color="#967446")
cls("card_dk", background_color="#3d2c17", opacity=60)
cls("tape", background_color="#b39c74", opacity=70)
cls("card_label", background_color="#cfc4a8", opacity=62)
cls("card_p", fill_color="#80603a")
cls("card_p_lit", fill_color="#a27f50")
cls("tape_p", fill_color="#b39c74", opacity=70)
cls("tin", fill_color="#c2b89d")
cls("tin_band", fill_color="#3c7873")
cls("tin_lid", fill_color="#dcd4bd")
cls("tin_b", background_color="#d9cfb4")
cls("tin_band_b", background_color="#3c7873")
cls("tin_lid_b", background_color="#f1ead6", border_radius=1)
cls("paint", fill_color="#efe6cc")
K.rect(696, 372, 800, 440, "card")
K.rect(696, 372, 800, 377, "card_lit")
K.rect(696, 420, 800, 440, "card_dk")
K.rect(696, 386, 800, 388, "card_dk")
K.rect(742, 372, 756, 440, "tape")
K.rect(706, 398, 730, 414, "card_label")
TILT = "{-1.4 * %s}" % SHOVE
PIV = (706, 372)
K.spin(PIV[0], PIV[1], 180, [(706, 320), (782, 320), (782, 372), (706, 372)], "card_p", TILT)
K.spin(PIV[0], PIV[1], 180, [(706, 320), (782, 320), (782, 325), (706, 325)], "card_p_lit", TILT)
K.spin(PIV[0], PIV[1], 180, [(738, 320), (750, 320), (750, 372), (738, 372)], "tape_p", TILT)
K.poly([(730, 292), (758, 292), (758, 320), (730, 320)], "tin", hidden="{d < -15}")
K.poly([(730, 300), (758, 300), (758, 312), (730, 312)], "tin_band", hidden="{d < -15}")
K.poly([(728, 288), (760, 288), (760, 293), (728, 293)], "tin_lid", hidden="{d < -15}")
CRATES = K.group(at={"x": "{88.75 + 0.375 * %s}" % SHOVE, "y": 71.88})

# ============================================================================================== the car
# One shapes group, drawn where it stands when the glass first touches the ball (d = 15); it slides with d.
C = Canvas(48, 170, 672, 280)
cls("ground_sh", background_color="#000000", opacity=34, border_radius=ROUND)
cls("body", fill_color="#3b6a94")
cls("body_lit", fill_color="#86b6dc")
cls("body_dk", fill_color="#162c44", opacity=50)
cls("body_mid", fill_color="#2c5378")
cls("body_band", fill_color="#b5dcf7", opacity=15)
cls("body_core", fill_color="#d6ecfa", opacity=26)
cls("body_warm", fill_color="#ffd9a0", opacity=34)
cls("body_hot", fill_color="#fff0cf", opacity=86)
cls("spark", fill_color="#ffffff", opacity=92)
stroke_w("seam", "#1b3552", 2)
cls("glass", fill_color="#2c4d60")
cls("glass_top", fill_color="#0a161e", opacity=42)
cls("sheen", fill_color="#cfe8f0", opacity=16)
cls("screen", fill_color="#c4e9f2")
cls("sil", fill_color="#0a141b")
cls("sil_b", background_color="#0a141b", border_radius=ROUND)
stroke_w("sil_l", "#0a141b", 5)
cls("chrome", background_color="#cfd6d6", border_radius=ROUND)
cls("chrome_dk", background_color="#7d898c", border_radius=ROUND)
cls("trim", background_color="#cfd6d6", opacity=75)
cls("arch", background_color="#0a1118", border_radius=ROUND)
cls("tyre", background_color="#17130f", border_radius=ROUND)
cls("tyre_in", background_color="#2a2520", border_radius=ROUND)
cls("hub", background_color="#aeb8ba", border_radius=ROUND)
cls("hub_hi", fill_color="#f4f7f7")
cls("hub_lo", fill_color="#66737a")
cls("hub_cap", background_color="#e3e9e9", border_radius=ROUND)
cls("arch_lip", fill_color="#7fb0d8")
cls("slat", background_color="#122438", opacity=85, border_radius=1)
cls("lens", background_color="#fff2c4", border_radius=ROUND)
cls("lens_in", background_color="#fffdf2", border_radius=ROUND)
cls("bloom", background_color="#ffe9a8", opacity=13, border_radius=ROUND)
cls("amber", background_color="#e89a2c", border_radius=ROUND)
cls("tail", border_radius=2)
cls("tail_off", background_color="#6a1712")
cls("tail_on", background_color="#ff4a34")

BODY = [(500, 290), (596, 293), (630, 302), (650, 318), (658, 340), (658, 376), (646, 404), (610, 412),
        (140, 412), (62, 404), (52, 376), (54, 330), (66, 304), (90, 290)]
HOUSE = [(496, 290), (419, 180), (392, 174), (330, 171), (250, 171), (196, 177), (158, 196), (126, 236),
         (100, 272), (86, 290)]
ROOF_EDGE = [(419, 180), (392, 174), (330, 171), (250, 171), (196, 177), (158, 196), (163, 201), (198, 182),
             (250, 176), (330, 176), (391, 179), (415, 186)]
BONNET_EDGE = [(500, 290), (596, 293), (630, 302), (650, 318), (645, 321), (627, 307), (595, 298), (500, 295)]
WARM_ROOF = [(262, 171), (330, 171), (392, 174), (419, 180), (416, 184), (391, 177.5), (330, 174.5), (262, 174.5)]
WARM_PILLAR = [(419, 180), (424, 187), (496, 290), (492, 290), (416, 184)]
WARM_BONNET = [(500, 290), (596, 293), (630, 302), (628, 305), (595, 296.5), (500, 293.5)]
C.rect(70, 435, 652, 447, "ground_sh")
for wx in (566, 188):
    C.rect(wx - 36, 437, wx + 36, 447, "ground_sh")
C.poly(HOUSE, "body")
C.poly(BODY, "body")
C.poly([(90, 290), (498, 290), (498, 293), (88, 293)], "body_lit")
C.poly(ROOF_EDGE, "body_lit")
C.poly(BONNET_EDGE, "body_lit")
# the flank's reflection: one long band under the shoulder that tapers at both ends, and a brighter core
C.poly([(74, 313), (110, 305), (300, 302), (500, 302), (598, 305), (632, 315), (644, 326), (600, 319), (500, 316),
        (300, 316), (110, 321)], "body_band")
C.poly([(128, 307), (300, 305), (500, 305), (596, 308), (624, 316), (596, 312), (500, 309.5), (300, 309.5),
        (128, 311)], "body_core")
C.poly([(53, 348), (658, 348), (658, 376), (646, 404), (610, 412), (140, 412), (62, 404), (52, 376)], "body_dk")
C.rect(72, 343, 640, 346, "trim")
# lamplight on the edges that face the bulb; on the mark they burn
for edge in (WARM_ROOF, WARM_BONNET):
    C.poly(edge, "body_warm")
for edge in (WARM_ROOF, WARM_PILLAR, WARM_BONNET):
    C.poly(edge, "body_hot", hidden=IN_STOP)
# glass, and who is behind it
C.poly([(476, 284), (407, 186), (304, 186), (304, 284)], "glass")
C.poly([(292, 284), (292, 186), (206, 188), (182, 202), (150, 240), (122, 284)], "glass")
C.poly([(407, 186), (304, 186), (304, 214), (427, 214)], "glass_top")
C.poly([(292, 186), (206, 188), (182, 202), (172, 214), (292, 214)], "glass_top")
C.poly([(334, 284), (338, 224), (346, 210), (358, 212), (362, 238), (366, 284)], "sil")
BACK, LEAN = "{d <= 100}", "{d > 100}"
C.poly([(368, 284), (370, 256), (380, 244), (398, 244), (410, 256), (416, 284)], "sil", hidden=BACK)
C.disc(390, 228, 15, "sil_b", hidden=BACK)
C.poly([(373, 223), (377, 211), (390, 207), (402, 210), (408, 217), (421, 222), (421, 226), (373, 226)], "sil",
       hidden=BACK)
C.poly([(368, 284), (376, 258), (394, 247), (412, 250), (424, 262), (426, 284)], "sil", hidden=LEAN)
C.disc(410, 236, 15, "sil_b", hidden=LEAN)
C.poly([(394, 229), (399, 218), (412, 215), (424, 219), (429, 226), (441, 233), (440, 237), (394, 234)], "sil",
       hidden=LEAN)
C.line([(444, 243), (457, 275)], "sil_l")
# the dog on the back seat, watching the ball too
C.poly([(226, 284), (229, 262), (237, 249), (252, 246), (262, 254), (266, 284)], "sil")
C.poly([(238, 252), (240, 236), (250, 228), (262, 230), (268, 238), (286, 243), (288, 249), (282, 253), (266, 254),
        (256, 258), (244, 258)], "sil")
C.poly([(240, 238), (243, 218), (251, 230)], "sil")
C.poly([(250, 230), (256, 215), (262, 231)], "sil")
C.poly([(441, 284), (372, 186), (392, 186), (461, 284)], "sheen")
C.poly([(421, 284), (352, 186), (358, 186), (427, 284)], "sheen")
C.poly([(232, 284), (190, 196), (204, 189), (252, 284)], "sheen")
# the windscreen, edge on: the ball touches this line
C.poly([(496, 290), (419, 180), (412, 180), (489, 290)], "screen")
C.poly([(462, 271), (481, 268), (485, 281), (466, 285)], "body_mid")
C.line([(298, 290), (298, 408)], "seam")
C.line([(484, 293), (480, 404)], "seam")
C.rect(308, 302, 330, 307, "chrome")
# wheels: arch, tyre, a hubcap of discs and wedges, a lit lip on the arch
for wx in (566, 188):
    C.disc(wx, 404, 44, "arch")
    C.disc(wx, 404, 37, "tyre")
    C.disc(wx, 404, 24, "tyre_in")
    C.polys(stroke(arc_pts(wx, 404, 46, 46, 194, 346, 21.7), 2.6), "arch_lip")
    C.disc(wx, 404, 20, "hub")
    for a0, c in ((205, "hub_hi"), (25, "hub_hi"), (115, "hub_lo"), (295, "hub_lo")):
        C.poly([(wx, 404)] + arc_pts(wx, 404, 20, 20, a0, a0 + 50, 12.5), c)
    C.disc(wx, 404, 7, "hub_cap")
C.rect(604, 374, 665, 388, "chrome")
C.rect(49, 374, 106, 388, "chrome")
for sy in (346, 352, 358):
    C.rect(641, sy, 656, sy + 3, "slat")
C.disc(642, 330, 30, "bloom")
C.disc(642, 330, 21, "bloom")
C.disc(642, 330, 13, "chrome_dk")
C.disc(642, 330, 10, "lens")
C.disc(642, 330, 5, "lens_in")
C.disc(650, 356, 4, "amber")
C.poly(spark(655, 377, 10), "spark")
C.rect(53, 308, 61, 332, ["tail", "{d > 100 ? 'tail_off' : 'tail_on'}"])
# past the mark: the tin lies on the bonnet and its paint runs down the wing
FALLEN = "{d >= -15}"
C.poly([(574, 276), (578, 290), (566, 294), (562, 318), (558, 324), (554, 318), (552, 296), (543, 296), (541, 336),
        (537, 343), (533, 336), (531, 296), (522, 294), (518, 289), (530, 285), (560, 284)], "paint", hidden=FALLEN)
C.rect(576, 265, 606, 292, "tin_b", hidden=FALLEN)
C.rect(584, 265, 596, 292, "tin_band_b", hidden=FALLEN)
C.rect(572, 263, 577, 294, "tin_lid_b", hidden=FALLEN)
CAR = C.group(at={"x": car_x(48), "y": 64.58})

# ====================================================================================== string and shadow
F = Canvas(0, 0, W, H)
stroke_w("string", "#eadfc4", 2)
cls("ball_sh", fill_color="#04090f", opacity=20)
CAP_SH = [(0, 0), (100, 0), (97, 33), (87, 66), (70, 90), (50, 100), (30, 90), (13, 66), (3, 33)]
for wd, dp in ((76, 11), (52, 7)):
    F.raw({"type": "polygon", "class": "ball_sh", "at": {"x": "{63.2+25*sin%s}" % ANG, "y": n((291 + dp / 2.0) / H * 100)},
           "width": pct(wd / float(W) * 100), "height": pct(dp / float(H) * 100), "points": CAP_SH,
           "hidden": "{d > 53 || d < -15}"}, plain=True)
F.raw({"type": "line", "class": "string", "points": [[62.5, 4.58], ["{%s}" % TAUT_X, "{%s}" % TAUT_Y]],
       "hidden": "{d < -15}"}, plain=True)
F.raw({"type": "line", "class": "string", "hidden": "{d >= -15}", "points": [
    [62.5, 4.58], [63.1, 12], ["{%s+7.75}" % ROOF_X, 22.5], ["{%s+7.6}" % ROOF_X, 28.5], ["{%s+6.2}" % ROOF_X, 31.3],
    ["{%s+4.6}" % ROOF_X, 30.4], ["{%s+3.6}" % ROOF_X, 27.5]]}, plain=True)
FRONT = F.group()

# ================================================================================================ the ball
B = Canvas(350, 72, 300, 300)
stroke_w("ray", "#fffbea", 4)
cls("felt", background_color="#d6e83c", gradient_to="#8a9f1c", gradient_shape="radial", fill_dither=True,
    fill_grain=12, fill_seed=5, border_radius=ROUND)
cls("felt_hi", background_color="#fdffc8", fill_glow=100, background_opacity=85, border_width=0)
cls("felt_dk", background_color="#4d5d0c", fill_glow=100, background_opacity=60, border_width=0)
cls("seam_w", fill_color="#f7f9e6")
B.raw({"type": "line", "class": "ray", "at": [50, 50], "width": "100%", "height": "100%",
       "ticks": {"count": 3, "from": 194, "to": 230, "inner": 16.5, "outer": 22.5}, "hidden": IN_STOP})
B.disc(500, 222, 42, "felt", fancy=True)
B.disc(486, 206, 24, "felt_hi", fancy=True)
B.disc(515, 240, 24, "felt_dk", fancy=True)
for ang, a_from, a_to in ((200, -19, 59), (20, 161, 239)):       # the seam: arcs of circles that sit outside the ball
    cx = 500 + 64 * math.cos(math.radians(ang))
    cy = 222 + 64 * math.sin(math.radians(ang))
    B.polys(stroke(arc_pts(cx, cy, 46, 46, a_from, a_to, 11.2), 5.0), "seam_w")
B.poly(spark(500 - 35.5, 222 + 25, 17), "spark", hidden=IN_STOP)         # where glass and ball meet
BALL = B.group(at={"x": BALL_X, "y": BALL_Y})

# ================================================================================================ the stage
cls("ground", background_color="bg")
STAGE = {"type": "box", "width": 800, "height": 480, "padding": 0,
         "when": by({"width": 800, "height": 480}, {"width": 534, "height": 320}, {"width": 400, "height": 240}),
         "children": [BACKDROP, FLARE, HAZE_S, HAZE_L, BRAKE_FLOOR, SIGN_GO, SIGN_SLOW, SIGN_STOP, SIGN_BACK, CRATES, CAR, FRONT,
                      BALL]}

DOC = {
    "lumilang": 1,
    "id": "parking_tennis",
    "_doc": "d = cm to the stop line (above 0 still to go, below 0 past it). Display only. Smaller boards crop "
            "the picture from the left.",
    "classes": CLASSES,
    "root": {"type": "row", "width": "fill", "height": "fill", "gap": 0, "padding": 0, "justify": "end",
             "class": "ground", "children": [STAGE]},
}


def build_doc():
    return tidy(DOC)


if __name__ == "__main__":
    sys.exit(parking(__file__, build_doc))
