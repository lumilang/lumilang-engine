"""Tiny 3D toolkit for the diorama: 2:1 isometric projection, flat-shaded faces from one
light, cast shadows onto the ground and onto chosen walls, convex clipping, and emitters
that turn 3D faces into LumiLang `shapes` children (percent of a 480x320 stage)."""
import math

W, H = 480.0, 320.0            # base stage in px; the stage keeps this 3:2 aspect on every board
C30 = math.cos(math.radians(30))
S, OX, OY = 12.0, 200.0, 70.0  # px per world unit and screen origin; set by fit()

# one light for everything: direction TO the light (front-left, high)
_L = (-0.30, 0.55, 0.78)
_n = math.sqrt(sum(v * v for v in _L))
LIGHT = tuple(v / _n for v in _L)
# shadow offset per unit of height on the ground (light travels along -LIGHT)
SHX, SHY = LIGHT[0] / LIGHT[2], LIGHT[1] / LIGHT[2]   # subtract h*SH from x,y
VIEW = (1.0, 1.0, 1.0)

def proj(p):
    x, y, z = p
    return (OX + (x - y) * C30 * S, OY + (x + y) * 0.5 * S - z * S)

def pct(q):
    return [round(min(100, max(0, q[0] / W * 100)), 2), round(min(100, max(0, q[1] / H * 100)), 2)]

def P(p):
    return pct(proj(p))

# ------------------------------------------------------------------ colour
def hx(c):
    c = c.lstrip("#"); return [int(c[i:i + 2], 16) for i in (0, 2, 4)]

def tohex(rgb):
    return "#" + "".join("%02x" % max(0, min(255, int(round(v)))) for v in rgb)

def mix(a, b, t):
    a, b = hx(a), hx(b); return tohex([a[i] + (b[i] - a[i]) * t for i in range(3)])

SHADE_TINT = "#3b3566"     # shadows lean cool violet, like a clay set under a warm key light

def lit(base, n):
    """Face colour for a face of `base` material with outward normal n."""
    k = max(0.0, sum(n[i] * LIGHT[i] for i in range(3)) / math.sqrt(sum(v * v for v in n)))
    if k >= 0.72:                                   # top-ish: lift toward warm white
        return mix(base, "#fff8ec", (k - 0.72) * 0.9)
    return mix(base, SHADE_TINT, (0.72 - k) * 0.62)

def shadow_of(base, amount=0.42):
    return mix(base, SHADE_TINT, amount)

# ------------------------------------------------------------------ 2D helpers
def cross2(o, a, b):
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])

def hull(pts):
    pts = sorted(set((round(p[0], 4), round(p[1], 4)) for p in pts))
    if len(pts) < 3: return pts
    lo, up = [], []
    for p in pts:
        while len(lo) >= 2 and cross2(lo[-2], lo[-1], p) <= 0: lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(up) >= 2 and cross2(up[-2], up[-1], p) <= 0: up.pop()
        up.append(p)
    return lo[:-1] + up[:-1]

def clip(subject, clipper):
    """Sutherland-Hodgman: subject polygon clipped by a convex clipper (both CCW or both CW is not
    required: the clipper's orientation is detected)."""
    if not subject: return []
    area = sum(cross2((0, 0), clipper[i], clipper[(i + 1) % len(clipper)]) for i in range(len(clipper)))
    sgn = 1 if area > 0 else -1
    out = list(subject)
    for i in range(len(clipper)):
        a, b = clipper[i], clipper[(i + 1) % len(clipper)]
        inp, out = out, []
        if not inp: break
        def inside(p, a=a, b=b): return sgn * cross2(a, b, p) >= -1e-9
        def inter(p, q, a=a, b=b):
            x1, y1, x2, y2 = p[0], p[1], q[0], q[1]
            x3, y3, x4, y4 = a[0], a[1], b[0], b[1]
            d = (x1 - x2) * (y3 - y4) - (y1 - y2) * (x3 - x4)
            t = ((x1 - x3) * (y3 - y4) - (y1 - y3) * (x3 - x4)) / d
            return (x1 + t * (x2 - x1), y1 + t * (y2 - y1))
        s = inp[-1]
        for e in inp:
            if inside(e):
                if not inside(s): out.append(inter(s, e))
                out.append(e)
            elif inside(s):
                out.append(inter(s, e))
            s = e
    return out

def area2(poly):
    return abs(sum(cross2((0, 0), poly[i], poly[(i + 1) % len(poly)]) for i in range(len(poly)))) / 2

def simplify(poly, maxn=16):
    poly = [p for i, p in enumerate(poly) if i == 0 or abs(p[0] - poly[i - 1][0]) + abs(p[1] - poly[i - 1][1]) > 1e-6]
    while len(poly) > maxn:
        best, bi = None, 0
        for i in range(len(poly)):
            a, b, c = poly[i - 1], poly[i], poly[(i + 1) % len(poly)]
            ar = abs(cross2(a, b, c))
            if best is None or ar < best: best, bi = ar, i
        poly.pop(bi)
    return poly

# ------------------------------------------------------------------ emitters
class Sink:
    """Collects shapes children and dedupes fill/stroke colours into classes."""
    def __init__(self, classes, prefix):
        self.classes, self.prefix, self.items = classes, prefix, []

    def fill_cls(self, col):
        name = "f" + col.lstrip("#")
        self.classes.setdefault(name, {"fill-color": col})
        return name

    def poly2(self, pts2, col, hidden=None, stroke=None):
        pts2 = simplify([tuple(p) for p in pts2])
        if len(pts2) < 3: return
        pp = [pct(q) for q in pts2]
        if len(set(map(tuple, pp))) < 3: return
        n = {"type": "polygon", "class": self.fill_cls(col), "points": pp}
        if stroke:
            n["style"] = {"stroke-color": stroke[0], "stroke-width": stroke[1]}
        if hidden is not None: n["hidden"] = hidden
        self.items.append(n)

    def face(self, pts3, col, hidden=None, stroke=None):
        self.poly2([proj(p) for p in pts3], col, hidden, stroke)

    def line(self, pts3, col, width, hidden=None):
        width = max(1, int(round(width)))
        pts = [P(p) for p in pts3]
        name = "l%s_%s" % (col.lstrip("#"), str(width).replace(".", "_"))
        self.classes.setdefault(name, {"stroke-color": col, "stroke-width": width})
        node = {"type": "line", "class": name, "points": pts}
        if hidden is not None: node["hidden"] = hidden
        self.items.append(node)

    def line_px(self, pts2, col, width, hidden=None):
        width = max(1, int(round(width)))
        name = "l%s_%s" % (col.lstrip("#"), width)
        self.classes.setdefault(name, {"stroke-color": col, "stroke-width": width})
        n = {"type": "line", "class": name, "points": [pct(q) for q in pts2]}
        if hidden is not None: n["hidden"] = hidden
        self.items.append(n)

    def box2(self, cx, cy, w, h, col, radius=None, opacity=None, hidden=None):
        """An axis-aligned screen box (percent sizes must be whole numbers)."""
        style = {"background-color": col}
        if radius: style["border-radius"] = radius
        if opacity is not None: style["opacity"] = opacity
        name = "b%s_%s_%s" % (col.lstrip("#"), radius or 0, opacity or 0)
        name = name.replace(".", "_").replace("%", "p")
        self.classes.setdefault(name, style)
        n = {"type": "box", "class": name, "at": pct((cx, cy)), "width": "%d%%" % max(1, round(w / W * 100)),
             "height": "%d%%" % max(1, round(h / H * 100))}
        if hidden is not None: n["hidden"] = hidden
        self.items.append(n)

# ------------------------------------------------------------------ solids
def visible(n):
    return sum(n[i] * VIEW[i] for i in range(3)) > 1e-9

def cuboid_faces(x0, x1, y0, y1, z0, z1):
    """(points, outward normal) for every face of an axis-aligned box; culling keeps the
    three the viewer sees (top, +y on the left, +x on the right)."""
    return [
        ([(x0, y0, z1), (x0, y1, z1), (x1, y1, z1), (x1, y0, z1)], (0, 0, 1)),
        ([(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)], (0, 1, 0)),
        ([(x1, y0, z0), (x1, y0, z1), (x1, y1, z1), (x1, y1, z0)], (1, 0, 0)),
        ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
        ([(x0, y0, z0), (x0, y1, z0), (x0, y1, z1), (x0, y0, z1)], (-1, 0, 0)),
        ([(x0, y0, z0), (x0, y1, z0), (x1, y1, z0), (x1, y0, z0)], (0, 0, -1)),
    ]

def solid(sink, faces, base, hidden=None, colours=None):
    """Draw the visible faces of a convex solid, each lit by its own normal."""
    for i, (f, n) in enumerate(faces):
        if not visible(n): continue
        col = (colours or {}).get(i) or lit(base, n)
        sink.face(f, col, hidden)

def cuboid(sink, x0, x1, y0, y1, z0, z1, base, hidden=None, colours=None, bevel=False):
    solid(sink, cuboid_faces(x0, x1, y0, y1, z0, z1), base, hidden, colours)
    if bevel:
        # clay: the two near top edges catch the light as a thin bright rim
        rim = mix(lit(base, (0, 0, 1)), "#ffffff", 0.5)
        sink.line([(x0, y1, z1), (x1, y1, z1), (x1, y0, z1)], rim, 1, hidden)

def ground_shadow(pts3, z_ground=0.0):
    """Shadow footprint (ground xy) of a set of 3D points."""
    return hull([(x - (z - z_ground) * SHX, y - (z - z_ground) * SHY) for x, y, z in pts3])

def wall_shadow_y(pts3, wy):
    """Shadow on the vertical plane y = wy of points standing in front of it (y > wy):
    returns (x, z) pairs of the hull. A ray goes along -LIGHT: y decreases."""
    out = []
    for x, y, z in pts3:
        t = (y - wy) / LIGHT[1]          # how far toward the light we walk back... along -LIGHT
        out.append((x - t * LIGHT[0], z - t * LIGHT[2]))
    return hull(out)

def wall_shadow_x(pts3, wx):
    """Shadow on the plane x = wx of points with x < wx (light travels +x)."""
    out = []
    for x, y, z in pts3:
        t = (wx - x) / (-LIGHT[0])
        out.append((y - t * LIGHT[1], z - t * LIGHT[2]))
    return hull(out)

def box_pts(x0, x1, y0, y1, z0, z1):
    return [(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]

def ellipse_pts(cx, cy, cz, r, plane="z", n=16, start=0, end=360, rz=None):
    """Points of a circle of radius r in a world plane: 'z' (horizontal), 'y' (wall facing +y),
    'x' (wall facing +x)."""
    out = []
    for i in range(n):
        a = math.radians(start + (end - start) * i / (n - (0 if end - start < 360 else 0)))
        ca, sa = math.cos(a) * r, math.sin(a) * (rz or r)
        if plane == "z": out.append((cx + ca, cy + sa, cz))
        elif plane == "y": out.append((cx + ca, cy, cz + sa))
        else: out.append((cx, cy + ca, cz + sa))
    return out

def cylinder(sink, cx, cy, z0, z1, r, base, bands=5, hidden=None, top_col=None):
    """Vertical cylinder: the visible side as `bands` vertical strips, each lit by its own normal
    (LumiLang has no gradient on polygons, so a curved surface is a fan of flat strips), and the top
    as a 16-gon."""
    # visible half: normals with n.VIEW > 0 -> angles from 135 to 315 deg in xy... view (1,1): visible
    # side faces have normal angle between -45 and 135 degrees.
    a0, a1 = -45.0, 135.0
    for i in range(bands):
        t0 = math.radians(a0 + (a1 - a0) * i / bands)
        t1 = math.radians(a0 + (a1 - a0) * (i + 1) / bands)
        tm = (t0 + t1) / 2
        n = (math.cos(tm), math.sin(tm), 0)
        col = lit(base, n)
        sub = 3
        top = [(cx + r * math.cos(t0 + (t1 - t0) * k / sub), cy + r * math.sin(t0 + (t1 - t0) * k / sub), z1) for k in range(sub + 1)]
        bot = [(x, y, z0) for x, y, _ in top]
        sink.face(top + bot[::-1], col, hidden)
    sink.face(ellipse_pts(cx, cy, z1, r), top_col or lit(base, (0, 0, 1)), hidden)

def sphere(sink, cx, cy, cz, r, base, hidden=None):
    """A clay ball: silhouette disc in the dark tone, then a lit disc offset toward the light,
    then a small highlight."""
    def disc(x, y, z, rr, col):
        c = proj((x, y, z))
        pts = [(c[0] + math.cos(math.radians(a)) * rr * S, c[1] + math.sin(math.radians(a)) * rr * S) for a in range(0, 360, 24)]
        sink.poly2(pts, col, hidden)
    disc(cx, cy, cz, r, lit(base, (1, 0, -0.2)))
    lx, ly, lz = LIGHT
    disc(cx - 0.0 + lx * r * 0.18, cy + ly * r * 0.10, cz + lz * r * 0.16, r * 0.82, lit(base, (0, 1, 0.4)))
    disc(cx + lx * r * 0.32, cy + ly * r * 0.2, cz + lz * r * 0.34, r * 0.55, lit(base, (0, 0.6, 1)))
    disc(cx + lx * r * 0.45, cy + ly * r * 0.3, cz + lz * r * 0.5, r * 0.2, mix(base, "#ffffff", 0.55))

# ------------------------------------------------------------------ flows
def _sub(a, b): return tuple(a[i] - b[i] for i in range(3))
def _add(a, b): return tuple(a[i] + b[i] for i in range(3))
def _mul(a, k): return tuple(v * k for v in a)
def _len(a): return math.sqrt(sum(v * v for v in a))
def _cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])

def seg_normal(a, b, wall):
    """Surface normal under a path segment: horizontal segments lie on the ground/top (+z) unless
    `wall` says they run on a wall; vertical ones lie on the given wall."""
    d = _sub(b, a)
    if abs(d[2]) > 1e-6 and abs(d[0]) + abs(d[1]) < 1e-6:
        return wall or (0, 1, 0)
    return wall if wall else (0, 0, 1)

def point_at(path, f):
    L = [_len(_sub(b, a)) for a, b in zip(path, path[1:])]
    t = f * sum(L)
    for i, l in enumerate(L):
        if t <= l or i == len(L) - 1:
            u = min(1, t / l) if l else 0
            return _add(path[i], _mul(_sub(path[i + 1], path[i]), u)), _mul(_sub(path[i + 1], path[i]), 1 / l), i
        t -= l

def arrow3(p, d, n, L, Wd):
    s = _cross(n, d); sl = _len(s) or 1; s = _mul(s, 1 / sl)
    p = _add(p, _mul(n, 0.04))
    tip = _add(p, _mul(d, L * 0.55))
    b = _sub(p, _mul(d, L * 0.45))
    return [tip, _add(b, _mul(s, Wd / 2)), _add(b, _mul(s, -Wd / 2))]

def offset2(pts, px):
    """Offset a screen polyline by px toward the upper-left (the light side)."""
    out = []
    for i, p in enumerate(pts):
        a = pts[max(0, i - 1)]; b = pts[min(len(pts) - 1, i + 1)]
        dx, dy = b[0] - a[0], b[1] - a[1]; l = math.hypot(dx, dy) or 1
        nx, ny = -dy / l, dx / l
        if nx + ny > 0: nx, ny = -nx, -ny
        out.append((p[0] + nx * px, p[1] + ny * px))
    return out
