#!/usr/bin/env python3
"""Generate perspective_house.lumi.json - DOC."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402

# ---- eng.py, the painter's own drawing kit ----

W, H = 480.0, 320.0
C = (-4.6, 8.2, -17.5)          # camera position (m): left of and in front of the house, eye above the ridge
YAW = math.radians(29)          # looking right of +Z
F = 450.0                       # focal length in px of the 480x320 base board
U0, HOR = 252.0, 62.0           # principal point: x, and y = the horizon line
NEAR = 1.0

FWD = (math.sin(YAW), 0.0, math.cos(YAW))
RGT = (math.cos(YAW), 0.0, -math.sin(YAW))

def norm(v):
    l = math.sqrt(sum(a * a for a in v)); return tuple(a / l for a in v)
def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def add(a, b): return tuple(x + y for x, y in zip(a, b))
def mul(a, k): return tuple(x * k for x in a)
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])

LIGHT = norm((-0.66, 0.70, -0.27))   # toward the sun: from the left and a little in front of the house
LI = norm((-0.30, 0.70, -0.65))      # interior fill light, through the cut

def tocam(P):
    d = sub(P, C)
    return (dot(d, RGT), d[1], dot(d, FWD))

def proj_c(c):
    x, y, z = c
    return (U0 + F * x / z, HOR - F * y / z)

def proj(P): return proj_c(tocam(P))

def dist(P): return math.sqrt(dot(sub(P, C), sub(P, C)))

def depth(P): return tocam(P)[2]

# ---------------------------------------------------------------- colour
def hx(s): s = s.lstrip('#'); return tuple(int(s[i:i + 2], 16) for i in (0, 2, 4))
def tohex(c): return '#%02x%02x%02x' % tuple(max(0, min(255, int(round(v)))) for v in c)
def mix(a, b, t): return tuple(x + (y - x) * t for x, y in zip(a, b))

HAZE = hx('#dce6ef')
def fog_t(d):
    return 0.0 if d < 18 else 0.9 * (1 - math.exp(-(d - 18) / 48.0))

SKY_TINT = (0.93, 0.96, 1.06)          # shadowed light is skylight: a little bluer
def shade(albedo, n, P, interior=1.0, k_amb=0.56, k_dif=0.62, fog=True, lit=True):
    a = hx(albedo) if isinstance(albedo, str) else albedo
    if interior < 1:
        k = (0.6 + 0.48 * max(0.0, dot(n, LI))) * interior
        c = tuple(min(255, v * k) for v in a)
    else:
        sun = k_dif * max(0.0, dot(n, LIGHT)) if lit else 0.0
        c = tuple(min(255, v * (k_amb * t + sun)) for v, t in zip(a, SKY_TINT))
    if fog: c = mix(c, HAZE, fog_t(dist(P)))
    return tohex(c)

def fogged(col, P, extra=0.0):
    a = hx(col) if isinstance(col, str) else col
    return tohex(mix(a, HAZE, min(1, fog_t(dist(P)) + extra)))

def quiet(col):
    """The other view's devices: greyed and pushed toward the haze, shading kept."""
    r, g, b = hx(col); y = 0.3 * r + 0.59 * g + 0.11 * b
    grey = (y, y, y * 1.02)
    return tohex(mix(grey, HAZE, 0.45))

# ---------------------------------------------------------------- clipping
def clip_near(cpts):
    out = []
    n = len(cpts)
    for i in range(n):
        a, b = cpts[i], cpts[(i + 1) % n]
        ina, inb = a[2] >= NEAR, b[2] >= NEAR
        if ina: out.append(a)
        if ina != inb:
            t = (NEAR - a[2]) / (b[2] - a[2]); out.append(tuple(a[k] + (b[k] - a[k]) * t for k in range(3)))
    return out

def clip_rect(pts, x0=0, y0=0, x1=W, y1=H):
    def clip(pts, inside, inter):
        out = []
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            if inside(a):
                out.append(a)
                if not inside(b): out.append(inter(a, b))
            elif inside(b): out.append(inter(a, b))
        return out
    def ix(xc):
        return lambda a, b: (xc, a[1] + (b[1] - a[1]) * (xc - a[0]) / (b[0] - a[0]))
    def iy(yc):
        return lambda a, b: (a[0] + (b[0] - a[0]) * (yc - a[1]) / (b[1] - a[1]), yc)
    for inside, inter in ((lambda p: p[0] >= x0, ix(x0)), (lambda p: p[0] <= x1, ix(x1)),
                          (lambda p: p[1] >= y0, iy(y0)), (lambda p: p[1] <= y1, iy(y1))):
        if not pts: return pts
        pts = clip(pts, inside, inter)
    return pts

def pct(p): return [round(p[0] / W * 100, 2), round(p[1] / H * 100, 2)]

def dedupe(pts):
    out = []
    for p in pts:
        if not out or abs(p[0] - out[-1][0]) > 0.01 or abs(p[1] - out[-1][1]) > 0.01: out.append(p)
    if len(out) > 1 and abs(out[0][0] - out[-1][0]) < 0.01 and abs(out[0][1] - out[-1][1]) < 0.01: out.pop()
    return out

def screen_poly(P3):
    c = clip_near([tocam(p) for p in P3])
    if len(c) < 3: return None
    s = clip_rect([proj_c(p) for p in c])
    s = dedupe([tuple(pct(p)) for p in s])
    if len(s) < 3: return None
    # drop degenerate (zero area)
    a = 0
    for i in range(len(s)):
        x0, y0 = s[i]; x1, y1 = s[(i + 1) % len(s)]; a += x0 * y1 - x1 * y0
    if abs(a) < 0.02: return None
    return [list(p) for p in s]

def clip_seg(a, b):
    """Clip a 2D segment to the screen (Liang-Barsky)."""
    t0, t1 = 0.0, 1.0; dx, dy = b[0] - a[0], b[1] - a[1]
    for p, q in ((-dx, a[0]), (dx, W - a[0]), (-dy, a[1]), (dy, H - a[1])):
        if p == 0:
            if q < 0: return None
        else:
            t = q / p
            if p < 0: t0 = max(t0, t)
            else: t1 = min(t1, t)
    if t0 > t1: return None
    return ((a[0] + dx * t0, a[1] + dy * t0), (a[0] + dx * t1, a[1] + dy * t1))

def near_clipped(start, end):
    """Camera-space segment start-end with what lies behind the NEAR plane cut off; None when none of it is in front."""
    if start[2] < NEAR and end[2] < NEAR: return None
    if start[2] < NEAR: along = (NEAR - start[2]) / (end[2] - start[2]); start = tuple(start[axis] + (end[axis] - start[axis]) * along for axis in range(3))
    if end[2] < NEAR: along = (NEAR - end[2]) / (start[2] - end[2]); end = tuple(end[axis] + (start[axis] - end[axis]) * along for axis in range(3))
    return start, end

def join_segments(segments):
    """Screen segments whose start meets the previous end (0.05 px) as polylines of two points or more."""
    lines, current = [], []
    for start, end in segments:
        if current and abs(current[-1][0] - start[0]) < 0.05 and abs(current[-1][1] - start[1]) < 0.05: current.append(end)
        else:
            if len(current) > 1: lines.append(current)
            current = [start, end]
    if len(current) > 1: lines.append(current)
    return lines

def screen_line(P3):
    """3D polyline -> list of screen polylines (percent), near-clipped and screen-clipped."""
    cs = [tocam(p) for p in P3]
    segments = []
    for a, b in zip(cs, cs[1:]):
        clipped = near_clipped(a, b)
        if clipped is None: continue
        screen_segment = clip_seg(proj_c(clipped[0]), proj_c(clipped[1]))
        if screen_segment: segments.append(screen_segment)
    out = []
    for line in join_segments(segments):
        points = [pct(point) for point in line]
        distinct = [points[0]] + [point for index, point in enumerate(points[1:]) if point != points[index]]
        if len(distinct) > 1: out.append(distinct)
    return out

def facing(P, n):
    return dot(n, sub(C, P)) > 0

def centroid(P3): return tuple(sum(p[k] for p in P3) / len(P3) for k in range(3))


CL = {}                                  # classes
def ccls(h, kind="fill"):
    name = ("c" if kind == "fill" else "s") + h.lstrip('#')
    if name not in CL:
        CL[name] = {"fill_color": h} if kind == "fill" else {"stroke_color": h}
    return name

def poly_node(P3, col, dev=None, extra_cls=None, hidden=None, stroke=None):
    pts = screen_poly(P3)
    if not pts: return None
    if len(pts) > 16: raise SystemExit(f"polygon with {len(pts)} points")
    if dev is None:
        cls = ccls(col)
    elif isinstance(dev, list):            # explicit class list builder
        cls = dev
    else:                                  # a device of view `dev`: quiet in the other view
        cls = [ccls(quiet(col)), {"$": "view", "eq": dev, "then": ccls(col)}]
    n = {"type": "polygon", "points": pts, "class": cls}
    if hidden is not None: n["hidden"] = hidden
    if stroke: n["style"] = {"stroke_color": stroke[0], "stroke_width": stroke[1]}
    return n

# ---------------------------------------------------------------- 3D primitives
def face(P3, albedo, n=None, interior=1.0, dev=None, hidden=None, flat=None, stroke=None, recv=False, lit=None):
    """A planar face. Exterior faces turned to the sun test their centre for a cast shadow,
    unless `recv` (a large receiver whose shadow is drawn as an exact polygon on top)."""
    if n is None:
        n = norm(cross(sub(P3[1], P3[0]), sub(P3[2], P3[0])))
        if not facing(centroid(P3), n): n = mul(n, -1)
    if lit is None:
        lit = True
        if not flat and interior >= 1 and not recv and dot(n, LIGHT) > 0:
            lit = not in_shadow(add(centroid(P3), mul(n, 0.03)))
    col = flat if flat else shade(albedo, n, centroid(P3), interior, lit=lit)
    return poly_node(P3, col, dev, hidden=hidden, stroke=stroke)

def box(x0, x1, y0, y1, z0, z1, albedo, interior=1.0, dev=None, faces=None, cols=None, hidden=None):
    """Visible faces of an axis-aligned box (back faces culled). cols overrides albedo per face."""
    F_ = {
        "-x": ([(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], (-1, 0, 0)),
        "+x": ([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], (1, 0, 0)),
        "-z": ([(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)], (0, 0, -1)),
        "+z": ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1)),
        "+y": ([(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)], (0, 1, 0)),
        "-y": ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
    }
    out = []
    for k, (P, n) in F_.items():
        if faces and k not in faces: continue
        if not facing(centroid(P), n): continue
        a = (cols or {}).get(k, albedo)
        nd = face(P, a, n, interior, dev, hidden)
        if nd: out.append(nd)
    return out

def circle3(c, r, axis, n=16, a0=0):
    """Circle points in 3D around centre c, in the plane normal to axis ('x','y','z')."""
    out = []
    for i in range(n):
        t = a0 + 2 * math.pi * i / n
        u, v = r * math.cos(t), r * math.sin(t)
        if axis == 'y': out.append((c[0] + u, c[1], c[2] + v))
        if axis == 'x': out.append((c[0], c[1] + v, c[2] + u))
        if axis == 'z': out.append((c[0] + u, c[1] + v, c[2]))
    return out

def cylinder(cx, cz, r, y0, y1, albedo, dev=None, strips=7, interior=1.0, top=None):
    """Vertical cylinder: shaded side strips facing the camera, then the top ellipse."""
    out = []
    view = sub(C, (cx, (y0 + y1) / 2, cz)); va = math.atan2(view[2], view[0])
    for i in range(strips):
        a0 = va - math.pi / 2 + math.pi * i / strips
        a1 = va - math.pi / 2 + math.pi * (i + 1) / strips
        am = (a0 + a1) / 2
        n = (math.cos(am), 0, math.sin(am))
        P = [(cx + r * math.cos(a0), y0, cz + r * math.sin(a0)), (cx + r * math.cos(a1), y0, cz + r * math.sin(a1)),
             (cx + r * math.cos(a1), y1, cz + r * math.sin(a1)), (cx + r * math.cos(a0), y1, cz + r * math.sin(a0))]
        nd = face(P, albedo, n, interior, dev)
        if nd: out.append(nd)
    nd = face(circle3((cx, y1, cz), r, 'y'), top or albedo, (0, 1, 0), interior, dev)
    if nd: out.append(nd)
    return out

def ground_shadow(P3, y=0.0, col="#5f7f4c"):
    """Shadow of points P3 cast along the sun onto the plane Y=y: convex hull."""
    pts = []
    for p in P3:
        t = (p[1] - y) / LIGHT[1]
        pts.append((p[0] - LIGHT[0] * t, p[2] - LIGHT[2] * t))
    hull = convex_hull(pts)
    return [(x, y, z) for x, z in hull]

def convex_hull(pts):
    pts = sorted(set((round(a, 4), round(b, 4)) for a, b in pts))
    if len(pts) < 3: return pts
    def cr(o, a, b): return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, up = [], []
    for p in pts:
        while len(lo) >= 2 and cr(lo[-2], lo[-1], p) <= 0: lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(up) >= 2 and cr(up[-2], up[-1], p) <= 0: up.pop()
        up.append(p)
    return lo[:-1] + up[:-1]

def clip_xz(poly, x0, x1, z0, z1):
    """Clip an XZ polygon (list of (x, y, z)) to a rectangle."""
    y = poly[0][1]
    pts = [(p[0], p[2]) for p in poly]
    def clip(pts, inside, inter):
        out = []
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            if inside(a):
                out.append(a)
                if not inside(b): out.append(inter(a, b))
            elif inside(b): out.append(inter(a, b))
        return out
    ixf = lambda xc: (lambda a, b: (xc, a[1] + (b[1] - a[1]) * (xc - a[0]) / (b[0] - a[0])))
    izf = lambda zc: (lambda a, b: (a[0] + (b[0] - a[0]) * (zc - a[1]) / (b[1] - a[1]), zc))
    for inside, inter in ((lambda p: p[0] >= x0, ixf(x0)), (lambda p: p[0] <= x1, ixf(x1)),
                          (lambda p: p[1] >= z0, izf(z0)), (lambda p: p[1] <= z1, izf(z1))):
        if not pts: return []
        pts = clip(pts, inside, inter)
    return [(a, y, b) for a, b in pts]

def bezier3(a, b, sag, n=10):
    """A hanging cable from a to b sagging by `sag` metres."""
    out = []
    for i in range(n + 1):
        t = i / n
        p = tuple(a[k] + (b[k] - a[k]) * t for k in range(3))
        out.append((p[0], p[1] - sag * 4 * t * (1 - t), p[2]))
    return out

# ---------------------------------------------------------------- sun shadows
OCC = []                                   # convex occluders as half-spaces [(n, d)]: inside n.x <= d
def occ_box(x0, x1, y0, y1, z0, z1):
    OCC.append([((-1, 0, 0), -x0), ((1, 0, 0), x1), ((0, -1, 0), -y0), ((0, 1, 0), y1), ((0, 0, -1), -z0), ((0, 0, 1), z1)])
def occ_planes(planes): OCC.append(planes)

def in_shadow(P):
    for planes in OCC:
        t0, t1 = 1e-3, 1e9; hit = True
        for n, d in planes:
            den = dot(n, LIGHT); num = d - dot(n, P)
            if abs(den) < 1e-9:
                if num < 0: hit = False; break
            elif den > 0: t1 = min(t1, num / den)
            else: t0 = max(t0, num / den)
            if t0 > t1: hit = False; break
        if hit and t1 > t0: return True
    return False

def cast(points, axis, val):
    """Project occluder points along the sun onto the plane axis=val; keep the sun side only."""
    k = "xyz".index(axis); out = []
    for p in points:
        t = (p[k] - val) / LIGHT[k]
        if t >= -1e-6: out.append(sub(p, mul(LIGHT, t)))
    return out

def shadow_poly(points, axis, val, rect):
    """Shadow of a convex occluder (its corner points) on an axis-aligned receiver rectangle.
    rect = (a0, a1, b0, b1) over the two other axes in xyz order."""
    k = "xyz".index(axis); o = [i for i in range(3) if i != k]
    pr = cast(points, axis, val)
    if len(pr) < 3: return None
    hull = convex_hull([(p[o[0]], p[o[1]]) for p in pr])
    a0, a1, b0, b1 = rect
    pts = clip_rect2(hull, a0, a1, b0, b1)
    if len(pts) < 3: return None
    out = []
    for a, b_ in pts:
        q = [0, 0, 0]; q[k] = val; q[o[0]] = a; q[o[1]] = b_; out.append(tuple(q))
    return out

def clip_rect2(pts, x0, x1, y0, y1):
    def clip(pts, inside, inter):
        out = []
        for i in range(len(pts)):
            a, b = pts[i], pts[(i + 1) % len(pts)]
            if inside(a):
                out.append(a)
                if not inside(b): out.append(inter(a, b))
            elif inside(b): out.append(inter(a, b))
        return out
    ixf = lambda xc: (lambda a, b: (xc, a[1] + (b[1] - a[1]) * (xc - a[0]) / (b[0] - a[0])))
    iyf = lambda yc: (lambda a, b: (a[0] + (b[0] - a[0]) * (yc - a[1]) / (b[1] - a[1]), yc))
    for inside, inter in ((lambda p: p[0] >= x0, ixf(x0)), (lambda p: p[0] <= x1, ixf(x1)),
                          (lambda p: p[1] >= y0, iyf(y0)), (lambda p: p[1] <= y1, iyf(y1))):
        if not pts: return []
        pts = clip(pts, inside, inter)
    return pts

def shadow_faces(occluders, axis, val, rect, albedo, n, interior=1.0, offset=0.004):
    """Draw each occluder's shadow on a receiver as the receiver's own colour without sun."""
    out = []
    k = "xyz".index(axis)
    for pts in occluders:
        P = shadow_poly(pts, axis, val, rect)
        if not P: continue
        P = [tuple(p[i] + (n[i] * offset if i == k else 0) for i in range(3)) for p in P]
        out.append(face(P, albedo, n, interior, lit=False))
    return out

def box_pts(x0, x1, y0, y1, z0, z1):
    return [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]

# ---------------------------------------------------------------- materials
GRASS = "#78a85a"; GRASS_LINE = "#5d8c45"
PAVE = "#d4cdc2"; DRIVE = "#bdb7ae"
PLASTER = "#f4eee4"; INWALL = "#efe3cf"; INWALL2 = "#e6dccb"
WOOD1 = "#c79566"; WOOD2 = "#b98b62"
POCHE = "#2c3038"; POCHE_EDGE = "#4a505b"
ROOF = "#59606c"; FASCIA = "#3b404a"
GLASS = "#9cc3e4"; GLASS_IN = "#bcd9ef"
PANEL = "#1f4588"; PANEL_FRAME = "#c9d2dc"; PANEL_CELL = "#3d6bb5"
GARFLOOR = "#bcb8b1"; GARWALL = "#e4ded3"
CAR = "#2f6fd6"; CAR_GLASS = "#22303f"; TYRE = "#22252b"
INV = "#eef0f2"; INV_ACC = "#ff8a1f"
BAT = "#17a596"; BAT_TOP = "#1fbfae"
WB = "#2a2f38"; WB_LED = "#38d36b"
HP = "#e9ecef"; HP_GRILLE = "#3b4048"; HP_FAN = "#5d636d"
TANK = "#f6f6f4"; TANK_BAND = "#e2553f"
LOOP_HOT = "#ff6a2a"; LOOP_IDLE = "#c9a789"
SOFA = "#6d7f99"; BED = "#e9e4dc"; BED_COVER = "#8fa7c4"; RUG = "#cfa77a"
LAMP_SHADE = "#ffd27a"; POLE = "#7a6552"

# ---------------------------------------------------------------- geometry (metres)
HX0, HX1, HZ0, HZ1 = 0.0, 9.0, 0.0, 6.5           # house footprint
WT = 0.3                                          # wall thickness
FL0 = 0.15                                        # ground-floor top (plinth)
S1A, S1B = 2.85, 3.15                             # first slab: bottom, top
S2A, S2B = 5.75, 6.0                              # ceiling slab under the roof
EAVE, RIDGE, ZR = 6.0, 7.75, 3.25                 # roof: eave height, ridge height, ridge Z
OVH = 0.45                                        # roof overhang
GX0, GX1 = 9.0, 15.0                              # garage
GZ0, GZ1 = -3.2, 3.5                              # garage projects 3.2 m in front of the house
GZC = 0.6                                         # garage roof cut: only Z > GZC keeps its roof
GH, GT = 2.75, 3.0                                # garage ceiling bottom, roof top
HPX0, HPX1, HPZ0, HPZ1, HPH = -1.75, -0.55, 0.9, 2.6, 1.15   # heat-pump outdoor unit
POLE_P = (-2.6, 0.0, 19.0); POLE_H = 7.6
POLES = [(-2.6, 19.0), (-3.4, 37.0), (-4.2, 55.0)]
TANK_C = (0.95, 1.5); TANK_R = 0.42; TANK_H = 1.6
INV_B = (8.3, HX1 - WT, 1.3, 2.05, 0.02, 0.85)   # x0 x1 y0 y1 z0 z1
BAT_B = (7.25, 8.25, FL0, 1.05, 0.22, 0.85)
WB_B = (GX1 - WT - 0.14, GX1 - WT, 1.0, 1.55, -2.45, -2.0)
CAR_X0, CAR_X1, CAR_Z0, CAR_Z1 = 10.5, 12.45, -2.55, 2.0

# ---- what throws shadows: the house (body + roof prism), the garage walls and roof, the heat pump
YE_R = EAVE - OVH * (RIDGE - EAVE) / (ZR - HZ0)
HOUSE_PTS = box_pts(HX0, HX1, 0, EAVE, HZ0, HZ1) + [
    (HX0 - OVH, YE_R, -OVH), (HX1 + OVH, YE_R, -OVH), (HX0 - OVH, YE_R, HZ1 + OVH), (HX1 + OVH, YE_R, HZ1 + OVH),
    (HX0 - OVH, RIDGE + 0.22, ZR), (HX1 + OVH, RIDGE + 0.22, ZR)]
occ_box(HX0, HX1, 0, EAVE, HZ0, HZ1)
_dyf, _dzf = RIDGE - YE_R, ZR + OVH
_dzb = HZ1 + OVH - ZR
occ_planes([((-1, 0, 0), -(HX0 - OVH)), ((1, 0, 0), HX1 + OVH), ((0, -1, 0), -YE_R),
            ((0, _dzf, -_dyf), _dzf * (YE_R + 0.22) - _dyf * (-OVH)),
            ((0, _dzb, _dyf), _dzb * (RIDGE + 0.22) + _dyf * ZR)])
GL_PTS = box_pts(GX0, GX0 + WT, 0, GT, GZ0, HZ0)          # garage left wall in front of the house
GR_PTS = box_pts(GX1 - WT, GX1, 0, GT, GZ0, GZ1)
GROOF_PTS = box_pts(GX0, GX1, GH, GT, GZC, GZ1)
HP_PTS = box_pts(HPX0, HPX1, 0.08, HPH, HPZ0, HPZ1)
occ_box(GX0, GX0 + WT, 0, GT, GZ0, HZ0); occ_box(GX1 - WT, GX1, 0, GT, GZ0, GZ1)
occ_box(GX0, GX1, GH, GT, GZC, GZ1); occ_box(GX0, GX1, 0, GT, GZ1 - WT, GZ1)
occ_box(HPX0, HPX1, 0.08, HPH, HPZ0, HPZ1)

nodes_bg = []       # ground-level scenery groups are built as several shapes nodes
def grp(gid, ch, hidden=None):
    """Shapes groups of at most SHAPES_MAX children, wrapped in one box when the
    whole group follows state."""
    ch = [c for c in ch if c]
    parts = [ch[i:i + _art.SHAPES_MAX] for i in range(0, len(ch), _art.SHAPES_MAX)] or [[]]
    nodes = [{"type": "shapes", "id": f"{gid}{k}" if len(parts) > 1 or hidden is not None else gid,
              "width": "100%", "height": "100%", "at": [50, 50], "children": p} for k, p in enumerate(parts)]
    if hidden is None: return nodes
    return [{"type": "box", "id": gid, "width": "100%", "height": "100%", "at": [50, 50], "padding": 0,
             "hidden": hidden, "children": nodes}]

def lines(P3, col, width, dev=None, hidden=None, cls_extra=None):
    out = []
    for pts in screen_line(P3):
        for i in range(0, len(pts) - 1, 15):
            seg = pts[i:i + 16]
            if len(seg) < 2: continue
            if dev is None: cls = ccls(col, "stroke")
            else: cls = [ccls(quiet(col), "stroke"), {"$": "view", "eq": dev, "then": ccls(col, "stroke")}]
            if isinstance(cls, str): cls = [cls]
            n = {"type": "line", "points": seg, "class": cls + [lw(width)]}
            if hidden is not None: n["hidden"] = hidden
            out.append(n)
    return out

def lw(px):
    """A stroke width class that grows on the wide board (800x480 is drawn 1.67x larger)."""
    name = "w" + str(px).replace('.', '_')
    if name not in CL:
        CL[name] = {"stroke_width": px, "when": {"wide": {"stroke_width": round(px * 1.6)}}}
    return name

# ================================================================ SKY, HORIZON, GROUND
def ground_col(y):
    """Fogged grass colour of the ground plane at screen row y (px)."""
    if y <= HOR + 0.5: return tohex(HAZE)
    z = F * C[1] / (y - HOR)            # camera-space depth of that row on Y=0
    d = math.sqrt(z * z + C[1] ** 2)
    return tohex(mix(hx(GRASS), HAZE, fog_t(d)))

def band(y0, y1, c0, c1):
    """A gradient strip; whole-percent heights, so the strip is re-centred to end inside the panel."""
    hp = max(1, round((y1 - y0) / H * 100))
    cy = (y0 + y1) / 2 / H * 100
    cy = min(cy, 100 - hp / 2)
    return {"type": "box", "at": [50, round(cy, 2)], "width": "100%",
            "height": f"{hp}%",
            "style": {"background_color": c0, "gradient_to": c1, "gradient_direction": "to_bottom"}}

def sky_and_ground():
    out = []
    out.append(band(0, HOR, "#6f9fd3", "#d3e1ee"))
    rows = [HOR, HOR + 4, HOR + 12, HOR + 30, HOR + 70, H]
    for a, b in zip(rows, rows[1:]):
        out.append(band(a, b, ground_col(a + 0.6), ground_col(b)))
    return out

def hills():
    """Far hills and a tree line straddling the horizon: the bluest, palest layer."""
    ch = []
    far = tohex(mix(hx("#7f9fbf"), HAZE, 0.55)); mid = tohex(mix(hx("#6f9a86"), HAZE, 0.5))
    pts = [(0, HOR + 1), (0, HOR - 9), (40, HOR - 13), (85, HOR - 7), (130, HOR - 15), (175, HOR - 10),
           (230, HOR - 4), (290, HOR - 8), (340, HOR - 16), (395, HOR - 11), (440, HOR - 6), (480, HOR - 10), (480, HOR + 1)]
    ch.append({"type": "polygon", "points": [pct(p) for p in pts], "class": ccls(far)})
    pts = [(0, HOR + 1), (0, HOR - 4), (30, HOR - 6), (70, HOR - 3), (120, HOR - 5), (160, HOR - 2),
           (300, HOR - 2), (350, HOR - 6), (400, HOR - 4), (450, HOR - 7), (480, HOR - 5), (480, HOR + 1)]
    ch.append({"type": "polygon", "points": [pct(p) for p in pts], "class": ccls(mid)})
    ch.append({"type": "line", "points": [pct((0, HOR + 0.5)), pct((480, HOR + 0.5))],
               "class": [ccls(tohex(mix(hx("#6d8aa6"), HAZE, 0.35)), "stroke"), lw(1)]})
    return ch

def grid():
    """Perspective grid on the ground, 2 m pitch; each line fades into the haze in steps."""
    ch = []
    base = hx(GRASS_LINE)
    def faded(P3):
        out = []
        # split into depth slices so far parts fade
        pts = P3
        for a, b in zip(pts, pts[1:]):
            n = 6
            for i in range(n):
                p = tuple(a[k] + (b[k] - a[k]) * i / n for k in range(3))
                q = tuple(a[k] + (b[k] - a[k]) * (i + 1) / n for k in range(3))
                m = tuple((p[k] + q[k]) / 2 for k in range(3))
                col = tohex(mix(base, HAZE, fog_t(dist(m))))
                if fog_t(dist(m)) > 0.72: continue
                out += lines([p, q], col, 1)
        return out
    for x in range(-40, 61, 2):
        ch += faded([(x, 0, -6), (x, 0, 18), (x, 0, 70)])
    for z in list(range(-6, 20, 2)) + list(range(20, 70, 4)):
        ch += faded([(-70, 0, z), (-20, 0, z), (20, 0, z), (90, 0, z)])
    return ch

def site():
    ch = []
    # terrace in front of the house, driveway in front of the garage, path to the heat pump
    ch.append(face([(HX0 - 0.2, 0.01, -2.2), (HX0 - 0.2, 0.01, 0), (HX1, 0.01, 0), (HX1, 0.01, -2.2)], PAVE, (0, 1, 0), recv=True))
    ch.append(face([(GX0, 0.01, -12), (GX0, 0.01, GZ0), (GX1, 0.01, GZ0), (GX1, 0.01, -12)], DRIVE, (0, 1, 0), recv=True))
    # terrace slab joints, receding to both vanishing points
    for x in (1.5, 3, 4.5, 6, 7.5):
        ch += lines([(x, 0.012, -2.2), (x, 0.012, 0)], shade("#b7aea1", (0, 1, 0), (x, 0, -1)), 1)
    ch += lines([(HX0 - 0.2, 0.012, -1.1), (HX1, 0.012, -1.1)], shade("#b7aea1", (0, 1, 0), (4, 0, -1)), 1)
    # heat-pump pad
    ch += box(HPX0 - 0.25, HPX1 + 0.1, 0, 0.08, HPZ0 - 0.25, HPZ1 + 0.25, "#cfcac2", faces=["-x", "-z"])
    ch.append(face([(HPX0 - 0.25, 0.08, HPZ0 - 0.25), (HPX0 - 0.25, 0.08, HPZ1 + 0.25), (HPX1 + 0.1, 0.08, HPZ1 + 0.25), (HPX1 + 0.1, 0.08, HPZ0 - 0.25)], "#cfcac2", (0, 1, 0), recv=True))
    return ch

# ================================================================ FAR OBJECTS: trees, pole
def tree(x, z, h, r, ch_list, crown="#4f8a3c"):
    """A lollipop tree: trunk, a shaded crown (stacked discs), a shadow on the grass."""
    base = (x, 0, z)
    # shadow ellipse on the ground, cast to the right
    sh = []
    for p in circle3((x, h * 0.62, z), r, 'y', 12):
        t = p[1] / LIGHT[1]; sh.append((p[0] - LIGHT[0] * t, 0.01, p[2] - LIGHT[2] * t))
    ch_list.append(face(sh, None, (0, 1, 0), flat=fogged(mix(hx(GRASS), (40, 60, 35), 0.45), base)))
    ch_list.append(face([(x - 0.12, 0, z), (x + 0.12, 0, z), (x + 0.12, h * 0.55, z), (x - 0.12, h * 0.55, z)], "#6b5443", (0, 0, -1)))
    # crown: three discs in the view plane, dark lower-right, lit upper-left
    for _k, (dx, dy, rr, kk) in enumerate([(0.1, -0.1, 1.0, 0.72), (-0.08, 0.08, 0.86, 0.95), (-0.22, 0.25, 0.5, 1.12)]):
        c3 = (x + dx * r, h * 0.62 + dy * r, z)
        pts = [add(c3, mul(RGT, rr * r * math.cos(a))) for a in [2 * math.pi * i / 14 for i in range(14)]]
        pts = [(p[0], c3[1] + rr * r * math.sin(2 * math.pi * i / 14), p[2]) for i, p in enumerate(pts)]
        colr = tuple(min(255, v * kk) for v in hx(crown))
        ch_list.append(face(pts, None, (0, 0, -1), flat=fogged(colr, c3)))

def far_objects():
    ch = []
    for (x, z, h, r) in [(-14, 30, 7, 2.2), (-6, 34, 8, 2.6), (22, 26, 7.5, 2.4), (30, 38, 9, 3), (4, 42, 8, 2.8),
                         (-24, 22, 6.5, 2.2), (14, 40, 7, 2.4)]:
        tree(x, z, h, r, ch)
    # grid poles receding toward the left vanishing point, cables sagging between them
    fogged(mix(hx(GRASS), (40, 60, 35), 0.45), POLE_P)
    prev = None
    for (px, pz) in reversed(POLES):
        t = POLE_H / LIGHT[1]
        P = (px, 0, pz)
        ch += lines([(px, 0.01, pz), (px - LIGHT[0] * t, 0.01, pz - LIGHT[2] * t)], fogged(mix(hx(GRASS), (40, 60, 35), 0.45), P), 2)
        ch += box(px - 0.14, px + 0.14, 0, POLE_H, pz - 0.14, pz + 0.14, POLE)
        ch += box(px - 0.9, px + 0.9, POLE_H - 0.6, POLE_H - 0.45, pz - 0.08, pz + 0.08, "#5d4b3d")
        for dx in (-0.7, 0.7):
            ch += box(px + dx - 0.06, px + dx + 0.06, POLE_H - 0.45, POLE_H - 0.25, pz - 0.06, pz + 0.06, "#e8e8e8")
        if prev:
            for dx in (-0.7, 0.7):
                ch += lines(bezier3((prev[0] + dx, POLE_H - 0.28, prev[1]), (px + dx, POLE_H - 0.28, pz), 0.9, 8),
                            fogged("#3c3f45", (px, 6, (pz + prev[1]) / 2)), 1)
        prev = (px, pz)
    # and on, out of the picture
    px, pz = POLES[-1]
    for dx in (-0.7, 0.7):
        ch += lines(bezier3((px + dx, POLE_H - 0.28, pz), (-5.6 + dx, POLE_H - 0.28, 80), 1.2, 8), fogged("#3c3f45", (-5, 6, 70)), 1)
    return ch

# ================================================================ SHADOWS ON THE GROUND
def ground_shadows():
    """Cast shadows on the grass, then the parts that fall on the terrace and the driveway."""
    ch = []
    occ = [HOUSE_PTS, box_pts(GX0, GX1, 0, GT, GZ0, GZ1), HP_PTS]
    big = (-60, 80, -40, 80)
    ch += shadow_faces(occ, 'y', 0.015, big, GRASS, (0, 1, 0))
    ch += shadow_faces(occ, 'y', 0.016, (HX0 - 0.2, HX1, -2.2, 0), PAVE, (0, 1, 0))
    ch += shadow_faces(occ, 'y', 0.016, (GX0, GX1, -12, GZ0), DRIVE, (0, 1, 0))
    ch += shadow_faces(occ, 'y', 0.09, (HPX0 - 0.25, HPX1 + 0.1, HPZ0 - 0.25, HPZ1 + 0.25), "#cfcac2", (0, 1, 0))
    return ch

# ================================================================ GARAGE (drawn before the house)
def garage():
    ch = []
    ii = 0.9   # interior light
    BW = GZ1 - WT                                   # back wall inner face
    RW = GX1 - WT                                   # right wall inner face
    ch.append(face([(GX0, 0.12, GZ0), (GX0, 0.12, GZ1), (GX1, 0.12, GZ1), (GX1, 0.12, GZ0)], GARFLOOR, (0, 1, 0), recv=True))
    g_occ = [HOUSE_PTS, GL_PTS, GROOF_PTS]
    ch += shadow_faces(g_occ, 'y', 0.12, (GX0 + WT, RW, GZ0, BW), GARFLOOR, (0, 1, 0))
    # ambient occlusion where the floor meets the back and right walls
    ch.append(face([(GX0, 0.121, BW - 0.5), (GX0, 0.121, BW), (RW, 0.121, BW), (RW, 0.121, BW - 0.5)], GARFLOOR, (0, 1, 0), ii * 0.88))
    ch.append(face([(RW - 0.45, 0.122, GZ0), (RW - 0.45, 0.122, BW), (RW, 0.122, BW), (RW, 0.122, GZ0)], GARFLOOR, (0, 1, 0), ii * 0.9))
    ch.append(face([(GX0, 0.12, BW), (RW, 0.12, BW), (RW, GH, BW), (GX0, GH, BW)], GARWALL, (0, 0, -1), ii))
    ch.append(face([(RW, 0.12, GZ0), (RW, GT, GZ0), (RW, GT, GZC), (RW, GH, GZC), (RW, GH, BW), (RW, 0.12, BW)], GARWALL, (-1, 0, 0), recv=True))
    ch += shadow_faces(g_occ, 'x', RW, (0.12, GT, GZ0, BW), GARWALL, (-1, 0, 0))
    # parking bay: painted lines (always there; the "No car" state shows them bare)
    bay = [(CAR_X0 - 0.35, CAR_Z0 - 0.3), (CAR_X0 - 0.35, CAR_Z1 + 0.5), (CAR_X1 + 0.35, CAR_Z1 + 0.5), (CAR_X1 + 0.35, CAR_Z0 - 0.3)]
    ch += lines([(bay[0][0], 0.125, bay[0][1]), (bay[1][0], 0.125, bay[1][1]), (bay[2][0], 0.125, bay[2][1]), (bay[3][0], 0.125, bay[3][1])],
                shade("#e9c23c", (0, 1, 0), (11, 0, 0)), 3)
    # wallbox on the right wall: a box with a lit LED
    x0, x1, y0, y1, z0, z1 = WB_B
    ch += box(x0, x1, y0, y1, z0, z1, WB, dev=0)
    ch.append(face([(x0 - 0.001, y1 - 0.14, z0 + 0.12), (x0 - 0.001, y1 - 0.14, z1 - 0.12), (x0 - 0.001, y1 - 0.08, z1 - 0.12), (x0 - 0.001, y1 - 0.08, z0 + 0.12)],
                   None, (-1, 0, 0), flat=WB_LED, dev=0))
    return ch

def car():
    """The car, parked nose-in: lower body, tapered cabin, wheels, lights; plus its contact shadow."""
    ch = []
    x0, x1, z0, z1 = CAR_X0, CAR_X1, CAR_Z0, CAR_Z1
    yb0, yb1 = 0.32, 0.92
    # contact shadow on the garage floor
    ch.append(face([(x0 - 0.12, 0.13, z0 - 0.1), (x0 - 0.12, 0.13, z1 + 0.1), (x1 + 0.25, 0.13, z1 + 0.15), (x1 + 0.25, 0.13, z0 - 0.05)],
                   None, (0, 1, 0), flat=shade("#8a857e", (0, 1, 0), (11, 0, 0), lit=False)))
    # far-side wheels peek out below the body (right side is hidden, left side drawn after the body)
    # body
    ch += box(x0, x1, yb0, yb1, z0, z1, CAR, dev=0, faces=["-x", "-z", "+y"])
    # tail lights and plate on the rear face
    ch.append(face([(x0 + 0.08, 0.72, z0 - 0.003), (x0 + 0.08, 0.84, z0 - 0.003), (x0 + 0.45, 0.84, z0 - 0.003), (x0 + 0.45, 0.72, z0 - 0.003)], None, (0, 0, -1), flat="#e0322b", dev=0))
    ch.append(face([(x1 - 0.45, 0.72, z0 - 0.003), (x1 - 0.45, 0.84, z0 - 0.003), (x1 - 0.08, 0.84, z0 - 0.003), (x1 - 0.08, 0.72, z0 - 0.003)], None, (0, 0, -1), flat="#e0322b", dev=0))
    ch.append(face([(x0 + 0.7, 0.45, z0 - 0.003), (x0 + 0.7, 0.6, z0 - 0.003), (x1 - 0.7, 0.6, z0 - 0.003), (x1 - 0.7, 0.45, z0 - 0.003)], None, (0, 0, -1), flat="#f4f4f0", dev=0))
    # cabin: trapezoid prism on the body (rear screen slopes, side windows)
    ci = 0.18; ya, yc = yb1, 1.5
    za, zb, zc, zd = z0 + 0.55, z0 + 1.2, z1 - 1.55, z1 - 1.0     # rear foot, rear top, front top, front foot
    rear = [(x0 + 0.05, ya, za), (x1 - 0.05, ya, za), (x1 - ci, yc, zb), (x0 + ci, yc, zb)]
    ch.append(face(rear, CAR_GLASS, None, dev=0))
    left = [(x0 + 0.05, ya, za), (x0 + ci, yc, zb), (x0 + ci, yc, zc), (x0 + 0.05, ya, zd)]
    ch.append(face(left, CAR_GLASS, None, dev=0))
    roof = [(x0 + ci, yc, zb), (x1 - ci, yc, zb), (x1 - ci, yc, zc), (x0 + ci, yc, zc)]
    ch.append(face(roof, CAR, (0, 1, 0), dev=0))
    # B-pillar on the side glass
    zm = (zb + zc) / 2
    ch.append(face([(x0 + 0.08, ya, zm - 0.07), (x0 + ci - 0.01, yc, zm - 0.07), (x0 + ci - 0.01, yc, zm + 0.07), (x0 + 0.08, ya, zm + 0.07)], CAR, (-1, 0.35, 0), dev=0))
    # wheels on the left side: dark discs with a lighter hub
    for zw in (z0 + 0.8, z1 - 0.85):
        ch.append(face(circle3((x0 - 0.02, 0.36, zw), 0.34, 'x', 14), TYRE, (-1, 0, 0), dev=0))
        ch.append(face(circle3((x0 - 0.03, 0.36, zw), 0.17, 'x', 10), "#b9bec6", (-1, 0, 0), dev=0))
    return ch

def garage_shell():
    """Garage roof: only its back part stays (cut at Z=GZC so the car shows from above); its left
    wall's lit outer face in front of the house; every cut face in poché; the house's shadow."""
    ch = []
    roof_top = [(GX0, GT, GZC), (GX0, GT, GZ1), (GX1, GT, GZ1), (GX1, GT, GZC)]
    ch.append(face(roof_top, "#9aa0a8", (0, 1, 0), recv=True))
    ch += shadow_faces([HOUSE_PTS], 'y', GT, (GX0, GX1, GZC, GZ1), "#9aa0a8", (0, 1, 0))
    ch.append(face([(GX0, GH, GZC), (GX0, GT, GZC), (GX1, GT, GZC), (GX1, GH, GZC)], None, (0, 0, -1), flat=POCHE))
    ch += lines([(GX0, GT, GZC - 0.005), (GX1, GT, GZC - 0.005)], POCHE_EDGE, 1)
    # left wall: outer face (lit, in front of the house), its top, its cut
    ch.append(face([(GX0, 0, GZ0), (GX0, 0, HZ0), (GX0, GT, HZ0), (GX0, GT, GZ0)], PLASTER, (-1, 0, 0), recv=True))
    ch.append(face([(GX0 - 0.01, 0, GZ0), (GX0 - 0.01, 0, HZ0), (GX0 - 0.01, 0.45, HZ0), (GX0 - 0.01, 0.45, GZ0)], "#c9c1b5", (-1, 0, 0), recv=True))
    ch += shadow_faces([HOUSE_PTS], 'x', GX0, (0, GT, GZ0, HZ0), PLASTER, (-1, 0, 0), offset=0.012)
    ch.append(face([(GX0, GT, GZ0), (GX0, GT, GZC), (GX0 + WT, GT, GZC), (GX0 + WT, GT, GZ0)], "#9aa0a8", (0, 1, 0)))
    ch.append(face([(GX0, 0, GZ0), (GX0, GT, GZ0), (GX0 + WT, GT, GZ0), (GX0 + WT, 0, GZ0)], None, (0, 0, -1), flat=POCHE))
    # right wall: its top in front of the cut, and its cut face
    ch.append(face([(GX1 - WT, GT, GZ0), (GX1 - WT, GT, GZC), (GX1, GT, GZC), (GX1, GT, GZ0)], "#9aa0a8", (0, 1, 0)))
    ch.append(face([(GX1 - WT, 0, GZ0), (GX1 - WT, GT, GZ0), (GX1, GT, GZ0), (GX1, 0, GZ0)], None, (0, 0, -1), flat=POCHE))
    ch.append(face([(GX0, 0, GZ0), (GX0, 0.12, GZ0), (GX1, 0.12, GZ0), (GX1, 0, GZ0)], None, (0, 0, -1), flat=POCHE))
    return ch

# ================================================================ HOUSE
def room_floor(y, ii, wood, zone_loops=None):
    ch = []
    x0, x1 = HX0 + WT, HX1 - WT
    ch.append(face([(x0, y, HZ0), (x0, y, HZ1 - WT), (x1, y, HZ1 - WT), (x1, y, HZ0)], wood, (0, 1, 0), ii))
    # floorboards receding to the left vanishing point (lines along Z)
    for k in range(1, 12):
        x = x0 + (x1 - x0) * k / 12
        ch += lines([(x, y + 0.002, HZ0), (x, y + 0.002, HZ1 - WT)], shade(wood, (0, 1, 0), (x, y, 3), ii * 0.9), 1)
    # ambient occlusion bands along the back and right walls
    ch.append(face([(x0, y + 0.003, HZ1 - WT - 0.45), (x0, y + 0.003, HZ1 - WT), (x1, y + 0.003, HZ1 - WT), (x1, y + 0.003, HZ1 - WT - 0.45)], wood, (0, 1, 0), ii * 0.86))
    ch.append(face([(x1 - 0.4, y + 0.004, HZ0), (x1 - 0.4, y + 0.004, HZ1 - WT), (x1, y + 0.004, HZ1 - WT), (x1, y + 0.004, HZ0)], wood, (0, 1, 0), ii * 0.88))
    return ch

def loops(y, x0, x1, z0, z1, key, wood):
    """Underfloor heating loops in the screed: a serpentine on the floor, hot when the zone runs."""
    pts = []; n = 7
    for i in range(n):
        x = x0 + (x1 - x0) * i / (n - 1)
        pts += [(x, y + 0.006, z0), (x, y + 0.006, z1)] if i % 2 == 0 else [(x, y + 0.006, z1), (x, y + 0.006, z0)]
    out = []
    for seg in screen_line(pts):
        for i in range(0, len(seg) - 1, 15):
            s = seg[i:i + 16]
            out.append({"type": "line", "points": s,
                        "class": [ccls(shade(wood, (0, 1, 0), (x0, y, z0), 0.8), "stroke"), {"$": "view", "eq": 1, "then": ccls(LOOP_IDLE, "stroke")},
                                  {"expr": f"view * {key}", "eq": 1, "then": ccls(LOOP_HOT, "stroke")}, lw(2)]})
    return out

def back_wall(y0, y1, ii, col, windows=()):
    ch = []
    x0, x1, z = HX0 + WT, HX1 - WT, HZ1 - WT
    ch.append(face([(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], col, (0, 0, -1), ii))
    # skirting shadow
    ch.append(face([(x0, y0, z - 0.002), (x1, y0, z - 0.002), (x1, y0 + 0.12, z - 0.002), (x0, y0 + 0.12, z - 0.002)], col, (0, 0, -1), ii * 0.85))
    for (wx0, wx1, wy0, wy1) in windows:
        # reveal (depth of the opening), then the glass showing the bright outside
        ch.append(face([(wx0, wy0, z), (wx1, wy0, z), (wx1, wy1, z), (wx0, wy1, z)], col, (0, 0, -1), ii * 0.8))
        ch.append(face([(wx0 + 0.12, wy0, z + 0.001), (wx1, wy0, z + 0.001), (wx1, wy1 - 0.12, z + 0.001), (wx0 + 0.12, wy1 - 0.12, z + 0.001)], None, (0, 0, -1), flat=GLASS_IN))
        ch += lines([((wx0 + wx1) / 2 + 0.06, wy0, z - 0.001), ((wx0 + wx1) / 2 + 0.06, wy1 - 0.12, z - 0.001)], "#f4f1ea", 2)
    return ch

def right_wall(y0, y1, ii, col):
    x = HX1 - WT
    ch = [face([(x, y0, HZ0), (x, y1, HZ0), (x, y1, HZ1 - WT), (x, y0, HZ1 - WT)], col, (-1, 0, 0), ii)]
    ch.append(face([(x - 0.002, y0, HZ0), (x - 0.002, y0 + 0.12, HZ0), (x - 0.002, y0 + 0.12, HZ1 - WT), (x - 0.002, y0, HZ1 - WT)], col, (-1, 0, 0), ii * 0.85))
    return ch

def ground_floor():
    ch = []
    ii = 0.92
    ch += room_floor(FL0, ii, WOOD1)
    ch += back_wall(FL0, S1A, ii, INWALL, windows=[(2.0, 3.6, 1.0, 2.4), (5.0, 6.6, 1.0, 2.4)])
    ch += right_wall(FL0, S1A, ii, INWALL2)
    ch += loops(FL0, 2.4, 6.6, 0.6, 4.6, "z1_on", WOOD1)
    # rug and sofa (zone 1 is the living room)
    ch.append(face([(3.0, FL0 + 0.01, 1.4), (3.0, FL0 + 0.01, 3.8), (6.0, FL0 + 0.01, 3.8), (6.0, FL0 + 0.01, 1.4)], RUG, (0, 1, 0), ii))
    ch += box(3.0, 6.0, FL0, 0.55, 5.25, 6.1, SOFA, ii)
    ch += box(3.0, 6.0, 0.55, 1.0, 5.85, 6.2, SOFA, ii)
    ch += box(2.75, 3.0, FL0, 0.8, 5.25, 6.2, SOFA, ii)
    ch += box(6.0, 6.25, FL0, 0.8, 5.25, 6.2, SOFA, ii)
    # utility corner: battery on the floor, inverter on the right wall (energy devices)
    x0, x1, y0, y1, z0, z1 = BAT_B
    ch.append(face([(x0 - 0.1, FL0 + 0.012, z0 - 0.1), (x0 - 0.1, FL0 + 0.012, z1 + 0.05), (x1, FL0 + 0.012, z1 + 0.05), (x1, FL0 + 0.012, z0 - 0.1)], WOOD1, (0, 1, 0), ii * 0.75))
    ch += box(x0, x1, y0, y1, z0, z1, BAT, ii, dev=0, cols={"+y": BAT_TOP})
    # state of charge: five LED bars on the battery's front face, lit from the bottom up
    for i in range(5):
        ya = 0.32 + i * 0.14; yb = ya + 0.09
        q = [(7.45, ya, z0 - 0.003), (7.45, yb, z0 - 0.003), (8.05, yb, z0 - 0.003), (8.05, ya, z0 - 0.003)]
        ch.append(face(q, None, (0, 0, -1), flat="#0d5f57", dev=0))
        ch.append(face(q, None, (0, 0, -1), flat="#a6f7dc", hidden={"expr": f"(bat_pct < {20 * i + 10}) + (view != 0)"}))
    x0, x1, y0, y1, z0, z1 = INV_B
    ch += box(x0, x1, y0, y1, z0, z1, INV, ii, dev=0)
    ch.append(face([(x0 - 0.001, y0 + 0.08, z0), (x0 - 0.001, y0 + 0.08, z1), (x0 - 0.001, y0 + 0.16, z1), (x0 - 0.001, y0 + 0.16, z0)], None, (-1, 0, 0), flat=INV_ACC, dev=0))
    # hot-water tank (heat device): a shaded cylinder with a red band, in the front-left corner
    return ch

def first_slab():
    """The floor between the storeys: top (= upper floor), cut section in front."""
    ch = []
    return ch

def upper_floor():
    ch = []
    ii = 0.95
    ch += room_floor(S1B, ii, WOOD2)
    ch += back_wall(S1B, S2A, ii, INWALL, windows=[(2.2, 3.8, 4.0, 5.3), (5.6, 7.2, 4.0, 5.3)])
    ch += right_wall(S1B, S2A, ii, INWALL2)
    ch += loops(S1B, 2.0, 5.0, 0.6, 3.4, "z2_on", WOOD2)
    # hot-water tank (heat device) upstairs in the front-left corner: a shaded cylinder with a red band
    cx, cz = TANK_C
    ch.append(face(circle3((cx + 0.1, S1B + 0.012, cz + 0.08), TANK_R + 0.06, 'y', 14), WOOD2, (0, 1, 0), ii * 0.72))
    ch += cylinder(cx, cz, TANK_R, S1B, S1B + TANK_H, TANK, dev=1, interior=ii, top="#e9e9e6")
    ch += cylinder(cx, cz, TANK_R + 0.005, S1B + 1.25, S1B + 1.35, TANK_BAND, dev=1, interior=ii)[:-1]
    # bed against the back wall, floor lamp (the home's load, glowing)
    ch += box(4.9, 7.4, S1B, S1B + 0.45, 3.9, 6.2, BED, ii, cols={"+y": BED_COVER})
    ch += box(4.9, 7.4, S1B, S1B + 0.95, 6.0, 6.2, "#b98f6a", ii)
    lx, lz = 1.4, 5.3
    ch.append(face(circle3((lx, S1B + 0.005, lz), 0.2, 'y', 10), "#4a4d55", (0, 1, 0), ii))
    ch += lines([(lx, S1B, lz), (lx, S1B + 1.35, lz)], "#4a4d55", 2)
    ch += cylinder(lx, lz, 0.24, S1B + 1.3, S1B + 1.6, LAMP_SHADE, interior=1.1, strips=5, top="#fff1c9")
    return ch

def sections():
    """Everything the cut plane Z=0 slices, in poché, plus the slab front edges."""
    ch = []
    P = lambda x0, x1, y0, y1: face([(x0, y0, 0), (x0, y1, 0), (x1, y1, 0), (x1, y0, 0)], None, (0, 0, -1), flat=POCHE)
    ch.append(P(HX0, HX1, -0.02, FL0))                  # ground slab
    ch.append(P(HX0, HX1, S1A, S1B))                    # first slab
    ch.append(P(HX0, HX1, S2A, S2B))                    # ceiling slab
    ch.append(P(HX0, HX0 + WT, 0, S2B))                 # left wall
    ch.append(P(HX1 - WT, HX1, 0, S2B))                 # right wall
    # a thin light edge on top of each cut slab: the cut catches the light
    for y in (FL0, S1B, S2B):
        ch += lines([(HX0, y, -0.005), (HX1, y, -0.005)], POCHE_EDGE, 1)
    return ch

def left_facade():
    """The lit gable end (X=0, facing the sun): plaster wall, windows with reveals, gable triangle."""
    ch = []
    wall = [(HX0, 0, HZ0), (HX0, 0, HZ1), (HX0, EAVE, HZ1), (HX0, RIDGE - 0.25, ZR), (HX0, EAVE, HZ0)]
    ch.append(face(wall, PLASTER, (-1, 0, 0), recv=True))
    # plinth band
    ch.append(face([(HX0 - 0.01, 0, HZ0), (HX0 - 0.01, 0, HZ1), (HX0 - 0.01, 0.45, HZ1), (HX0 - 0.01, 0.45, HZ0)], "#c9c1b5", (-1, 0, 0), recv=True))
    ch += shadow_faces([HP_PTS], 'x', HX0, (0, 0.45, HZ0, HZ1), "#c9c1b5", (-1, 0, 0), offset=0.015)
    ch += shadow_faces([HP_PTS], 'x', HX0, (0.45, EAVE, HZ0, HZ1), PLASTER, (-1, 0, 0), offset=0.015)
    # windows: the reveal's lit side is the far jamb, the head casts a shadow onto the glass
    for (z0, z1, y0, y1) in [(3.6, 5.2, 1.0, 2.3), (3.6, 5.2, 3.9, 5.2), (1.3, 2.5, 4.1, 5.2)]:
        d = 0.18
        ch.append(face([(HX0, y0, z0), (HX0, y0, z1), (HX0, y1, z1), (HX0, y1, z0)], "#3e4b5a", (-1, 0, 0)))
        ch.append(face([(HX0 + d, y0, z0 + 0.0), (HX0 + d, y0, z1), (HX0 + d, y1 - 0.18, z1), (HX0 + d, y1 - 0.18, z0)], GLASS, (-1, 0, 0)))
        ch.append(face([(HX0 + d, y0 + (y1 - y0) * 0.55, z0), (HX0 + d, y0 + (y1 - y0) * 0.55, z1), (HX0 + d, y1 - 0.18, z1), (HX0 + d, y1 - 0.18, z0)], "#c8def0", (-1, 0, 0)))
        # far jamb (faces -Z... the camera sees the jamb at z1 facing -Z)
        ch.append(face([(HX0, y0, z1), (HX0 + d, y0, z1), (HX0 + d, y1, z1), (HX0, y1, z1)], PLASTER, (0, 0, -1)))
        # sill
        ch += box(HX0 - 0.08, HX0 + 0.02, y0 - 0.06, y0, z0 - 0.06, z1 + 0.06, "#d9d3c9")
        ch += lines([(HX0 + d - 0.01, y0, (z0 + z1) / 2), (HX0 + d - 0.01, y1 - 0.18, (z0 + z1) / 2)], "#f4f1ea", 2)
    # downpipe at the back corner
    ch += box(HX0 - 0.12, HX0 - 0.02, 0, EAVE, HZ1 - 0.25, HZ1 - 0.15, "#8e949c")
    return ch

def roof():
    """Gable roof (ridge along X), front slope toward the camera with eight solar panels."""
    ch = []
    x0, x1 = HX0 - OVH, HX1 + OVH
    ze, ye = HZ0 - OVH, EAVE - OVH * (RIDGE - EAVE) / (ZR - HZ0)
    # left verge: the roof's thickness seen on the gable side
    th = 0.22
    verge = [(x0, ye, ze), (x0, RIDGE, ZR), (x0, RIDGE + th, ZR), (x0, ye + th, ze)]
    ch.append(face(verge, FASCIA, (-1, 0, 0)))
    back_verge = [(x0, RIDGE, ZR), (x0, ye, HZ1 + OVH), (x0, ye + th, HZ1 + OVH), (x0, RIDGE + th, ZR)]
    ch.append(face(back_verge, FASCIA, (-1, 0, 0)))
    # chimney on the back slope: drawn before the front slope, which hides its foot
    ch += box(6.9, 7.5, RIDGE - 0.6, RIDGE + 0.9, ZR + 0.6, ZR + 1.2, "#b46a4f")
    ch += box(6.85, 7.55, RIDGE + 0.9, RIDGE + 1.0, ZR + 0.55, ZR + 1.25, "#8e5a47")
    # front slope
    slope = [(x0, ye + th, ze), (x0, RIDGE + th, ZR), (x1, RIDGE + th, ZR), (x1, ye + th, ze)]
    n = norm(cross(sub(slope[1], slope[0]), sub(slope[3], slope[0])))
    if n[1] < 0: n = mul(n, -1)
    ch.append(face(slope, ROOF, n))
    # tile courses: lines along X, receding to the right vanishing point
    for k in range(1, 9):
        t = k / 9
        p = lambda xx, t=t: (xx, ye + th + (RIDGE - ye) * t + 0.002, ze + (ZR - ze) * t)
        ch += lines([p(x0), p(x1)], shade(ROOF, n, p(4), 0.85), 1)
    # ridge cap and fascia
    ch += box(x0, x1, RIDGE + th - 0.02, RIDGE + th + 0.1, ZR - 0.12, ZR + 0.12, "#4a505b")
    ch.append(face([(x0, ye, ze), (x0, ye + th, ze), (x1, ye + th, ze), (x1, ye, ze)], FASCIA, (0, 0, -1)))
    # gutter
    ch += box(x0, x1, ye - 0.12, ye + 0.02, ze - 0.14, ze, "#9aa1aa")
    # solar panels: 2 rows x 4, raised 8 cm on the slope, frame + cells
    def on_slope(xx, t, lift=0.08):
        return (xx, ye + th + (RIDGE - ye) * t + lift * n[1], ze + (ZR - ze) * t + lift * n[2])
    cols = [(0.55, 2.4), (2.55, 4.4), (4.55, 6.4), (6.55, 8.4)]
    rows = [(0.16, 0.5), (0.54, 0.88)]
    for (a, b) in cols:
        for (s, e) in rows:
            # panel edge (thickness) on the lower side
            ch.append(face([on_slope(a, s, 0.0), on_slope(b, s, 0.0), on_slope(b, s, 0.08), on_slope(a, s, 0.08)], "#2b2f36", (0, 0, -1), dev=0))
            ch.append(face([on_slope(a, s), on_slope(a, e), on_slope(b, e), on_slope(b, s)], PANEL_FRAME, n, dev=0))
            ch.append(face([on_slope(a + 0.06, s + 0.02), on_slope(a + 0.06, e - 0.02), on_slope(b - 0.06, e - 0.02), on_slope(b - 0.06, s + 0.02)], PANEL, n, dev=0))
            # sky reflection: a lighter wedge across the upper part of each panel
            ch.append(face([on_slope(a + 0.06, e - 0.02), on_slope(b - 0.06, e - 0.02), on_slope(b - 0.06, s + (e - s) * 0.62)],
                           "#3a64ad", n, dev=0))
            for k in (1, 2):
                xx = a + (b - a) * k / 3
                ch += lines([on_slope(xx, s + 0.02, 0.081), on_slope(xx, e - 0.02, 0.081)], shade(PANEL_CELL, n, (xx, 6, 1)), 1, dev=0)
            m = (s + e) / 2
            ch += lines([on_slope(a + 0.06, m, 0.081), on_slope(b - 0.06, m, 0.081)], shade(PANEL_CELL, n, (a, 6, 1)), 1, dev=0)
    return ch

def heat_pump():
    """Outdoor unit on its pad beside the lit gable: casing, fan grille (an ellipse in perspective)."""
    ch = []
    ch += box(HPX0, HPX1, 0.08, HPH, HPZ0, HPZ1, HP, dev=1)
    zc = (HPZ0 + HPZ1) / 2 + 0.15; yc = 0.08 + HPH * 0.5
    ch.append(face(circle3((HPX0 - 0.002, yc, zc), 0.42, 'x', 16), HP_GRILLE, (-1, 0, 0), dev=1))
    ch.append(face(circle3((HPX0 - 0.004, yc, zc), 0.12, 'x', 10), HP_FAN, (-1, 0, 0), dev=1))
    for a in range(3):
        t = a * 2 * math.pi / 3
        p0 = (HPX0 - 0.005, yc + 0.12 * math.sin(t), zc + 0.12 * math.cos(t))
        p1 = (HPX0 - 0.005, yc + 0.36 * math.sin(t + 0.5), zc + 0.36 * math.cos(t + 0.5))
        ch += lines([p0, p1], shade("#8a9099", (-1, 0, 0), p0), 2, dev=1)
    # side vents on the front face
    for k in range(4):
        y = 0.3 + k * 0.18
        ch += lines([(HPX0 + 0.12, y, HPZ0 - 0.003), (HPX1 - 0.12, y, HPZ0 - 0.003)], shade("#9aa0a8", (0, 0, -1), (HPX0, y, HPZ0)), 1, dev=1)
    return ch

# ================================================================ FLOWS
STEP = [("thin", "{k} >= 2", 2), ("mid", "({k} < 2) + ({k} >= 6)", 4), ("thick", "{k} < 6", 6)]

def flow(fid, path, key, col, gate, heads, ref=None):
    """A pipe/cable along a 3D path: dark casing, coloured core, highlight; three power steps.
    heads: [(tip3, dir3, normal3, hidden)] arrowheads modelled flat on the surface the pipe runs on."""
    ch = []
    dark = tohex(mix(hx(col), (20, 22, 28), 0.45)); light = tohex(mix(hx(col), (255, 255, 255), 0.55))
    for name, hid, wpx in STEP:
        h = {"expr": hid.format(k=key)}
        for seg in screen_line(path):
            for i in range(0, len(seg) - 1, 15):
                s = seg[i:i + 16]
                ch.append({"type": "line", "points": s, "class": [ccls(dark, "stroke"), lw(wpx + 2)], "hidden": h})
                ch.append({"type": "line", "points": s, "class": [ccls(col, "stroke"), lw(wpx)], "hidden": h})
                off = [[round(p[0] - 0.12 * wpx / W * 100 * 0.9, 2), round(p[1] - 0.25 * wpx / H * 100, 2)] for p in s]
                ch.append({"type": "line", "points": off, "class": [ccls(light, "stroke"), lw(max(1, round(wpx * 0.3)))], "hidden": h})
        for (tip, d, nrm, hh) in heads:
            size = {"thin": 0.32, "mid": 0.42, "thick": 0.55}[name]
            d = norm(d); side = norm(cross(d, nrm))
            base = sub(tip, mul(d, size * 1.25))
            tri = [tip, add(base, mul(side, size * 0.75)), add(base, mul(side, -size * 0.75))]
            pts = screen_poly(tri)
            if not pts: continue
            hidden = h if hh is None else {"expr": f"({hid.format(k=key)}) + ({hh})"}
            ch.append({"type": "polygon", "points": pts, "class": ccls(col), "hidden": hidden,
                       "style": {"stroke_color": dark, "stroke_width": 1}})
    return grp(fid, ch, {"expr": gate})[0]

# ================================================================ assemble
scene = []
scene += sky_and_ground()
scene += grp("hills", hills())
scene += grp("ground_grid", grid())
scene += grp("site", site() + far_objects() + ground_shadows())
scene += grp("garage", garage())
scene += grp("car", car(), {"$": "ev_present", "eq": 0})
scene += grp("garshell", garage_shell())
scene += grp("gf", ground_floor())
scene += grp("uf", upper_floor())
scene += grp("shell", left_facade() + sections())
scene += grp("roof", roof())
scene += grp("hp_unit", heat_pump())

# ================================================================ FLOWS (3D paths, metres)
ENERGY_C = {"sun": "#f2a900", "grid_in": "#e5484d", "grid_out": "#2f9e44", "bat": "#0ea5a0", "home": "#ff7d1a", "ev": "#2f80ed"}
HEAT_C = "#e8503a"
Zs = -0.03                                   # just in front of the cut plane: pipes run on the poché
up, dn = (0, 1, 0), (0, -1, 0)
NZ = (0, 0, -1); NX = (-1, 0, 0); NY = (0, 1, 0)

ix0, ix1, iy0, iy1, iz0, iz1 = INV_B
INV_TOP = ((ix0 + ix1) / 2, iy1, (iz0 + iz1) / 2)
bx0, bx1, by0, by1, bz0, bz1 = BAT_B

# solar: from the array down the roof to the eave, then down the right wall's cut face into the inverter
ye_ = EAVE - OVH * (RIDGE - EAVE) / (ZR - HZ0)
def slope_pt(x, t, lift=0.1):
    return (x, ye_ + 0.22 + (RIDGE - ye_) * t + lift, -OVH + (ZR + OVH) * t)
pv_path = [slope_pt(8.4, 0.33), slope_pt(8.85, 0.33), slope_pt(8.85, 0.02), (8.85, ye_ + 0.1, Zs - 0.42), (8.85, S2B, Zs), (8.85, iy1 + 0.02, Zs)]
f_pv = flow("f_pv", pv_path, "pv_kw", ENERGY_C["sun"], "pv_kw < 0.05",
            [((8.85, iy1 + 0.02, Zs), dn, NZ, None)])

# grid: pole -> gable (overhead), down the lit gable, along the gable to the front, along the first slab's cut to the inverter
px, pz = POLES[0]
GA = (HX0 - 0.05, 6.15, 3.0)
grid_path = bezier3((px + 0.7, POLE_H - 0.28, pz), GA, 0.7, 10) + [(HX0 - 0.03, 3.0, 3.0), (HX0 - 0.03, 3.0, Zs), (8.45, 3.0, Zs), (8.45, iy1 + 0.02, Zs)]
f_grid = flow("f_grid", grid_path, "grid_kw", ENERGY_C["grid_in"], "(grid_kw < 0.05) + (grid_dir != 1)",
              [((8.45, iy1 + 0.02, Zs), dn, NZ, None)])
grid_out_path = list(reversed(grid_path))
f_grid_x = flow("f_grid_x", grid_out_path, "grid_kw", ENERGY_C["grid_out"], "(grid_kw < 0.05) + (grid_dir != -1)",
                [((px + 0.7, POLE_H - 0.28, pz), sub((px + 0.7, POLE_H - 0.28, pz), GA), NZ, None)])

# battery: inverter's left face <-> top of the battery
bat_path = [(ix0, 1.55, 0.5), (7.75, 1.55, 0.5), (7.75, by1 + 0.02, 0.5)]
f_bat = flow("f_bat", bat_path, "bat_kw", ENERGY_C["bat"], "bat_kw < 0.05",
             [((7.75, by1 + 0.02, 0.5), dn, NZ, "bat_dir != 1"), ((ix0 - 0.02, 1.55, 0.5), (1, 0, 0), NZ, "bat_dir == 1")])

# home: inverter down to the floor, then left along the ground slab's cut face into the house
trunk = [(8.85, iy0 - 0.02, Zs), (8.85, FL0 - 0.04, Zs)]
home_path = trunk + [(1.2, FL0 - 0.04, Zs)]
f_home = flow("f_home", home_path, "home_kw", ENERGY_C["home"], "home_kw < 0.05",
              [((0.9, FL0 - 0.04, Zs), (-1, 0, 0), NZ, None)])
# car: the same trunk, right along the house slab, forward along the garage's left wall foot,
# right along the garage slab's cut, up the right wall's cut, into the wallbox
wx0, wx1, wy0, wy1, wz0, wz1 = WB_B
WBY = (wy0 + wy1) / 2
ev_path = trunk + [(GX0 - 0.03, FL0 - 0.04, Zs), (GX0 - 0.03, 0.06, GZ0 - 0.03), (GX1 - 0.15, 0.06, GZ0 - 0.03),
                   (GX1 - 0.15, WBY, GZ0 - 0.03), (wx0 - 0.02, WBY, GZ0 + 0.05), (wx0 - 0.02, WBY, wz0 - 0.02)]
EV_CHG = "ev_present * ev_plugged * ev_kw < 0.05"
f_ev = flow("f_ev", ev_path, "ev_kw", ENERGY_C["ev"], EV_CHG,
            [((wx0 - 0.02, WBY, wz0 - 0.02), (0, 0, 1), NX, None)])
# charge cable from the wallbox to the port at the car's rear right: drawn when plugged in
PORT = (CAR_X1 - 0.12, 0.8, CAR_Z0 - 0.02)
cable_pts = bezier3((wx0 - 0.03, wy0 + 0.05, (wz0 + wz1) / 2), PORT, 0.75, 12)
cable = grp("cable", lines(cable_pts, "#1d2129", 3), {"expr": "ev_present * ev_plugged < 1"})[0]
f_car = flow("f_car", cable_pts, "ev_kw", ENERGY_C["ev"], EV_CHG,
             [(PORT, sub(PORT, cable_pts[-3]), NZ, None)])

# heat: the outdoor unit -> along the terrace edge -> the left wall's cut -> zones and tank
HP_OUT = ((HPX0 + HPX1) / 2, 0.35, HPZ0 - 0.02)
hp_trunk = [HP_OUT, (HP_OUT[0], 0.35, -0.25), (0.15, 0.35, -0.25), (0.15, 0.35, Zs)]
z1_path = hp_trunk + [(0.15, FL0 + 0.05, Zs), (2.4, FL0 + 0.05, Zs), (2.4, FL0 + 0.02, 0.55)]
z2_path = hp_trunk + [(0.15, S1B + 0.05, Zs), (2.0, S1B + 0.03, Zs), (2.0, S1B + 0.02, 0.55)]
TKY = S1B + 0.45
tk_path = hp_trunk + [(0.15, TKY, Zs), (TANK_C[0], TKY, Zs), (TANK_C[0], TKY, TANK_C[1] - TANK_R - 0.05)]
HG = "hp_on * {} < 1"
f_z1 = flow("f_z1", z1_path, "hp_kw", HEAT_C, HG.format("z1_on"), [((2.4, FL0 + 0.02, 0.6), (0, 0, 1), NY, None)])
f_z2 = flow("f_z2", z2_path, "hp_kw", HEAT_C, HG.format("z2_on"), [((2.0, S1B + 0.02, 0.6), (0, 0, 1), NY, None)])
f_tk = flow("f_tk", tk_path, "hp_kw", HEAT_C, HG.format("dhw_on"),
            [((TANK_C[0], TKY, TANK_C[1] - TANK_R - 0.02), (0, 0, 1), NX, None)])

# ================================================================ LABELS, LEADERS, HEADER
CL.update({
    "card": {"background_color": "#ffffff", "background_opacity": 90, "border_radius": "1mm",
             "border_color": "#b8c2ce", "border_width": 1, "padding": "0.6mm"},
    "v": {"font": "body", "color": "#141c26", "text_align": "end", "when": {"wide": {"font": "title"}}},
    "u": {"font": "caption", "color": "#4a5768", "when": {"wide": {"font": "label"}}},
    "n": {"font": "caption", "color": "#4a5768", "when": {"wide": {"font": "label"}}},
    "lead": {"stroke_color": "#3b4654", "stroke_width": 1},
    "dot": {"background_color": "#141c26", "border_radius": "1mm", "border_color": "#ffffff", "border_width": 1},
    "tab": {"background_color": "#ffffff", "background_opacity": 85, "border_radius": "4mm", "color": "#1b2735",
            "border_color": "#b8c2ce", "border_width": 1,
            "while": [{"state": "pressed", "background_color": "#1b2735", "color": "#ffffff"}]},
    "tab_on": {"background_color": "#1b2735", "background_opacity": 100, "color": "#ffffff", "border_color": "#1b2735"},
    "tabt": {"font": "label", "when": {"wide": {"font": "body"}}},
    "hero": {"background_color": "#ffffff", "background_opacity": 88, "border_radius": "1.5mm", "padding": "0.8mm",
             "border_color": "#b8c2ce", "border_width": 1},
    "hnum": {"font": "numeral"},
    "h_ok": {"color": "#23843a"}, "h_bad": {"color": "#d43a3f"},
    "hw": {"font": "body", "when": {"wide": {"font": "title"}}},
    "hs": {"font": "caption", "color": "#4a5768", "when": {"wide": {"font": "label"}}},
    "hz": {"font": "numeral", "color": "#141c26", "text_align": "end"},
})

def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}
def vrow(rid, value, unit, hidden=None):
    r = {"type": "row", "gap": "0.5mm", "align": "end", "padding": 0, "children": [
        {"type": "label", "id": rid, "class": "v", "text": value},
        {"type": "label", "class": "u", "text": unit}]}
    if hidden is not None: r["hidden"] = hidden
    return r
def name(text, lid=None, hidden=None):
    n = {"type": "label", "class": "n", "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n
def card(cid, at_px, rows, align="start", hidden=None):
    n = {"type": "col", "id": cid, "class": "card", "gap": 0, "align": align,
         "at": [round(at_px[0] / W * 100, 2), round(at_px[1] / H * 100, 2)], "children": rows}
    if hidden is not None: n["hidden"] = hidden
    return n
def leader(frm_px, anchor3, hidden=None):
    a = proj(anchor3)
    ch = [{"type": "line", "points": [pct(frm_px), pct(a)], "class": "lead"},
          {"type": "box", "class": "dot", "at": pct(a), "width": 6, "height": 6}]
    return ch

# readings for the energy view: each card sits in free space with a short leader to its device
def vrow2(parts, hidden=None):
    ch = []
    for rid, value, unit in parts:
        ch += [{"type": "label", "id": rid, "class": "v", "text": value}, {"type": "label", "class": "u", "text": unit}]
    r = {"type": "row", "gap": "0.5mm", "align": "end", "padding": 0, "children": ch}
    for k in range(2, len(ch), 2): ch[k] = dict(ch[k], style={"padding": 0})
    if hidden is not None: r["hidden"] = hidden
    return r

e_cards = [
    card("c_pv", (436, 86), [vrow("pv", num("pv_kw", 0, 99.9), "kW"), name("Solar")]),
    card("c_grid", (38, 200), [name("Grid", "gridname"), name({"$": "grid_dir", "eq": 1, "then": "importing", "else": "exporting"}, "gridst")]),
    card("c_inv", (359, 210), [vrow("inv", num("inv_kw", 0, 99.9), "kW"), name("Inverter")]),
    card("c_bat", (222, 207), [vrow2([("batp", num("bat_pct", 0, 100, 1), "%"), ("batk", num("bat_kw", 0, 99.9), "kW")]),
                               name({"$": "bat_dir", "eq": 1, "then": "Battery charging", "else": "Battery discharging"}, "batst")]),
    card("c_home", (178, 296), [{"type": "row", "gap": "1.2mm", "align": "end", "padding": 0, "children": [
        vrow("home", num("home_kw", 0, 99.9), "kW"), name("Home")]}]),
    card("c_ev", (432, 150), [
        vrow("evkw", num("ev_kw", 0, 22), "kW", {"expr": EV_CHG}),
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%", {"$": "ev_present", "eq": 0}),
        name("Car charging", "ev_chg", {"expr": EV_CHG}),
        name("Car plugged in", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        name("Car unplugged", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}),
        name("No car", "ev_none", {"$": "ev_present", "eq": 1})]),
]
e_leads = []
e_leads += leader((412, 84), (7.9, 7.45, 2.65))
e_leads += leader((38, 186), (POLES[0][0], 3.0, POLES[0][1]))
e_leads += leader((328, 204), (ix0, 1.68, 0.45))
e_leads += leader((262, 212), (bx0, 0.62, 0.55))
e_leads += leader((168, 282), (1.1, FL0 - 0.1, Zs))
e_leads_g = {"type": "shapes", "id": "e_leads", "width": "100%", "height": "100%", "at": [50, 50], "children": e_leads}
ev_lead = {"type": "shapes", "id": "ev_lead", "width": "100%", "height": "100%", "at": [50, 50],
           "hidden": {"$": "ev_present", "eq": 0}, "children": leader((420, 178), (11.9, 1.5, -1.3))}
nocar_lead = {"type": "shapes", "id": "nocar_lead", "width": "100%", "height": "100%", "at": [50, 50],
              "hidden": {"$": "ev_present", "eq": 1}, "children": leader((420, 162), (12.75, 0.13, -1.9))}

h_cards = [
    card("c_hp", (38, 205), [vrow("hp", num("hp_kw", 0, 99.9), "kW"), name("Heat pump"),
                             name({"$": "hp_on", "eq": 1, "then": "running", "else": "off"}, "hpst")]),
    card("c_dhw", (38, 122), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), name("Hot water")]),
    card("c_z2", (434, 116), [name("Zone 2"), name({"$": "z2_on", "eq": 1, "then": "heating", "else": "idle"}, "z2st"),
                             vrow("z2sp", num("z2_sp", 5, 35), "°C set")]),
    card("c_z1", (262, 300), [{"type": "row", "gap": "1.2mm", "align": "end", "padding": 0, "children": [
        name("Zone 1"), name({"$": "z1_on", "eq": 1, "then": "heating", "else": "idle"}, "z1st"),
        vrow("z1sp", num("z1_sp", 5, 35), "°C set")]}]),
]
h_leads = []
h_leads += leader((60, 226), (HPX0, 0.8, (HPZ0 + HPZ1) / 2))
h_leads += leader((64, 122), (TANK_C[0] - TANK_R * 0.7, S1B + 1.58, TANK_C[1] - TANK_R * 0.7))
h_leads += leader((408, 118), (6.6, S1B + 0.02, 1.4))
h_leads += leader((262, 287), (5.6, FL0 + 0.02, 1.2))
h_leads_g = {"type": "shapes", "id": "h_leads", "width": "100%", "height": "100%", "at": [50, 50], "children": h_leads}

def tab(tid, text, v, wmm):
    return {"type": "box", "id": tid, "width": f"{wmm}mm", "height": "7mm", "when": {"wide": {"width": f"{round(wmm * 1.35)}mm"}},
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [{"type": "label", "class": "tabt", "text": text, "at": [50, 50]}]}

hero_e = {"type": "row", "id": "hero_e", "class": "hero", "gap": "1mm", "align": "center",
          "hidden": {"$": "view", "ne": 0}, "children": [
    {"type": "col", "gap": 0, "align": "end", "padding": 0, "children": [
        {"type": "label", "id": "hero_word", "class": ["hw", {"$": "grid_dir", "eq": 1, "then": "h_bad", "else": "h_ok"}],
         "text": {"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}},
        {"type": "label", "id": "hero_sub", "class": "hs",
         "text": {"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}}]},
    {"type": "label", "id": "gridkw", "class": ["hnum", {"$": "grid_dir", "eq": 1, "then": "h_bad", "else": "h_ok"}],
     "text": num("grid_kw", 0, 99.9)},
    {"type": "label", "class": ["hw", {"$": "grid_dir", "eq": 1, "then": "h_bad", "else": "h_ok"}], "text": "kW"}]}

def zone_hero(zid, n, key):
    return {"type": "col", "gap": 0, "align": "end", "padding": 0, "children": [
        {"type": "label", "class": "hs", "text": f"Zone {n} · °C"},
        {"type": "label", "id": zid, "class": "hz", "text": num(key, 0, 99.9)}]}
hero_h = {"type": "row", "id": "hero_h", "class": "hero", "gap": "2.5mm", "align": "center",
          "hidden": {"$": "view", "ne": 1}, "children": [zone_hero("z1t", "1", "z1_t"), zone_hero("z2t", "2", "z2_t")]}

header = {"type": "row", "id": "header", "width": "fill", "height": "hug", "padding": "1.5mm",
          "gap": "1.5mm", "align": "start", "children": [
              tab("tab_e", "Energy", 0, 12), tab("tab_h", "Heat pump", 1, 17),
              {"type": "spacer", "width": "fill"}, hero_e, hero_h]}

energy = {"type": "box", "id": "energy", "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
          "hidden": {"$": "view", "ne": 0},
          "children": [f_grid, f_grid_x, f_pv, f_bat, f_home, f_ev, cable, f_car, e_leads_g, ev_lead, nocar_lead] + e_cards}
heat = {"type": "box", "id": "heat", "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
        "hidden": {"$": "view", "ne": 1},
        "children": [f_z1, f_z2, f_tk, h_leads_g] + h_cards}

# the charge cable belongs to the car, not the view: keep it in the scene in both views
energy["children"].remove(cable)
scene.insert(scene.index(next(g for g in scene if g.get("id", "").startswith("garshell"))), cable)

doc = {"lumilang": 1, "id": "perspective_house", "classes": CL,
       "root": {"type": "box", "id": "root", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background_color": "#dce6ef"},
                "children": scene + [energy, heat, {"type": "col", "id": "hud", "at": [50, 50], "width": "100%", "height": "100%",
                                                     "padding": 0, "children": [header]}]}}


__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))

