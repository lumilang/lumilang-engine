#!/usr/bin/env python3
"""Generate parking_diorama.lumi.json - a garage parking aid as a night diorama:
a small 3D garage, a toy car and the lamp it parks under.

Three 3D `shapes` groups share one camera and hold the garage in metres: the room, the car, the lamp (back to
front). State: d = cm to the stop line. A solid's `position` takes no state, so the car's group is moved along x
by its camera's `position`; the car's shadow is a face on the floor whose corners read d, and its head and brake
lamps are two soft 2D lights placed by the same projection. Three light moods (night, lit, alarm) share the
geometry: every surface has a class per mood, picked in its class list by d.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import tidy  # noqa: E402
from _parking import parking  # noqa: E402
from check_examples import _class_uses  # noqa: E402

# ------------------------------------------------------------------ the world, in metres
ANGLE, PITCH = 27, 32
L, W = 7.22, 4.4             # the room: back wall's inner face at x = L, the cut side at y = W
T = 0.22                     # wall thickness
H, HS, XK = 2.6, 1.45, 4.25  # wall height, its height at the door end, where the sloped cut reaches full height
DADO = 0.7
XS, CY = 6.8, 2.3            # the stop line (the nose's target), the bay's centre line
CL, CW = 3.3, 1.6            # the car
LX, LY = XS - CL / 2, CY     # the lamp hangs over the parked car's centre
R4, R3, R2, R1, R0 = 3.0, 2.25, 1.7, 1.12, 0.58   # the pool's steps; the widest only while the lamp is at full
D_LO, D_HI = -32, 330        # the car's travel in cm
TRAVEL = "clamp(d, %d, %d)" % (D_LO, D_HI)

W_PX, H_PX = 800, 480
S = 66.0                     # px per metre on 800x480
OX, OY = 164.0, 291.0        # where the world origin lands, px
LIGHT, LEVELS = [-0.35, 0.45, 0.82], [0.3, 0.732]   # three exact tones: faces toward the viewer, toward the door, tops

ca, sa = math.cos(math.radians(ANGLE)), math.sin(math.radians(ANGLE))
cp, sp = math.cos(math.radians(PITCH)), math.sin(math.radians(PITCH))


def proj(x, y, z, s=S, ox=OX, oy=OY):
    u, dd = x * ca + y * sa, y * ca - x * sa
    return ox + u * s, oy + (dd * sp - z * cp) * s


# ------------------------------------------------------------------ numbers that follow d: k + m * travel, never below lo
class B:
    def __init__(self, k, m, lo=None):
        self.k, self.m, self.lo = round(k, 3), round(m, 5), lo

    def json(self):
        core = f"{self.k:g} {'+' if self.m >= 0 else '-'} {TRAVEL} * {abs(self.m):g}"
        return "{" + (core if self.lo is None else f"max({self.lo:g}, {core})") + "}"


def nx(k=0.0, m=1.0):
    """m * n + k, with n = XS - travel / 100 the nose's x."""
    return B(m * XS + k, -m / 100)


def out(c):
    return c.json() if isinstance(c, B) else round(c, 2)


def pt(p):
    return [out(c) for c in p]


# ------------------------------------------------------------------ the palette: night, lit, alarm
MOOD = "{d < -15 ? '%s_a' : d <= 15 ? '%s_l' : ''}"
LIT = "{d <= 100 ? '%s_l' : ''}"

FLAT = {  # name: (night, lit, alarm)
    "ring3": ("#353a40", "#8d8468", "#4a2b2e"),
    "ring2": ("#5a5545", "#c9b27c", "#7c3531"),
    "ring1": ("#8a7950", "#f0d894", "#ad463a"),
    "ring0": ("#b89d5c", "#fdeab0", "#cc5a44"),
    "line0": ("#454b55", "#6b727c", "#4b3d43"),
    "line3": ("#666a6c", "#b9b29a", "#7c4c49"),
    "line2": ("#a39a80", "#e6dcb6", "#b4665c"),
    "haz_k": ("#15171b", "#1d2026", "#190f11"),
    "haz_y": ("#c79a2b", "#ffd23d", "#e0a22f"),
    "shadow": ("#171a20", "#1f232a", "#170e11"),
    "wall_u": ("#364152", "#5b6475", "#48303a"),
    "wall_d": ("#2a3341", "#475062", "#38242c"),
    "wall_t": ("#77839a", "#a9b4c6", "#8a5c66"),
    "wall_c": ("#4a5669", "#6d778a", "#5c3c47"),
    "scal2": ("#434c59", "#8f8a7c", "#6a3a3c"),
    "scal1": ("#5f6360", "#b9a981", "#8e4640"),
    "scal_d2": ("#353d48", "#77736a", "#55303a"),
    "scal_d1": ("#4c504e", "#9a8d6e", "#733a36"),
    "rail": ("#59647a", "#8d98ab", "#6e4650"),
    "ply": ("#5d4630", "#7d6044", "#4d3228"),
}
RAMP = {  # name: (toward the viewer, toward the door, top) per mood
    "pl": (("#6f553b", "#8a6b4c", "#2a2f37"), ("#8a6a4a", "#a88560", "#3b414b"), ("#5c3c31", "#73493b", "#2b2428")),
    "bw": (("#2e3847", "#3e4a5c", "#77839a"), ("#4a5364", "#667085", "#a9b4c6"), ("#3a252d", "#57363f", "#8a5c66")),
}
RAMP1 = {
    "cu": ("#8b5a2c", "#b77a3c", "#e0a25a"),      # copper
    "rb": ("#0e1013", "#1b1e24", "#2c3038"),      # rubber
    "yc": ("#b88e2c", "#d6a62e", "#f2c84e"),      # the rail's yellow cap
    "sg": ("#12161c", "#1d232c", "#2c3440"),      # the sign's case
    "sh": ("#4e3d2e", "#5f4a38", "#7a6048"),      # a shelf
    "can_a": ("#6f6d68", "#817f79", "#9a978e"), "can_b": ("#5c2f2b", "#6e3833", "#8a4a42"), "can_c": ("#2f4a66", "#3a5978", "#4d7194"),
}
CAR = {  # in the dark, in the light
    "car": (("#1c4750", "#245963", "#2f6f79"), ("#2fa69c", "#48c0b4", "#7adccf")),
    "gl": (("#10171f", "#18222d", "#202d3a"), ("#1c2b36", "#2a3e4d", "#3e586b")),
}
CARFLAT = {
    "roof": ("#2f6f79", "#7adccf"),
    "pillar": ("#1c4750", "#2fa69c"),
    "hub": ("#566170", "#cfd6dc"),
    "tail": ("#7e2620", "#ff4a3a"),
    "seam": ("#12323a", "#1f7f77"),
    "glint": ("#1a2733", "#5b7a90"),
    "shine": ("#2f6f79", "#b4f0e7"),
}
ONE = {
    "tyre": "#0d0f12", "plate": "#d9d6c8", "bump": "#11161b", "head": "#fff0c0",
    "ring4": "#5d5d5a", "line4": "#8e8f8c", "scal3": "#6f7480", "scal_d3": "#5a6070",
    "rev": "#5d6470", "rev_a": "#ffffff",
    "hit": "#ffe38a",
    "led_go": "#63d98a", "led_slow": "#ffb93f", "led_stop": "#ff5440", "led_off": "#12161c",
}


def classes():
    c = {}
    for name, (a, b, e) in FLAT.items():
        c[name], c[name + "_l"], c[name + "_a"] = {"fill-color": a}, {"fill-color": b}, {"fill-color": e}
    for name, moods in RAMP.items():
        for suffix, tones in zip(("", "_l", "_a"), moods):
            for k, tone in enumerate(tones):
                c[f"{name}{suffix}{k}"] = {"fill-color": tone}
    for name, tones in RAMP1.items():
        for k, tone in enumerate(tones):
            c[f"{name}{k}"] = {"fill-color": tone}
    for name, moods in CAR.items():
        for suffix, tones in zip(("", "_l"), moods):
            for k, tone in enumerate(tones):
                c[f"{name}{suffix}{k}"] = {"fill-color": tone}
    for name, (a, b) in CARFLAT.items():
        c[name], c[name + "_l"] = {"fill-color": a}, {"fill-color": b}
    for name, a in ONE.items():
        c[name] = {"fill-color": a}
    by_board = {"wide": {"stroke-width": 3}, "compact": {"stroke-width": 1}}   # 800x480 is regular and wide: the base is regular
    c["arm"] = {"stroke-color": "#11151b", "stroke-width": 2, "when": by_board}
    c["cord"] = {"stroke-color": "#11151b", "stroke-width": 2, "when": {"compact": {"stroke-width": 1}}}
    c["headglow"] = {"background-color": "#fff1c4", "fill-glow": 100, "opacity": 38}
    c["brakeglow"] = {"background-color": "#ff3b2e", "fill-glow": 100, "opacity": 48}
    c["brakeglow_l"] = {"opacity": 24}      # fainter once the room is lit
    c["brakeglow_a"] = {"opacity": 36}
    c["glow"] = {"background-color": "#ffcf7a", "fill-glow": 100, "opacity": 45}
    c["glow_l"] = {"background-color": "#ffe2a6", "opacity": 70}
    c["glow_a"] = {"background-color": "#ff5a48", "opacity": 60}
    return c


def mood(name):
    return [name, MOOD % (name, name)]


def lit(name):
    return [name, LIT % name]


# ------------------------------------------------------------------ geometry helpers
def face(cls, points, on=None, hidden=None):
    f = {"type": "face", "class": cls, "points": [pt(p) for p in points]}
    if on is not None:
        f["on-face"] = on
    if hidden:
        f["hidden"] = hidden
    return f


def line(cls, points, hidden=None):
    f = {"type": "polyline", "class": cls, "points": [pt(p) for p in points]}
    if hidden:
        f["hidden"] = hidden
    return f


def cuboid(cls, x0, x1, y0, y1, z0, z1, top=None, kids=None, **kw):
    size = [round(x1 - x0, 2), round(y1 - y0, 2), round(z1 - z0, 2)] + ([round(top[0], 2), round(top[1], 2)] if top else [])
    node = {"type": "cuboid", "class": cls, "position": [round((x0 + x1) / 2, 3), round((y0 + y1) / 2, 3), round(z0, 2)],
            "size": size, **kw}
    if kids:
        node["children"] = kids
    return node


def clip(poly, inside, cut):
    """Sutherland-Hodgman against one half-plane."""
    res = []
    for i, a in enumerate(poly):
        b = poly[(i + 1) % len(poly)]
        ia, ib = inside(a), inside(b)
        if ia:
            res.append(a)
        if ia != ib:
            res.append(cut(a, b))
    return res


def clip_rect(poly, x0, x1, y0, y1):
    def cutter(axis, v):
        def cut(a, b):
            t = (v - a[axis]) / (b[axis] - a[axis])
            return tuple(a[k] + t * (b[k] - a[k]) for k in range(len(a)))
        return cut
    poly = clip(poly, lambda p: p[0] >= x0, cutter(0, x0))
    poly = clip(poly, lambda p: p[0] <= x1, cutter(0, x1))
    poly = clip(poly, lambda p: p[1] >= y0, cutter(1, y0))
    poly = clip(poly, lambda p: p[1] <= y1, cutter(1, y1))
    return poly


def fan(poly, centre, lift, cls, on, maxpts=16):
    """A convex polygon as faces of at most `maxpts` points, fanned from `centre`."""
    faces, i, ring = [], 0, poly + [poly[0]]
    while i < len(ring) - 1:
        faces.append(face(cls, [lift(p) for p in [centre] + ring[i:i + maxpts - 1]], on))
        i += maxpts - 2
    return faces


def disc(cx, cy, r, count=28):
    return [(cx + r * math.cos(2 * math.pi * k / count), cy + r * math.sin(2 * math.pi * k / count)) for k in range(count)]


def parabola(c, half, peak, count=9):
    """A scallop of lamplight on a wall: the area under a parabola, as (along, z) pairs."""
    pts = []
    for i in range(count):
        a = c - half + 2 * half * i / (count - 1)
        pts.append((a, max(0.0, peak * (1 - ((a - c) / half) ** 2))))
    return pts


# ------------------------------------------------------------------ the floor: the plinth and everything painted on it
FLOOR_TOP = 4
ON_MARK = "{d > 15 || d < -15}"   # hidden unless the car is on the mark


def floor_decals():
    k = []
    on_floor = lambda p: (p[0], p[1], 0)
    y_lines = (CY - 1.25, CY + 1.25)
    x_line0, x_line1 = 0.5, XS + 0.18

    def bay(cls, x0, x1):
        return [face(cls, [(x0, y - 0.05, 0), (x1, y - 0.05, 0), (x1, y + 0.05, 0), (x0, y + 0.05, 0)], FLOOR_TOP)
                for y in y_lines if x1 > x0]

    k.append(face(mood("line0"), [(0, 0, 0), (0.1, 0, 0), (0.1, W, 0), (0, W, 0)], FLOOR_TOP))   # the door's threshold
    k += bay(mood("line0"), x_line0, x_line1)
    for r, ring, paint, hide in ((R4, "ring4", "line4", ON_MARK), (R3, mood("ring3"), mood("line3"), None),
                                 (R2, mood("ring2"), mood("line2"), None), (R1, mood("ring1"), None, None),
                                 (R0, mood("ring0"), None, None)):
        new = fan(clip_rect(disc(LX, LY, r), 0, L, 0, W), (LX, LY), on_floor, ring, FLOOR_TOP)
        half = r * r - 1.25 * 1.25
        if half > 0 and paint:
            half = math.sqrt(half)
            new += bay(paint, max(x_line0, LX - half), min(x_line1, LX + half))
        for f in new:
            if hide:
                f["hidden"] = hide
        k += new
    xb = XS - CL - 0.2
    k.append(face(mood("line3"), [(xb - 0.1, y_lines[0] + 0.05, 0), (xb, y_lines[0] + 0.05, 0), (xb, y_lines[1] - 0.05, 0), (xb - 0.1, y_lines[1] - 0.05, 0)],
                  FLOOR_TOP))   # the bay's tail line: with the long lines and the stop line it boxes the parked car
    # the stop line: hazard parallelograms, yellow on black
    y0, y1 = y_lines[0] - 0.05, y_lines[1] + 0.05
    k.append(face(mood("haz_k"), [(XS, y0, 0), (XS + 0.18, y0, 0), (XS + 0.18, y1, 0), (XS, y1, 0)], FLOOR_TOP))
    count = 9
    pitch = (y1 - y0) / count
    for i in range(count):
        a = y0 + i * pitch
        pts = [(XS, a + 0.02, 0), (XS + 0.18, a + pitch * 0.5 + 0.02, 0), (XS + 0.18, min(y1, a + pitch + 0.02), 0), (XS, a + pitch * 0.5 + 0.02, 0)]
        k.append(face(mood("haz_y"), pts, FLOOR_TOP))
    # the car's shadow leans away from the lamp
    lean = 0.16
    xt, xn = nx(-CL * (1 + lean) - lean * LX, 1 + lean), nx(-lean * LX, 1 + lean)
    xt2, xn2 = nx(-CL * (1 + lean) - lean * LX + 0.22, 1 + lean), nx(-lean * LX - 0.22, 1 + lean)
    ya, yb = CY - CW / 2 * (1 + lean) - 0.02, CY + CW / 2 * (1 + lean) + 0.02
    k.append(face(mood("shadow"), [(xt2, ya, 0), (xn2, ya, 0), (xn, ya + 0.2, 0), (xn, yb - 0.2, 0), (xn2, yb, 0), (xt2, yb, 0),
                                   (xt, yb - 0.2, 0), (xt, ya + 0.2, 0)], FLOOR_TOP))
    return k


def plinth():
    x0, x1, y0, y1 = -0.55, L + T, -T, W + 0.15
    kids = floor_decals()
    kids.append(face(mood("ply"), [(x0, y1, -0.2), (x1, y1, -0.2), (x1, y1, -0.14), (x0, y1, -0.14)], 1))   # a ply line
    kids.append(face(mood("ply"), [(x0, y0, -0.2), (x0, y1, -0.2), (x0, y1, -0.14), (x0, y0, -0.14)], 2))
    return cuboid(mood("pl"), x0, x1, y0, y1, -0.32, 0, kids=kids)


# ------------------------------------------------------------------ the walls
def side_wall():
    wall = lambda p: (p[0], 0, p[1])
    scallops = ((3.5, 2.05, "scal3", "scal_d3", ON_MARK), (2.5, 1.5, mood("scal2"), mood("scal_d2"), None),
                (1.75, 0.98, mood("scal1"), mood("scal_d1"), None))
    k = [face(mood("wall_u"), [(0, 0, HS), (L, 0, HS), (L, 0, H), (XK, 0, H)], 1)]
    for half, peak, up, _, hide in scallops:
        k.append(face(up, [wall(p) for p in clip_rect(parabola(LX, half, peak), 0, L, 0, H)], 1, hidden=hide))
    k.append(face(mood("wall_d"), [(0, 0, 0), (L, 0, 0), (L, 0, DADO), (0, 0, DADO)], 1))
    for half, peak, _, down, hide in scallops:
        k.append(face(down, [wall(p) for p in clip_rect(parabola(LX, half, peak), 0, L, 0, DADO)], 1, hidden=hide))
    k.append(face(mood("rail"), [(0, 0, DADO), (L, 0, DADO), (L, 0, DADO + 0.05), (0, 0, DADO + 0.05)], 1))
    k.append(face("bump", [(LX - 0.08, 0, 2.1), (LX + 0.08, 0, 2.1), (LX + 0.08, 0, 2.57), (LX - 0.08, 0, 2.57)], 1))   # the bracket's plate
    # the cut: the sloped top, the level top, the door end
    k.append(face(mood("wall_t"), [(0, 0, HS), (XK, 0, H), (XK, -T, H), (0, -T, HS)]))
    k.append(face(mood("wall_t"), [(XK, 0, H), (L, 0, H), (L, -T, H), (XK, -T, H)]))
    k.append(face(mood("wall_c"), [(0, -T, 0), (0, 0, 0), (0, 0, HS), (0, -T, HS)]))
    return cuboid(mood("wall_u"), 0, L, -T, 0, 0, HS, kids=k, open=[0, 2, 3, 4])


def back_wall():
    wall = lambda p: (L, p[0], p[1])
    y1 = W + 0.15
    k = [face(mood("scal2"), [wall(p) for p in clip_rect(parabola(LY, 1.9, 1.2), 0, y1, 0, H)], 2),
         face(mood("wall_d"), [(L, 0, 0), (L, y1, 0), (L, y1, DADO), (L, 0, DADO)], 2),
         face(mood("scal_d2"), [wall(p) for p in clip_rect(parabola(LY, 1.9, 1.2), 0, y1, 0, DADO)], 2),
         face(mood("rail"), [(L, 0, DADO), (L, y1, DADO), (L, y1, DADO + 0.05), (L, 0, DADO + 0.05)], 2)]
    return cuboid(mood("bw"), L, L + T, -T, y1, 0, H, kids=k)


def kerb():
    return cuboid(mood("bw"), 0, L, W, W + 0.15, 0, 0.13)


# the sign: an LED board on the side wall, its letters drawn on a 4 x 6 grid (stroke 1)
GLYPH = {
    "S": [[(0, 6), (4, 6), (4, 5), (1, 5), (1, 3.5), (4, 3.5), (4, 0), (0, 0), (0, 1), (3, 1), (3, 2.5), (0, 2.5)]],
    "T": [[(0, 6), (4, 6), (4, 5), (2.5, 5), (2.5, 0), (1.5, 0), (1.5, 5), (0, 5)]],
    "O": [[(0, 0), (4, 0), (4, 6), (0, 6)], [(1, 1), (3, 1), (3, 5), (1, 5)]],
    "P": [[(0, 0), (1, 0), (1, 2.5), (4, 2.5), (4, 6), (0, 6)], [(1, 3.5), (3, 3.5), (3, 5), (1, 5)]],
    "L": [[(0, 0), (4, 0), (4, 1), (1, 1), (1, 6), (0, 6)]],
    "W": [[(0, 6), (1, 6), (1, 1), (1.5, 1), (1.5, 4), (2.5, 4), (2.5, 1), (3, 1), (3, 6), (4, 6), (4, 0), (0, 0)]],
    "B": [[(0, 0), (3.4, 0), (4, 0.6), (4, 2.6), (3.6, 3), (4, 3.4), (4, 5.4), (3.4, 6), (0, 6)], [(1, 1), (3, 1), (3, 2.5), (1, 2.5)],
          [(1, 3.5), (3, 3.5), (3, 5), (1, 5)]],
    "A": [[(0, 0), (1, 0), (1, 2), (3, 2), (3, 0), (4, 0), (4, 5.4), (3.4, 6), (0.6, 6), (0, 5.4)], [(1, 3), (3, 3), (3, 5), (1, 5)]],
    "C": [[(0, 0), (4, 0), (4, 1), (1, 1), (1, 5), (4, 5), (4, 6), (0, 6)]],
    "K": [[(0, 0), (1, 0), (1, 2.3), (2.8, 0), (4, 0), (1.9, 3), (4, 6), (2.8, 6), (1, 3.7), (1, 6), (0, 6)]],
    ">": [[(0, 6), (1.6, 6), (4, 3), (1.6, 0), (0, 0), (2.4, 3)]],
}
SIGN_X0, SIGN_X1, SIGN_Z0, SIGN_Z1, SIGN_Y = 2.25, 4.95, 0.98, 1.94, 0.08


def word(text, cls, hidden, unit=0.12, gap=1.0):
    width = (len(text) * 4 + (len(text) - 1) * gap) * unit
    x = (SIGN_X0 + SIGN_X1) / 2 - width / 2
    z = (SIGN_Z0 + SIGN_Z1) / 2 - 3 * unit
    faces = []
    for ch in text:
        for i, poly in enumerate(GLYPH[ch]):
            faces.append(face(cls if i == 0 else "led_off", [(x + px * unit, SIGN_Y, z + pz * unit) for px, pz in poly], 1, hidden=hidden))
        x += (4 + gap) * unit
    return faces


def sign():
    k = (word(">>>", "led_go", "{d <= 100}", gap=1.6) + word("SLOW", "led_slow", "{d > 100 || d <= 15}")
         + word("STOP", "led_stop", ON_MARK) + word("BACK", "led_stop", "{d >= -15}"))
    return cuboid("sg", SIGN_X0, SIGN_X1, 0, SIGN_Y, SIGN_Z0, SIGN_Z1, kids=k)


def shelf():
    items = [cuboid("sh", 0.5, 1.8, 0, 0.3, 0.92, 0.97)]
    for cls, x0, w, h in (("can_a", 0.62, 0.26, 0.3), ("can_b", 0.97, 0.22, 0.24), ("can_c", 1.36, 0.3, 0.2)):
        items.append(cuboid(cls, x0, x0 + w, 0.04, 0.26, 0.97, 0.97 + h))
    return items


def rail():
    x0, x1 = L - 0.14, L
    y0, y1 = CY - 1.05, CY + 1.2
    return [cuboid("rb", x0, x1, y0, y1, 0.34, 0.62), cuboid("yc", x0 - 0.01, x1, y1, y1 + 0.13, 0.32, 0.64)]


# ------------------------------------------------------------------ the car, parked with its nose on the line; its camera moves it
def ngon(count, r, cx, y, cz):
    return [(cx + r * math.cos(2 * math.pi * i / count + math.pi / count), y, cz + r * math.sin(2 * math.pi * i / count + math.pi / count))
            for i in range(count)]


def car():
    n = XS
    y0, y1 = CY - CW / 2, CY + CW / 2
    zb0, zb1 = 0.24, 0.80
    side, tail = 1, 2
    k = []
    k.append(face("bump", [(n - CL, y1, zb0), (n, y1, zb0), (n, y1, zb0 + 0.07), (n - CL, y1, zb0 + 0.07)], side))   # the sill
    for off in (-0.72, -CL + 0.7):                       # arches, tyres and hubs on the near side
        k.append(face(lit("seam"), [p for p in ngon(12, 0.45, n + off, y1, 0.37) if p[2] >= zb0 - 0.01], side))
        k.append(face("tyre", ngon(12, 0.37, n + off, y1, 0.37), side))
        k.append(face(lit("hub"), ngon(8, 0.19, n + off, y1, 0.37), side))
        k.append(face("tyre", ngon(6, 0.07, n + off, y1, 0.37), side))
    k.append(face("head", [(n - 0.14, y1, 0.5), (n - 0.02, y1, 0.5), (n - 0.02, y1, 0.68), (n - 0.14, y1, 0.68)], side))
    k.append(face(lit("tail"), [(n - CL + 0.02, y1, 0.5), (n - CL + 0.13, y1, 0.5), (n - CL + 0.13, y1, 0.68), (n - CL + 0.02, y1, 0.68)], side))
    k.append(face(lit("seam"), [(n - 1.58, y1, 0.3), (n - 1.55, y1, 0.3), (n - 1.55, y1, zb1), (n - 1.58, y1, zb1)], side))
    k.append(face(lit("seam"), [(n - 2.2, y1, 0.62), (n - 2.02, y1, 0.62), (n - 2.02, y1, 0.66), (n - 2.2, y1, 0.66)], side))
    xt = n - CL
    k.append(face("bump", [(xt, y0, zb0), (xt, y1, zb0), (xt, y1, zb0 + 0.08), (xt, y0, zb0 + 0.08)], tail))
    for a, b in ((y0 + 0.02, y0 + 0.28), (y1 - 0.28, y1 - 0.02)):   # the rear tyres under the body
        k.append(face("tyre", [(xt, a, 0), (xt, b, 0), (xt, b, zb0), (xt, a, zb0)], tail))
    for a, b in ((y0 + 0.1, y0 + 0.5), (y1 - 0.5, y1 - 0.1)):       # the tail lamps
        k.append(face(lit("tail"), [(xt, a, 0.5), (xt, b, 0.5), (xt, b, 0.68), (xt, a, 0.68)], tail))
    k.append(face("plate", [(xt, CY - 0.24, 0.36), (xt, CY + 0.24, 0.36), (xt, CY + 0.24, 0.47), (xt, CY - 0.24, 0.47)], tail))
    k.append(face(["rev", "{d < -15 ? 'rev_a' : ''}"], [(xt, CY - 0.1, 0.53), (xt, CY + 0.1, 0.53), (xt, CY + 0.1, 0.65), (xt, CY - 0.1, 0.65)], tail))
    k.append(face(lit("shine"), [(n - 0.74, y0 + 0.12, zb1), (n - 0.56, y0 + 0.12, zb1), (n - 0.3, y1 - 0.12, zb1), (n - 0.48, y1 - 0.12, zb1)], 4))
    body = cuboid(lit("car"), n - CL, n, y0, y1, zb0, zb1, kids=k)

    # the glasshouse, tapered, with the roof and a pillar in the body's enamel
    gx, gl, gw = n - 1.92, 2.0, 1.5
    tl, tw = 1.28, 1.16
    zt = zb1 + 0.56
    roof = face(lit("roof"), [(gx - tl / 2, CY - tw / 2, zt), (gx + tl / 2, CY - tw / 2, zt), (gx + tl / 2, CY + tw / 2, zt), (gx - tl / 2, CY + tw / 2, zt)])
    yb, yt = CY + gw / 2, CY + tw / 2
    pillar = face(lit("pillar"), [(gx - 0.06, yb, zb1), (gx + 0.06, yb, zb1), (gx + 0.06, yt, zt), (gx - 0.06, yt, zt)], side)
    glint = face(lit("glint"), [(gx + 0.35, yb, zb1), (gx + 0.5, yb, zb1), (gx + 0.3, yt, zt), (gx + 0.15, yt, zt)], side)
    gloss = face(lit("shine"), [(gx - 0.34, CY - tw / 2 + 0.08, zt), (gx - 0.08, CY - tw / 2 + 0.08, zt), (gx + 0.3, CY + tw / 2 - 0.08, zt),
                                (gx + 0.04, CY + tw / 2 - 0.08, zt)])
    cabin = cuboid(lit("gl"), gx - gl / 2, gx + gl / 2, CY - gw / 2, CY + gw / 2, zb1, zt, top=(tl, tw), kids=[pillar, glint, roof, gloss], open=[4])
    # where the nose meets the rail: a small star at the near corner, facing the viewer
    star = [(n + 0.04 + (0.36 if i % 2 == 0 else 0.15) * math.cos(math.pi * i / 8 + 0.2), y1 + 0.14,
             0.56 + (0.36 if i % 2 == 0 else 0.15) * math.sin(math.pi * i / 8 + 0.2)) for i in range(16)]
    return [body, cabin, face("hit", star, hidden="{d > -27}")]


# ------------------------------------------------------------------ the lamp
def lamp():
    shade = cuboid("cu", LX - 0.43, LX + 0.43, LY - 0.43, LY + 0.43, 1.95, 2.25, top=(0.24, 0.24))
    cap_kids = [line("cord", [(LX, LY, 2.33), (LX, LY, 2.5)]),
                line("arm", [(LX, 0, 2.5), (LX, LY + 0.12, 2.5)]),
                line("cord", [(LX, 0, 2.14), (LX, 0.8, 2.5)])]
    cap = cuboid("cu", LX - 0.1, LX + 0.1, LY - 0.1, LY + 0.1, 2.25, 2.34, kids=cap_kids)
    return [shade, cap]


def glow():
    x, y = proj(LX, LY, 1.74)
    return {"type": "box", "class": ["glow", MOOD % ("glow", "glow")], "at": [round(x / W_PX * 100, 2), round(y / H_PX * 100, 2)],
            "width": "13.2%", "height": "22%"}


def headlamps():
    x0, y0 = proj(XS + 0.3, CY, 0.42)
    kx, ky = ca * S / 100 / W_PX * 100, sa * sp * S / 100 / H_PX * 100   # percent per cm of travel
    return {"type": "box", "class": "headglow", "hidden": "{d <= 15}", "width": "7.2%", "height": "12%",
            "at": ["{%.2f - %s * %.4f}" % (x0 / W_PX * 100, TRAVEL, kx), "{%.2f + %s * %.4f}" % (y0 / H_PX * 100, TRAVEL, ky)]}


def brakelamps():
    x0, y0 = proj(XS - CL - 0.06, CY, 0.58)
    kx, ky = ca * S / 100 / W_PX * 100, sa * sp * S / 100 / H_PX * 100
    return {"type": "box", "class": ["brakeglow", MOOD % ("brakeglow", "brakeglow")], "hidden": "{d > 100}", "width": "6.6%", "height": "11%",
            "at": ["{%.2f - %s * %.4f}" % (x0 / W_PX * 100, TRAVEL, kx), "{%.2f + %s * %.4f}" % (y0 / H_PX * 100, TRAVEL, ky)]}


def camera(**more):
    cam = {"angle": ANGLE, "pitch": PITCH, "scale": [round(S / W_PX * 100, 4), round(S / H_PX * 100, 4)],
           "at": [round(OX / W_PX * 100, 3), round(OY / H_PX * 100, 3)], "light": LIGHT, "levels": LEVELS}
    cam.update(more)
    return cam


def group(gid, kids, **more):
    return {"type": "shapes", "id": gid, "width": "100%", "height": "100%", "camera": camera(**more), "children": kids}


def groups():
    room = [plinth(), side_wall(), back_wall(), kerb(), sign()] + shelf() + rail()
    return [group("room", room), headlamps(), group("car", car(), position=["{0 - %s / 100}" % TRAVEL, 0, 0]), brakelamps(), glow(),
            group("lamp", lamp(), ramps={"cu": [0.6, 0.9]})]   # the shade's slopes need their own thresholds


# ------------------------------------------------------------------ the page: ground, picture, alarm wash, type
def octagon():
    k = 29.3   # the corner cut of a regular octagon in a square, percent
    return [[k, 0], [100 - k, 0], [100, k], [100, 100 - k], [100 - k, 100], [k, 100], [0, 100 - k], [0, k]]


ZONES = (  # word, hidden unless in the zone, glyph points, mark token
    ("Keep coming", "{d <= 100}", [[8, 4], [96, 50], [8, 96]], "ok"),
    ("Slow down", "{d > 100 || d <= 15}", [[50, 0], [100, 50], [50, 100], [0, 50]], "warn"),
    ("Stop", ON_MARK, octagon(), "danger"),
    ("Back up", "{d >= -15}", [[92, 4], [4, 50], [92, 96]], "danger"),
)


def page():
    ground = {"type": "box", "at": [58, 62], "width": "100%", "height": "100%", "class": "ground"}
    wash = {"type": "box", "width": "100%", "height": "100%", "class": "wash",
            "while": [{"state": "{d < -15}", "repeat": -1, "duration": 520, "background-opacity": 24}]}
    marks = [{"type": "polygon", "class": "glyph", "points": p, "fill-color": token, "hidden": h} for _, h, p, token in ZONES]
    words = [{"type": "label", "class": "word", "text": text, "hidden": h} for text, h, _, _ in ZONES]
    number = {"type": "label", "class": "num", "text": {"$": "d", "min": -40, "max": 400, "step": 1}}
    # the caption only on the wide board; the small board takes a smaller word and mark (classes)
    type_block = {"type": "col", "class": "type", "children": [
        number,
        {"type": "label", "class": "cap", "reserve": "cm past the line", "text": "{d < 0 ? 'cm past the line' : 'cm to the line'}",
         "hidden": True, "when": {"wide": {"hidden": False}}},
        {"type": "row", "class": "wordrow", "children": marks + words}]}
    stage = {"type": "col", "width": "100%", "height": "100%", "justify": "end", "align": "center",
             "children": [{"type": "box", "width": "100%", "height": "90%", "when": {"wide": {"height": "100%"}, "compact": {"height": "80%"}},
                           "children": groups()}]}
    return {"type": "box", "width": "fill", "height": "fill", "background-color": "bg", "children": [ground, stage, wash, type_block]}


def page_classes():
    return {
        "ground": {"background-color": "surface-1", "gradient-to": "bg", "gradient-shape": "radial", "fill-dither": True,
                   "fill-grain": 2, "fill-seed": 5, "border-width": 0},
        "wash": {"background-color": "danger", "background-opacity": 0, "border-width": 0},
        "type": {"width": "100%", "height": "100%", "padding": "2.5mm", "gap": 0, "align": "start", "justify": "start",
                 "when": {"wide": {"padding": "4.5mm", "gap": "0.6mm"}, "compact": {"padding": "2mm"}}},
        "num": {"font": "numeral", "color": "fg", "when": {"wide": {"font": "display"}}},
        "cap": {"font": "label", "color": "muted"},
        "wordrow": {"gap": "1.8mm", "align": "center", "margin-top": "1.4mm", "when": {"compact": {"gap": "1.2mm", "margin-top": 0}}},
        "word": {"font": "title", "color": "fg", "when": {"compact": {"font": "body"}}},
        "glyph": {"width": "4.2mm", "height": "4.2mm", "when": {"compact": {"width": "3mm", "height": "3mm"}}},
    }


def build_doc():
    styles = {**classes(), **page_classes()}
    doc = tidy({"lumilang": 1, "id": "parking_diorama", "classes": dict(styles), "root": page()})
    plainly, by_state = _class_uses([doc["root"]])
    # tidy() keeps what a node names, and none names a solid's shade ramp: `car` stands for `car0`, `car1`, `car2`
    doc["classes"].update({name: tone for name, tone in styles.items()
                           if name[-1].isdigit() and (name[:-1] in plainly or name[:-1] in by_state)})
    return doc


if __name__ == "__main__":
    sys.exit(parking(__file__, build_doc))
