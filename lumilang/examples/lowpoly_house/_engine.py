"""Tiny flat-shaded 3D engine that emits LumiLang polygons.

World: metres, x right, y up, z away from the viewer.  One directional light.
Every face is projected with a perspective camera, back-faces are culled, the
face is flat-shaded from the light (Lambert + ambient, warm key / cool fill),
the shade is quantised to a step so faces of one material share a class, and
the result is a 3-4 point LumiLang polygon in percent of the 480x320 stage.
Shadows are cast onto horizontal receiver planes (convex), clipped per receiver
face and drawn in the receiver's own shadowed colour (no opacity on polygons).
"""
import math

W, H = 480.0, 320.0

def sub(a, b): return (a[0] - b[0], a[1] - b[1], a[2] - b[2])
def add(a, b): return (a[0] + b[0], a[1] + b[1], a[2] + b[2])
def mul(a, k): return (a[0] * k, a[1] * k, a[2] * k)
def dot(a, b): return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]
def cross(a, b): return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])
def norm(a):
    l = math.sqrt(dot(a, a)) or 1.0
    return (a[0] / l, a[1] / l, a[2] / l)
def centroid(ps):
    n = len(ps)
    return tuple(math.fsum(p[i] for p in ps) / n for i in range(3))   # fsum: sum() rounds differently before Python 3.12 (#9)

def hx(c): return tuple(int(c[i:i + 2], 16) for i in (1, 3, 5))
def tohex(rgb): return "#%02x%02x%02x" % tuple(max(0, min(255, int(round(v)))) for v in rgb)
def mix(a, b, t): return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))

X = lambda px: round(px / W * 100, 2)
Y = lambda py: round(py / H * 100, 2)


class Camera:
    def __init__(self, eye, target, scale, cx, cy, mirror=False):
        self.eye, self.scale, self.cx, self.cy = eye, scale, cx, cy
        self.m = -1 if mirror else 1
        self.f = norm(sub(target, eye))
        self.r = norm(cross((0, 1, 0), self.f))
        self.u = cross(self.f, self.r)

    def cam(self, p):
        d = sub(p, self.eye)
        return dot(d, self.r), dot(d, self.u), dot(d, self.f)

    def proj(self, p):
        x, y, z = self.cam(p)
        return (self.cx + self.m * self.scale * x / z, self.cy - self.scale * y / z)

    def depth(self, p):
        return self.cam(p)[2]


class Shader:
    """Lambert with a warm key light and a cool sky fill, quantised."""
    def __init__(self, light, amb=0.42, dif=0.70, step=0.05,
                 warm=(255, 236, 200), cool=(120, 140, 200)):
        self.L = norm(light)
        self.amb, self.dif, self.step, self.warm, self.cool = amb, dif, step, warm, cool

    def level(self, n):
        lam = max(0.0, dot(n, self.L))
        sky = 0.5 + 0.5 * n[1]                     # faces looking up get more sky fill
        i = self.amb * (0.75 + 0.25 * sky) + self.dif * lam
        return round(round(i / self.step) * self.step, 2)

    def level_shadow(self, n):
        sky = 0.5 + 0.5 * n[1]
        i = self.amb * (0.75 + 0.25 * sky)
        return round(round(i / self.step) * self.step, 2)

    def colour(self, base, i):
        b = hx(base)
        c = tuple(v * i for v in b)
        if i > self.amb + 0.15:                     # lit side drifts warm
            c = mix(c, self.warm, min(0.18, (i - self.amb) * 0.18))
        else:                                       # shade side drifts cool
            c = mix(c, self.cool, 0.10)
        return tohex(c)


class Face:
    def __init__(self, pts, mat, normal=None, cull=True, flat=None):
        self.pts, self.mat, self.cull, self.flat = pts, mat, cull, flat
        if normal is None:
            a, b, c = pts[0], pts[1], pts[2]
            normal = norm(cross(sub(b, a), sub(c, a)))
        self.n = normal


class Obj:
    """A convex-ish solid or a flat sheet.  hidden: LumiLang condition for its group."""
    def __init__(self, name, faces, hidden=None, view=None, shadow=False, order=None):
        self.name, self.faces, self.hidden, self.view, self.shadow = name, faces, hidden, view, shadow

    def outward(self):
        c = centroid([p for f in self.faces for p in f.pts])
        for f in self.faces:
            fc = centroid(f.pts)
            if dot(f.n, sub(fc, c)) < 0:
                f.n = mul(f.n, -1)
        return self


# ------------------------------------------------------------------ solids
def box(x0, x1, y0, y1, z0, z1, mat, mats=None):
    """Axis box; mats may override per side: dict(top, bottom, front, back, left, right)."""
    m = dict(top=mat, bottom=mat, front=mat, back=mat, left=mat, right=mat)
    if mats: m.update(mats)
    P = lambda x, y, z: (x, y, z)
    return [
        Face([P(x0, y1, z0), P(x1, y1, z0), P(x1, y1, z1), P(x0, y1, z1)], m["top"], (0, 1, 0)),
        Face([P(x0, y0, z0), P(x0, y0, z1), P(x1, y0, z1), P(x1, y0, z0)], m["bottom"], (0, -1, 0)),
        Face([P(x0, y0, z0), P(x1, y0, z0), P(x1, y1, z0), P(x0, y1, z0)], m["front"], (0, 0, -1)),
        Face([P(x0, y0, z1), P(x0, y1, z1), P(x1, y1, z1), P(x1, y0, z1)], m["back"], (0, 0, 1)),
        Face([P(x0, y0, z0), P(x0, y1, z0), P(x0, y1, z1), P(x0, y0, z1)], m["left"], (-1, 0, 0)),
        Face([P(x1, y0, z0), P(x1, y0, z1), P(x1, y1, z1), P(x1, y1, z0)], m["right"], (1, 0, 0)),
    ]

def prism(base, y0, y1, mat, top=None, nfn=None):
    """Vertical prism over a convex xz polygon (list of (x, z))."""
    c = (sum(p[0] for p in base) / len(base), sum(p[1] for p in base) / len(base))
    fs = [Face([(x, y1, z) for x, z in base], top or mat, (0, 1, 0)),
          Face([(x, y0, z) for x, z in base], mat, (0, -1, 0))]
    n = len(base)
    for i in range(n):
        (ax, az), (bx, bz) = base[i], base[(i + 1) % n]
        nn = norm((bz - az, 0, -(bx - ax)))
        mx, mz = (ax + bx) / 2 - c[0], (az + bz) / 2 - c[1]
        if nn[0] * mx + nn[2] * mz < 0: nn = mul(nn, -1)
        fs.append(Face([(ax, y0, az), (bx, y0, bz), (bx, y1, bz), (ax, y1, az)], mat, nn))
    return fs

def ngon(cx, cz, r, n, rot=0.0):
    return [(cx + r * math.cos(rot + 2 * math.pi * i / n), cz + r * math.sin(rot + 2 * math.pi * i / n)) for i in range(n)]

def cylinder_x(cx, cy, cz, r, x0, x1, n, mat, capmat=None):
    """Cylinder along x (wheels): n-gon in the yz plane."""
    ring = [(cy + r * math.cos(2 * math.pi * i / n + math.pi / n), cz + r * math.sin(2 * math.pi * i / n + math.pi / n)) for i in range(n)]
    fs = [Face([(x0, y, z) for y, z in ring], capmat or mat, (-1, 0, 0)),
          Face([(x1, y, z) for y, z in ring], capmat or mat, (1, 0, 0))]
    for i in range(n):
        (ay, az), (by, bz) = ring[i], ring[(i + 1) % n]
        my, mz = (ay + by) / 2 - cy, (az + bz) / 2 - cz
        fs.append(Face([(x0, ay, az), (x1, ay, az), (x1, by, bz), (x0, by, bz)], mat, norm((0, my, mz))))
    return fs

def cone(cx, cz, y0, y1, r, n, mat, rot=0.0, bottom=True):
    ring = ngon(cx, cz, r, n, rot)
    apex = (cx, y1, cz)
    fs = []
    for i in range(n):
        a, b = ring[i], ring[(i + 1) % n]
        pa, pb = (a[0], y0, a[1]), (b[0], y0, b[1])
        nn = norm(cross(sub(pb, pa), sub(apex, pa)))
        mid = ((a[0] + b[0]) / 2 - cx, 0, (a[1] + b[1]) / 2 - cz)
        if dot(nn, mid) < 0: nn = mul(nn, -1)
        fs.append(Face([pa, pb, apex], mat, nn))
    if bottom:
        fs.append(Face([(x, y0, z) for x, z in ring], mat, (0, -1, 0)))
    return fs

def sphere(c, r, mat, rings=3, segs=6, rot=0.0):
    """Low-poly UV sphere: triangles at the poles, quads between."""
    cx, cy, cz = c
    def P(i, j):
        th = math.pi * i / rings
        ph = 2 * math.pi * j / segs + rot + (0.5 * 2 * math.pi / segs if i % 2 else 0)
        return (cx + r * math.sin(th) * math.cos(ph), cy + r * math.cos(th), cz + r * math.sin(th) * math.sin(ph))
    fs = []
    for i in range(rings):
        for j in range(segs):
            a, b, cc, d = P(i, j), P(i, j + 1), P(i + 1, j + 1), P(i + 1, j)
            if i == 0: pts = [a, cc, d]
            elif i == rings - 1: pts = [a, b, d]
            else: pts = [a, b, cc, d]
            n = norm(sub(centroid(pts), c))
            fs.append(Face(pts, mat, n))
    return fs


# ------------------------------------------------------------------ 2D helpers
def hull(points):
    pts = sorted(set((round(p[0], 4), round(p[1], 4)) for p in points))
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

def clip(subject, clipper):
    """Sutherland-Hodgman: convex clipper, both CCW or both CW lists of (x, z)."""
    def area(poly):
        return sum(poly[i][0] * poly[(i + 1) % len(poly)][1] - poly[(i + 1) % len(poly)][0] * poly[i][1] for i in range(len(poly)))
    if area(clipper) < 0: clipper = clipper[::-1]
    out = subject
    for i in range(len(clipper)):
        a, b = clipper[i], clipper[(i + 1) % len(clipper)]
        inp, out = out, []
        if not inp: break
        def inside(p, b=b, a=a): return (b[0] - a[0]) * (p[1] - a[1]) - (b[1] - a[1]) * (p[0] - a[0]) >= 0
        def inter(p, q, a=a, b=b):
            x1, y1, x2, y2 = p[0], p[1], q[0], q[1]
            x3, y3, x4, y4 = a[0], a[1], b[0], b[1]
            den = (x1 - x2) * (y3 - y4) - (y1 - y2) * (x3 - x4)
            if abs(den) < 1e-12: return q
            t = ((x1 - x3) * (y3 - y4) - (y1 - y3) * (x3 - x4)) / den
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

def shadow_poly(obj_faces, L, h):
    pts = []
    for f in obj_faces:
        for p in f.pts:
            if p[1] < h - 1e-6: p = (p[0], h, p[2])
            t = (p[1] - h) / L[1]
            pts.append((p[0] - L[0] * t, p[2] - L[2] * t))
    return hull(pts)
