#!/usr/bin/env python3
"""Generate diorama_house.lumi.json - DOC."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402
import _geo as geo  # noqa: E402
import _readings as readings  # noqa: E402
from _geo import (Sink, cuboid, solid, cylinder, sphere, lit, mix, proj, P, pct, clip,
                 ground_shadow, wall_shadow_y, box_pts, ellipse_pts, point_at, arrow3, offset2, shadow_of,
                 seg_normal, SHADE_TINT)  # noqa: E402
from _values import calc, read  # noqa: E402



CLASSES = {}

# ------------------------------------------------------------------ palette (clay)
SKY_TOP, SKY_BOT = "#d9e4ee", "#f6e8d8"
GRASS, GRASS_LIP, SOIL, SOIL2 = "#a3cc7e", "#86b766", "#bf8a5e", "#9c6b48"
PAVE, PAD = "#e6dccd", "#d9d4cc"
WALL, ROOF, TRIM = "#f3e6d1", "#e2765a", "#fbf7f0"
GARAGE, GDOOR = "#cbd8de", "#aabfca"
POLE = "#a88566"
GLASS, DOOR = "#a7cbe0", "#9a6650"
TRUNK, LEAF, LEAF2 = "#8f6448", "#86bb62", "#6aa95c"
SIL = "#cfcacb"                  # other view's devices: grey clay under the same light
PANEL, INV, BAT, HP, TANK = "#33548c", "#f6f3ec", "#6fcdb4", "#eef1f3", "#f4f1eb"
CAR, WB = "#4f8fd6", "#3d4650"
WARM_WALL, WARM_GLASS, COOL_GLASS = "#f7cf9f", "#ffc36a", "#b9d3e3"
INK, INK2 = "#2e2a33", "#6d6670"
# flow colours: core / dark rim
F = {"pv": ("#f5b815", "#b9850b"), "home": ("#f08a3c", "#b45f22"), "bat": ("#18b394", "#0f7d67"),
     "imp": ("#e5484d", "#a3282d"), "exp": ("#3fae4f", "#24782f"), "ev": ("#2f86e0", "#1d5da3"),
     "heat": ("#f0643c", "#b2401f"), "dhw": ("#e0457b", "#a32b55")}
CONDUIT, CONDUIT_D = "#b9b2ab", "#8d857e"

# ------------------------------------------------------------------ world (metres-ish)
SX, SY, ST = 20.4, 11.4, 1.4
HX0, HX1, HY0, HY1, HZ = 0.6, 9.0, 0.9, 6.2, 4.8
HYM, HZR, OVH = (HY0 + HY1) / 2, 7.3, 0.4
FL = 2.4
GX0, GX1, GY0, GY1, GZ = 13.0, 18.2, 0.8, 5.6, 3.2
POLE_X, POLE_Y, POLE_H = 0.1, 1.5, 7.5
LAND = (HX0, 2.4, 4.3)                         # grid cable lands on the hidden left gable
INVB = (2.55, 3.75, HY1, HY1 + 0.34, 2.25, 3.2)  # inverter on the front wall
BATB = (2.35, 3.95, 6.45, 7.1, 0.0, 1.35)      # battery cabinet on the ground below it
HPB = (10.2, 11.9, 3.55, 4.45, 0.18, 1.55)     # heat pump in the gap between house and garage
TANKC = (9.6, 5.45, 0.46, 2.2)                  # hot water tank: cx, cy, r, h
CARB = (14.05, 16.05, 6.35, 10.45)             # car footprint
WBB = (17.25, 17.85, GY1, GY1 + 0.26, 0.95, 1.8)  # wallbox on the garage front
DOORX = (6.35, 7.25)
WIN_Y_UP = ((4.3, 5.4), (5.95, 7.05), (7.7, 8.6))
WIN_Y_GND = ((4.4, 5.7), (7.85, 8.7))
WIN_X = ((1.6, 2.8),)
PORT = (CARB[1], 7.05, 0.82)                   # car charge port, right side near the back

def fit(pts3, box):
    geo.S, geo.OX, geo.OY = 1.0, 0.0, 0.0
    q = [proj(p) for p in pts3]
    minx, maxx = min(a for a, _ in q), max(a for a, _ in q)
    miny, maxy = min(b for _, b in q), max(b for _, b in q)
    s = min((box[2] - box[0]) / (maxx - minx), (box[3] - box[1]) / (maxy - miny))
    geo.S = s
    geo.OX = box[0] - minx * s + ((box[2] - box[0]) - (maxx - minx) * s) / 2
    geo.OY = box[1] - miny * s + ((box[3] - box[1]) - (maxy - miny) * s) / 2

fit([(0, 0, 0), (SX, 0, 0), (0, SY, -ST), (SX, SY, -ST), (HX0 - OVH, HYM, HZR), (0.3, 0.25, 6.6)],
    (84, 8, 472, 300))

# ------------------------------------------------------------------ state expressions (hidden = true hides)
EV_CAR = read("ev_present", eq=0)
EV_NOCAR = read("ev_present", eq=1)
EV_PLUG = calc("ev_present * ev_plugged < 1")
def weights(key):
    """Hidden expressions for thin (<2 kW), medium (<6 kW) and thick (>=6) strokes; all hide at ~0."""
    return [("t", f"({key} < 0.05) + ({key} >= 2)"), ("m", f"({key} < 2) + ({key} >= 6)"), ("k", f"{key} < 6")]
WPX = {"t": 2, "m": 4, "k": 6}
AHD = {"t": (0.62, 0.62), "m": (0.78, 0.78), "k": (0.98, 0.98)}

# ------------------------------------------------------------------ helpers
def roof_pt(u_x, v):
    """Point on the front roof plane: v=0 at the ridge, 1 at the eave (with overhang)."""
    slope = (HZR - HZ) / (HY1 - HYM)
    eyF, ezF = HY1 + OVH, HZ - slope * OVH
    return (u_x, HYM + v * (eyF - HYM), HZR + v * (ezF - HZR))

ROOF_N = (0, (HZR - HZ), (HY1 - HYM))

def window_y(s, x0, x1, z0, z1, glass=GLASS, hidden=None, frame=TRIM, wy=HY1):
    """Recessed window on a +y wall: trim, glass, dark left jamb, lit sill, a glint."""
    t = 0.12
    s.face([(x0 - t, wy, z0 - t), (x1 + t, wy, z0 - t), (x1 + t, wy, z1 + t), (x0 - t, wy, z1 + t)], lit(frame, (0, 1, 0)), hidden)
    s.face([(x0, wy, z0), (x1, wy, z0), (x1, wy, z1), (x0, wy, z1)], lit(glass, (0, 1, 0)), hidden)
    d = 0.16
    s.face([(x0, wy, z0), (x0 + d, wy, z0 + d * 0.6), (x0 + d, wy, z1), (x0, wy, z1)], lit(glass, (1, 0, 0)), hidden)
    s.face([(x0, wy, z1), (x1, wy, z1), (x1, wy, z1 - d * 0.9), (x0 + d, wy, z1 - d * 0.9)], mix(lit(glass, (0, 1, 0)), SHADE_TINT, 0.35), hidden)
    s.face([(x0 - t, wy, z0), (x1 + t, wy, z0), (x1 + t, wy + 0.22, z0), (x0 - t, wy + 0.22, z0)], lit(frame, (0, 0, 1)), hidden)
    gx = x0 + (x1 - x0) * 0.55
    s.face([(gx, wy, z1 - 0.15), (gx + 0.22, wy, z1 - 0.15), (gx - 0.15, wy, z0 + 0.12), (gx - 0.37, wy, z0 + 0.12)], mix(lit(glass, (0, 1, 0)), "#ffffff", 0.45), hidden)

def window_x(s, y0, y1, z0, z1, glass=GLASS, hidden=None, frame=TRIM, wx=HX1):
    """Recessed window on a +x wall (the shaded side)."""
    t = 0.12
    s.face([(wx, y0 - t, z0 - t), (wx, y1 + t, z0 - t), (wx, y1 + t, z1 + t), (wx, y0 - t, z1 + t)], lit(frame, (1, 0, 0)), hidden)
    s.face([(wx, y0, z0), (wx, y1, z0), (wx, y1, z1), (wx, y0, z1)], lit(glass, (1, 0, 0)), hidden)
    d = 0.16
    s.face([(wx, y0, z0), (wx, y0 + d, z0 + d * 0.6), (wx, y0 + d, z1), (wx, y0, z1)], lit(glass, (0, 1, 0)), hidden)
    s.face([(wx, y0 - t, z0), (wx, y1 + t, z0), (wx + 0.22, y1 + t, z0), (wx + 0.22, y0 - t, z0)], lit(frame, (0, 0, 1)), hidden)
    gy = y0 + (y1 - y0) * 0.5
    s.face([(wx, gy, z1 - 0.15), (wx, gy + 0.2, z1 - 0.15), (wx, gy - 0.15, z0 + 0.12), (wx, gy - 0.35, z0 + 0.12)], mix(lit(glass, (1, 0, 0)), "#ffffff", 0.3), hidden)

def tube(s, path, core, rim, w, hidden, hi=True):
    """A pipe/cable in 3D: dark rim, core, and a highlight offset toward the light."""
    pts2 = [proj(p) for p in path]
    s.line(path, rim, w + 2, hidden)
    s.line(path, core, w, hidden)
    if hi and w >= 3:
        hl = offset2(pts2, w * 0.22)
        name = "l%s_%s" % (mix(core, "#ffffff", 0.55).lstrip("#"), str(max(1, round(w * 0.3))).replace(".", "_"))
        CLASSES.setdefault(name, {"stroke-color": mix(core, "#ffffff", 0.55), "stroke-width": max(1, round(w * 0.3))})
        node = {"type": "line", "class": name, "points": [pct(spot) for spot in hl]}
        if hidden is not None: node["hidden"] = hidden
        s.items.append(node)

def conduit(s, path, w=2.2, hidden=None):
    s.line(path, CONDUIT_D, w + 1.4, hidden)
    s.line(path, CONDUIT, w, hidden)

def flow(s, path, key, fk, heads=(0.55,), walls=None, gate=None, reverse=False):
    """Coloured flow over a conduit: three stroke weights by power, arrowheads lying in the surface
    under them (wall or ground), pointing along the path (or against it with reverse)."""
    core, rim = F[fk]
    for wk, expr in weights(key):
        hid = calc(f"({expr})" + (f" + ({gate})" if gate else ""))
        tube(s, path, core, rim, WPX[wk], hid)
        L, Wd = AHD[wk]
        for f in heads:
            p, d, i = point_at(path, f)
            n = (walls or {}).get(i) or seg_normal(path[i], path[i + 1], None)
            if reverse: d = tuple(-v for v in d)
            tri = arrow3(p, d, n, L, Wd)
            s.face(tri, core, hid, stroke=(rim, 1))

def sag(a, b, drop, n=12):
    return [(a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t - drop * 4 * t * (1 - t))
            for t in [i / (n - 1) for i in range(n)]]

# ------------------------------------------------------------------ ground regions + shadows
SLAB_TOP = [(0, 0), (SX, 0), (SX, SY), (0, SY)]
PAVES = [
    ([(CARB[0] - 0.55, GY1), (CARB[1] + 0.6, GY1), (CARB[1] + 0.6, SY), (CARB[0] - 0.55, SY)], PAVE),   # driveway
    ([(DOORX[0] - 0.05, HY1), (DOORX[1] + 0.05, HY1), (DOORX[1] + 0.05, SY), (DOORX[0] - 0.05, SY)], PAVE),  # path
    ([(HPB[0] - 0.3, HPB[2] - 0.3), (HPB[1] + 0.3, HPB[2] - 0.3), (HPB[1] + 0.3, HPB[3] + 0.3), (HPB[0] - 0.3, HPB[3] + 0.3)], PAD),
]

def cast(s, pts3, hidden=None, receivers_y=()):
    """Ground shadow of a convex point set, clipped to the slab and coloured per ground material;
    `receivers_y` are walls (y, x0, x1, ztop) in front of which the shadow climbs the wall."""
    g = ground_shadow(pts3)
    for wy, _wx0, _wx1, _wz in receivers_y:
        g = clip(g, [(-50, wy), (50, wy), (50, 50), (-50, 50)])
    g = clip(g, SLAB_TOP)
    if len(g) >= 3:
        s.poly2([proj((x, y, 0)) for x, y in g], shadow_of(GRASS, 0.40), hidden)
        for poly, col in PAVES:
            c = clip(g, poly)
            if len(c) >= 3: s.poly2([proj((x, y, 0)) for x, y in c], shadow_of(col, 0.36), hidden)

def wall_cast(s, pts3, wy, x0, x1, ztop, base, hidden=None):
    w = wall_shadow_y(pts3, wy)
    w = clip(w, [(x0, 0), (x1, 0), (x1, ztop), (x0, ztop)])
    if len(w) >= 3:
        s.face([(x, wy + 0.01, z) for x, z in w], shadow_of(lit(base, (0, 1, 0)), 0.30), hidden)

def ao_box(s, x0, x1, y0, y1, hidden=None, ground=GRASS, w=0.32):
    """Contact shadow where a solid meets the ground: a soft band along its two front edges (the +x
    edge sits in the object's own shadow, so it is darker)."""
    lit_c = mix(ground, SHADE_TINT, 0.22)
    sh_c = mix(shadow_of(ground, 0.40), SHADE_TINT, 0.18)
    s.face([(x0, y1, 0), (x1, y1, 0), (x1 + w * 0.6, y1 + w, 0), (x0 + w * 0.3, y1 + w, 0)], lit_c, hidden)
    s.face([(x1, y0, 0), (x1, y1, 0), (x1 + w * 0.6, y1 + w, 0), (x1 + w * 0.6, y0 + w * 0.2, 0)], sh_c, hidden)

# ------------------------------------------------------------------ scenery (drawn once)
def tree_pts(x, y, h, r):
    return [(x + r * math.cos(a), y + r * math.sin(a), h + r * math.sin(b)) for a in [i * math.pi / 4 for i in range(8)] for b in (-0.5, 0.6)] + [(x, y, 0)]

TREES_BACK = [(19.4, 1.0, 3.1, 0.95), (9.9, 0.5, 3.4, 1.0)]
TREES_FRONT = [(19.9, 6.4, 2.6, 0.85), (12.6, 10.9, 0.8, 0.5), (9.6, 10.6, 0.8, 0.55), (11.4, 10.85, 0.75, 0.5), (3.6, 10.7, 0.7, 0.5)]

def tree(s, x, y, h, r):
    if h > 1.2:
        cylinder(s, x, y, 0, h - r * 0.6, 0.13, TRUNK, bands=2)
        sphere(s, x, y, h, r, LEAF)
    else:
        sphere(s, x, y, h * 0.55 + 0.05, r, LEAF2)

def soil_slab(sink):
    zs = [0, -0.24, -0.85, -ST]
    for (za, zb), col in zip(zip(zs, zs[1:]), [GRASS_LIP, SOIL, SOIL2]):
        sink.face([(0, SY, za), (SX, SY, za), (SX, SY, zb), (0, SY, zb)], lit(col, (0, 1, 0)))
        sink.face([(SX, 0, za), (SX, SY, za), (SX, SY, zb), (SX, 0, zb)], lit(col, (1, 0, 0)))
    # pebbles in the soil face, for scale
    for x, z in ((2.5, -1.05), (6.8, -0.6), (11.2, -1.2), (15.5, -0.75)):
        sink.face(ellipse_pts(x, SY + 0.01, z, 0.22, "y", 10, rz=0.12), lit(SOIL, (0, 1, 0.5)))
    for y, z in ((3.0, -1.1), (8.4, -0.62)):
        sink.face(ellipse_pts(SX + 0.01, y, z, 0.22, "x", 10, rz=0.12), lit(SOIL, (1, 0, 0.5)))

def paving(sink):
    sink.face([(0, 0, 0), (SX, 0, 0), (SX, SY, 0), (0, SY, 0)], lit(GRASS, (0, 0, 1)))
    for poly, col in PAVES:
        sink.face([(x, y, 0) for x, y in poly], lit(col, (0, 0, 1)))
    # paving joints on the driveway and path
    for y in (7.4, 8.8, 10.2, 11.4):
        sink.line([(CARB[0] - 0.55, y, 0), (CARB[1] + 0.6, y, 0)], mix(PAVE, SHADE_TINT, 0.15), 1)
    for y in (7.2, 8.4, 9.6, 10.8):
        sink.line([(DOORX[0] - 0.05, y, 0), (DOORX[1] + 0.05, y, 0)], mix(PAVE, SHADE_TINT, 0.15), 1)
    # pad edge (raised a little)
    x0, x1, y0, y1 = PAVES[2][0][0][0], PAVES[2][0][1][0], PAVES[2][0][0][1], PAVES[2][0][2][1]
    cuboid(sink, x0, x1, y0, y1, 0, 0.12, PAD, bevel=True)

def shade_ground(sink):
    # every cast shadow on the ground (the car's follows ev_present)
    cast(sink, box_pts(HX0, HX1, HY0, HY1, 0, HZ) + [(HX0, HYM, HZR), (HX1, HYM, HZR)])
    cast(sink, box_pts(GX0, GX1, GY0, GY1, 0, GZ))
    cast(sink, box_pts(POLE_X - 0.15, POLE_X + 0.15, POLE_Y - 1, POLE_Y + 1, POLE_H - 0.6, POLE_H) + [(POLE_X, POLE_Y, 0)])
    cast(sink, box_pts(POLE_X - 0.1, POLE_X + 0.1, POLE_Y - 0.2, POLE_Y + 1.5, POLE_H - 0.75, POLE_H - 0.55) + [(POLE_X, POLE_Y, 0)])
    for placement in TREES_BACK + TREES_FRONT:
        cast(sink, tree_pts(*placement))
    cast(sink, box_pts(*BATB), receivers_y=[(HY1, 0, 0, 0)])
    cast(sink, box_pts(HPB[0], HPB[1], HPB[2], HPB[3], 0, HPB[5]))
    cx, cy, r, h = TANKC
    cast(sink, [(cx + r * math.cos(angle), cy + r * math.sin(angle), z) for angle in [step * math.pi / 6 for step in range(12)] for z in (0, h)])
    cast(sink, box_pts(CARB[0], CARB[1], CARB[2], CARB[3], 0, 1.6), EV_CAR, receivers_y=[(GY1, 0, 0, 0)])
    # contact shadows
    ao_box(sink, HX0, HX1, HY0, HY1)
    ao_box(sink, GX0, GX1, GY0, GY1)
    ao_box(sink, BATB[0], BATB[1], BATB[2], BATB[3], w=0.22)
    ao_box(sink, HPB[0], HPB[1], HPB[2], HPB[3], ground=PAD, w=0.22)
    ao_box(sink, CARB[0], CARB[1], CARB[2] + 0.2, CARB[3] - 0.2, EV_CAR, ground=PAVE, w=0.25)

def parking_outline(sink):
    # no-car parking outline (dashes) on the driveway
    x0, x1, y0, y1 = CARB[0] - 0.1, CARB[1] + 0.1, CARB[2], CARB[3]
    dash = mix(PAVE, "#ffffff", 0.7)
    for a, b in (((x0, y0), (x0, y1)), ((x1, y0), (x1, y1)), ((x0, y1), (x1, y1))):
        n = 6
        for i in range(n):
            t0, t1 = i / n, (i + 0.55) / n
            sink.line([(a[0] + (b[0] - a[0]) * t0, a[1] + (b[1] - a[1]) * t0, 0), (a[0] + (b[0] - a[0]) * t1, a[1] + (b[1] - a[1]) * t1, 0)], dash, 2, EV_NOCAR)

def grid_pole(sink):
    # ---- grid pole: round pole, cross-arm, insulators, cable to the gable
    cylinder(sink, POLE_X, POLE_Y, 0, POLE_H, 0.17, POLE, bands=3)
    cuboid(sink, POLE_X - 0.1, POLE_X + 0.1, POLE_Y - 0.2, POLE_Y + 1.5, POLE_H - 0.75, POLE_H - 0.55, POLE)
    for dy in (0.0, 0.7, 1.35):
        cylinder(sink, POLE_X, POLE_Y + dy, POLE_H - 0.55, POLE_H - 0.3, 0.08, "#e9e4dc", bands=2)
    sink.line(CABLE, "#5b5560", 2)

def house_walls(sink):
    walls = [
        ([(HX0, HY1, 0), (HX1, HY1, 0), (HX1, HY1, HZ), (HX0, HY1, HZ)], (0, 1, 0)),
        ([(HX1, HY0, 0), (HX1, HY1, 0), (HX1, HY1, HZ), (HX1, HYM, HZR), (HX1, HY0, HZ)], (1, 0, 0)),
    ]
    solid(sink, walls, WALL)
    # ambient occlusion at the wall foot and the floor line
    sink.face([(HX0, HY1, 0), (HX1, HY1, 0), (HX1, HY1, 0.35), (HX0, HY1, 0.35)], mix(lit(WALL, (0, 1, 0)), SHADE_TINT, 0.12))
    sink.face([(HX1, HY0, 0), (HX1, HY1, 0), (HX1, HY1, 0.35), (HX1, HY0, 0.35)], mix(lit(WALL, (1, 0, 0)), SHADE_TINT, 0.12))
    sink.line([(HX0, HY1, FL), (HX1, HY1, FL)], mix(lit(WALL, (0, 1, 0)), SHADE_TINT, 0.10), 1)
    sink.line([(HX1, HY0, FL), (HX1, HY1, FL)], mix(lit(WALL, (1, 0, 0)), SHADE_TINT, 0.10), 1)
    # eave shadow on the lit wall (overhang 0.4, light 35 deg from the wall)
    sh = OVH * geo.LIGHT[2] / geo.LIGHT[1]
    sink.face([(HX0, HY1, HZ - sh), (HX1, HY1, HZ - sh), (HX1, HY1, HZ), (HX0, HY1, HZ)], shadow_of(lit(WALL, (0, 1, 0)), 0.28))
    # windows and door
    for x0, x1 in WIN_Y_UP: window_y(sink, x0, x1, 3.05, 4.1)
    for x0, x1 in WIN_Y_GND: window_y(sink, x0, x1, 0.85, 1.9)
    for y0, y1 in WIN_X:
        window_x(sink, y0, y1, 0.85, 1.9)
        window_x(sink, y0, y1, 3.05, 4.1)
    window_x(sink, 3.2, 3.9, 5.15, 5.85)
    x0, x1 = DOORX
    sink.face([(x0 - 0.12, HY1, 0), (x1 + 0.12, HY1, 0), (x1 + 0.12, HY1, 2.17), (x0 - 0.12, HY1, 2.17)], lit(TRIM, (0, 1, 0)))
    sink.face([(x0, HY1, 0), (x1, HY1, 0), (x1, HY1, 2.05), (x0, HY1, 2.05)], lit(DOOR, (0, 1, 0)))
    sink.face([(x0, HY1, 0), (x0 + 0.16, HY1, 0.1), (x0 + 0.16, HY1, 2.05), (x0, HY1, 2.05)], lit(DOOR, (1, 0, 0)))
    sink.face([(x0, HY1, 2.05), (x1, HY1, 2.05), (x1, HY1, 1.9), (x0 + 0.16, HY1, 1.9)], mix(lit(DOOR, (0, 1, 0)), SHADE_TINT, 0.4))
    cuboid(sink, x0 - 0.2, x1 + 0.2, HY1, HY1 + 0.45, 0, 0.14, PAD)          # door step
    sink.face(ellipse_pts(x1 - 0.18, HY1 + 0.01, 1.1, 0.07, "y", 8), "#e8c25a")

def house_roof(sink):
    # roof
    slope = (HZR - HZ) / (HY1 - HYM)
    ex0, ex1 = HX0 - OVH, HX1 + OVH
    eyF, ezF = HY1 + OVH, HZ - slope * OVH
    eyB, ezB = HY0 - OVH, HZ - slope * OVH
    solid(sink, [([(ex0, HYM, HZR), (ex1, HYM, HZR), (ex1, eyF, ezF), (ex0, eyF, ezF)], ROOF_N)], ROOF)
    # roof tiles: courses as lines down the slope
    for v in (0.2, 0.4, 0.6, 0.8):
        a, b = roof_pt(ex0, v), roof_pt(ex1, v)
        sink.line([a, b], mix(lit(ROOF, ROOF_N), SHADE_TINT, 0.12), 1)
    th = 0.24
    sink.face([(ex1, eyB, ezB), (ex1, HYM, HZR), (ex1, eyF, ezF), (ex1, eyF, ezF - th), (ex1, HYM, HZR - th), (ex1, eyB, ezB - th)], lit(ROOF, (1, 0, 0)))
    sink.face([(ex0, eyF, ezF), (ex1, eyF, ezF), (ex1, eyF, ezF - th), (ex0, eyF, ezF - th)], lit(ROOF, (0, 1, 0)))
    sink.line([(ex0, HYM, HZR + 0.02), (ex1, HYM, HZR + 0.02)], mix(lit(ROOF, (0, 0, 1)), "#ffffff", 0.25), 2)   # ridge cap

def garage(sink):
    # ---- garage: walls, recessed flat roof, sectional door
    cuboid(sink, GX0, GX1, GY0, GY1, 0, GZ, GARAGE, bevel=True)
    p = 0.28
    sink.face([(GX0 + p, GY0 + p, GZ), (GX0 + p, GY1 - p, GZ), (GX1 - p, GY1 - p, GZ), (GX1 - p, GY0 + p, GZ)], mix(lit(GARAGE, (0, 0, 1)), SHADE_TINT, 0.16))
    sink.face([(GX0 + p, GY0 + p, GZ), (GX1 - p, GY0 + p, GZ), (GX1 - p, GY0 + p + 0.18, GZ), (GX0 + p + 0.18, GY0 + p + 0.18, GZ)], lit(GARAGE, (0, 1, 0)))
    sink.face([(GX0 + p, GY0 + p, GZ), (GX0 + p + 0.18, GY0 + p + 0.18, GZ), (GX0 + p + 0.18, GY1 - p, GZ), (GX0 + p, GY1 - p, GZ)], lit(GARAGE, (1, 0, 0)))
    sink.face([(GX0, GY1, 0), (GX1, GY1, 0), (GX1, GY1, 0.3), (GX0, GY1, 0.3)], mix(lit(GARAGE, (0, 1, 0)), SHADE_TINT, 0.12))
    dx0, dx1, dz = 12.65, 15.45, 2.45
    sink.face([(dx0 - 0.12, GY1, 0), (dx1 + 0.12, GY1, 0), (dx1 + 0.12, GY1, dz + 0.12), (dx0 - 0.12, GY1, dz + 0.12)], lit(TRIM, (0, 1, 0)))
    sink.face([(dx0, GY1, 0), (dx1, GY1, 0), (dx1, GY1, dz), (dx0, GY1, dz)], lit(GDOOR, (0, 1, 0)))
    sink.face([(dx0, GY1, 0), (dx0 + 0.16, GY1, 0.1), (dx0 + 0.16, GY1, dz), (dx0, GY1, dz)], lit(GDOOR, (1, 0, 0)))
    sink.face([(dx0, GY1, dz), (dx1, GY1, dz), (dx1, GY1, dz - 0.15), (dx0 + 0.16, GY1, dz - 0.15)], mix(lit(GDOOR, (0, 1, 0)), SHADE_TINT, 0.4))
    for z in (0.5, 1.0, 1.5, 2.0):
        sink.line([(dx0 + 0.16, GY1, z), (dx1, GY1, z)], mix(lit(GDOOR, (0, 1, 0)), SHADE_TINT, 0.22), 1)
    # side window on the garage's shaded wall
    window_x(sink, 2.2, 3.6, 1.3, 2.2, wx=GX1)

def scenery_back():
    sink = Sink(CLASSES, "bk")
    soil_slab(sink)
    paving(sink)
    shade_ground(sink)
    parking_outline(sink)
    # back trees
    for placement in TREES_BACK: tree(sink, *placement)
    grid_pole(sink)
    house_walls(sink)
    house_roof(sink)
    garage(sink)
    return sink

def wall_shadows():
    """Devices standing in front of the walls throw shadows up the walls (shared by both views)."""
    s = Sink(CLASSES, "ws")
    wall_cast(s, box_pts(*BATB), HY1, HX0, HX1, HZ, WALL)
    wall_cast(s, box_pts(CARB[0], CARB[1], CARB[2], CARB[3], 0.3, 1.6), GY1, GX0, GX1, GZ, GARAGE, EV_CAR)
    return s

POLE_TOP = (POLE_X, POLE_Y + 1.35, POLE_H - 0.3)
CABLE = sag(POLE_TOP, LAND, 0.35, 8)

def cable_line():
    s = Sink(CLASSES, "cb")
    s.line(CABLE, "#5b5560", 1.6)
    return s

# ------------------------------------------------------------------ devices (colour or silhouette)
def raised(points, up):
    """`points` lifted by `up`, a panel's thickness."""
    return [tuple(point[axis] + up[axis] for axis in range(3)) for point in points]

def solar_panel(sink, silhouette, colour, rim, x0, x1, row_start, row_end, up):
    lower_left, lower_right, upper_right, upper_left = roof_pt(x0, row_start), roof_pt(x1, row_start), roof_pt(x1, row_end), roof_pt(x0, row_end)
    top_lower_left, top_lower_right, top_upper_right, top_upper_left = raised((lower_left, lower_right, upper_right, upper_left), up)
    sink.face([upper_left, upper_right, top_upper_right, top_upper_left], lit(rim, (0, 1, 0)))                 # lower edge thickness
    sink.face([top_lower_left, top_lower_right, top_upper_right, top_upper_left], lit(rim, ROOF_N))
    margin = 0.08
    inner = [roof_pt(x0 + margin, row_start + 0.03), roof_pt(x1 - margin, row_start + 0.03), roof_pt(x1 - margin, row_end - 0.03), roof_pt(x0 + margin, row_end - 0.03)]
    sink.face(raised(inner, up), lit(colour, ROOF_N))
    if not silhouette:
        glint_start, glint_end = x0 + (x1 - x0) * 0.25, x0 + (x1 - x0) * 0.42
        glint = [roof_pt(glint_start, row_end - 0.04), roof_pt(glint_start + 0.35, row_end - 0.04), roof_pt(glint_end + 0.35, row_start + 0.04), roof_pt(glint_end, row_start + 0.04)]
        sink.face(raised(glint, up), mix(lit(colour, ROOF_N), "#ffffff", 0.22))
        middle = x0 + (x1 - x0) / 2
        sink.line(raised((roof_pt(middle, row_start + 0.03), roof_pt(middle, row_end - 0.03)), up), mix(lit(colour, ROOF_N), "#ffffff", 0.12), 1)

def solar(s, sil):
    colour = SIL if sil else PANEL
    rim = mix(SIL, "#ffffff", 0.3) if sil else "#e9edf2"
    xs = [(1.55, 3.65), (3.8, 5.9), (6.05, 8.15)]
    up = tuple(0.09 * v / math.sqrt(sum(w * w for w in ROOF_N)) for v in ROOF_N)
    for row_start, row_end in ((0.14, 0.47), (0.52, 0.86)):
        for x0, x1 in xs:
            solar_panel(s, sil, colour, rim, x0, x1, row_start, row_end, up)

def inverter(s, sil):
    x0, x1, y0, y1, z0, z1 = INVB
    cuboid(s, x0, x1, y0, y1, z0, z1, SIL if sil else INV, bevel=True)
    if not sil:
        s.face([(x0 + 0.18, y1, z1 - 0.45), (x0 + 0.62, y1, z1 - 0.45), (x0 + 0.62, y1, z1 - 0.18), (x0 + 0.18, y1, z1 - 0.18)], "#3d4650")
        s.face(ellipse_pts(x1 - 0.22, y1 + 0.01, z1 - 0.3, 0.06, "y", 8), "#44c06a")

def battery(s, sil):
    x0, x1, y0, y1, z0, z1 = BATB
    base = SIL if sil else BAT
    cuboid(s, x0, x1, y0, y1, z0, z1, base, bevel=True)
    cuboid(s, x0 + 0.08, x1 - 0.08, y0 + 0.08, y1 - 0.08, z1, z1 + 0.08, mix(base, "#ffffff", 0.3))
    if sil: return
    # five charge cells on the front face, lit by bat_pct
    for i in range(5):
        za, zb = 0.3 + i * 0.22, 0.3 + i * 0.22 + 0.15
        xa, xb = x0 + 0.2, x1 - 0.2
        s.face([(xa, y1, za), (xb, y1, za), (xb, y1, zb), (xa, y1, zb)], mix(lit(BAT, (0, 1, 0)), SHADE_TINT, 0.35))
        s.face([(xa, y1, za), (xb, y1, za), (xb, y1, zb), (xa, y1, zb)], "#f4fff9", calc(f"bat_pct < {i * 20 + 10}"))

def heatpump(s, sil, on_hidden=None):
    x0, x1, y0, y1, z0, z1 = HPB
    base = SIL if sil else HP
    # feet
    for fx in (x0 + 0.2, x1 - 0.35):
        cuboid(s, fx, fx + 0.15, y0 + 0.1, y1 - 0.1, 0.12, z0, mix(base, SHADE_TINT, 0.4))
    cuboid(s, x0, x1, y0, y1, z0, z1, base, bevel=True)
    cx, cz, r = x0 + (x1 - x0) * 0.42, (z0 + z1) / 2, 0.52
    s.face(ellipse_pts(cx, y1 + 0.01, cz, r + 0.06, "y"), mix(lit(base, (0, 1, 0)), SHADE_TINT, 0.18))
    s.face(ellipse_pts(cx, y1 + 0.01, cz, r, "y"), mix(lit(base, (0, 1, 0)), SHADE_TINT, 0.45))
    if not sil:
        # fan blades (spin look), hub, grille rings, and side vents
        for k in range(3):
            a = math.radians(30 + k * 120)
            pts = [(cx, y1 + 0.02, cz), (cx + math.cos(a) * r * 0.9, y1 + 0.02, cz + math.sin(a) * r * 0.9),
                   (cx + math.cos(a + 0.7) * r * 0.85, y1 + 0.02, cz + math.sin(a + 0.7) * r * 0.85)]
            s.face(pts, "#9aa7b2", on_hidden)
        s.face(ellipse_pts(cx, y1 + 0.03, cz, 0.12, "y", 8), "#e9edf0")
        for k in range(4):
            z = z0 + 0.3 + k * 0.22
            s.line([(x1, y0 + 0.15, z), (x1, y1 - 0.15, z)], mix(lit(base, (1, 0, 0)), SHADE_TINT, 0.25), 1)
        s.face([(x1 - 0.55, y1, z1 - 0.38), (x1 - 0.15, y1, z1 - 0.38), (x1 - 0.15, y1, z1 - 0.18), (x1 - 0.55, y1, z1 - 0.18)], "#3d4650")
        s.face(ellipse_pts(x1 - 0.25, y1 + 0.01, z0 + 0.3, 0.06, "y", 8), "#44c06a", on_hidden)

def tank(s, sil):
    cx, cy, r, h = TANKC
    base = SIL if sil else TANK
    cylinder(s, cx, cy, 0, h, r, base, bands=6)
    cylinder(s, cx, cy, h, h + 0.12, r * 0.75, mix(base, SHADE_TINT, 0.1), bands=3)
    if not sil:
        # a red band and a dial on the front
        a = math.radians(45)
        px, py = cx + math.cos(a) * (r + 0.01), cy + math.sin(a) * (r + 0.01)
        s.face([(px - 0.12, py + 0.12, 1.45), (px + 0.12, py - 0.12, 1.45), (px + 0.12, py - 0.12, 1.75), (px - 0.12, py + 0.12, 1.75)], "#3d4650")

def car(s, sil):
    x0, x1, y0, y1 = CARB
    base = SIL if sil else CAR
    glass = mix(SIL, "#ffffff", 0.35) if sil else "#cfe3f1"
    hid = EV_CAR
    # wheels: dark discs on the visible right side (+x), the far ones peek below the body
    for wy in (y0 + 0.95, y1 - 0.95):
        s.face(ellipse_pts(x1 - 0.05, wy, 0.4, 0.4, "x", 14), "#2f2b33", hid)
        s.face(ellipse_pts(x1 - 0.04, wy, 0.4, 0.2, "x", 10), mix(SIL, "#ffffff", 0.2) if sil else "#c9ccd3", hid)
    # body (lower box), rounded bumpers suggested by a lighter top
    cuboid(s, x0, x1, y0, y1, 0.32, 1.02, base, hid, bevel=True)
    for wy in (y0 + 0.95, y1 - 0.95):          # wheel arches cut into the side
        s.face(ellipse_pts(x1 + 0.005, wy, 0.38, 0.47, "x", 12, 180, 360), "#2f2b33", hid)
        s.face(ellipse_pts(x1 + 0.01, wy, 0.38, 0.38, "x", 12, 180, 360), "#3a3540", hid)
        s.face(ellipse_pts(x1 + 0.015, wy, 0.38, 0.17, "x", 10), mix(SIL, "#ffffff", 0.2) if sil else "#c9ccd3", hid)
    # cabin: roof, windscreen, side glass (trapezoid prism)
    cx0, cx1 = x0 + 0.2, x1 - 0.2
    yr0, yr1, yb0, yb1 = y0 + 1.15, y1 - 1.55, y0 + 0.55, y1 - 0.85
    zb, zt = 1.02, 1.62
    s.face([(cx1, yb0, zb), (cx1, yb1, zb), (cx1, yr1, zt), (cx1, yr0, zt)], lit(base, (1, 0, 0)), hid)
    s.face([(cx1, yb0 + 0.25, zb + 0.06), (cx1, yb1 - 0.3, zb + 0.06), (cx1, yr1 - 0.05, zt - 0.08), (cx1, yr0 + 0.1, zt - 0.08)], lit(glass, (1, 0, 0)), hid)
    nW = (0, zt - zb, yb1 - yr1)
    s.face([(cx0, yr1, zt), (cx1, yr1, zt), (cx1, yb1, zb), (cx0, yb1, zb)], lit(glass, nW), hid)
    s.face([(cx0, yr0, zt), (cx0, yr1, zt), (cx1, yr1, zt), (cx1, yr0, zt)], lit(base, (0, 0, 1)), hid)
    # headlights and grille on the nose (+y)
    for hx in (x0 + 0.25, x1 - 0.6):
        s.face([(hx, y1, 0.72), (hx + 0.35, y1, 0.72), (hx + 0.35, y1, 0.86), (hx, y1, 0.86)], "#fff6d6" if not sil else mix(SIL, "#ffffff", 0.4), hid)
    if not sil:
        s.face([(x0 + 0.75, y1, 0.48), (x1 - 0.75, y1, 0.48), (x1 - 0.75, y1, 0.6), (x0 + 0.75, y1, 0.6)], mix(lit(CAR, (0, 1, 0)), SHADE_TINT, 0.35), hid)
        # charge-port flap
        s.face([(x1 + 0.01, PORT[1] - 0.15, 0.72), (x1 + 0.01, PORT[1] + 0.15, 0.72), (x1 + 0.01, PORT[1] + 0.15, 0.92), (x1 + 0.01, PORT[1] - 0.15, 0.92)], "#2b3440", hid)

def wallbox(s, sil):
    x0, x1, y0, y1, z0, z1 = WBB
    cuboid(s, x0, x1, y0, y1, z0, z1, SIL if sil else WB, bevel=True)
    if not sil:
        s.face([(x0 + 0.15, y1, z1 - 0.35), (x1 - 0.15, y1, z1 - 0.35), (x1 - 0.15, y1, z1 - 0.2), (x0 + 0.15, y1, z1 - 0.2)], "#56b6ff",
               calc("ev_present * ev_plugged * ev_kw < 0.05"))
        s.face([(x0 + 0.15, y1, z1 - 0.35), (x1 - 0.15, y1, z1 - 0.35), (x1 - 0.15, y1, z1 - 0.2), (x0 + 0.15, y1, z1 - 0.2)], "#8a939c",
               calc("ev_present * ev_plugged * ev_kw >= 0.05"))

# ------------------------------------------------------------------ flow paths (3D)
INV_C = ((INVB[0] + INVB[1]) / 2, INVB[3], (INVB[4] + INVB[5]) / 2)
_px = 3.15
_ez = roof_pt(0, 1.0)[2]
PV_PATH = [roof_pt(_px, 0.84), roof_pt(_px, 1.0), (_px, HY1 + 0.36, _ez - 0.3), (_px, HY1 + 0.02, HZ - 0.62), (_px, HY1 + 0.02, INVB[5])]
HOME_PATH = [(INVB[1], HY1 + 0.02, 2.95), (5.05, HY1 + 0.02, 2.95), (5.05, HY1 + 0.02, 2.0)]
GRID_PATH = [(HX0 + 0.01, HY1 + 0.02, 3.95), (1.55, HY1 + 0.02, 3.95), (1.55, HY1 + 0.02, 2.95), (INVB[0], HY1 + 0.02, 2.95)]
BAT_PATH = [(_px, HY1 + 0.02, INVB[4]), (_px, HY1 + 0.02, BATB[5] + 0.18), (_px, BATB[2] + 0.3, BATB[5] + 0.05)]
EV_PATH = [(INVB[1], HY1 + 0.02, 2.45), (4.15, HY1 + 0.02, 2.45), (4.15, HY1 + 0.02, 0.02), (4.15, 7.5, 0.02), (13.45, 7.5, 0.02),
           (13.45, GY1 + 0.25, 0.02), (WBB[0] + 0.3, GY1 + 0.25, 0.02), (WBB[0] + 0.3, GY1 + 0.02, 0.02), (WBB[0] + 0.3, GY1 + 0.02, WBB[4])]
CHG_PATH = sag((WBB[0] + 0.3, WBB[3], WBB[4] + 0.1), (PORT[0] + 0.05, PORT[1], PORT[2]), 0.55, 10)

WALL_Y = (0, 1, 0); WALL_X = (1, 0, 0)

def energy_group():
    s = Sink(CLASSES, "en")
    solar(s, False)
    # conduits (the physical cables), then flows over them
    conduit(s, PV_PATH); conduit(s, HOME_PATH); conduit(s, GRID_PATH); conduit(s, BAT_PATH)
    flow(s, PV_PATH, "pv_kw", "pv", heads=(0.18, 0.84), walls={0: geo._mul(ROOF_N, 1 / geo._len(ROOF_N)), 3: WALL_Y})
    flow(s, HOME_PATH, "home_kw", "home", heads=(0.88,), walls={0: WALL_Y, 1: WALL_Y})
    for fk, gexpr, rev in (("imp", "grid_dir < 0.5", False), ("exp", "grid_dir + 1 > 0.5", True)):
        flow(s, GRID_PATH, "grid_kw", fk, heads=(0.22, 0.86), walls={0: WALL_Y, 1: WALL_Y, 2: WALL_Y}, gate=gexpr, reverse=rev)
    inverter(s, False)
    for gexpr, rev in (("bat_dir < 0.5", False), ("bat_dir + 1 > 0.5", True)):
        flow(s, BAT_PATH, "bat_kw", "bat", heads=(0.45,), walls={0: WALL_Y}, gate=gexpr, reverse=rev)
    # heat devices as silhouettes (in the gap, behind the ground cable)
    heatpump(s, True)
    tank(s, True)
    battery(s, False)
    conduit(s, EV_PATH)
    flow(s, EV_PATH, "ev_kw", "ev", heads=(0.22, 0.5, 0.8), walls={0: WALL_Y, 1: WALL_Y, 7: WALL_Y}, gate="ev_present * ev_plugged < 1")
    car(s, False)
    wallbox(s, False)
    conduit(s, CHG_PATH, 2.0, EV_PLUG)
    flow(s, CHG_PATH, "ev_kw", "ev", heads=(0.55,), gate="ev_present * ev_plugged < 1")
    return s

# heat pipes: HP back -> along the ground to the wall -> risers to each floor; HP -> tank
Z1_PATH = [(HPB[0], 3.75, 0.4), (HX1 + 0.02, 3.75, 0.4), (HX1 + 0.02, 3.75, 1.35), (HX1 + 0.02, 2.95, 1.35)]
Z2_PATH = [(HPB[0], 4.1, 0.75), (HX1 + 0.02, 4.1, 0.75), (HX1 + 0.02, 4.1, 3.55), (HX1 + 0.02, 2.95, 3.55)]
DHW_PATH = [(10.45, HPB[3], 0.45), (10.45, TANKC[1], 0.45), (TANKC[0] + TANKC[2] + 0.02, TANKC[1], 0.45)]

def heat_group():
    s = Sink(CLASSES, "ht")
    solar(s, True)
    # floors that are heating glow warm (wall bands + windows), others stay cool
    for zk, za, zb in (("z1_on", 0.0, FL), ("z2_on", FL, HZ)):
        hid = read(zk, eq=0)
        s.face([(HX0, HY1, za), (HX1, HY1, za), (HX1, HY1, zb), (HX0, HY1, zb)], mix(lit(WALL, (0, 1, 0)), WARM_WALL, 0.55), hid)
        s.face([(HX1, HY0, za), (HX1, HY1, za), (HX1, HY1, zb), (HX1, HY0, zb)], mix(lit(WALL, (1, 0, 0)), WARM_WALL, 0.35), hid)
        glass = WARM_GLASS
        if za == 0:
            for x0, x1 in WIN_Y_GND: window_y(s, x0, x1, 0.85, 1.9, glass, hid)
            for y0, y1 in WIN_X: window_x(s, y0, y1, 0.85, 1.9, glass, hid)
            x0, x1 = DOORX
            s.face([(x0 - 0.12, HY1, 0), (x1 + 0.12, HY1, 0), (x1 + 0.12, HY1, 2.17), (x0 - 0.12, HY1, 2.17)], lit(TRIM, (0, 1, 0)), hid)
            s.face([(x0, HY1, 0), (x1, HY1, 0), (x1, HY1, 2.05), (x0, HY1, 2.05)], lit(DOOR, (0, 1, 0)), hid)
            s.face([(x0, HY1, 0), (x0 + 0.16, HY1, 0.1), (x0 + 0.16, HY1, 2.05), (x0, HY1, 2.05)], lit(DOOR, (1, 0, 0)), hid)
        else:
            for x0, x1 in WIN_Y_UP: window_y(s, x0, x1, 3.05, 4.1, glass, hid)
            for y0, y1 in WIN_X: window_x(s, y0, y1, 3.05, 4.1, glass, hid)
            sh = OVH * geo.LIGHT[2] / geo.LIGHT[1]
            s.face([(HX0, HY1, HZ - sh), (HX1, HY1, HZ - sh), (HX1, HY1, HZ), (HX0, HY1, HZ)], shadow_of(mix(lit(WALL, (0, 1, 0)), WARM_WALL, 0.55), 0.28), hid)
    inverter(s, True)
    battery(s, True)
    conduit(s, Z1_PATH, 3); conduit(s, Z2_PATH, 3)
    gate1, gate2 = "(z1_on < 1) + (hp_on < 1)", "(z2_on < 1) + (hp_on < 1)"
    flow(s, Z1_PATH, "hp_kw", "heat", heads=(0.3, 0.9), walls={1: WALL_X, 2: WALL_X}, gate=gate1)
    flow(s, Z2_PATH, "hp_kw", "heat", heads=(0.3, 0.93), walls={1: WALL_X, 2: WALL_X}, gate=gate2)
    heatpump(s, False, read("hp_on", eq=0))
    tank(s, False)
    conduit(s, DHW_PATH, 3)
    flow(s, DHW_PATH, "hp_kw", "dhw", heads=(0.45,), gate="(dhw_on < 1) + (hp_on < 1)")
    car(s, True)
    wallbox(s, True)
    return s

def scenery_front():
    s = Sink(CLASSES, "fr")
    for t in TREES_FRONT: tree(s, *t)
    return s

# ------------------------------------------------------------------ widgets: readings, header
def scr(p):
    """World point -> stage percent (for callout anchors)."""
    return P(p)

def main():
    back = scenery_back()
    wsh = wall_shadows()
    en = energy_group()
    ht = heat_group()
    fr = scenery_front()
    def shp(sid, sink, hidden=None):
        """A shapes widget holds at most SHAPES_MAX children: chunk the painter-ordered list into consecutive
        shapes nodes (draw order is kept: later siblings paint on top)."""
        out = []
        for i in range(0, len(sink.items), _art.SHAPES_MAX):
            out.append({"type": "shapes", "id": "%s%d" % (sid, i // _art.SHAPES_MAX), "width": "100%", "height": "100%", "at": [50, 50],
                        "children": sink.items[i:i + _art.SHAPES_MAX]})
        return out
    e_labels, h_labels, header = readings.build(CLASSES, globals(), en, ht)
    energy = {"type": "box", "id": "energy", "width": "100%", "height": "100%", "at": [50, 50], "hidden": read("view", eq=1),
              "children": shp("e_geo", en) + e_labels}
    heat = {"type": "box", "id": "heat", "width": "100%", "height": "100%", "at": [50, 50], "hidden": read("view", eq=0),
            "children": shp("h_geo", ht) + h_labels}
    doc = {
        "lumilang": 1, "id": "diorama_house", "classes": CLASSES,
        "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill",
                 "style": {"background-color": SKY_TOP, "gradient-to": SKY_BOT, "gradient-direction": "to-bottom"},
                 "children": [
                     {"type": "box", "id": "stage", "width": "100%", "height": "100%", "at": [50, 50],
                      "when": {"wide": {"width": 720, "height": 480}},
                      "children": shp("back", back) + shp("wall_sh", wsh) + [energy, heat] + shp("front", fr)},
                 ] + header}}
    return doc


# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "1.1": "#dee7ef",
    "1.2": "#dee7ef",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, main, GROUND))

