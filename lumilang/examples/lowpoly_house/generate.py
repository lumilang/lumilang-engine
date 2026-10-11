#!/usr/bin/env python3
# ruff: noqa: F405 - names from the painter's kit (_engine.py)
"""Generate lowpoly_house.lumi.json - DOC."""
import json
import math
import random
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402
from _engine import *  # noqa: E402, F403 - the painter's kit, star-imported as the painter wrote it

rnd = random.Random(11)

# ------------------------------------------------------------------ camera, light
# The picture is the mirror image of the world (camera.mirror): the camera stands front-left
# in the model, so on screen it stands front-right, the garage is left of the house and the
# sun (from the model's +x side) comes from the screen's upper left, shadows falling right.
CAM = Camera(eye=(-5.8, 6.3, -16.0), target=(6.2, 2.6, 2.2), scale=1, cx=0, cy=0, mirror=True)
def _fit(points, box):
    """scale + offset so that the key points fill the box (x0, y0, x1, y1) in px."""
    pr = [CAM.proj(p) for p in points]
    xs = [p[0] for p in pr]; ys = [p[1] for p in pr]
    k = min((box[2] - box[0]) / (max(xs) - min(xs)), (box[3] - box[1]) / (max(ys) - min(ys)))
    CAM.scale = k
    CAM.cx = box[0] - k * min(xs) + ((box[2] - box[0]) - k * (max(xs) - min(xs))) / 2
    CAM.cy = box[1] - k * min(ys) + ((box[3] - box[1]) - k * (max(ys) - min(ys))) / 2
_fit([(12.4, 0.0, -5.7), (17.0, 7.6, 3.0), (1.75, 8.6, 3.95), (-1.2, 0.0, 0.3), (-1.4, 0.0, 3.7), (8.0, 0, -0.3), (4.0, 7.95, 3.0)],
     (24, 72, 418, 282))
_fh = norm((CAM.f[0], 0, CAM.f[2]))
SUN = norm(add(add(mul(CAM.r, 0.70), (0, 0.78, 0)), mul(_fh, -0.22)))
SH = Shader(SUN)

# ------------------------------------------------------------------ materials
# name: (base colour, view) ; view None = scenery, 0 = energy device, 1 = heat device
MAT = {
    "wall": ("#efe4cf", None), "wall_g": ("#e2d6c4", None), "trim": ("#ffffff", None),
    "roof": ("#5a5f73", None), "roof_e": ("#40445a", None),
    "glass": ("#7fa7c9", None), "reveal": ("#c9bba3", None), "sill": ("#f6f1e8", None),
    "door": ("#8a5a3c", None), "gdoor": ("#cfd3d8", None), "gdoor_l": ("#b4b9c0", None),
    "garage": ("#ddd3c2", None), "groof": ("#6b6f7d", None),
    "lawn_a": ("#7cb342", None), "lawn_b": ("#86bb4a", None), "lawn_c": ("#72a83c", None),
    "drive": ("#c4bdb2", None), "path": ("#d6c9b0", None), "kerb": ("#a69f95", None),
    "trunk": ("#7a5638", None), "leaf_a": ("#3f8f4a", None), "leaf_b": ("#4f9e3f", None), "leaf_c": ("#2f7d55", None),
    "pole": ("#8a6a4c", None), "chimney": ("#b5694b", None),
    # energy devices
    "pv": ("#1f3f8f", 0), "pv_frame": ("#cfd6e2", 0), "inv": ("#f2f4f7", 0), "inv_d": ("#2c3e50", 0),
    "bat": ("#4c6b7d", 0), "bat_d": ("#22313b", 0), "wbox": ("#2d3436", 0),
    "car": ("#d64541", 0), "car_g": ("#2a3b55", 0), "tyre": ("#262626", None), "rim": ("#b0b6bf", None),
    "light_f": ("#fff4c2", 0), "light_r": ("#ff6b5a", 0),
    # heat devices
    "hp": ("#f1f2f4", 1), "hp_d": ("#3a4552", 1), "tank": ("#e9eef2", 1), "tank_b": ("#b0bec5", 1),
}
QUIET = "#a9b0b8"                      # devices of the other view: one quiet grey, still shaded
CLASSES = {}

def cls_for(mat, level):
    base, view = MAT[mat]
    name = f"{mat}_{int(round(level * 100))}"
    if name not in CLASSES:
        CLASSES[name] = {"fill_color": SH.colour(base, level)}
    if view is None:
        return name
    q = f"q_{int(round(level * 100))}"
    if q not in CLASSES:
        CLASSES[q] = {"fill_color": SH.colour(QUIET, level)}
    return {"$": "view", "eq": view, "then": name, "else": q}

def flat_cls(name, hexcol, view=None, quiet=None):
    if name not in CLASSES: CLASSES[name] = {"fill_color": hexcol}
    if view is None: return name
    qn = f"{name}_q"
    if qn not in CLASSES: CLASSES[qn] = {"fill_color": quiet or QUIET}
    return {"$": "view", "eq": view, "then": name, "else": qn}

def P2(p):  # screen px -> percent pair
    return [X(p[0]), Y(p[1])]

RECT = [(0, 0), (W, 0), (W, H), (0, H)]
def poly2(pts, cls, hidden=None):
    if any(not (0 <= p[0] <= W and 0 <= p[1] <= H) for p in pts):
        pts = clip(pts, RECT)
        if len(pts) < 3: return None
    pts = [(min(W, max(0, p[0])), min(H, max(0, p[1]))) for p in pts]
    n = {"type": "polygon", "points": [P2(p) for p in pts], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def line2(pts, cls, hidden=None):
    pts = [(min(W, max(0, p[0])), min(H, max(0, p[1]))) for p in pts]
    n = {"type": "line", "points": [P2(p) for p in pts], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

# ------------------------------------------------------------------ draw list
LAYERS = []          # list of (hidden, node)

def emit_faces(faces, hidden=None, level_bias=0.0):
    vis = []
    for f in faces:
        c = centroid(f.pts)
        if f.cull and dot(f.n, sub(CAM.eye, c)) <= 1e-6: continue
        vis.append((CAM.depth(c), f))
    vis.sort(key=lambda t: -t[0])
    for _, f in vis:
        if f.flat is not None:
            cls = f.flat
        else:
            lv = SH.level(f.n) + level_bias
            cls = cls_for(f.mat, lv)
        LAYERS.append((hidden, poly2([CAM.proj(p) for p in f.pts], cls)))

def emit(faces, hidden=None):
    """faces of one convex solid; normals made outward first."""
    Obj("o", faces).outward()
    emit_faces(faces, hidden)

def emit_sheet(faces, hidden=None):
    emit_faces(faces, hidden)

def emit_line3(pts3, cls, hidden=None):
    LAYERS.append((hidden, line2([CAM.proj(p) for p in pts3], cls)))

# ------------------------------------------------------------------ shadows
def shadow_level():
    return round(round((SH.amb * 0.8) / SH.step) * SH.step, 2)

RECEIVERS = []       # (layer tag, y, [(x,z) convex], mat)

def shadow_on_y(caster_faces, y, poly_xz):
    """The caster's shadow on the plane at height y, clipped to a convex (x, z) polygon; [] for none."""
    sp = shadow_poly(caster_faces, SUN, y)
    return clip(sp, poly_xz) if len(sp) >= 3 else []

def cast(caster_faces, receivers, hidden=None):
    lv = shadow_level()
    for y, poly_xz, mat in receivers:
        c = shadow_on_y(caster_faces, y, poly_xz)
        if len(c) < 3: continue
        pts = [CAM.proj((x, y + 0.002, z)) for x, z in c]
        # drop slivers
        a = abs(sum(pts[i][0] * pts[(i + 1) % len(pts)][1] - pts[(i + 1) % len(pts)][0] * pts[i][1] for i in range(len(pts)))) / 2
        if a < 1.0: continue
        if len(pts) > 16: pts = pts[:16]
        LAYERS.append((hidden, poly2(pts, cls_for(mat, lv))))

# ================================================================== SCENE
# ---- far hills: three angular ridges, hazier with distance (aerial perspective)
SKY_LOW = "#f4e4c8"
HAZE = "#cdd7e6"
_T = (6.8, 2.5)
def G(u, d, y=0.0):
    """ground frame aligned with the camera: u to the model's right-of-camera, d away from it."""
    return (_T[0] + CAM.r[0] * u + _fh[0] * d, y, _T[1] + CAM.r[2] * u + _fh[2] * d)

def ridge(z0, z1, hmin, hmax, step, cols, haze, seed):
    r = random.Random(seed)
    us = [u for u in range(-120, 121, step)]
    top = [G(u + r.uniform(-1.5, 1.5), z1 + r.uniform(-2, 2), r.uniform(hmin, hmax)) for u in us]
    mid = [G(u + step / 2 + r.uniform(-1, 1), (z0 + z1) / 2 + r.uniform(-2, 2), r.uniform(hmin * 0.3, hmin * 0.8)) for u in us]
    bot = [G(u, z0) for u in us]
    faces = []
    for i in range(len(us) - 1):
        for tri in ([bot[i], bot[i + 1], mid[i]], [mid[i], bot[i + 1], mid[i + 1]],
                    [mid[i], mid[i + 1], top[i]], [top[i], mid[i + 1], top[i + 1]]):
            f = Face(tri, r.choice(cols))
            if dot(f.n, _fh) > 0: f.n = mul(f.n, -1)          # face the viewer
            faces.append(f)
    # haze: blend materials toward the horizon colour
    for f in faces:
        base, _ = MAT[f.mat]
        lv = SH.level(f.n)
        col = mix(hx(SH.colour(base, lv)), hx(HAZE), haze)
        name = f"hz{seed}_{tohex(col)[1:]}"
        f.flat = flat_cls(name, tohex(col))
        f.cull = False
    return faces

MAT.update({"hill_a": ("#6aa84f", None), "hill_b": ("#5b9a55", None), "hill_c": ("#7fb35a", None),
            "mtn_a": ("#6f7fb0", None), "mtn_b": ("#5f6f9f", None), "mtn_c": ("#8494c0", None)})

# ---- sky: the sun as a angular disc + a few low-poly clouds (screen space, behind everything)
def sun2d(cx, cy, r):
    out = []
    n = 10
    ring = [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
    inner = [(cx + r * 0.55 * math.cos(2 * math.pi * (i + 0.5) / n), cy + r * 0.55 * math.sin(2 * math.pi * (i + 0.5) / n)) for i in range(n)]
    shades = ["#fff6d8", "#ffe9a8", "#ffd978", "#ffcd5a", "#ffc24a"]
    for i in range(n):
        a, b, m = ring[i], ring[(i + 1) % n], inner[i]
        ang = math.atan2(m[1] - cy, m[0] - cx)
        k = int(2 + 2 * math.cos(ang - math.radians(-135)))      # bright toward upper-left
        out.append(poly2([a, b, m], flat_cls(f"sun{k}", shades[4 - k] if k <= 4 else shades[0])))
        out.append(poly2([m, b, inner[(i + 1) % n]] if True else [], flat_cls(f"sun{max(0, k - 1)}", shades[max(0, 4 - k + 1) if k > 0 else 4])))
    out.append(poly2(inner, flat_cls("sun_c", "#fff8e6")))
    return out

def cloud2d(cx, cy, s, seed):
    """three angular domes on a flat base; faces lit from the upper left."""
    out = []
    shade = lambda ang: "#ffffff" if math.cos(ang - math.radians(-135)) > 0.35 else ("#eef0f7" if math.cos(ang - math.radians(-135)) > -0.3 else "#d6dbe8")
    for (dx, dy, rr) in ((-1.05, 0.15, 0.75), (0.0, -0.15, 1.05), (1.05, 0.2, 0.7)):
        x0, y0, R = cx + dx * s, cy + dy * s + 0.6 * s, rr * s
        n = 5
        outer = [(x0 + R * math.cos(math.pi + math.pi * i / n), y0 + R * 0.9 * math.sin(math.pi + math.pi * i / n)) for i in range(n + 1)]
        inner = [(x0 + R * 0.5 * math.cos(math.pi + math.pi * (i + 0.5) / n), y0 + R * 0.45 * math.sin(math.pi + math.pi * (i + 0.5) / n)) for i in range(n)]
        for i in range(n):
            ang = math.pi + math.pi * (i + 0.5) / n
            c1 = shade(ang); c2 = shade(ang + 0.5)
            out.append(poly2([outer[i], outer[i + 1], inner[i]], flat_cls("cl_" + c1[1:], c1)))
            if i < n - 1:
                out.append(poly2([inner[i], outer[i + 1], inner[i + 1]], flat_cls("cl_" + c2[1:], c2)))
        out.append(poly2([outer[0]] + inner + [outer[-1]], flat_cls("cl_e4e8f1", "#e4e8f1")))
    return out

# sun and clouds live in their own group that keeps its aspect on the wide board (stays round)
SKYOBJ = [(None, n) for n in sun2d(34, 82, 15) + cloud2d(150, 80, 10, 1) + cloud2d(452, 96, 8, 2)]

emit_sheet(ridge(95, 130, 9, 19, 13, ["mtn_a", "mtn_b", "mtn_c"], 0.55, 1))
emit_sheet(ridge(55, 80, 3, 7, 9, ["hill_a", "hill_b", "hill_c"], 0.30, 2))
emit_sheet(ridge(35, 52, 1.5, 4, 7, ["hill_a", "hill_b", "hill_c", "lawn_a"], 0.10, 3))

# ---- ground: flat lawn in jittered triangles
gu = list(range(-42, 43, 7)); gd = list(range(-17, 42, 6))
def _g2(u, d):
    p = G(u, d); return (p[0], p[2])
def lawn_grid(us, ds, r):
    """((x, z) triangle, lawn material) over the ground grid us x ds, materials drawn from r."""
    out = []
    for i in range(len(us) - 1):
        for j in range(len(ds) - 1):
            a, b, c, d = _g2(us[i], ds[j]), _g2(us[i + 1], ds[j]), _g2(us[i + 1], ds[j + 1]), _g2(us[i], ds[j + 1])
            for tri in ([a, b, c], [a, c, d]) if (i + j) % 2 else ([a, b, d], [b, c, d]):
                out.append((tri, r.choice(["lawn_a", "lawn_b", "lawn_c"])))
    return out
lawn_tris = lawn_grid(gu, gd, rnd)
lawn_faces = [Face([(x, 0, z) for x, z in t], m, (0, 1, 0), cull=False) for t, m in lawn_tris]
emit_sheet(lawn_faces)
GROUND_RX = [(0.0, t, m) for t, m in lawn_tris]

# drive (in front of the garage) and the path to the door
DRIVE = [(9.2, 0.0), (13.6, 0.0), (14.2, -14), (8.2, -14)]
PATH = [(2.85, 0.0), (4.15, 0.0), (4.6, -14), (2.4, -14)]
emit_sheet([Face([(x, 0.01, z) for x, z in DRIVE], "drive", (0, 1, 0), cull=False),
            Face([(x, 0.01, z) for x, z in PATH], "path", (0, 1, 0), cull=False)])
PAVE_RX = [(0.01, DRIVE, "drive"), (0.01, PATH, "path")]

# ------------------------------------------------------------------ solids (for shadows first)
HX0, HX1, HZ0, HZ1, HWALL = 0.0, 8.0, 0.0, 6.0, 5.4
house_body = box(HX0, HX1, 0, HWALL, HZ0, HZ1, "wall", {"left": "wall"})
gable_l = [Face([(HX0, HWALL, HZ0), (HX0, HWALL, HZ1), (HX0, 7.75, 3.0)], "wall", (-1, 0, 0))]

def slab(quad, thick, mat, edge=None):
    """A thick sheet: top quad, its copy pushed down along -normal, and the four edges."""
    n = norm(cross(sub(quad[1], quad[0]), sub(quad[3], quad[0])))
    if n[1] < 0: n = mul(n, -1)
    bot = [sub(p, mul(n, thick)) for p in quad]
    fs = [Face(quad, mat, n), Face(bot[::-1], edge or mat, mul(n, -1))]
    for i in range(4):
        a, b = i, (i + 1) % 4
        fs.append(Face([quad[a], bot[a], bot[b], quad[b]], edge or mat))
    return fs

RY, RZ, EY, EZ0, EZ1, OX = 7.95, 3.0, 5.25, -0.65, 6.65, 0.45
roof_front = slab([(HX0 - OX, EY, EZ0), (HX1 + OX, EY, EZ0), (HX1 + OX, RY, RZ), (HX0 - OX, RY, RZ)], 0.22, "roof", "roof_e")
roof_back = slab([(HX0 - OX, RY, RZ), (HX1 + OX, RY, RZ), (HX1 + OX, EY, EZ1), (HX0 - OX, EY, EZ1)], 0.22, "roof", "roof_e")
chimney = box(1.4, 2.1, 6.0, 8.6, 3.6, 4.3, "chimney")

GX0_, GX1_, GZ0_, GZ1_, GH = 8.6, 13.9, 0.2, 6.0, 3.0
garage_body = box(GX0_, GX1_, 0, GH, GZ0_, GZ1_, "garage")
garage_roof = box(GX0_ - 0.15, GX1_ + 0.2, GH, GH + 0.3, GZ0_ - 0.3, GZ1_ + 0.1, "groof")

BAT = (6.55, 7.55, 0.0, 1.5, -0.6, -0.02)
battery = box(BAT[0], BAT[1], BAT[2], BAT[3], BAT[4], BAT[5], "bat", {"top": "bat", "front": "bat"})
INV = (4.95, 6.25, 1.6, 2.7, -0.3, -0.01)
inverter = box(*INV, "inv")

HP = (-1.15, -0.12, 0.0, 1.35, 0.3, 2.3)
heatpump = box(*HP, "hp")
TANK_C, TANK_R, TANK_H = (-0.78, 3.65), 0.62, 2.3
tank = prism(ngon(TANK_C[0], TANK_C[1], TANK_R, 8, math.pi / 8), 0.0, TANK_H, "tank")
tank_cap = cone(TANK_C[0], TANK_C[1], TANK_H, TANK_H + 0.3, TANK_R, 8, "tank_b", math.pi / 8, bottom=False)

POLE_C = (15.8, -0.8)
pole = prism(ngon(POLE_C[0], POLE_C[1], 0.16, 6), 0, 7.6, "pole")
pole_arm = box(POLE_C[0] - 1.1, POLE_C[0] + 1.1, 6.9, 7.1, POLE_C[1] - 0.08, POLE_C[1] + 0.08, "pole")

# car (nose toward the viewer)
CX0, CX1, CZ0, CZ1 = 10.3, 12.25, -5.6, -1.1
def chamfer(x0, x1, z0, z1, c):
    return [(x0 + c, z0), (x1 - c, z0), (x1, z0 + c), (x1, z1 - c), (x1 - c, z1), (x0 + c, z1), (x0, z1 - c), (x0, z0 + c)]
car_body = prism(chamfer(CX0, CX1, CZ0, CZ1, 0.35), 0.32, 1.0, "car")
def hexa(b, t, mats):
    """b, t: 4 xz-y corners (bottom ring, top ring) in order; mats: top, sides..."""
    fs = [Face(t, mats[0]), Face(b[::-1], mats[0])]
    for i in range(4):
        a, c = i, (i + 1) % 4
        fs.append(Face([b[a], b[c], t[c], t[a]], mats[1 + i]))
    return fs
cab_b = [(CX0 + 0.12, 1.0, CZ0 + 1.25), (CX1 - 0.12, 1.0, CZ0 + 1.25), (CX1 - 0.12, 1.0, CZ1 - 0.5), (CX0 + 0.12, 1.0, CZ1 - 0.5)]
cab_t = [(CX0 + 0.3, 1.62, CZ0 + 2.1), (CX1 - 0.3, 1.62, CZ0 + 2.1), (CX1 - 0.3, 1.62, CZ1 - 0.95), (CX0 + 0.3, 1.62, CZ1 - 0.95)]
car_cab = hexa(cab_b, cab_t, ["car", "car_g", "car_g", "car_g", "car_g"])
wheels = []
for wz in (CZ0 + 0.9, CZ1 - 0.9):
    wheels.append(cylinder_x(CX0 - 0.02, 0.36, wz, 0.36, CX0 - 0.06, CX0 + 0.22, 8, "tyre", "tyre"))
    wheels.append(cylinder_x(CX1 + 0.02, 0.36, wz, 0.36, CX1 - 0.22, CX1 + 0.06, 8, "tyre", "tyre"))

# trees: stacked low-poly cones on a trunk
def tree(x, z, s, seed):
    r = random.Random(seed)
    fs_trunk = prism(ngon(x, z, 0.16 * s, 5), 0, 1.2 * s, "trunk")
    mat = r.choice(["leaf_a", "leaf_b", "leaf_c"])
    rot = r.uniform(0, 1)
    c1 = cone(x, z, 0.9 * s, 3.0 * s, 1.15 * s, 6, mat, rot)
    c2 = cone(x, z, 2.1 * s, 4.1 * s, 0.85 * s, 6, mat, rot + 0.4)
    return fs_trunk, c1, c2

def round_tree(x, z, s, seed):
    r = random.Random(seed)
    fs_trunk = prism(ngon(x, z, 0.16 * s, 5), 0, 1.4 * s, "trunk")
    crown = sphere((x, 2.4 * s, z), 1.25 * s, r.choice(["leaf_a", "leaf_b"]), rings=3, segs=7, rot=r.uniform(0, 1))
    return fs_trunk, crown

BACK_TREES = [tree(-6.5, 9.0, 1.3, 1), tree(4.0, 11.0, 1.5, 2), round_tree(11.0, 10.5, 1.2, 3),
              tree(21.0, 8.0, 1.4, 4), round_tree(-12.0, 6.0, 1.3, 5), tree(26.0, 12, 1.6, 6)]
FRONT_TREES = [round_tree(-7.0, -2.0, 1.15, 7), tree(20.5, -3.5, 1.2, 8)]
MAT["bush"] = ("#4f9a3c", None); MAT["bush_b"] = ("#5aa847", None)
BUSHES = [sphere((1.1, 0.42, -0.75), 0.55, "bush", rings=2, segs=6, rot=0.3),
          sphere((2.05, 0.36, -0.7), 0.45, "bush_b", rings=2, segs=5, rot=1.1),
          sphere((5.0, 0.32, -0.62), 0.4, "bush_b", rings=2, segs=5, rot=0.7)]

# ------------------------------------------------------------------ shadows on ground, pavement, garage roof
def all_casters():
    out = [house_body + roof_front + roof_back + chimney, garage_body + garage_roof, battery, heatpump,
           tank + tank_cap, pole, pole_arm]
    for t in BACK_TREES + FRONT_TREES:
        out += [t[0], [f for part in t[1:] for f in part]]
    out += BUSHES
    return out

def ground_shadows(receivers):
    for c in all_casters():
        cast(c, receivers)
    cast(car_body + car_cab, receivers, {"$": "ev_present", "eq": 0})

# lawn shadows are drawn after the lawn, pavement shadows after the pavement
# (the pavement was emitted after the lawn already, so re-emit order: lawn, lawn shadow, pave, pave shadow)
# -> move the pavement emit after lawn shadows:
_pave = LAYERS[-2:]; del LAYERS[-2:]
ground_shadows(GROUND_RX)
LAYERS.extend(_pave)
ground_shadows(PAVE_RX)

# ------------------------------------------------------------------ back to front
for t in BACK_TREES:
    for part in t: emit(part)

emit(pole); emit(pole_arm)
emit(roof_back)
emit(chimney)
def shadow_on_z(caster_faces, z0, recv):
    """The caster's shadow on a wall facing -z at z = z0, clipped to a convex (x, y) polygon; [] for none."""
    pts = []
    for f in caster_faces:
        for p in f.pts:
            if p[2] > z0: p = (p[0], p[1], z0)
            t = (p[2] - z0) / SUN[2]
            pts.append((p[0] - SUN[0] * t, p[1] - SUN[1] * t))
    h = hull(pts)
    return clip(h, recv) if len(h) >= 3 else []

def cast_z(casters, z0, recv, mat, n=(0, 0, -1), hidden=None):
    """shadows on a wall facing -z at z = z0; recv is a convex (x, y) polygon."""
    lv = SH.level_shadow(n)
    for c in casters:
        cpoly = shadow_on_z(c, z0, recv)
        if len(cpoly) < 3: continue
        sp = [CAM.proj((x, y, z0 - 0.004)) for x, y in cpoly]
        ar = abs(sum(sp[i][0] * sp[(i + 1) % len(sp)][1] - sp[(i + 1) % len(sp)][0] * sp[i][1] for i in range(len(sp)))) / 2
        if ar < 1.0: continue
        LAYERS.append((hidden, poly2(sp[:16], cls_for(mat, lv))))

def rect_xy(x0, x1, y0, y1): return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]

WB = (8.85, 9.45, 0.95, 1.75, GZ0_ - 0.2, GZ0_)
wallbox = box(*WB, "wbox")
emit(garage_body)
cast_z([garage_roof, wallbox], GZ0_, rect_xy(GX0_, GX1_, 0, GH), "garage")
emit(garage_roof)
# house shadow on the garage roof
cast(house_body + roof_front + roof_back + chimney, [(GH + 0.3, [(GX0_ - 0.15, GZ0_ - 0.3), (GX1_ + 0.2, GZ0_ - 0.3), (GX1_ + 0.2, GZ1_ + 0.1), (GX0_ - 0.15, GZ1_ + 0.1)], "groof")])
emit(house_body)
emit_faces(gable_l)

# --- facade details: recessed windows (glass behind the wall plane, sill + reveal in front)
def window_front(x0, x1, y0, y1, depth=0.16, mat="glass"):
    fs = [Face([(x0, y0, depth), (x1, y0, depth), (x1, y1, depth), (x0, y1, depth)], mat, (0, 0, -1), cull=False)]
    fs.append(Face([(x0, y0, 0), (x1, y0, 0), (x1, y0, depth), (x0, y0, depth)], "reveal", (0, 1, 0), cull=False))
    fs.append(Face([(x1, y0, 0), (x1, y0, depth), (x1, y1, depth), (x1, y1, 0)], "reveal", (-1, 0, 0), cull=False))
    fs.append(Face([(x0, y1, 0), (x0, y1, depth), (x1, y1, depth), (x1, y1, 0)], "reveal", (0, -1, 0), cull=False))
    return fs
def sill(x0, x1, y):
    return box(x0 - 0.12, x1 + 0.12, y - 0.12, y, -0.18, 0.0, "sill")
def window_left(z0, z1, y0, y1, depth=0.16):
    x = HX0
    fs = [Face([(x + depth, y0, z0), (x + depth, y0, z1), (x + depth, y1, z1), (x + depth, y1, z0)], "glass", (-1, 0, 0), cull=False)]
    fs.append(Face([(x, y0, z0), (x, y0, z1), (x + depth, y0, z1), (x + depth, y0, z0)], "reveal", (0, 1, 0), cull=False))
    fs.append(Face([(x, y0, z1), (x + depth, y0, z1), (x + depth, y1, z1), (x, y1, z1)], "reveal", (0, 0, -1), cull=False))
    fs.append(Face([(x, y1, z0), (x + depth, y1, z0), (x + depth, y1, z1), (x, y1, z1)], "reveal", (0, -1, 0), cull=False))
    return fs

WIN_G = [(0.6, 2.3, 0.95, 2.45)]
WIN_U = [(0.6, 2.3, 3.35, 4.6), (2.9, 4.4, 3.35, 4.6), (6.2, 7.5, 3.35, 4.6)]
DOOR = (2.9, 4.1, 0.0, 2.3)
WIN_L = [(1.6, 3.4, 3.35, 4.6), (4.4, 5.4, 1.0, 2.4)]
SILLS = [sill(w[0], w[1], w[2]) for w in WIN_G + WIN_U]
CANOPY = box(DOOR[0] - 0.25, DOOR[1] + 0.25, 2.3, 2.42, -0.5, 0.0, "trim")
BAND = box(HX0 - 0.06, HX1 + 0.06, 2.95, 3.08, HZ0 - 0.08, HZ0, "trim")
FACADE_CASTERS = [roof_front, BAND, CANOPY, inverter, battery] + SILLS
cast_z(FACADE_CASTERS, HZ0, rect_xy(HX0, HX1, 0, HWALL), "wall")
for w in WIN_L:
    emit_sheet(window_left(*w))
    emit(box(-0.18, 0.0, w[2] - 0.12, w[2], w[0] - 0.12, w[1] + 0.12, "sill"))
for w in WIN_G + WIN_U:
    emit_sheet(window_front(*w))
emit_sheet(window_front(*DOOR, mat="door"))
for x0, x1, y0, y1 in WIN_G + WIN_U:     # sky reflection: a lighter face in the upper corner
    sheen = [(x1, y1, 0.159), (x1 - 0.55 * (x1 - x0), y1, 0.159), (x1, y0 + 0.3 * (y1 - y0), 0.159)]
    LAYERS.append((None, poly2([CAM.proj(p) for p in sheen], cls_for("glass", SH.level((0, 0, -1)) + 0.2))))
for z0, z1, y0, y1 in WIN_L:
    sheen = [(0.159, y1, z0), (0.159, y1, z0 + 0.55 * (z1 - z0)), (0.159, y0 + 0.3 * (y1 - y0), z0)]
    LAYERS.append((None, poly2([CAM.proj(p) for p in sheen], cls_for("glass", SH.level((-1, 0, 0)) + 0.2))))
for w in WIN_G + WIN_U:
    cast_z(FACADE_CASTERS, HZ0, rect_xy(*w), "glass")
cast_z(FACADE_CASTERS, HZ0, rect_xy(*DOOR), "door")
for sl in SILLS: emit(sl)
emit(CANOPY)
# floor band between storeys (a shallow string course)
emit(BAND)
emit(box(HX0 - 0.08, HX0, 2.95, 3.08, HZ0, HZ1, "trim"))

# garage door: recessed with panel joints
GD = (9.75, 13.45, 0.0, 2.45)
emit_sheet([Face([(GD[0], GD[2], 0.32), (GD[1], GD[2], 0.32), (GD[1], GD[3], 0.32), (GD[0], GD[3], 0.32)], "gdoor", (0, 0, -1), cull=False),
            Face([(GD[1], GD[2], 0.2), (GD[1], GD[2], 0.32), (GD[1], GD[3], 0.32), (GD[1], GD[3], 0.2)], "reveal", (-1, 0, 0), cull=False),
            Face([(GD[0], GD[3], 0.2), (GD[0], GD[3], 0.32), (GD[1], GD[3], 0.32), (GD[1], GD[3], 0.2)], "reveal", (0, -1, 0), cull=False)])
CLASSES["l_gd"] = {"stroke_color": SH.colour("#9aa0a8", SH.level((0, 0, -1))), "stroke_width": 1}
for k in range(1, 4):
    yy = GD[2] + (GD[3] - GD[2]) * k / 4
    emit_line3([(GD[0], yy, 0.31), (GD[1], yy, 0.31)], "l_gd")

emit(roof_front)

# solar array on the front slope: 2 x 4 panels, raised, each split into two sheen triangles
def on_roof(u, v, lift=0.0):
    """u along the eave (x), v up the slope 0..1."""
    a = (HX0 - OX, EY, EZ0); b = (HX0 - OX, RY, RZ)
    p = add((u, 0, 0), add(a, mul(sub(b, a), v)))
    n = norm(cross((1, 0, 0), sub(b, a)))
    return add(p, mul(n, lift)), n
pv_faces = []
pv_lines = []
for row in range(2):
    for col in range(4):
        u0, u1 = 0.9 + col * 1.75 + 2.2 * (col >= 2) * 0, 0.9 + col * 1.75 + 1.6
        u0 += 0.35 * (col >= 2); u1 += 0.35 * (col >= 2)
        v0, v1 = 0.12 + row * 0.40, 0.12 + row * 0.40 + 0.36
        (p00, n), (p10, _), (p11, _), (p01, _) = on_roof(u0, v0, 0.14), on_roof(u1, v0, 0.14), on_roof(u1, v1, 0.14), on_roof(u0, v1, 0.14)
        pv_faces.append(Face([p00, p10, p11], "pv", n))
        f2 = Face([p00, p11, p01], "pv", n); pv_faces.append(f2)
        f2.sheen = True
        # frame edge facing down-slope (thickness)
        q00, _ = on_roof(u0, v0, 0.0); q10, _ = on_roof(u1, v0, 0.0)
        pv_faces.append(Face([q00, q10, p10, p00], "pv_frame", norm(sub(mul(n, 0.2), sub(on_roof(0, 1)[0], on_roof(0, 0)[0])))))
        q01, _ = on_roof(u0, v1, 0.0)
        pv_faces.append(Face([q00, p00, p01, q01], "pv_frame", (-1, 0, 0)))
        # cell lines
        for k in (1, 2):
            pa, _ = on_roof(u0 + (u1 - u0) * k / 3, v0, 0.145); pb, _ = on_roof(u0 + (u1 - u0) * k / 3, v1, 0.145)
            pv_lines.append((pa, pb))
        pa, _ = on_roof(u0, (v0 + v1) / 2, 0.145); pb, _ = on_roof(u1, (v0 + v1) / 2, 0.145)
        pv_lines.append((pa, pb))
for f in pv_faces:
    if f.mat == "pv" and getattr(f, "sheen", False):
        c = centroid(f.pts)
        if dot(f.n, sub(CAM.eye, c)) <= 0: continue
        LAYERS.append((None, poly2([CAM.proj(p) for p in f.pts], cls_for("pv", SH.level(f.n) + 0.12))))
    else:
        emit_faces([f])
CLASSES["l_cell"] = {"stroke_color": "#5d7fc4", "stroke_width": 1}
CLASSES["l_cell_q"] = {"stroke_color": "#c4cad1", "stroke_width": 1}
for a, b in pv_lines:
    emit_line3([a, b], {"$": "view", "eq": 0, "then": "l_cell", "else": "l_cell_q"})

# devices on the facade
emit(inverter)
emit_sheet([Face([(INV[0] + 0.2, 2.1, INV[4] - 0.005), (INV[1] - 0.2, 2.1, INV[4] - 0.005), (INV[1] - 0.2, 2.5, INV[4] - 0.005), (INV[0] + 0.2, 2.5, INV[4] - 0.005)], "inv_d", (0, 0, -1))])
emit(battery)
# battery level: five cells on the front face, lit from the bottom up
for i in range(5):
    y0 = 0.25 + i * 0.22; y1 = y0 + 0.16
    cell = [(6.8, y0, BAT[4] - 0.006), (7.3, y0, BAT[4] - 0.006), (7.3, y1, BAT[4] - 0.006), (6.8, y1, BAT[4] - 0.006)]
    pts = [CAM.proj(p) for p in cell]
    LAYERS.append((None, poly2(pts, flat_cls("cell_off", "#1c2830"))))
    LAYERS.append(({"expr": f"bat_pct < {i * 20 + 10}"}, poly2(pts, flat_cls("cell_on", "#46e08a", 0, "#c9ced4"))))
emit(tank); emit_faces(tank_cap)
emit(heatpump)
# heat pump fan: an octagonal grille on the outward (-x) face, louvres beside it
fx = HP[0] - 0.01
fc = (fx, 0.68, 0.95)
oct8 = [(fx, fc[1] + 0.47 * math.sin(2 * math.pi * i / 8 + math.pi / 8), fc[2] + 0.47 * math.cos(2 * math.pi * i / 8 + math.pi / 8)) for i in range(8)]
emit_sheet([Face(oct8, "hp_d", (-1, 0, 0))])
CLASSES["l_fan"] = {"stroke_color": "#8796a5", "stroke_width": 1}
FANL = {"$": "view", "eq": 1, "then": "l_fan", "else": "l_cell_q"}
for i in range(4):
    emit_line3([oct8[i], oct8[i + 4]], FANL)
for y in (0.35, 0.6, 0.85, 1.1):
    emit_line3([(fx, y, 1.6), (fx, y, 2.1)], FANL)

for b in BUSHES: emit(b)
# wallbox on the garage front wall
emit(wallbox)

# ------------------------------------------------------------------ car states
CAR_ON = {"$": "ev_present", "eq": 0}
for w in wheels[:2]: emit(w, CAR_ON)       # far-side wheels first
emit(car_body, CAR_ON)
emit(car_cab, CAR_ON)
for w in wheels[2:]: emit(w, CAR_ON)
# headlights on the nose
for x0 in (CX0 + 0.35, CX1 - 0.75):
    emit_sheet([Face([(x0, 0.62, CZ0 - 0.005), (x0 + 0.4, 0.62, CZ0 - 0.005), (x0 + 0.4, 0.82, CZ0 - 0.005), (x0, 0.82, CZ0 - 0.005)], "light_f", (0, 0, -1))], CAR_ON)
# empty bay: painted outline on the drive (in perspective)
CLASSES["l_bay"] = {"stroke_color": "#f4f1ea", "stroke_width": 2}
bay = [(CX0 - 0.3, 0.02, -0.4), (CX0 - 0.3, 0.02, CZ0 - 0.4), (CX1 + 0.3, 0.02, CZ0 - 0.4), (CX1 + 0.3, 0.02, -0.4)]
emit_line3(bay, "l_bay", {"$": "ev_present", "eq": 1})

# ------------------------------------------------------------------ front trees last
for t in FRONT_TREES:
    for part in t: emit(part)

SCENE = LAYERS[:]; LAYERS.clear()

# ================================================================== TUBES
TUBE_COL = {   # rim, body, core, specular, glow halo
    "sun":  ("#8a5200", "#ffab00", "#ffd54f", "#fffbe6", "#ffe7a3"),
    "grid": ("#2e1f7a", "#7048e8", "#a990ff", "#f1ecff", "#cdbfff"),
    "bat":  ("#0f5a2c", "#20c463", "#86efac", "#f0fff5", "#b6f5cf"),
    "use":  ("#00566b", "#00b8d4", "#7ee8f7", "#efffff", "#b2f1fa"),
    "heat": ("#7a1d00", "#ff5a1f", "#ff9f78", "#fff1ea", "#ffc2a8"),
}
STEPS = [  # (name, body px at 480, hidden expr template)
    ("t", 3, "{k} >= 2"), ("m", 5, "({k} < 2) + ({k} >= 6)"), ("k", 8, "{k} < 6")]
WIDE = 1.5

def lcls(name, col, w):
    if name not in CLASSES:
        CLASSES[name] = {"stroke_color": col, "stroke_width": int(w), "when": {"wide": {"stroke_width": int(round(w * WIDE))}}}
    return name

def offset_path(pts, d):
    """shift a screen polyline sideways by d px toward the upper left (the light)."""
    out = []
    for i, p in enumerate(pts):
        a = pts[max(0, i - 1)]; b = pts[min(len(pts) - 1, i + 1)]
        tx, ty = b[0] - a[0], b[1] - a[1]
        l = math.hypot(tx, ty) or 1
        nx, ny = -ty / l, tx / l
        if nx * -0.6 + ny * -0.8 < 0: nx, ny = -nx, -ny
        out.append((p[0] + nx * d, p[1] + ny * d))
    return out

def cone_head(tip, frm, w, col, hidden=None):
    """two-face cone: the half toward the light uses the core colour, the other the rim."""
    rim, body, core, spec, glow = TUBE_COL[col]
    dx, dy = tip[0] - frm[0], tip[1] - frm[1]
    l = math.hypot(dx, dy) or 1
    ux, uy = dx / l, dy / l
    L = 1.6 * w + 5; hw = w + 2.5
    bx, by = tip[0] - ux * L, tip[1] - uy * L
    nx, ny = -uy, ux
    left = (bx + nx * hw, by + ny * hw); right = (bx - nx * hw, by - ny * hw); mid = (bx, by)
    lit_left = (nx * -0.6 + ny * -0.8) > 0
    a = flat_cls(f"hd_{col}_l", core); b = flat_cls(f"hd_{col}_d", body); r = flat_cls(f"hd_{col}_r", rim)
    out = [poly2([tip, left, right], r, hidden),                         # dark outline/base
           poly2([tip, left, mid], a if lit_left else b, hidden),
           poly2([tip, mid, right], b if lit_left else a, hidden)]
    return out

TUBES = []   # (path3, col, key, heads, nodes) of every tube: lowpoly_house_3d reads the routes
def tube(path3, col, key, heads, extra=None):
    """path3: 3D points; heads: [(index of tip point, index of the point before, hidden)]"""
    pts = [CAM.proj(p) for p in path3]
    rim, body, core, spec, glow = TUBE_COL[col]
    out = []
    for nm, w, hexpr in STEPS:
        hid = {"expr": hexpr.format(k=key)}
        out.append(line2(pts, lcls(f"tg_{col}_{nm}", glow, w + 6), hid))
        out.append(line2(pts, lcls(f"tr_{col}_{nm}", rim, w + 2), hid))
        out.append(line2(pts, lcls(f"tb_{col}_{nm}", body, w), hid))
        out.append(line2(offset_path(pts, w * 0.22), lcls(f"tc_{col}_{nm}", core, max(1, w * 0.5)), hid))
        if w >= 5:
            out.append(line2(offset_path(pts, w * 0.32), lcls(f"ts_{col}_{nm}", spec, 1 if w < 8 else 2), hid))
    for ti, fi, hh in heads:
        tip3, frm3 = path3[ti], path3[fi]
        tip, frm = CAM.proj(tip3), CAM.proj(frm3)
        for _nm, w, hexpr in STEPS:
            e = hexpr.format(k=key)
            hid = {"expr": e} if hh is None else {"expr": f"({e}) + ({hh})"}
            out += cone_head(tip, frm, w, col, hid)
    TUBES.append((path3, col, key, heads, out))
    return out

def put(nodes, hidden):
    for n in nodes: LAYERS.append((hidden, n))

EV = {"expr": "view != 0"}
# solar: down the facade between the upper windows into the inverter's side
put(tube([(5.6, 5.0, -0.24), (5.6, 2.74, -0.24)], "sun", "pv_kw", [(1, 0, None)]),
    {"expr": "(view == 0) * (pv_kw >= 0.05) < 1"})
# home: inverter -> the front door
put(tube([(4.92, 1.95, -0.2), (4.2, 1.95, -0.2)], "use", "home_kw", [(1, 0, None)]),
    {"expr": "(view == 0) * (home_kw >= 0.05) < 1"})
# battery <-> inverter (bat_dir 1 = charging: head at the battery)
put(tube([(5.95, 1.58, -0.2), (5.95, 0.85, -0.2), (6.5, 0.85, -0.2)], "bat", "bat_kw",
         [(2, 1, "bat_dir != 1"), (0, 1, "bat_dir == 1")]),
    {"expr": "(view == 0) * (bat_kw >= 0.05) < 1"})
# grid: along the service drop from the pole, down the corner, into the inverter (grid_dir 1 = import)
GRID_P = [(POLE_C[0] - 0.95, 6.95, POLE_C[1]), (13.95, 3.15, -0.42), (8.3, 3.15, -0.42), (7.95, 3.15, -0.25), (7.95, 2.3, -0.25), (6.3, 2.3, -0.25)]
put(tube(GRID_P, "grid", "grid_kw", [(5, 4, "grid_dir != 1"), (0, 1, "grid_dir == 1")]),
    {"expr": "(view == 0) * (grid_kw >= 0.05) < 1"})
# house -> wallbox, then along the cable into the car while it charges
put(tube([(7.8, 1.3, 0.0), (7.8, 1.3, -0.3), (8.8, 1.3, -0.3)], "use", "ev_kw", [(2, 1, None)]),
    {"expr": "(view == 0) * ev_present * ev_plugged * (ev_kw >= 0.05) < 1"})
CABLE = [(9.2, 0.95, -0.15), (9.35, 0.45, -0.5), (9.7, 0.12, -1.0), (10.05, 0.4, -1.45), (10.27, 0.82, -1.7)]
CLASSES["l_cable"] = {"stroke_color": "#22262b", "stroke_width": 2, "when": {"wide": {"stroke_width": 3}}}
put([line2([CAM.proj(p) for p in CABLE], "l_cable")], {"expr": "ev_present * ev_plugged < 1"})
put(tube(CABLE, "use", "ev_kw", [(4, 3, None)]), {"expr": "(view == 0) * ev_present * ev_plugged * (ev_kw >= 0.05) < 1"})
ENERGY = LAYERS[:]; LAYERS.clear()

# ================================================================== HEAT
# windows glow warm while their zone heats (zone 1 ground floor, zone 2 upper floor)
MAT.update({"glow1": ("#ffb36b", None), "glow2": ("#ff9a52", None)})
def glow_front(w, hid):
    x0, x1, y0, y1 = w
    put([poly2([CAM.proj(p) for p in [(x0, y0, 0.16), (x1, y0, 0.16), (x1, y1, 0.16), (x0, y1, 0.16)]], flat_cls("glow_a", "#ffc27a"), None),
         poly2([CAM.proj(p) for p in [(x0, y0, 0.16), (x1, y1, 0.16), (x0, y1, 0.16)]], flat_cls("glow_b", "#ffad5c"), None)], hid)
def glow_left(w, hid):
    z0, z1, y0, y1 = w; x = 0.16
    put([poly2([CAM.proj(p) for p in [(x, y0, z0), (x, y0, z1), (x, y1, z1), (x, y1, z0)]], flat_cls("glow_a", "#ffc27a"), None),
         poly2([CAM.proj(p) for p in [(x, y0, z0), (x, y1, z1), (x, y1, z0)]], flat_cls("glow_b", "#ffad5c"), None)], hid)
Z1 = {"expr": "(view == 1) * z1_on < 1"}; Z2 = {"expr": "(view == 1) * z2_on < 1"}
for w in WIN_G: glow_front(w, Z1)
glow_left(WIN_L[1], Z1)
for w in WIN_U: glow_front(w, Z2)
glow_left(WIN_L[0], Z2)
HV = "(view == 1) * hp_on"
# zone 1: from the unit's front, along the facade into the ground-floor window
put(tube([(-0.62, 1.0, 0.28), (-0.62, 1.0, -0.25), (0.6, 1.0, -0.25), (0.6, 1.65, -0.25), (0.66, 1.65, -0.25)], "heat", "hp_kw", [(4, 3, None)]),
    {"expr": HV + " * z1_on < 1"})
# zone 2: up the gable wall into the upper-floor window
put(tube([(-0.2, 1.36, 0.75), (-0.2, 3.95, 0.75), (-0.2, 3.95, 1.5)], "heat", "hp_kw", [(2, 1, None)]),
    {"expr": HV + " * z2_on < 1"})
# hot water: out of the back of the unit into the tank
put(tube([(-0.62, 1.36, 2.0), (-0.62, 1.9, 2.0), (-0.62, 1.9, 2.98)], "heat", "hp_kw", [(2, 1, None)]),
    {"expr": HV + " * dhw_on < 1"})
HEAT = LAYERS[:]; LAYERS.clear()

# ================================================================== CALLOUTS
TXT = {"sun": "#9a5300", "grid": "#5a3ec8", "bat": "#11743a", "use": "#00728a", "heat": "#c23a0b", "ink": "#6a7385"}
CLASSES.update({
    "card": {"background_color": "#ffffff", "background_opacity": 92, "border_radius": "1mm",
             "border_color": "#d5dbe4", "border_width": 1},
    "cshadow": {"background_color": "#1d2a3a", "opacity": 35, "border_radius": "1mm"},
    "val": {"font": "label", "color": "#1b2333", "text_align": "end"},
    "unit": {"font": "caption", "color": "#5d6678"},
    "lead": {"stroke_color": "#26324a", "stroke_width": 1},
    "lead_dot": {"fill_color": "#26324a"},
})
for k, c in TXT.items():
    CLASSES[f"nm_{k}"] = {"font": "caption", "color": c}

def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}
def lab(text, cls, lid=None, hidden=None):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n
def vrow(*kids, hidden=None, rid=None):
    n = {"type": "row", "gap": "0.5mm", "align": "end", "padding": 0, "children": list(kids)}
    if hidden is not None: n["hidden"] = hidden
    if rid: n["id"] = rid
    return n

def card(cid, at, w, h, rows, hidden=None):
    """a white plate with a soft drop shadow (both fixed px, so the shadow always fits)."""
    x, y = at
    sh = {"type": "box", "class": "cshadow", "at": [X(x + 2), Y(y + 2.5)], "width": w, "height": h}
    c = {"type": "col", "id": cid, "class": "card", "at": [X(x), Y(y)], "width": w, "height": h,
         "padding": "0.6mm", "gap": 0, "align": "center", "justify": "center", "children": rows}
    if hidden is not None:
        sh["hidden"] = hidden; c["hidden"] = hidden
    return [sh, c]

LEADS = []   # (world anchor, card corner, hidden) of every leader, for lowpoly_house_3d
def leader(frm, to, hidden=None):
    LEADS.append((ANCHOR[0], to, hidden))
    x, y = frm
    d = 2.2
    return [line2([frm, to], "lead", hidden), poly2([(x - d, y), (x, y - d), (x + d, y), (x, y + d)], "lead_dot", hidden)]

LBL_E, LBL_H = [], []
LEAD_E, LEAD_H = [], []
ANCHOR = [None]   # the world point A() projected last: leader()'s anchor
def A(p):
    ANCHOR[0] = p
    return CAM.proj(p)

# ---- energy readings
LEAD_E += leader(A((4.2, 6.4, 1.2)), (196, 80))
LBL_E += card("c_pv", (196, 80), 66, 32, [vrow(lab(num("pv_kw", 0, 99.9), "val", "pv"), lab("kW", "unit")), lab("Solar", "nm_sun")])
LEAD_E += leader(A((6.0, 2.7, -0.3)), (174, 148))
LBL_E += card("c_inv", (174, 148), 66, 32, [vrow(lab(num("inv_kw", 0, 99.9), "val", "inv"), lab("kW", "unit")), lab("Inverter", "nm_use")])
LEAD_E += leader(A((7.05, 0.1, -0.6)), (196, 290))
LBL_E += card("c_bat", (196, 290), 118, 32, [
    vrow(lab(num("bat_pct", 0, 100, 1), "val", "batp"), lab("%", "unit"), lab(num("bat_kw", 0, 99.9), "val", "batk"), lab("kW", "unit")),
    lab({"$": "bat_dir", "eq": 1, "then": "Battery charging", "else": "Battery discharging"}, "nm_bat", "batst")])
LEAD_E += leader(A((3.5, 0.4, -0.05)), (296, 290))
LBL_E += card("c_home", (296, 290), 66, 32, [vrow(lab(num("home_kw", 0, 99.9), "val", "home"), lab("kW", "unit")), lab("Home", "nm_use")])
LEAD_E += leader(A((11.3, 0.4, -4.4)), (60, 290), {"$": "ev_present", "eq": 0})
EVC = "ev_present * ev_plugged * (ev_kw >= 0.05) < 1"
CHG = {"expr": EVC}
LBL_E += card("c_ev", (64, 290), 112, 32, [
    vrow(lab(num("ev_kw", 0, 22), "val", "evkw", CHG), lab("kW", "unit", "evkwu", CHG),
         lab(num("ev_soc", 0, 100, 1), "val", "evsoc"), lab("%", "unit"), rid="ev_r1"),
    lab("Car charging", "nm_use", "ev_chg", CHG),
    lab("Car plugged in", "nm_use", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
    lab("Car not plugged in", "nm_use", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})],
    {"$": "ev_present", "eq": 0})
LBL_E += card("c_noev", (60, 290), 50, 18, [lab("No car", "unit", "nocar")], {"$": "ev_present", "eq": 1})
LEAD_E += leader(A((POLE_C[0] + 1.0, 7.0, POLE_C[1])), (42, 122))
LBL_E += card("c_grid", (42, 122), 36, 18, [lab("Grid", "nm_grid", "gridn")])

# ---- heat readings
def zone_card(cid, at, n, on_key, sp_key):
    return card(cid, at, 96, 32, [
        vrow(lab("set", "unit"), lab(num(sp_key, 5, 35), "val", cid + "sp"), lab("°C", "unit")),
        lab({"$": on_key, "eq": 1, "then": f"Zone {n} heating", "else": f"Zone {n} idle"}, "nm_heat", cid + "st")])
LEAD_H += leader(A((-0.0, 4.2, 2.6)), (428, 128))
LBL_H += zone_card("z2c", (428, 128), 2, "z2_on", "z2_sp")
LEAD_H += leader(A((1.7, 1.4, 0.0)), (322, 290))
LBL_H += zone_card("z1c", (322, 290), 1, "z1_on", "z1_sp")
LEAD_H += leader(A((-0.78, 1.6, 3.2)), (440, 196))
LBL_H += card("c_dhw", (440, 196), 72, 32, [vrow(lab(num("dhw_t", 0, 99, 1), "val", "dhw"), lab("°C", "unit")),
                                            lab("Hot water", "nm_heat")])
LEAD_H += leader(A((-1.15, 0.4, 1.9)), (430, 290))
LBL_H += card("c_hp", (430, 290), 72, 32, [vrow(lab(num("hp_kw", 0, 99.9), "val", "hp"), lab("kW", "unit")),
                                          lab({"$": "hp_on", "eq": 1, "then": "Heat pump", "else": "Heat pump off"}, "nm_heat", "hpst")])

# ================================================================== assemble
def chunk_groups(SRC, prefix):
    groups, cur, cur_h = [], [], "__none__"
    def flush():
        if cur:
            groups.append((cur_h, list(cur)))
    for h, n in SRC:
        if n is None: continue
        key = json.dumps(h, sort_keys=True)
        if key != cur_h or len(cur) >= _art.SHAPES_MAX:
            flush(); cur.clear(); cur_h = key
        cur.append(n)
    flush()
    out = []
    for i, (hk, ch) in enumerate(groups):
        g = {"type": "shapes", "id": f"{prefix}{i}", "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
        h = json.loads(hk)
        if h is not None: g["hidden"] = h
        out.append(g)
    return out

def shapes_of(sid, ch):
    return {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": [c for c in ch if c]}

# ================================================================== HEADER
CLASSES.update({
    "tab": {"background_color": "#24477d", "border_radius": "1.5mm", "border_color": "#3a64a3", "border_width": 1,
            "while": [{"state": "pressed", "background_color": "#173360"}]},
    "tab_on": {"background_color": "#fbfcfe", "border_color": "#ffffff"},
    "tab_base": {"background_color": "#122a4f", "border_radius": "1.5mm"},
    "tab_base_on": {"background_color": "#8fa3c2"},
    "tabt": {"font": "label", "color": "#dce7f8"},
    "tabt_on": {"font": "label", "color": "#16243d"},
    "hero": {"background_color": "#ffffff", "background_opacity": 94, "border_radius": "1.5mm",
             "border_color": "#d5dbe4", "border_width": 1},
    "h_ok": {"font": "numeral", "color": "#16803c", "text_align": "end"}, "h_bad": {"font": "numeral", "color": "#c62828", "text_align": "end"},
    "ht_ok": {"font": "title", "color": "#16803c"}, "ht_bad": {"font": "title", "color": "#c62828"},
    "hcap": {"font": "caption", "color": "#5d6678"},
    "hz": {"font": "numeral", "color": "#c23a0b", "text_align": "end"}, "hzu": {"font": "label", "color": "#c23a0b"},
    "hzl": {"font": "caption", "color": "#1b2333"}, "hzn": {"font": "title", "color": "#1b2333"},
})
def tab(tid, cx, w, text, v):
    base = {"type": "box", "at": [cx, 9.8], "width": w, "height": "7mm",
            "class": ["tab_base", {"$": "view", "eq": v, "then": "tab_base_on"}]}
    face = {"type": "box", "id": tid, "at": [cx, 8.6], "width": w, "height": "7mm",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, ["tabt", {"$": "view", "eq": v, "then": "tabt_on"}])],
            "align": "center", "justify": "center", "padding": 0}
    face["type"] = "row"
    return [base, face]

HERO_E = {"type": "row", "id": "hero_e", "class": "hero", "at": [70.6, 10.3], "width": "57%", "height": 64,
          "padding": "0.4mm", "gap": "1.5mm", "align": "center", "justify": "center", "hidden": {"$": "view", "ne": 0},
          "children": [
              {"type": "col", "gap": 0, "padding": 0, "align": "end", "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"},
                      {"$": "grid_dir", "eq": 1, "then": "ht_bad", "else": "ht_ok"}, "hero_w"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hcap", "hero_s")]},
              lab(num("grid_kw", 0, 99.9), {"$": "grid_dir", "eq": 1, "then": "h_bad", "else": "h_ok"}, "grid"),
              lab("kW", {"$": "grid_dir", "eq": 1, "then": "ht_bad", "else": "ht_ok"})]}
def zhero(zid, n, key):
    return {"type": "col", "gap": 0, "padding": 0, "align": "start", "children": [
        lab(f"Zone {n}", "hzl"),
        {"type": "row", "gap": "0.5mm", "padding": 0, "align": "end", "children": [
            lab(num(key, 0, 99.9), "hz", zid), lab("°C", "hzu")]}]}
HERO_H = {"type": "row", "id": "hero_h", "class": "hero", "at": [70.6, 10.3], "width": "57%", "height": 64,
          "padding": 0, "gap": "4mm", "align": "center", "justify": "center", "hidden": {"$": "view", "ne": 1},
          "children": [zhero("z1t", 1, "z1_t"), zhero("z2t", 2, "z2_t")]}
HEADER = tab("tab_e", 9.5, 78, "Energy", 0) + tab("tab_h", 30.5, 96, "Heat pump", 1) + [HERO_E, HERO_H]


def document():
    groups = chunk_groups(SCENE, "s")
    skyg = chunk_groups(SKYOBJ, "sky")
    for g in skyg: g["when"] = {"wide": {"width": "90%"}}
    eg = chunk_groups(ENERGY, "e"); hg = chunk_groups(HEAT, "h")
    def grp(gid, ch, v):
        return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
                "hidden": {"$": "view", "ne": v}, "children": ch}
    stage = {"type": "box", "id": "stage", "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
             "children": skyg + groups + [grp("energy", eg + [shapes_of("le", LEAD_E)] + LBL_E, 0),
                                   grp("heat", hg + [shapes_of("lh", LEAD_H)] + LBL_H, 1)]}
    groups = skyg + groups + eg + hg
    doc = {"lumilang": 1, "id": "lowpoly_house", "classes": CLASSES,
           "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                    "style": {"background_color": "#4f7fc0", "gradient_to": SKY_LOW, "gradient_direction": "to_bottom"},
                    "children": [stage] + HEADER}}
    txt = json.dumps(doc["root"])
    used = set()
    import re as _re
    for m in _re.finditer(r'"([a-z][a-z0-9_]*)"', txt): used.add(m.group(1))
    doc["classes"] = {k: v for k, v in CLASSES.items() if k in used}
    return doc


__name__ == "__main__" and sys.exit(_art.house(__file__, document))

