#!/usr/bin/env python3
"""Generate castle_house.lumi.json - DOC."""
import math
import random
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402

# ---- lib.py, the painter's own drawing kit ----

PXX, PXY = 4.8, 3.2


def r2(v):
    return round(v + 0.0, 2)


def P(pts):
    return [[r2(min(100, max(0, x))), r2(min(100, max(0, y)))] for x, y in pts]


def _h(n, hidden):
    if hidden is not None:
        n["hidden"] = hidden
    return n


def poly(pts, cls, hidden=None):
    """Polygon child of a full-scene shapes group (points in scene %)."""
    return _h({"type": "polygon", "points": P(pts), "class": cls}, hidden)


def ln(pts, cls, hidden=None, w=None):
    n = {"type": "line", "points": P(pts), "class": cls}
    if w is not None:
        n["style"] = {"stroke-width": w}
    return _h(n, hidden)


def rect(x0, y0, x1, y1, cls, hidden=None, **kw):
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)],
         "width": f"{max(1, round(x1 - x0))}%", "height": f"{max(1, round(y1 - y0))}%", "class": cls}
    n.update(kw)
    return _h(n, hidden)


def rectpx(cx, cy, wpx, hpx, cls, hidden=None, **kw):
    """Box of fixed pixel size centred at (cx, cy) %."""
    n = {"type": "box", "at": [r2(cx), r2(cy)], "width": int(round(wpx)), "height": int(round(hpx)), "class": cls}
    n.update(kw)
    return _h(n, hidden)


def rectp(x0, y0, x1, y1, cls, hidden=None):
    """Exact rectangle as a 4-point polygon (no whole-percent rounding)."""
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], cls, hidden)


def dot(cx, cy, dpx, cls, hidden=None):
    return rectpx(cx, cy, dpx, dpx, cls, hidden, style={"border-radius": int(dpx)})


def circ_pts(cx, cy, rpx, n=16, a0=0.0, ry=None):
    ry = rpx if ry is None else ry
    return [(cx + rpx * math.cos(a0 + 2 * math.pi * i / n) / PXX,
             cy + ry * math.sin(a0 + 2 * math.pi * i / n) / PXY) for i in range(n)]


MAXSH = _art.SHAPES_MAX


def shapes(sid, children, hidden=None):
    """A full-scene shapes group; over MAXSH children it becomes a box of several groups."""
    if len(children) <= MAXSH:
        n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": children}
        return _h(n, hidden)
    parts = [children[i:i + MAXSH] for i in range(0, len(children), MAXSH)]
    return group(sid, [{"type": "shapes", "id": f"{sid}_{k}", "width": "100%", "height": "100%", "at": [50, 50],
                        "children": p} for k, p in enumerate(parts)], hidden)


def group(gid, children, hidden=None):
    n = {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
         "children": children}
    return _h(n, hidden)


def head(tip, frm, cls, hidden=None, L=13, hw=7.5):
    """Arrowhead polygon with its tip at `tip`, pointing away from `frm` (both scene %)."""
    tx, ty = tip
    dx, dy = (tx - frm[0]) * PXX, (ty - frm[1]) * PXY
    d = math.hypot(dx, dy) or 1
    ux, uy = dx / d, dy / d
    bx, by = tx * PXX - ux * L, ty * PXY - uy * L
    p1 = ((bx - uy * hw) / PXX, (by + ux * hw) / PXY)
    p2 = ((bx + uy * hw) / PXX, (by - ux * hw) / PXY)
    return poly([(tx, ty), p1, p2], cls, hidden)


def trim(path, px):
    """Shorten the last segment of a polyline by px (so the line ends under the arrowhead)."""
    (x0, y0), (x1, y1) = path[-2], path[-1]
    dx, dy = (x1 - x0) * PXX, (y1 - y0) * PXY
    d = math.hypot(dx, dy) or 1
    k = max(0, (d - px)) / d
    return path[:-1] + [(x0 + (x1 - x0) * k, y0 + (y1 - y0) * k)]


def trim_start(path, px):
    return list(reversed(trim(list(reversed(path)), px)))


WEIGHTS = (("0.3mm", "0.65mm", "{k} >= 2"),
           ("0.6mm", "1.0mm", "({k} < 2) + ({k} >= 6)"),
           ("1.0mm", "1.45mm", "{k} < 6"))


def flow(fid, path, key, line_cls, edge_cls, head_cls, gate, fwd_hidden=None, rev_hidden=None,
         both=False, extra=None):
    """A flow line in three weights (thin < 2 kW, medium < 6, thick >= 6) drawn over a darker
    edge line, with an arrowhead at the end (and, with `both`, one at the start for the
    reverse direction; fwd_hidden / rev_hidden pick which head shows)."""
    ch = []
    body = trim(path, 8)
    if both:
        body = trim_start(body, 8)
    for _thin, thick, hid in WEIGHTS:
        h = {"expr": hid.format(k=key)}
        ch.append(ln(body, edge_cls, h, thick))
    for thin, _thick, hid in WEIGHTS:
        h = {"expr": hid.format(k=key)}
        ch.append(ln(body, line_cls, h, thin))
    ch.append(head(path[-1], path[-2], head_cls, fwd_hidden))
    if both:
        ch.append(head(path[0], path[1], head_cls, rev_hidden))
    if extra:
        ch += extra
    return shapes(fid, ch, {"expr": gate})


def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}


def lab(text, cls, lid=None, hidden=None, at=None, **kw):
    n = {"type": "label", "class": cls, "text": text}
    if lid:
        n["id"] = lid
    if at is not None:
        n["at"] = [r2(at[0]), r2(at[1])]
    n.update(kw)
    return _h(n, hidden)


def row(children, gap="0.6mm", align="end", hidden=None, rid=None, **kw):
    n = {"type": "row", "gap": gap, "align": align, "padding": 0, "children": children}
    if rid:
        n["id"] = rid
    n.update(kw)
    return _h(n, hidden)


def col(children, gap=0, align="center", hidden=None, cid=None, at=None, **kw):
    n = {"type": "col", "gap": gap, "align": align, "padding": 0, "children": children}
    if cid:
        n["id"] = cid
    if at is not None:
        n["at"] = [r2(at[0]), r2(at[1])]
    n.update(kw)
    return _h(n, hidden)


def strip_none(o):
    if isinstance(o, dict):
        return {k: strip_none(v) for k, v in o.items() if v is not None}
    if isinstance(o, list):
        return [strip_none(v) for v in o]
    return o


def count_nodes(o):
    if isinstance(o, dict):
        return (1 if "type" in o else 0) + sum(count_nodes(v) for v in o.values())
    if isinstance(o, list):
        return sum(count_nodes(v) for v in o)
    return 0


def _cls_names(c):
    if isinstance(c, str):
        return [c]
    if isinstance(c, list):
        return [n for x in c for n in _cls_names(x)]
    if isinstance(c, dict):
        return [n for k in ("then", "else") if isinstance(c.get(k), str) for n in [c[k]]]
    return []


def prune_classes(doc):
    """Drop paint keys a class's users never read (fill/stroke on boxes, background on polygons)."""
    use = {}

    def walk(n):
        if isinstance(n, dict):
            if "type" in n and "class" in n:
                for c in _cls_names(n["class"]):
                    use.setdefault(c, set()).add(n["type"])
            for v in n.values():
                walk(v)
        elif isinstance(n, list):
            for v in n:
                walk(v)
    walk(doc["root"])
    for name in [n for n in doc.get("classes", {}) if n not in use]:
        del doc["classes"][name]
    for name, cls in doc.get("classes", {}).items():
        t = use.get(name, set())
        if t and not (t & {"polygon", "line"}):
            for key in ("fill-color", "stroke-color", "stroke-width"):
                cls.pop(key, None)
        if t and t <= {"polygon", "line"}:
            cls.pop("background-color", None)
            if "line" not in t and "polygon" in t and "stroke-color" not in cls:
                cls.pop("stroke-width", None)


def finished(doc):
    doc = strip_none(doc)
    prune_classes(doc)
    return doc


def dashes(path, dash=7.0, gap=4.0):
    """Split a polyline (scene %) into dash segments measured in base-board px (a running stitch)."""
    segs, on, left = [], True, dash
    cur = [path[0]]
    for (x0, y0), (x1, y1) in zip(path, path[1:]):
        dx, dy = (x1 - x0) * PXX, (y1 - y0) * PXY
        L = math.hypot(dx, dy)
        t = 0.0
        while L - t > 1e-6:
            step = min(left, L - t)
            t += step
            p = (x0 + (x1 - x0) * t / L, y0 + (y1 - y0) * t / L)
            left -= step
            if on:
                cur.append(p)
            if left <= 1e-6:
                if on:
                    segs.append(cur)
                on = not on
                left = dash if on else gap
                cur = [p]
            elif on and abs(t - L) < 1e-6:
                pass
        if on:
            cur = cur  # corner: keep accumulating
    if on and len(cur) > 1:
        segs.append(cur)
    return [s for s in segs if len(s) >= 2]



# ------------------------------------------------------------------ isometric engine (2:1 dimetric)
class Iso:
    """World (x right-down, y left-down, z up) -> scene percent on the 480x320 base board.
    Visible faces of an axis box: top, +y (left-front) and +x (right-front). Light comes from the
    upper left: top brightest, +y face mid, +x face dark; shadows fall along +x (screen right)."""

    def __init__(self, ox, oy, s):
        self.ox, self.oy, self.s = ox, oy, s

    def p(self, x, y, z=0.0):
        sx = self.ox + (x - y) * self.s
        sy = self.oy + (x + y) * self.s / 2 - z * self.s
        return (sx / PXX, sy / PXY)

    def pts(self, ws):
        return [self.p(*w) for w in ws]


def hexc(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def mixc(a, b, t):
    ca, cb = hexc(a), hexc(b)
    return "#%02x%02x%02x" % tuple(round(ca[i] + (cb[i] - ca[i]) * t) for i in range(3))


def quiet_of(c, base="#cfc6b4", t=0.72):
    """Quiet (other-view) version of a colour: mostly a stone-grey, keeping a hint of its value."""
    r, g, b = hexc(c)
    lum = (0.3 * r + 0.59 * g + 0.11 * b) / 255
    grey = "#%02x%02x%02x" % tuple(round(v) for v in (lum * 255,) * 3)
    return mixc(mixc(c, grey, 0.8), base, t * 0.7)


ISO = Iso(240.0, 98.0, 21.0)
W = D = 9.0
p = ISO.p

C = {}
_pc = {}


def paint(fill, stroke=None, sw=1):
    key = (fill, stroke, sw)
    if key in _pc:
        return _pc[key]
    name = "c" + fill.lstrip("#") + ("s" + stroke.lstrip("#") + str(sw) if stroke else "")
    fill_style = {"fill-color": fill, "background-color": fill}
    if stroke:
        fill_style["stroke-color"] = stroke
        fill_style["stroke-width"] = sw
    C[name] = fill_style
    _pc[key] = name
    return name


def stroke(col, w=1):
    name = "l" + col.lstrip("#") + "w" + str(w).replace(".", "_")
    C[name] = {"stroke-color": col, "stroke-width": w}
    return name


def dpaint(view, fill, stk=None, sw=1):
    """Device paint: full colour in its own view, a quiet stone-grey (still shaded) in the other."""
    q = quiet_of(fill)
    qs = quiet_of(stk) if stk else None
    return [{"$": "view", "eq": view, "then": paint(fill, stk, sw), "else": paint(q, qs, sw)}]


def dstroke(view, col, w=1):
    return [{"$": "view", "eq": view, "then": stroke(col, w), "else": stroke(quiet_of(col), w)}]


OUT = "#3b342c"         # outline thread
# ------------------------------------------------------------------ primitives (world space)


def face(ws, cls, hidden=None):
    return poly(ISO.pts(ws), cls, hidden)


def wline(ws, cls, hidden=None, w=None):
    return ln(ISO.pts(ws), cls, hidden, w)


def box(x0, y0, z0, x1, y1, z1, top, left, right, view=None, stk=OUT, hidden=None):
    """An axis box: +x face, +y face, then top. Colours are hex; view makes it a device."""
    pf = (lambda c: dpaint(view, c, stk)) if view is not None else (lambda c: paint(c, stk))
    return [face([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], pf(right), hidden),
            face([(x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)], pf(left), hidden),
            face([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], pf(top), hidden)]


def shade(dark, light, nx, ny):
    """Colour for a vertical face with outward normal (nx, ny): lit from (-1, +0.5)."""
    lx, ly = -1 / math.sqrt(1.25), 0.5 / math.sqrt(1.25)
    t = max(0.0, min(1.0, 0.5 + 0.6 * (nx * lx + ny * ly)))
    return mixc(dark, light, t)


def cylinder(cx, cy, z0, z1, r, dark, light, top, n=14, view=None, stk=None):
    pf = (lambda c: dpaint(view, c, stk)) if view is not None else (lambda c: paint(c, stk))
    out = []
    faces = []
    for i in range(n):
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        am = (a0 + a1) / 2
        nx, ny = math.cos(am), math.sin(am)
        if nx + ny <= -0.05:
            continue                      # faces turned away from the viewer
        x0, y0 = cx + r * math.cos(a0), cy + r * math.sin(a0)
        x1, y1 = cx + r * math.cos(a1), cy + r * math.sin(a1)
        faces.append((nx + ny, [(x0, y0, z0), (x1, y1, z0), (x1, y1, z1), (x0, y0, z1)], shade(dark, light, nx, ny)))
    for _, ws, col in sorted(faces, key=lambda f: f[0]):
        out.append(face(ws, pf(col)))
    out.append(face([(cx + r * math.cos(2 * math.pi * i / 16), cy + r * math.sin(2 * math.pi * i / 16), z1)
                     for i in range(16)], pf(top)))
    return out


def cone(cx, cy, z0, r, h, dark, light, n=12, view=None, stk=None):
    pf = (lambda c: dpaint(view, c, stk)) if view is not None else (lambda c: paint(c, stk))
    faces = []
    for i in range(n):
        a0, a1 = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
        am = (a0 + a1) / 2
        nx, ny = math.cos(am), math.sin(am)
        x0, y0 = cx + r * math.cos(a0), cy + r * math.sin(a0)
        x1, y1 = cx + r * math.cos(a1), cy + r * math.sin(a1)
        faces.append((nx + ny, [(x0, y0, z0), (x1, y1, z0), (cx, cy, z0 + h)], shade(dark, light, nx, ny)))
    return [face(ws, pf(col)) for _, ws, col in sorted(faces, key=lambda f: f[0]) if _ > -0.6]


def hull(points):
    pts = sorted(set(points))
    if len(pts) < 3:
        return pts

    def cross(o, a, b):
        return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])
    lo, up = [], []
    for q in pts:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], q) <= 0:
            lo.pop()
        lo.append(q)
    for q in reversed(pts):
        while len(up) >= 2 and cross(up[-2], up[-1], q) <= 0:
            up.pop()
        up.append(q)
    return lo[:-1] + up[:-1]


SH = (0.62, -0.31)       # shadow offset per unit of height (light from the upper left)


def shadow_box(x0, y0, x1, y1, h, cls):
    fp = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    pts = fp + [(x + SH[0] * h, y + SH[1] * h) for x, y in fp]
    hp = hull([(round(a, 3), round(b, 3)) for a, b in pts])
    return face([(a, b, 0.0) for a, b in hp], cls)


def shadow_round(cx, cy, r, h, cls):
    ring = [(cx + r * math.cos(2 * math.pi * i / 10), cy + r * math.sin(2 * math.pi * i / 10)) for i in range(10)]
    pts = ring + [(x + SH[0] * h, y + SH[1] * h) for x, y in ring]
    hp = hull([(round(a, 3), round(b, 3)) for a, b in pts])
    if len(hp) > 16:
        hp = hp[::2]
    return face([(a, b, 0.0) for a, b in hp], cls)


# ------------------------------------------------------------------ palette
STONE_T, STONE_L, STONE_R = "#ddd5c4", "#b9ad97", "#877c69"
WALL_T, WALL_L, WALL_R = "#d3cab6", "#ada18a", "#7d725f"
TIM_T, TIM_L, TIM_R = "#b3824a", "#8f6234", "#694524"
ROOF_L, ROOF_R = "#c8674a", "#8e3a26"
THATCH_L, THATCH_R, THATCH_T = "#d6b25a", "#9f7c32", "#c39a45"
YARD, YARD_SH = "#cbbf9f", "#a89b7c"
GRASS, GRASS_SH = "#93b45a", "#6f8f42"
SOIL_L, SOIL_R, ROCK = "#8f6c46", "#694e31", "#5a4a3a"
PV, PV_L = "#24396a", "#6f8fcf"
GOLD, GOLD_D = "#e0ae35", "#9c7414"
RED, BLUE = "#b3322a", "#2d4f99"
WATER = "#3f86b8"
WIN, WIN_WARM = "#2c2a33", "#ffc56a"
SKY = "#d6e4ec"

# ------------------------------------------------------------------ the slab (diorama base)
TH = 0.8                # slab thickness in world units
slab = [
    face([(W, 0, 0), (W, D, 0), (W, D, -TH), (W, 0, -TH)], paint(SOIL_R, OUT)),
    face([(0, D, 0), (W, D, 0), (W, D, -TH), (0, D, -TH)], paint(SOIL_L, OUT)),
    face([(0, 0, 0), (W, 0, 0), (W, D, 0), (0, D, 0)], paint(GRASS, OUT)),
]
for k in (0.33, 0.62):          # rock strata on the soil faces
    slab.append(wline([(0, D, -TH * k), (W, D, -TH * k)], stroke(ROCK, 1)))
    slab.append(wline([(W, 0, -TH * k), (W, D, -TH * k)], stroke(ROCK, 1)))
yard = [face([(0.35, 0.35, 0), (W - 0.5, 0.35, 0), (W - 0.5, D - 0.5, 0), (0.35, D - 0.5, 0)], paint(YARD))]
# cobble specks
random.seed(3)
for _i in range(70):
    x, y = random.uniform(0.6, W - 0.8), random.uniform(0.6, D - 0.8)
    yard.append(dot(*p(x, y, 0), 3, paint(mixc(YARD, "#8f846a", random.uniform(0.25, 0.5)))))
# grass tufts on the rim
for i in range(26):
    t = i / 26
    for (x, y) in [((W - 0.25), t * D), (t * W, D - 0.25)]:
        a = p(x, y, 0)
        yard.append(ln([(a[0] - 0.4, a[1]), (a[0], a[1] - 1.6), (a[0] + 0.4, a[1])], stroke("#5f7f36", 1)))

# ------------------------------------------------------------------ objects (each: depth key, nodes)
objs = []
shadows = []
SHC = paint(YARD_SH)


def obj(depth, nodes):
    objs.append((depth, nodes))


# curtain walls along the back edges, with timber hoardings
WT, WH = 0.35, 1.05
wall = box(WT, 0, 0, W, WT, WH, WALL_T, WALL_L, WALL_R) + box(0, WT, 0, WT, D, WH, WALL_T, WALL_L, WALL_R) \
    + box(0, 0, 0, WT, WT, WH, WALL_T, WALL_L, WALL_R)
hoard = box(0.9, -0.1, WH, W - 0.2, WT + 0.16, WH + 0.32, TIM_T, TIM_L, TIM_R) + \
    box(-0.1, 0.9, WH, WT + 0.16, D - 0.2, WH + 0.32, TIM_T, TIM_L, TIM_R)
for i in range(12):             # hoarding planks
    x = 1.2 + i * 0.66
    hoard.append(wline([(x, WT + 0.16, WH + 0.02), (x, WT + 0.16, WH + 0.3)], stroke(TIM_R, 1)))
    y = 1.2 + i * 0.66
    hoard.append(wline([(WT + 0.16, y, WH + 0.02), (WT + 0.16, y, WH + 0.3)], stroke(TIM_R, 1)))
obj(-5, wall + hoard)
# corner tower at the back corner
obj(-4, cylinder(0.55, 0.55, 0, 1.55, 0.78, STONE_R, STONE_T, STONE_T, stk=None)
    + cone(0.55, 0.55, 1.55, 0.92, 0.75, "#7a3020", ROOF_L))

# the keep: home, two floors; a gabled roof (ridge along y) whose +x slope carries the solar panels
KX0, KY0, KX1, KY1, KH = 1.6, 1.4, 4.4, 4.0, 2.9
KR = KH + 1.0
RIDGE = (KX0 + KX1) / 2
keep = box(KX0, KY0, 0, KX1, KY1, KH, STONE_T, STONE_L, STONE_R)
keep.append(wline([(KX0, KY1, 1.45), (KX1, KY1, 1.45), (KX1, KY0, 1.45)], stroke(STONE_R, 2)))     # string course


def win_y(x, z0, z1, zone=None):
    """A window on the +y face at x; lit warm in the heat view while `zone` heats."""
    ws = [(x - 0.2, KY1 + 0.01, z0), (x + 0.2, KY1 + 0.01, z0), (x + 0.2, KY1 + 0.01, z1 - 0.12),
          (x, KY1 + 0.01, z1), (x - 0.2, KY1 + 0.01, z1 - 0.12)]
    n = [face(ws, paint(WIN))]
    if zone:
        n.append(face(ws, paint(WIN_WARM), {"expr": f"view * z{zone}_on < 1"}))
    return n


def win_x(y, z0, z1, zone=None):
    ws = [(KX1 + 0.01, y - 0.2, z0), (KX1 + 0.01, y + 0.2, z0), (KX1 + 0.01, y + 0.2, z1 - 0.12),
          (KX1 + 0.01, y, z1), (KX1 + 0.01, y - 0.2, z1 - 0.12)]
    n = [face(ws, paint(WIN))]
    if zone:
        n.append(face(ws, paint(mixc(WIN_WARM, "#c98a3a", 0.35)), {"expr": f"view * z{zone}_on < 1"}))
    return n


for x in (2.4, 3.95):
    keep += win_y(x, 1.85, 2.55, 2)
keep += win_y(3.95, 0.5, 1.15, 1)
for y in (2.05, 3.5):
    keep += win_x(y, 1.85, 2.55, 2) + win_x(y, 0.5, 1.15, 1)
DOORX = 2.2
keep.append(face([(DOORX - 0.3, KY1 + 0.01, 0), (DOORX + 0.3, KY1 + 0.01, 0), (DOORX + 0.3, KY1 + 0.01, 0.8),
                  (DOORX, KY1 + 0.01, 1.0), (DOORX - 0.3, KY1 + 0.01, 0.8)], paint("#5a3a22", OUT)))
# roof: the lit -x slope, the dark +x slope with the panels, the +y gable, then the merlons in front
keep.append(face([(KX0, KY0, KH), (RIDGE, KY0, KR), (RIDGE, KY1, KR), (KX0, KY1, KH)],
                 paint(mixc(ROOF_L, "#e08a66", 0.3), OUT)))
keep.append(face([(RIDGE, KY0, KR), (RIDGE, KY1, KR), (KX1, KY1, KH), (KX1, KY0, KH)], paint(ROOF_R, OUT)))
pv = []
for r_ in range(2):
    for c_ in range(3):
        u0, u1 = 0.1 + c_ * 0.28, 0.1 + c_ * 0.28 + 0.24        # along y
        v0, v1 = 0.12 + r_ * 0.42, 0.12 + r_ * 0.42 + 0.36      # from ridge down the slope

        def rp(u, v):
            return (RIDGE + (KX1 - RIDGE) * v, KY0 + (KY1 - KY0) * u, KR - (KR - KH) * v + 0.02)
        pv.append(face([rp(u0, v0), rp(u1, v0), rp(u1, v1), rp(u0, v1)], dpaint(0, PV, "#16233f")))
        pv.append(wline([rp((u0 + u1) / 2, v0), rp((u0 + u1) / 2, v1)], dstroke(0, PV_L, 1)))
keep += pv
keep.append(face([(KX0, KY1, KH), (KX1, KY1, KH), (RIDGE, KY1, KR)], paint(ROOF_L, OUT)))
for i in range(6):              # merlons along the two front parapet edges
    x = KX0 + 0.05 + i * (KX1 - KX0 - 0.35) / 5
    keep += box(x, KY1 - 0.22, KH, x + 0.3, KY1, KH + 0.3, STONE_T, STONE_L, STONE_R)
for i in range(5):
    y = KY0 + 0.05 + i * (KY1 - KY0 - 0.6) / 4
    keep += box(KX1 - 0.22, y, KH, KX1, y + 0.3, KH + 0.3, STONE_T, STONE_L, STONE_R)
# a banner on the front corner
keep.append(wline([(KX1 - 0.1, KY1 - 0.1, KH + 0.3), (KX1 - 0.1, KY1 - 0.1, KH + 1.05)], stroke("#3b342c", 2)))
keep.append(face([(KX1 - 0.1, KY1 - 0.1, KH + 1.05), (KX1 + 0.55, KY1 - 0.1, KH + 0.92), (KX1 - 0.1, KY1 - 0.1, KH + 0.74)],
                 paint(RED, "#6e1a14")))
obj(KX0 + KY0 + 1.5, keep)
shadows.append(shadow_box(KX0, KY0, KX1, KY1, KH + 0.5, SHC))

# inverter: an iron lantern-box on a stone pedestal, between the keep and the treasury tower
IX0, IY0, IX1, IY1 = 5.5, 1.9, 6.3, 2.7
inv = box(IX0, IY0, 0, IX1, IY1, 0.32, STONE_T, STONE_L, STONE_R, view=0) + \
    box(IX0 + 0.08, IY0 + 0.08, 0.32, IX1 - 0.08, IY1 - 0.08, 0.85, "#5d6a78", "#46505c", "#30373f", view=0)
inv.append(face([(IX0 + 0.2, IY1 - 0.07, 0.48), (IX1 - 0.2, IY1 - 0.07, 0.48), (IX1 - 0.2, IY1 - 0.07, 0.68),
                 (IX0 + 0.2, IY1 - 0.07, 0.68)], dpaint(0, GOLD)))
inv += box(IX0 + 0.02, IY0 + 0.02, 0.85, IX1 - 0.02, IY1 - 0.02, 0.95, "#3d4550", "#2c323a", "#22272d", view=0)
obj(IX0 + IY0 + 0.8, inv)
shadows.append(shadow_box(IX0, IY0, IX1, IY1, 0.95, SHC))

# the treasury tower: battery, its gauge slot fills with gold
BX, BY, BR, BH = 8.05, 1.0, 0.68, 1.9
tower = cylinder(BX, BY, 0, BH, BR, "#7f7462", "#ddd3c0", "#e3dbc9", view=0) + \
    cone(BX, BY, BH, BR + 0.12, 0.85, "#2a3f74", "#5f7ec4", view=0)
tower.append(wline([(BX, BY, BH + 0.85), (BX, BY, BH + 1.4)], dstroke(0, "#3b342c", 2)))
tower.append(face([(BX, BY, BH + 1.4), (BX + 0.55, BY - 0.15, BH + 1.27), (BX, BY, BH + 1.1)], dpaint(0, GOLD, GOLD_D)))
obj(BX + BY + 0.2, tower)
shadows.append(shadow_round(BX, BY, BR, BH + 0.5, SHC))
FRX, FRY = BX + BR * 0.72, BY + BR * 0.72          # front-most point of the tower
g_top, g_bot = p(FRX, FRY, 1.6), p(FRX, FRY, 0.3)
gauge = [rectp(g_top[0] - 0.75, g_top[1], g_top[0] + 0.75, g_bot[1], dpaint(0, "#2a2018", "#2a2018")),
         {"type": "box", "class": dpaint(0, GOLD), "width": 5,
          "height": {"expr": f"bat_pct * {(g_bot[1] - g_top[1]) / 100:.4f} * 1%"},
          "at": [r2(g_top[0]), {"expr": f"{g_bot[1]:.2f} - bat_pct * {(g_bot[1] - g_top[1]) / 200:.4f}"}]}]

# grid: a road leaving through a gate arch at the right edge, with a banner
GY0, GY1 = 2.25, 2.85
road = [face([(IX1, GY0, 0.01), (W, GY0, 0.01), (W, GY1, 0.01), (IX1, GY1, 0.01)], dpaint(0, "#b9a985"))]
gate = box(W - 0.45, GY0 - 0.35, 0, W - 0.1, GY0 - 0.05, 1.3, WALL_T, WALL_L, WALL_R, view=0) + \
    box(W - 0.45, GY1 + 0.05, 0, W - 0.1, GY1 + 0.35, 1.3, WALL_T, WALL_L, WALL_R, view=0) + \
    box(W - 0.5, GY0 - 0.4, 1.3, W - 0.05, GY1 + 0.4, 1.6, WALL_T, WALL_L, WALL_R, view=0)
gate += [wline([(W - 0.28, GY1 + 0.2, 1.6), (W - 0.28, GY1 + 0.2, 2.5)], dstroke(0, "#3b342c", 2)),
         face([(W - 0.28, GY1 + 0.2, 2.5), (W - 0.28, GY1 + 0.95, 2.35), (W - 0.28, GY1 + 0.2, 2.15)],
              dpaint(0, BLUE, "#1a2f60"))]
obj(W - 0.3 + GY0, gate)
shadows.append(shadow_box(W - 0.5, GY0 - 0.4, W - 0.05, GY1 + 0.4, 1.6, SHC))

# smithy (heat pump): open timber shed, stone forge with glowing coals, a chimney through the roof
SX0, SY0, SX1, SY1, SHh = 0.6, 5.6, 2.6, 7.6, 1.15
smithy_back = box(SX0, SY0, 0, SX1, SY0 + 0.12, SHh, TIM_T, TIM_L, TIM_R) + \
    box(SX0, SY0, 0, SX0 + 0.12, SY1, SHh, TIM_T, TIM_L, TIM_R)
forge = box(0.95, 5.95, 0, 1.85, 6.75, 0.5, "#cfc4ae", "#9f937c", "#71675a", view=1)
forge.append(face([(1.05, 6.05, 0.51), (1.75, 6.05, 0.51), (1.75, 6.65, 0.51), (1.05, 6.65, 0.51)],
                  dpaint(1, "#ff8c2e", "#a3410f")))
glow = [face([(1.15, 6.15, 0.52), (1.65, 6.15, 0.52), (1.65, 6.55, 0.52), (1.15, 6.55, 0.52)], paint("#ffe07a"),
             {"expr": "view * hp_on < 1"})]
gh = p(1.4, 6.35, 0.9)
glow_halo = {"type": "box", "at": [r2(gh[0]), r2(gh[1])], "width": 40, "height": 30,
             "style": {"background-color": "#ffb04a", "border-radius": 20, "opacity": 38},
             "hidden": {"expr": "view * hp_on < 1"}}
anvil = box(2.0, 6.8, 0, 2.3, 7.0, 0.3, "#55565c", "#3e3f44", "#2c2d31", view=1)
chimney = box(0.75, 5.72, 0.5, 1.15, 6.12, SHh + 0.75, "#cfc4ae", "#9f937c", "#71675a", view=1)
smithy_roof = [
    face([(SX0 - 0.1, SY0 - 0.1, SHh + 0.25), (SX1 + 0.1, SY0 - 0.1, SHh + 0.25), (SX1 + 0.1, SY1 + 0.15, SHh - 0.1),
          (SX0 - 0.1, SY1 + 0.15, SHh - 0.1)], paint(THATCH_T, "#7d5f22")),
    face([(SX0 - 0.1, SY1 + 0.15, SHh - 0.1), (SX1 + 0.1, SY1 + 0.15, SHh - 0.1), (SX1 + 0.1, SY1 + 0.15, SHh - 0.22),
          (SX0 - 0.1, SY1 + 0.15, SHh - 0.22)], paint(THATCH_L)),
    face([(SX1 + 0.1, SY0 - 0.1, SHh + 0.25), (SX1 + 0.1, SY1 + 0.15, SHh - 0.1), (SX1 + 0.1, SY1 + 0.15, SHh - 0.22),
          (SX1 + 0.1, SY0 - 0.1, SHh + 0.13)], paint(THATCH_R)),
]
posts = box(SX1 - 0.12, SY1 - 0.12, 0, SX1, SY1, SHh - 0.1, TIM_T, TIM_L, TIM_R) + \
    box(SX0, SY1 - 0.12, 0, SX0 + 0.12, SY1, SHh - 0.1, TIM_T, TIM_L, TIM_R) + \
    box(SX1 - 0.12, SY0, 0, SX1, SY0 + 0.12, SHh, TIM_T, TIM_L, TIM_R)
chim_top = box(0.75, 5.72, SHh + 0.25, 1.15, 6.12, SHh + 0.75, "#cfc4ae", "#9f937c", "#71675a", view=1)
obj(SX0 + SY0 + 1.0, smithy_back + forge + glow + anvil + chimney + smithy_roof + chim_top + posts)
shadows.append(shadow_box(SX0, SY0, SX1, SY1, SHh, SHC))

# cistern well (hot water): a stone drum of water with a windlass; steam while it heats
WX, WY, WR = 3.9, 7.85, 0.5
well = cylinder(WX, WY, 0, 0.5, WR, "#7d7362", "#d8cfbc", "#c8bea8", view=1)
well.append(face([(WX + (WR - 0.08) * math.cos(2 * math.pi * i / 14), WY + (WR - 0.08) * math.sin(2 * math.pi * i / 14), 0.51)
                  for i in range(14)], dpaint(1, WATER)))
well += box(WX - 0.05, WY - WR - 0.04, 0.5, WX + 0.05, WY - WR + 0.06, 0.85, TIM_T, TIM_L, TIM_R, view=1)
well += box(WX - 0.05, WY + WR - 0.06, 0.5, WX + 0.05, WY + WR + 0.04, 0.85, TIM_T, TIM_L, TIM_R, view=1)
well.append(wline([(WX, WY - WR, 0.8), (WX, WY + WR, 0.8)], dstroke(1, "#5a3a20", 2)))
well.append(wline([(WX, WY + 0.1, 0.8), (WX, WY + 0.1, 0.62)], dstroke(1, "#3b342c", 1)))
obj(WX + WY, well)
shadows.append(shadow_round(WX, WY, WR, 0.6, SHC))
steam = []
for _k, (dx, dz, d) in enumerate([(0.0, 1.0, 12), (0.2, 1.35, 10), (-0.1, 1.7, 8)]):
    a = p(WX + dx, WY + 0.1, dz)
    steam.append({"type": "box", "at": [r2(a[0]), r2(a[1])], "width": d, "height": d,
                  "style": {"background-color": "#ffffff", "border-radius": d, "opacity": 70},
                  "hidden": {"expr": "view * hp_on * dhw_on < 1"}})

# stable (garage): open timber stable, hitching post (wallbox), cart (car)
TX0, TY0, TX1, TY1, THh = 6.6, 5.2, 8.7, 7.2, 1.1
stable_back = box(TX0, TY0, 0, TX1, TY0 + 0.12, THh, TIM_T, TIM_L, TIM_R) + \
    box(TX1 - 0.12, TY0, 0, TX1, TY1, THh, TIM_T, TIM_L, TIM_R) + \
    box(TX0, TY0, 0, TX0 + 0.12, TY1, THh, TIM_T, TIM_L, TIM_R)
stall = [face([(TX0 + 0.12, TY0 + 0.12, 0.01), (TX1 - 0.12, TY0 + 0.12, 0.01), (TX1 - 0.12, TY1, 0.01),
               (TX0 + 0.12, TY1, 0.01)], paint("#b49a6a"))]
for i in range(5):                      # straw on the stall floor
    a = p(TX0 + 0.4 + i * 0.35, TY1 - 0.35, 0.02)
    stall.append(ln([(a[0] - 0.6, a[1]), (a[0] + 0.6, a[1] - 0.4)], stroke("#d9c27a", 1)))
stable_roof = [
    face([(TX0 - 0.1, TY0 - 0.1, THh + 0.3), (TX1 + 0.1, TY0 - 0.1, THh + 0.3), (TX1 + 0.1, TY0 + 0.75, THh),
          (TX0 - 0.1, TY0 + 0.75, THh)], paint(THATCH_T, "#7d5f22")),
    face([(TX1 + 0.1, TY0 - 0.1, THh + 0.3), (TX1 + 0.1, TY0 + 0.75, THh), (TX1 + 0.1, TY0 + 0.75, THh - 0.1),
          (TX1 + 0.1, TY0 - 0.1, THh + 0.2)], paint(THATCH_R)),
    face([(TX0 - 0.1, TY0 + 0.75, THh), (TX1 + 0.1, TY0 + 0.75, THh), (TX1 + 0.1, TY0 + 0.75, THh - 0.1),
          (TX0 - 0.1, TY0 + 0.75, THh - 0.1)], paint(THATCH_L)),
]
CY0, CY1 = 6.15, 6.8
cart = box(7.0, CY0, 0.38, 8.4, CY1, 0.8, "#c08a4e", "#9a6a36", "#714c25", view=0)
cart.append(face([(7.0, CY1 + 0.01, 0.45), (8.4, CY1 + 0.01, 0.45), (8.4, CY1 + 0.01, 0.55), (7.0, CY1 + 0.01, 0.55)],
                 dpaint(0, RED)))
cart += [wline([(7.0, CY0 + 0.2, 0.5), (6.4, CY0 + 0.2, 0.32)], dstroke(0, "#5a3a20", 2)),
         wline([(7.0, CY1 - 0.15, 0.5), (6.4, CY1 - 0.15, 0.32)], dstroke(0, "#5a3a20", 2))]
wheel_c = (7.7, CY1 + 0.05, 0.38)
wheel = [face([(wheel_c[0] + 0.38 * math.cos(2 * math.pi * i / 14), wheel_c[1], wheel_c[2] + 0.38 * math.sin(2 * math.pi * i / 14))
               for i in range(14)], dpaint(0, "#4a3220", "#2a1a0e"))]
wheel.append(face([(wheel_c[0] + 0.12 * math.cos(2 * math.pi * i / 8), wheel_c[1] + 0.01, wheel_c[2] + 0.12 * math.sin(2 * math.pi * i / 8))
                   for i in range(8)], dpaint(0, GOLD)))
for k in range(4):
    a = math.pi * k / 4
    wheel.append(wline([(wheel_c[0] - 0.34 * math.cos(a), wheel_c[1] + 0.01, wheel_c[2] - 0.34 * math.sin(a)),
                        (wheel_c[0] + 0.34 * math.cos(a), wheel_c[1] + 0.01, wheel_c[2] + 0.34 * math.sin(a))],
                       dstroke(0, "#c9a35a", 1)))
cart_g = shapes("car", cart + wheel, {"$": "ev_present", "eq": 0})
cart_shadow = shapes("car_sh", [shadow_box(7.0, CY0, 8.4, CY1, 0.5, paint("#957f55"))], {"$": "ev_present", "eq": 0})
bay = []
for (a, b) in [((7.0, 6.0), (8.45, 6.0)), ((8.45, 6.0), (8.45, 7.0)), ((8.45, 7.0), (7.0, 7.0)), ((7.0, 7.0), (7.0, 6.0))]:
    for s in dashes([p(*a, 0.02), p(*b, 0.02)], 5, 4):
        bay.append(ln(s, stroke("#fff6dc", 2)))
bay_g = shapes("bay", bay, {"$": "ev_present", "eq": 1})
POST = (6.3, 7.6)
post = box(POST[0] - 0.08, POST[1] - 0.08, 0, POST[0] + 0.08, POST[1] + 0.08, 0.95, TIM_T, TIM_L, TIM_R, view=0)
post += box(POST[0] - 0.13, POST[1] - 0.13, 0.95, POST[0] + 0.13, POST[1] + 0.13, 1.2, "#6d7a88", "#4f5a66", "#38404a", view=0)
post.append(face([(POST[0] - 0.08, POST[1] + 0.135, 1.0), (POST[0] + 0.08, POST[1] + 0.135, 1.0),
                  (POST[0] + 0.08, POST[1] + 0.135, 1.15), (POST[0] - 0.08, POST[1] + 0.135, 1.15)], dpaint(0, GOLD)))
cable_g = shapes("cable", [wline([(POST[0] + 0.05, POST[1] + 0.13, 1.0), (6.75, 7.3, 0.3), (7.0, CY1, 0.5)],
                                 dstroke(0, "#2a2018", 2))], {"expr": "ev_present * ev_plugged < 1"})
obj(TX0 + TY0 + 0.4, stable_back + stall)
obj_stable_roof = stable_roof
shadows.append(shadow_box(TX0, TY0, TX1, TY0 + 0.75, THh + 0.3, SHC))

# ------------------------------------------------------------------ flows on the ground (and the PV cable)
C["fe_h"] = {"fill-color": GOLD, "stroke-color": "#5a4210", "stroke-width": 1}
C["fh_h"] = {"fill-color": "#e2532d", "stroke-color": "#6a1f0e", "stroke-width": 1}
C["fe"] = {"stroke-color": GOLD}
C["fe_edge"] = {"stroke-color": "#5a4210"}
C["fh"] = {"stroke-color": "#e2532d"}
C["fh_edge"] = {"stroke-color": "#6a1f0e"}


def wflow(fid, wpath, key, gate, heat=False, both=False, fh=None, rh=None):
    """A flow along a world path; arrowheads at ground ends lie flat on the ground (iso-skewed)."""
    sp = ISO.pts(wpath)
    kw = dict(line_cls="fh" if heat else "fe", edge_cls="fh_edge" if heat else "fe_edge",
              head_cls="fh_h" if heat else "fe_h")
    n = flow(fid, sp, key, gate=gate, both=both, fwd_hidden=fh, rev_hidden=rh, **kw)
    ch = n["children"]

    def ghead(tip, frm, hid):
        (tx, ty, tz), (fx, fy, _fz) = tip, frm
        dx, dy = tx - fx, ty - fy
        d = math.hypot(dx, dy) or 1
        ux, uy = dx / d, dy / d
        L, hw = 0.5, 0.26
        bx, by = tx - ux * L, ty - uy * L
        return face([(tx, ty, tz), (bx - uy * hw, by + ux * hw, tz), (bx + uy * hw, by - ux * hw, tz)],
                    kw["head_cls"], hid)
    if wpath[-1][2] == wpath[-2][2] == Z:
        ch[-1 - (1 if both else 0)] = ghead(wpath[-1], wpath[-2], fh)
    if both and wpath[0][2] == wpath[1][2] == Z:
        ch[-1] = ghead(wpath[0], wpath[1], rh)
    return n


Z = 0.02
R_HOME = [(5.7, IY1 + 0.05), (5.7, 3.05), (KX1 + 0.08, 3.05)]
R_BAT = [(IX1 + 0.05, 2.05), (7.6, 2.05), (7.6, 1.6)]
R_GRID = [(IX1 + 0.05, 2.55), (7.75, 2.55)]
R_EV = [(6.1, IY1 + 0.05), (6.1, 3.75), (5.0, 3.75), (5.0, 7.6), (POST[0] - 0.15, 7.6)]
R_Z1 = [(SX1 + 0.05, 6.0), (3.0, 6.0), (3.0, KY1 + 0.08)]
R_Z2 = [(SX1 + 0.05, 6.45), (3.55, 6.45), (3.55, KY1 + 0.03)]
R_DHW = [(2.3, SY1 + 0.08), (2.3, 8.62), (WX, 8.62), (WX, WY + WR + 0.06)]


def zp(r):
    return [(x, y, Z) for x, y in r]


f_pv = wflow("f_pv", [(KX1 + 0.05, 3.0, KH - 0.15), (5.1, 2.65, 1.7), (5.85, 2.3, 0.97)], "pv_kw", "pv_kw < 0.05")
f_home = wflow("f_home", zp(R_HOME), "home_kw", "home_kw < 0.05")
f_bat = wflow("f_bat", zp(R_BAT), "bat_kw", "bat_kw < 0.05", both=True, fh={"$": "bat_dir", "ne": 1},
              rh={"$": "bat_dir", "eq": 1})
f_grid = wflow("f_grid", zp(R_GRID), "grid_kw", "grid_kw < 0.05", both=True, fh={"$": "grid_dir", "eq": 1},
               rh={"$": "grid_dir", "ne": 1})
f_ev = wflow("f_ev", zp(R_EV), "ev_kw", "ev_present * ev_plugged * ev_kw < 0.05")
f_z1 = wflow("f_z1", zp(R_Z1), "hp_kw", "hp_on * z1_on < 1", heat=True)
f_z2 = wflow("f_z2", zp(R_Z2) + [(3.55, KY1 + 0.03, 1.75)], "hp_kw", "hp_on * z2_on < 1", heat=True)
f_dhw = wflow("f_dhw", zp(R_DHW), "hp_kw", "hp_on * dhw_on < 1", heat=True)

# ------------------------------------------------------------------ occlusion check for the flow routes
BLOCKS = [(KX0, KY0, KX1, KY1, KH + 1.0), (BX - BR, BY - BR, BX + BR, BY + BR, BH + 0.8),
          (SX0, SY0, SX1, SY1, SHh + 0.25), (TX0, TY0, TX1, TY1, THh + 0.3), (IX0, IY0, IX1, IY1, 0.95),
          (WX - WR, WY - WR, WX + WR, WY + WR, 0.85), (W - 0.5, GY0 - 0.4, W - 0.05, GY1 + 0.4, 1.6)]


def occluded(x, y, z):
    for (a0, b0, a1, b1, h) in BLOCKS:
        if a0 - 1e-3 <= x <= a1 + 1e-3 and b0 - 1e-3 <= y <= b1 + 1e-3:
            continue
        for k in range(1, 60):
            t = k * 0.05
            X, Y, Zz = x + t, y + t, z + t * 2
            if a0 < X < a1 and b0 < Y < b1 and Zz < h:
                return True
    return False


for name, wp in [("home", R_HOME), ("bat", R_BAT), ("grid", R_GRID), ("ev", R_EV), ("z1", R_Z1), ("z2", R_Z2),
                 ("dhw", R_DHW)]:
    bad = []
    for (x0, y0), (x1, y1) in zip(wp, wp[1:]):
        for i in range(21):
            x, y = x0 + (x1 - x0) * i / 20, y0 + (y1 - y0) * i / 20
            if occluded(x, y, 0):
                bad.append((round(x, 2), round(y, 2)))
    if bad:
        print("OCCLUDED", name, bad[:4], len(bad))

# ------------------------------------------------------------------ tags (heraldic plaques) with leaders
C["tag"] = {"background-color": "#f5ecd8", "border-color": "#4a3b2a", "border-width": 1, "border-radius": 3}
C["v"] = {"font": "label", "color": "#2a2420", "text-align": "end"}
C["u"] = {"font": "caption", "color": "#2a2420"}
C["n"] = {"font": "caption", "color": "#8e2a1e"}
C["s"] = {"font": "caption", "color": "#2d4f99"}
C["leader"] = {"stroke-color": "#3b342c", "stroke-width": 1}
C["ldot"] = {"background-color": "#3b342c"}


def tag(tid, at, wpx, hpx, rows, hidden=None):
    return {"type": "box", "id": tid, "class": "tag", "at": [r2(at[0]), r2(at[1])], "width": wpx, "height": hpx,
            "padding": 0, "hidden": hidden, "children": [col(rows, at=(50, 50))]}


def leader(a, b):
    return [ln([a, b], "leader"), dot(b[0], b[1], 4, "ldot")]


def edge(t, wpx, hpx, side):
    x, y = t
    return {"r": (x + wpx / 2 / PXX, y), "l": (x - wpx / 2 / PXX, y),
            "b": (x, y + hpx / 2 / PXY), "t": (x, y - hpx / 2 / PXY)}[side]


A = {
    "pv": p(RIDGE + 0.75, 2.3, KR - 0.5), "inv": p(IX1 - 0.05, IY0 + 0.3, 0.9), "bat": p(BX + 0.25, BY + 0.25, BH + 0.35),
    "home": p(1.85, KY1, 2.65), "car": p(8.3, 6.5, 0.8), "grid": p(W - 0.28, GY1 + 0.55, 2.4),
    "hp": p(0.95, 5.92, SHh + 0.75), "dhw": p(WX + 0.42, WY + 0.3, 0.3), "z2": p(2.4, KY1, 2.2),
    "z1": p(3.95, KY1, 0.8),
}
# ------------------------------------------------------------------ tag placement (base-board px) and leaders


def px(x, y):
    return (x / PXX, y / PXY)


T = {"pv": (px(346, 70), 96, 22, "l"), "inv": (px(338, 101), 62, 34, "b"), "bat": (px(447, 106), 62, 48, "l"),
     "home": (px(84, 92), 92, 22, "r"), "grid": (px(455, 205), 40, 18, "l"), "car": (px(392, 292), 110, 34, "l"),
     "z2": (px(70, 78), 92, 34, "r"), "z1": (px(70, 116), 92, 34, "r"), "hp": (px(38, 156), 64, 34, "r"),
     "dhw": (px(172, 296), 98, 22, "t")}

e_tags = [
    tag("t_pv", T["pv"][0], 96, 22, [row([lab(num("pv_kw", 0, 99.9), "v", "pv"), lab("kW", "u"), lab("Solar", "n")])]),
    tag("t_inv", T["inv"][0], 62, 34, [row([lab(num("inv_kw", 0, 99.9), "v", "inv"), lab("kW", "u")]),
                                       lab("Inverter", "n")]),
    tag("t_home", T["home"][0], 92, 22, [row([lab(num("home_kw", 0, 99.9), "v", "home"), lab("kW", "u"),
                                              lab("Home", "n")])]),
    tag("t_bat", T["bat"][0], 62, 48, [row([lab(num("bat_pct", 0, 100, 1), "v", "batp"), lab("%", "u")]),
                                       row([lab(num("bat_kw", 0, 99.9), "v", "batk"), lab("kW", "u")]),
                                       lab("Battery", "n")]),
    tag("t_grid", T["grid"][0], 40, 18, [lab("Grid", "n")]),
    tag("t_car", T["car"][0], 110, 34, [
        row([row([lab(num("ev_kw", 0, 22), "v", "evkw"), lab("kW", "u")],
                 hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}, rid="ev_l1"),
             row([lab(num("ev_soc", 0, 100, 1), "v", "evsoc"), lab("%", "u")], rid="ev_l2")], gap="2mm"),
        lab("Car charging", "n", "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Car plugged in", "n", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Car not plugged", "n", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}),
    ], hidden={"$": "ev_present", "eq": 0}),
]


def lead(k):
    t, w, h, side = T[k]
    return leader(edge(t, w, h, side), A[k])


e_lead = shapes("e_lead", lead("pv") + lead("inv") + lead("home") + lead("bat") + lead("grid"))
car_lead = shapes("car_lead", lead("car"), {"$": "ev_present", "eq": 0})
C["nocar"] = {"font": "caption", "color": "#4a3b2a"}
nocar = lab("No car", "nocar", "nocar", {"$": "ev_present", "eq": 1}, at=p(7.72, 6.5, 0.02))


def ztag(tid, at, z, sp, on):
    return tag(tid, at, 92, 34, [
        row([lab(f"Zone {z}", "n"), lab({"$": on, "eq": 1, "then": "heating", "else": "idle"}, "s", f"z{z}st")],
            gap="1.2mm", align="center"),
        row([lab("set", "u"), lab(num(sp, 5, 35), "v", f"z{z}sp"), lab("°C", "u")])])


h_tags = [
    ztag("t_z2", T["z2"][0], 2, "z2_sp", "z2_on"),
    ztag("t_z1", T["z1"][0], 1, "z1_sp", "z1_on"),
    tag("t_hp", T["hp"][0], 64, 34, [row([lab(num("hp_kw", 0, 99.9), "v", "hp"), lab("kW", "u")]), lab("Heat pump", "n")]),
    tag("t_dhw", T["dhw"][0], 98, 22, [row([lab(num("dhw_t", 0, 99, 1), "v", "dhw"), lab("°C", "u"), lab("Hot water", "n")])]),
]
h_lead = shapes("h_lead", lead("z2") + lead("z1") + lead("hp") + lead("dhw"))

# ------------------------------------------------------------------ header
C["tabt"] = {"font": "title", "color": "#fbf3dc"}
C["tabt_q"] = {"font": "title", "color": "#5a5145"}
C["tab"] = {"background-color": "#c9bfab", "border-color": "#7d725f", "border-width": 2, "border-radius": 4,
            "while": [{"state": "pressed", "background-color": GOLD}]}
C["tab_on"] = {"background-color": BLUE, "border-color": GOLD, "border-width": 2}


def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 9.0], "width": f"{round(x1 - x0)}%", "height": "15%",
            "padding": 0, "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, [{"$": "view", "eq": v, "then": "tabt", "else": "tabt_q"}], at=(50, 50))]}


EXP, IMP = "#2c6a2a", "#a3271b"
C["hw_exp"] = {"font": "title", "color": EXP}
C["hw_imp"] = {"font": "title", "color": IMP}
C["hn_exp"] = {"font": "numeral", "color": EXP, "text-align": "end"}
C["hn_imp"] = {"font": "numeral", "color": IMP, "text-align": "end"}
C["hu_exp"] = {"font": "body", "color": EXP}
C["hu_imp"] = {"font": "body", "color": IMP}
C["hsub"] = {"font": "caption", "color": "#3b342c"}


def gd(a, b):
    return [{"$": "grid_dir", "eq": 1, "then": b, "else": a}]


hero_e = {"type": "box", "id": "hero_e", "at": [72.2, 9.7], "width": "54%", "height": 62, "padding": 0,
          "children": [row([
              col([lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, gd("hw_exp", "hw_imp"),
                       "hero_word"),
                   lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hsub", "hero_sub")],
                  align="end"),
              lab(num("grid_kw", 0, 99.9), gd("hn_exp", "hn_imp"), "grid"),
              lab("kW", gd("hu_exp", "hu_imp"))], gap="0.8mm", align="center", at=[50, 50])]}
C["hz1"] = {"font": "numeral", "color": "#a3271b", "text-align": "end"}
C["hz2"] = {"font": "numeral", "color": BLUE, "text-align": "end"}
C["hzu"] = {"font": "body", "color": "#2a2420"}
C["hzn1"] = {"font": "caption", "color": "#a3271b"}
C["hzn2"] = {"font": "caption", "color": BLUE}


def zt(zid, key, z, ncls, ucls):
    return col([lab(f"Zone {z}", ucls),
                row([lab(num(key, 0, 99.9), ncls, zid), lab("°C", "hzu")], gap="0.6mm", align="center")],
               align="start")


hero_h = {"type": "box", "id": "hero_h", "at": [72.2, 9.7], "width": "54%", "height": 62, "padding": 0,
          "children": [row([zt("z1t", "z1_t", 1, "hz1", "hzn1"), zt("z2t", "z2_t", 2, "hz2", "hzn2")],
                           gap="1.6mm", align="center", at=[50, 50])]}

# clouds in the sky (2D, behind everything)
clouds = []
for (cx, cy, w) in [(30, 24, 1.0), (63, 22, 0.8), (93, 60, 0.7), (6, 86, 0.8)]:
    for (dx, dy, d) in [(-3.2, 0.6, 18), (0, -0.4, 26), (3.4, 0.6, 20), (1.2, 1.4, 22)]:
        clouds.append(dot(cx + dx * w, cy + dy * w, d * w, paint("#eef4f7")))

# ------------------------------------------------------------------ assemble back to front
art = [shapes("clouds", clouds), shapes("slab", slab), shapes("yard", yard), shapes("road", road), shapes("shadows", shadows)]
objs.sort(key=lambda o: o[0])
for i, (_d, nodes) in enumerate(objs):
    art.append(shapes(f"o{i}", nodes))
    if nodes is not None and i == len(objs) - 1:
        pass
# the stable's roof goes in front of the cart; the cart sits inside the stall
idx = len(art)
trees = []
tree_sh = []
for (tx, ty, th) in [(8.45, 8.35, 1.25), (0.85, 8.35, 1.1), (8.5, 4.3, 1.0)]:
    tree_sh.append(shadow_round(tx, ty, 0.32, th, SHC))
    trees += box(tx - 0.07, ty - 0.07, 0, tx + 0.07, ty + 0.07, th * 0.35, TIM_T, TIM_L, TIM_R)
    trees += cone(tx, ty, th * 0.3, 0.42, th * 0.5, "#3f6a2a", "#86b04e")
    trees += cone(tx, ty, th * 0.6, 0.32, th * 0.45, "#47752e", "#93bd58")
art.insert(5, shapes("tree_sh", tree_sh))
art += [bay_g, cart_shadow, cart_g, shapes("stable_roof", obj_stable_roof), nocar, cable_g,
        shapes("post", post), shapes("gauge", gauge), glow_halo, *steam,
        shapes("trees", trees)]
energy = group("energy", [f_pv, f_home, f_bat, f_grid, f_ev, e_lead, car_lead, *e_tags, hero_e], {"$": "view", "ne": 0})
heat = group("heat", [f_z1, f_z2, f_dhw, h_lead, *h_tags, hero_h], {"$": "view", "ne": 1})
tabs = [tab("tab_e", 1.5, 18.5, "Energy", 0), tab("tab_h", 19.5, 44, "Heat pump", 1)]

doc = {"lumilang": 1, "id": "castle_house", "classes": C,
       "root": {"type": "box", "id": "sky", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": SKY}, "children": art + [energy, heat] + tabs}}


# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "28.13": "#d6e7ef",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: finished(doc), GROUND))

