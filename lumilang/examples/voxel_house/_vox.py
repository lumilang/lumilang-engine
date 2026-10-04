"""Tiny voxel engine for LumiLang: isometric cuboids -> shaded polygons in painter order.

Grid axes: x runs down-right on screen, y runs down-left, z up. The viewer sits at
+x +y +z, so a cuboid shows its top, its +x face ("r", right, in shade) and its +y
face ("l", left, lit). The sun is at the upper left (-x side): shadows fall to +x.
Screen coordinates are px on the 480x320 base board, emitted as percent of the scene."""

W, H = 480.0, 320.0
U, HZ = 9.0, 10.8          # px: half-width of a cell's top, height of one cell
OX, OY = 240.0, 120.0      # screen position of grid origin (set by the scene)

def setup(u, hz, ox, oy):
    global U, HZ, OX, OY
    U, HZ, OX, OY = u, hz, ox, oy

def S(x, y, z=0.0):
    return (OX + (x - y) * U, OY + (x + y) * U / 2 - z * HZ)

def r2(v): return round(v, 2)

def pc(p):
    x, y = p
    return [r2(min(100, max(0, x / W * 100))), r2(min(100, max(0, y / H * 100)))]

def P(pts3):
    return [pc(S(*p)) for p in pts3]

# ------------------------------------------------------------------ faces
def face_pts(b, f):
    x0, y0, z0, x1, y1, z1 = b
    if f == "t": return [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)]
    if f == "r": return [(x1, y0, z1), (x1, y1, z1), (x1, y1, z0), (x1, y0, z0)]
    if f == "l": return [(x0, y1, z1), (x1, y1, z1), (x1, y1, z0), (x0, y1, z0)]

def on_face(b, f, a0, a1, v0, v1, eps=0.0):
    """A rectangle on a face: for 'l' (a along x, v along z), 'r' (a along y, v along z),
    't' (a along x, v along y). Returns 3D points."""
    x0, y0, z0, x1, y1, z1 = b
    if f == "l": return [(a0, y1 + eps, v1), (a1, y1 + eps, v1), (a1, y1 + eps, v0), (a0, y1 + eps, v0)]
    if f == "r": return [(x1 + eps, a0, v1), (x1 + eps, a1, v1), (x1 + eps, a1, v0), (x1 + eps, a0, v0)]
    if f == "t": return [(a0, v0, z1 + eps), (a1, v0, z1 + eps), (a1, v1, z1 + eps), (a0, v1, z1 + eps)]

def face_map(b, f):
    """(a, v) -> 3D point on a face (same axes as on_face)."""
    x0, y0, z0, x1, y1, z1 = b
    if f == "l": return lambda a, v: (a, y1, v)
    if f == "r": return lambda a, v: (x1, a, v)
    if f == "t": return lambda a, v: (a, v, z1)

class Box:
    """A cuboid. `cls(face)` gives the class value of a face; decos are extra nodes drawn
    right after the faces (windows, seams, textures), in the same depth slot."""
    def __init__(self, x0, y0, z0, x1, y1, z1, mat, faces="tlr", view=None, hidden=None,
                 picks=None, name=""):
        self.b = (x0, y0, z0, x1, y1, z1)
        self.mat, self.faces, self.view, self.hidden, self.picks = mat, faces, view, hidden, picks or []
        self.decos = []
        self.name = name
        self.rim = "t" in faces

    def cls(self, f):
        base = f"{self.mat}_{f}"
        if self.view is None and not self.picks:
            return base
        out = [base]
        for key, op, val, then in self.picks:
            out.append({"$": key, op: val, "then": f"{then}_{f}"})
        if self.view is not None:
            out.append({"$": "view", "ne": self.view, "then": f"q_{f}"})
        return out

    def nodes(self):
        out = []
        for f in self.faces:
            n = {"type": "polygon", "points": P(face_pts(self.b, f)), "class": self.cls(f)}
            if self.hidden is not None: n["hidden"] = self.hidden
            out.append(n)
        if self.rim:
            x0, y0, z0, x1, y1, z1 = self.b
            n = {"type": "line", "points": P([(x0, y1, z1), (x1, y1, z1), (x1, y0, z1)]), "class": self.cls("h")}
            if self.hidden is not None: n["hidden"] = self.hidden
            out.append(n)
        for d in self.decos:
            d = dict(d)
            if self.hidden is not None and "hidden" not in d: d["hidden"] = self.hidden
            out.append(d)
        return out

    def deco_poly(self, pts3, cls):
        self.decos.append({"type": "polygon", "points": P(pts3), "class": cls})

    def deco_line(self, pts3, cls, width=None):
        n = {"type": "line", "points": P(pts3), "class": cls}
        if width: n["style"] = {"stroke_width": width}
        self.decos.append(n)

    def seams(self, f, axis, values, cls):
        """Serpentine seam polylines across a face: lines of constant `axis` ('a' or 'v')
        at `values`, joined along the face's border (<= 16 points each)."""
        x0, y0, z0, x1, y1, z1 = self.b
        m = face_map(self.b, f)
        ar = {"l": (x0, x1), "r": (y0, y1), "t": (x0, x1)}[f]
        vr = {"l": (z0, z1), "r": (z0, z1), "t": (y0, y1)}[f]
        vals = list(values)
        for i in range(0, len(vals), 8):
            chunk, pts = vals[i:i + 8], []
            for j, c in enumerate(chunk):
                lo, hi = (vr if axis == "a" else ar)
                ends = (lo, hi) if j % 2 == 0 else (hi, lo)
                for e in ends:
                    pts.append(m(c, e) if axis == "a" else m(e, c))
            self.deco_line(pts, cls)

def depth_sort(boxes):
    """Painter order: A before B when a separating plane puts A behind B."""
    n = len(boxes)
    def scr(b):
        x0, y0, z0, x1, y1, z1 = b.b
        xs = [S(x, y, z) for x in (x0, x1) for y in (y0, y1) for z in (z0, z1)]
        return (min(p[0] for p in xs), min(p[1] for p in xs), max(p[0] for p in xs), max(p[1] for p in xs))
    bb = [scr(b) for b in boxes]
    after = {i: set() for i in range(n)}   # i must come after these
    for i in range(n):
        for j in range(i + 1, n):
            a, c = bb[i], bb[j]
            if a[2] <= c[0] or c[2] <= a[0] or a[3] <= c[1] or c[3] <= a[1]:
                continue
            A, B = boxes[i].b, boxes[j].b
            e = 1e-6
            a_behind = A[3] <= B[0] + e or A[4] <= B[1] + e or A[5] <= B[2] + e
            b_behind = B[3] <= A[0] + e or B[4] <= A[1] + e or B[5] <= A[2] + e
            if a_behind and not b_behind: after[j].add(i)
            elif b_behind and not a_behind: after[i].add(j)
    key = lambda i: sum(boxes[i].b[:3]) + sum(boxes[i].b[3:])
    done, order = set(), []
    while len(order) < n:
        ready = [i for i in range(n) if i not in done and after[i] <= done]
        if not ready:  # cycle: break it by depth
            ready = [min((i for i in range(n) if i not in done), key=key)]
        i = min(ready, key=key)
        done.add(i); order.append(boxes[i])
    return order

# ------------------------------------------------------------------ shadows
SHX, SHY = 0.55, -0.3      # ground shift per unit of height (towards +x, a little -y)

def hull(pts):
    pts = sorted(set(pts))
    if len(pts) <= 2: return pts
    def cross(o, a, b): return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, hi = [], []
    for p in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], p) <= 0: lo.pop()
        lo.append(p)
    for p in reversed(pts):
        while len(hi) >= 2 and cross(hi[-2], hi[-1], p) <= 0: hi.pop()
        hi.append(p)
    return lo[:-1] + hi[:-1]

def shadow(x0, y0, x1, y1, h, z=0.0, base=0.0):
    """Ground shadow of a cuboid footprint whose top is h above the ground plane z."""
    pts = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    pts += [(x + SHX * h, y + SHY * h) for x, y in pts]
    return [(x, y, z) for x, y in hull(pts)]

# ------------------------------------------------------------------ moving cubes
def cube_pts():
    """Hexagon faces of a cube in its own bounding box (percent), independent of size."""
    a = 0.5 * U / (U + HZ) * 100      # top rhombus half-height
    t = [[50, 0], [100, r2(a)], [50, r2(2 * a)], [0, r2(a)]]
    l = [[0, r2(a)], [50, r2(2 * a)], [50, 100], [0, r2(100 - a)]]
    r = [[50, r2(2 * a)], [100, r2(a)], [100, r2(100 - a)], [50, 100]]
    return t, l, r

def cube_box_pct(c):
    """Bounding box of a cube of edge c (grid units), percent of the scene."""
    return 2 * c * U / W * 100, (c * U + c * HZ) / H * 100
