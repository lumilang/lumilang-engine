#!/usr/bin/env python3
"""Generate tapestry_house.lumi.json - DOC."""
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


def stitch_flow(fid, path, key, cls, head_cls, gate, fwd_hidden=None, rev_hidden=None, both=False,
                widths=("0.35mm", "0.7mm", "1.1mm"), dash=7.0, gap=4.0):
    """A flow as a running stitch: dashes in three weights (thin < 2 kW, medium < 6, thick >= 6),
    each weight one shapes group, plus solid stitched arrowheads."""
    body = trim(path, 9)
    if both:
        body = trim_start(body, 9)
    groups = []
    for (w, (_, _, hid)) in zip(widths, WEIGHTS):
        segs = [ln(s, cls, None, w) for s in dashes(body, dash, gap)]
        groups.append(shapes(f"{fid}_{w.replace('.', '')}", segs, {"expr": hid.format(k=key)}))
    heads = [head(path[-1], path[-2], head_cls, fwd_hidden)]
    if both:
        heads.append(head(path[0], path[1], head_cls, rev_hidden))
    groups.append(shapes(f"{fid}_hd", heads))
    return group(fid, groups, {"expr": gate})


# ------------------------------------------------------------------ wool palette
LIN, LIN_T, LIN_D = "#eadfc4", "#e1d5b8", "#cbbb94"        # linen, weave thread, darker linen
TER, TER_D, TER_L = "#b0573a", "#7f3a24", "#c9775a"        # terracotta
OCH, OCH_D, OCH_L = "#c8973a", "#946a1f", "#ddb662"        # ochre
OLV, OLV_D, OLV_L = "#6d7838", "#4a5224", "#8e9a58"        # olive
IND, IND_D, IND_L = "#34466e", "#222e4c", "#5c6e98"        # indigo
SAGE = "#9aa77a"
BUFF = "#e2cf9f"
INK = "#262a3a"
Q, Q_S = "#d6c9a6", "#b8a982"                                # quiet: undyed wool on linen

C = {}


def fc(name, fill, stroke=None, sw=2):
    fill_style = {"fill-color": fill, "background-color": fill}
    if stroke:
        fill_style["stroke-color"] = stroke
        fill_style["stroke-width"] = sw
    C[name] = fill_style
    return name


def sc(name, stroke, w=2):
    C[name] = {"stroke-color": stroke, "stroke-width": w}
    return name


def tc(name, font, color, **kw):
    C[name] = {"font": font, "color": color, **kw}
    return name


def dv(view, cls, q="q"):
    return [{"$": "view", "eq": view, "then": cls, "else": q}]


fc("q", Q, Q_S); fc("qf", Q); sc("ql", Q_S, 2); sc("ql1", Q_S, 1)

# ------------------------------------------------------------------ linen ground and borders
fc("lin_d", LIN_D); sc("weave", "#d9cba9", 1); sc("frame", IND_D, 2)
BT0, BT1 = 19.8, 25.2          # upper border
BB0, BB1 = 88.2, 93.8          # lower border
REG0, REG1 = BT1, BB0          # main register

random.seed(7)
weave = []          # slubs: short thicker threads that make plain linen read as woven cloth
for _i in range(64):
    x = random.uniform(1.5, 96.0)
    y = random.choice([random.uniform(1.0, 18.6), random.uniform(26.0, 80.0), random.uniform(95.0, 99.0)])
    L = random.uniform(1.2, 3.6)
    weave.append(ln([(x, y), (x + L, y + random.uniform(-0.15, 0.15))], "weave"))
# the strip edges: indigo-black framing threads
frame = [ln([(0.6, BT0), (99.4, BT0)], "frame"), ln([(0.6, BT1), (99.4, BT1)], "frame"),
         ln([(0.6, BB0), (99.4, BB0)], "frame"), ln([(0.6, BB1), (99.4, BB1)], "frame")]

fc("bird_t", TER, IND_D, 1); fc("bird_o", OLV, IND_D, 1); fc("bird_i", IND_L, IND_D, 1); fc("bird_c", OCH, IND_D, 1)
sc("bar_t", TER, 5); sc("bar_o", OLV, 5); sc("bar_i", IND, 5); sc("bar_c", OCH, 5)
BIRD = ["bird_t", "bird_o", "bird_i", "bird_c"]
BAR = ["bar_o", "bar_c", "bar_t", "bar_i"]


def bird(cx, cy, s, cls, flip=False):
    """A little embroidered bird (Bayeux border filler), s = half length in px."""
    f = -1 if flip else 1
    pts = [(-1.0, 0.1), (-0.5, -0.35), (0.25, -0.35), (0.55, -0.75), (0.95, -0.55), (0.6, -0.2),
           (0.75, 0.25), (0.2, 0.45), (-0.55, 0.35), (-1.1, 0.6)]
    return poly([(cx + f * x * s / PXX, cy + y * s / PXY) for x, y in pts], cls)


def beast(cx, cy, s, cls, flip=False):
    """A small striding beast (lion/hound) for the lower border."""
    f = -1 if flip else 1
    pts = [(-1.0, -0.35), (-0.6, -0.5), (0.45, -0.5), (0.65, -0.95), (1.0, -0.8), (0.9, -0.35),
           (0.75, 0.0), (0.7, 0.75), (0.5, 0.75), (0.45, 0.1), (-0.45, 0.1), (-0.55, 0.75),
           (-0.75, 0.75), (-0.75, 0.0), (-1.25, -0.2)]
    return poly([(cx + f * x * s / PXX, cy + y * s / PXY) for x, y in pts], cls)


borders = []
N = 11
for k in range(N + 1):
    x = 0.6 + k * (98.8 / N)
    # diagonal bands, as on the Bayeux borders
    borders.append(ln([(x - 1.2, BT1 - 0.6), (x + 1.2, BT0 + 0.6)], BAR[k % 4]))
    borders.append(ln([(x - 1.2, BB1 - 0.6), (x + 1.2, BB0 + 0.6)], BAR[(k + 2) % 4]))
    if k < N:
        xm = x + 98.8 / N / 2
        borders.append(bird(xm, (BT0 + BT1) / 2 + 0.2, 10, BIRD[k % 4], k % 2 == 1))
        borders.append(beast(xm, (BB0 + BB1) / 2 - 0.1, 10, BIRD[(k + 1) % 4], k % 2 == 0))

# ------------------------------------------------------------------ ground: stitched hillocks
fc("grnd", OLV_L, OLV_D, 2); sc("couch_g", OLV, 1)
GY = 82.4
ground = [poly([(0.6, GY + 0.6), (8, GY - 0.6), (18, GY + 0.3), (30, GY - 0.8), (42, GY + 0.2), (55, GY - 0.6),
                (68, GY + 0.4), (80, GY - 0.7), (90, GY + 0.3), (99.4, GY - 0.4), (99.4, BB0), (0.6, BB0)], "grnd")]
for i in range(3):
    y = GY + 1.6 + i * 1.6
    ground.append(ln([(1.2, y), (98.8, y)], "couch_g"))

# ------------------------------------------------------------------ devices and buildings
# outlines are stem stitch in a contrasting wool, fills laid work with couching threads
fc("sun", OCH_L, TER_D); fc("ray", OCH, TER_D, 1); sc("face", TER_D, 2); fc("eye", IND_D)
fc("mill", OLV, IND_D); fc("mill_r", TER, IND_D); sc("sail", IND, 3); sc("sail_x", IND_L, 1); sc("post", INK, 4)
fc("pot", INK, OCH_D); fc("fire", OCH_L, TER_D, 1); fc("fire2", TER, TER_D, 1); sc("stick", TER_D, 3)
fc("hall_w", OCH, TER_D); fc("hall_r", TER, IND_D); sc("shingle", TER_D, 1); fc("hall_in", "#f3ead2", OCH_D)
fc("warm", "#f2c48a"); fc("col", OLV, IND_D, 1); fc("arch", IND, IND_D, 1); sc("couch_o", OCH_D, 1)
fc("keep", TER_L, TER_D); fc("keep_d", TER, TER_D, 1); fc("store", BUFF, TER_D, 1); fc("grain", OCH, OCH_D, 1)
fc("door", IND_D); sc("couch_t", TER, 1)
fc("gate", OLV_L, OLV_D); fc("gate_r", IND, IND_D); fc("gate_a", INK); sc("couch_v", OLV, 1)
fc("shed", "#a77f4c", "#6e5130"); fc("shed_r", OLV, OLV_D); fc("shed_in", "#7a5a38")
fc("hull", TER, IND_D); fc("hull2", OCH, IND_D, 1); fc("shield1", IND_L, IND_D, 1); fc("shield2", OCH_L, TER_D, 1)
fc("prow", OLV, IND_D, 1)
fc("mpost", INK, OCH_D); fc("ring", OCH_L, OCH_D, 1); sc("rope", OCH_D, 2); sc("chalk", "#fbf5e6", 2)
fc("road", BUFF, OCH_D, 1); fc("tree", OLV, OLV_D); fc("tree2", SAGE, OLV_D, 1); sc("trunk", OCH_D, 3)
fc("tunic", IND, IND_D, 1); fc("tunic2", TER, TER_D, 1); fc("skin", "#efd9b5", TER_D, 1); sc("leg", INK, 2)
fc("bag", OCH, OCH_D, 1); sc("staff", OCH_D, 2)
sc("leader", INK, 1)

# --- sun (solar)
SUN = (56.3, 34.0)


def sun_shapes():
    cx, cy = SUN
    ch = []
    for i in range(12):
        a = 2 * math.pi * i / 12 + 0.13
        tip = (cx + 22 * math.cos(a) / PXX, cy + 22 * math.sin(a) / PXY)
        b1 = (cx + 14 * math.cos(a - 0.2) / PXX, cy + 14 * math.sin(a - 0.2) / PXY)
        b2 = (cx + 14 * math.cos(a + 0.2) / PXX, cy + 14 * math.sin(a + 0.2) / PXY)
        ch.append(poly([tip, b1, b2], dv(0, "ray")))
    ch.append(poly(circ_pts(cx, cy, 14.5, 16), dv(0, "sun")))
    ch += [dot(cx - 5 / PXX, cy - 3 / PXY, 4, dv(0, "eye", "qf")), dot(cx + 5 / PXX, cy - 3 / PXY, 4, dv(0, "eye", "qf")),
           ln([(cx, cy - 2 / PXY), (cx - 1 / PXX, cy + 2 / PXY), (cx + 1 / PXX, cy + 2.5 / PXY)], dv(0, "face", "ql")),
           ln([(cx - 6 / PXX, cy + 5 / PXY), (cx, cy + 8 / PXY), (cx + 6 / PXX, cy + 5 / PXY)], dv(0, "face", "ql"))]
    return ch


# --- windmill (heat pump): a post mill on a trestle
MX, MY = 12.4, 53.0
mill = [ln([(MX, 60), (MX, GY)], dv(1, "post", "ql")),
        ln([(MX - 3.4, GY), (MX, 70)], dv(1, "post", "ql")), ln([(MX + 3.4, GY), (MX, 70)], dv(1, "post", "ql")),
        poly([(MX - 2.4, 50), (MX, 45.6), (MX + 2.4, 50), (MX + 2.4, 62.0), (MX - 2.4, 62.0)], dv(1, "mill")),
        poly([(MX - 2.4, 50), (MX, 45.6), (MX + 2.4, 50)], dv(1, "mill_r"))]
for k in range(4):
    a = math.pi / 4 + k * math.pi / 2
    tip = (MX + 26 * math.cos(a) / PXX, MY + 26 * math.sin(a) / PXY)
    mill.append(ln([(MX, MY), tip], dv(1, "sail", "ql")))
    side = (MX + 22 * math.cos(a + 0.22) / PXX, MY + 22 * math.sin(a + 0.22) / PXY)
    base = (MX + 8 * math.cos(a + 0.5) / PXX, MY + 8 * math.sin(a + 0.5) / PXY)
    mill.append(ln([base, side, tip], dv(1, "sail_x", "ql1")))
mill.append(dot(MX, MY, 6, dv(1, "ring", "qf")))

# --- cauldron (hot water) on a tripod over a fire
KX = 4.4
cauldron = [ln([(KX - 2.6, GY), (KX, 66.5)], dv(1, "stick", "ql")), ln([(KX + 2.6, GY), (KX, 66.5)], dv(1, "stick", "ql")),
            ln([(KX, 66.5), (KX, 71)], dv(1, "leg", "ql1")),
            poly([(KX - 2.4, 71), (KX + 2.4, 71), (KX + 2.0, 75.5), (KX + 1.0, 77.2), (KX - 1.0, 77.2),
                  (KX - 2.0, 75.5)], dv(1, "pot")),
            poly([(KX - 1.8, GY), (KX - 1.0, 78.6), (KX - 0.4, 80.2), (KX + 0.3, 78.2), (KX + 1.0, 80.0),
                  (KX + 1.8, GY)], "fire", {"expr": "view * hp_on * dhw_on < 1"}),
            poly([(KX - 0.9, GY), (KX - 0.2, 80.0), (KX + 0.8, GY)], "fire2", {"expr": "view * hp_on * dhw_on < 1"})]

# --- the hall (home): two storeys of arcades under a shingled roof
HX0, HX1 = 20.0, 42.0
HYR, HY2, HY1 = 40.6, 48.6, 65.4
hall = [
    poly([(HX0 - 1.4, HY2 + 0.4), (HX0 + 2.6, HYR), (HX1 - 2.6, HYR), (HX1 + 1.4, HY2 + 0.4)], "hall_r"),
]
for i in range(1, 4):
    y = HYR + i * (HY2 - HYR) / 4
    xl = HX0 + 2.6 - 4.0 * i / 4
    xr = HX1 - 2.6 + 4.0 * i / 4
    pts = []
    n = 8
    for j in range(n + 1):
        x = xl + (xr - xl) * j / n
        pts.append((x, y - (0.7 if j % 2 else 0)))
    hall.append(ln(pts, "shingle"))
hall += [
    rectp(HX0, HY2, HX1, GY, "hall_w"),
    rectp(HX0 + 1.4, HY2 + 1.6, HX1 - 1.4, HY1 - 0.8, "hall_in"),
    rectp(HX0 + 1.4, HY1 + 1.2, HX1 - 1.4, GY, "hall_in"),
    rectp(HX0 + 1.4, HY2 + 1.6, HX1 - 1.4, HY1 - 0.8, "warm", {"expr": "view * z2_on < 1"}),
    rectp(HX0 + 1.4, HY1 + 1.2, HX1 - 1.4, GY, "warm", {"expr": "view * z1_on < 1"}),
    # arches over each storey (blue stitched spandrels) and the floor band
    poly([(HX0 + 1.4, HY2 + 1.6), (HX1 - 1.4, HY2 + 1.6), (HX1 - 1.4, HY2 + 3.6), ((HX0 + HX1) / 2 + 3, HY2 + 2.4),
          ((HX0 + HX1) / 2, HY2 + 3.0), ((HX0 + HX1) / 2 - 3, HY2 + 2.4), (HX0 + 1.4, HY2 + 3.6)], "arch"),
    poly([(HX0 + 1.4, HY1 + 1.2), (HX1 - 1.4, HY1 + 1.2), (HX1 - 1.4, HY1 + 3.2), ((HX0 + HX1) / 2 + 3, HY1 + 2.0),
          ((HX0 + HX1) / 2, HY1 + 2.6), ((HX0 + HX1) / 2 - 3, HY1 + 2.0), (HX0 + 1.4, HY1 + 3.2)], "arch"),
    rectp(HX0, HY1 - 0.8, HX1, HY1 + 1.2, "col"),
    ln([(HX0 + 0.5, HY2 + 2), (HX0 + 0.5, GY - 0.5)], "couch_o"), ln([(HX1 - 0.5, HY2 + 2), (HX1 - 0.5, GY - 0.5)], "couch_o"),
]

# --- the keep (battery): a treasury/granary tower whose store fills with grain
KX0, KX1, KYT = 44.6, 50.6, 57.4
keep = [
    rectp(KX0, KYT, KX1, GY, dv(0, "keep")),
]
for j in range(4):
    w = (KX1 - KX0) / 7
    x0 = KX0 + j * 2 * w
    keep.append(rectp(x0, KYT - 2.4, x0 + w, KYT + 0.2, dv(0, "keep_d")))
keep += [
    rectp(KX0 + 1.4, KYT + 3.0, KX1 - 1.4, GY - 4.4, dv(0, "store", "qf")),
    {"type": "box", "class": dv(0, "grain", "q"), "width": "4%",
     "height": {"expr": f"bat_pct * {(GY - 4.4 - KYT - 3.0) / 100:.4f} * 1%"},
     "at": [r2((KX0 + KX1) / 2), {"expr": f"{GY - 4.4} - bat_pct * {(GY - 4.4 - KYT - 3.0) / 200:.4f}"}]},
    poly([((KX0 + KX1) / 2 - 1.3, GY), ((KX0 + KX1) / 2 - 1.3, GY - 2.6), ((KX0 + KX1) / 2, GY - 3.6),
          ((KX0 + KX1) / 2 + 1.3, GY - 2.6), ((KX0 + KX1) / 2 + 1.3, GY)], dv(0, "door", "qf")),
    ln([(KX0 + 0.5, KYT + 1), (KX0 + 0.5, GY - 0.5)], dv(0, "couch_t", "ql1")),
    ln([(KX1 - 0.5, KYT + 1), (KX1 - 0.5, GY - 0.5)], dv(0, "couch_t", "ql1")),
]

# --- gatehouse (inverter): a tower with an arched gate and a pointed roof
GX0, GX1, GYT = 53.6, 59.0, 57.0
GXC = (GX0 + GX1) / 2
gate = [
    rectp(GX0, GYT, GX1, GY, dv(0, "gate")),
    poly([(GX0 - 0.8, GYT + 0.2), (GXC, GYT - 5.6), (GX1 + 0.8, GYT + 0.2)], dv(0, "gate_r")),
    poly([(GXC - 1.6, GY), (GXC - 1.6, 74.5), (GXC - 0.8, 72.6), (GXC, 72.0), (GXC + 0.8, 72.6), (GXC + 1.6, 74.5),
          (GXC + 1.6, GY)], dv(0, "gate_a", "qf")),
    rectp(GXC - 1.4, 61.0, GXC + 1.4, 64.6, dv(0, "gate_r", "qf")),
    ln([(GX0 + 0.5, GYT + 1), (GX0 + 0.5, GY - 0.5)], dv(0, "couch_v", "ql1")),
    ln([(GX1 - 0.5, GYT + 1), (GX1 - 0.5, GY - 0.5)], dv(0, "couch_v", "ql1")),
]

# --- boat-shed (garage) with a mooring post (wallbox)
SX0, SX1, SYT = 65.4, 82.6, 62.0
shed = [
    rectp(SX0, SYT, SX1, GY, "shed_in"),
    poly([(SX0 - 1.2, SYT + 0.6), (SX0 + 2.0, SYT - 6.0), (SX1 - 2.0, SYT - 6.0), (SX1 + 1.2, SYT + 0.6)], "shed_r"),
    rectp(SX0, SYT, SX0 + 1.0, GY, "shed"), rectp(SX1 - 1.0, SYT, SX1, GY, "shed"),
]
for i in range(1, 4):
    y = SYT - 6.0 + i * 1.6
    shed.append(ln([(SX0 + 2.0 - 0.53 * i * 1.6, y), (SX1 - 2.0 + 0.53 * i * 1.6, y)], "couch_g"))
PX_, PYT = 62.4, 68.0
mpost = [rectp(PX_ - 0.6, PYT, PX_ + 0.6, GY, dv(0, "mpost")),
         poly(circ_pts(PX_ + 0.6 + 4 / PXX, 71.0, 4, 8), dv(0, "ring", "qf"))]

# --- the longship (car), drawn up in the shed, mast lowered


def sx(x):
    """Ship drawing coordinates (designed for a 64-82 berth) mapped into the shed."""
    return SX0 + 1.0 + (x - 64.0) * (SX1 - SX0 - 2.0) / 18.0


ship = [
    poly([(sx(64.6), 72.6), (sx(67.0), 78.6), (sx(79.0), 78.6), (sx(81.4), 72.6), (sx(78.6), 75.0), (sx(67.4), 75.0)],
         dv(0, "hull")),
    poly([(sx(67.0), 78.6), (sx(66.0), 77.0), (sx(80.0), 77.0), (sx(79.0), 78.6)], dv(0, "hull2", "qf")),
    poly([(sx(64.6), 72.6), (sx(64.0), 68.8), (sx(65.6), 67.6), (sx(66.4), 68.6), (sx(65.4), 69.2), (sx(65.6), 73.6)],
         dv(0, "prow", "qf")),
    poly([(sx(81.4), 72.6), (sx(82.0), 69.2), (sx(80.8), 68.4), (sx(80.6), 73.6)], dv(0, "prow", "qf")),
    ln([(sx(66.0), 73.8), (sx(80.0), 73.8)], dv(0, "post", "ql")),
]
for i, x in enumerate([68.2, 70.6, 73.0, 75.4, 77.8]):
    ship.append(dot(sx(x), 75.6, 9, dv(0, "shield1" if i % 2 == 0 else "shield2", "q")))
ship_g = shapes("car", ship, {"$": "ev_present", "eq": 0})
RING = (PX_ + 0.6 + 4 / PXX, 71.0)
rope_g = shapes("cable", [ln([(RING[0] + 3 / PXX, 71.6), (sx(63.6), 73.6), (sx(64.8), 72.4)], dv(0, "rope", "ql"))],
                {"expr": "ev_present * ev_plugged < 1"})
berth = []
B0, B1 = sx(65.0), sx(81.0)
for (a, b) in [((B0, 70.0), (B1, 70.0)), ((B1, 70.0), (B1, 79.6)), ((B1, 79.6), (B0, 79.6)), ((B0, 79.6), (B0, 70.0))]:
    berth += [ln(s, "chalk") for s in dashes([a, b], 6, 4)]
berth_g = shapes("bay", berth, {"$": "ev_present", "eq": 1})
tc("nocar", "caption", "#fbf5e6")
nocar = lab("No car", "nocar", "nocar", {"$": "ev_present", "eq": 1}, at=((B0 + B1) / 2, 74.8))

# --- feasting in the upper hall (energy view only; the heat view shows zone 2 there)
fc("table", OLV, IND_D, 1)
feast = [rectp(HX0 + 3.0, 61.0, HX1 - 3.0, 62.8, "table")]
for i, x in enumerate([HX0 + 5.0, HX0 + 9.5, HX1 - 9.5, HX1 - 5.0]):
    feast += [poly([(x - 1.4, 61.0), (x - 1.0, 56.6), (x + 1.0, 56.6), (x + 1.4, 61.0)], "tunic" if i % 2 else "tunic2"),
              dot(x, 54.8, 9, "skin")]
feast += [poly([(HX0 + 7.2, 61.0), (HX0 + 7.6, 59.4), (HX0 + 8.0, 61.0)], "bag"),
          poly([(HX1 - 7.6, 61.0), (HX1 - 7.2, 59.4), (HX1 - 6.8, 61.0)], "bag")]
feast_g = shapes("feast", feast, {"$": "view", "ne": 0})

# --- messenger road (grid): a road leaving the strip, with a running messenger


def messenger(cx, cy, facing, hidden):
    f = facing
    ch = [
        poly([(cx - 1.3 * f, cy - 2.0), (cx + 1.1 * f, cy - 2.0), (cx + 1.8 * f, cy + 3.4), (cx - 1.8 * f, cy + 3.4)],
             "tunic"),
        dot(cx + 0.2 * f, cy - 4.4, 9, "skin"),
        ln([(cx - 0.8 * f, cy + 3.4), (cx - 2.4 * f, cy + 7.4)], "leg"),
        ln([(cx + 0.8 * f, cy + 3.4), (cx + 2.2 * f, cy + 6.4), (cx + 3.0 * f, cy + 7.4)], "leg"),
        ln([(cx + 1.0 * f, cy - 1.4), (cx + 3.0 * f, cy - 3.6)], "leg"),
        ln([(cx - 1.0 * f, cy - 1.0), (cx - 3.0 * f, cy + 1.6)], "leg"),
        ln([(cx + 3.2 * f, cy - 6.6), (cx + 3.2 * f, cy + 7.4)], "staff"),
        poly([(cx - 2.8 * f, cy - 0.6), (cx - 1.4 * f, cy - 0.6), (cx - 1.4 * f, cy + 1.6), (cx - 2.8 * f, cy + 1.6)],
             "bag"),
    ]
    return shapes(f"msg{'l' if f < 0 else 'r'}", ch, hidden)


road = [poly([(86.0, GY - 0.2), (99.4, GY - 1.6), (99.4, GY + 2.6), (86.0, GY + 1.4)], dv(0, "road", "qf"))]
grid_marker = [ln([(97.6, GY - 9.0), (97.6, GY - 0.8)], dv(0, "post", "ql")),
               poly([(96.2, GY - 9.6), (99.0, GY - 9.6), (99.0, GY - 7.0), (96.2, GY - 7.0)], dv(0, "gate_r", "qf"))]
msg_in = messenger(91.2, 72.0, -1, {"expr": "(view > 0) + (grid_dir < 1)"})          # importing: walks to the house
msg_out = messenger(91.2, 72.0, 1, {"expr": "(view > 0) + (grid_dir > 0)"})          # exporting: walks away
msg_q = [poly([(89.9, 70.0), (92.3, 70.0), (93.0, 75.4), (89.4, 75.4)], "q"), dot(91.2, 67.6, 9, "q"),
         ln([(90.4, 75.4), (89.0, 79.4)], "ql"), ln([(92.0, 75.4), (93.4, 79.4)], "ql")]
msg_quiet = shapes("msgq", msg_q, {"$": "view", "eq": 0})

# --- scene-divider trees (Bayeux's interlaced trees)


def tree(cx, base, h, cls):
    return [ln([(cx, base), (cx, base - h * 0.45)], "trunk"),
            poly([(cx, base - h), (cx + 2.2, base - h * 0.62), (cx + 1.0, base - h * 0.62), (cx + 2.4, base - h * 0.36),
                  (cx - 2.4, base - h * 0.36), (cx - 1.0, base - h * 0.62), (cx - 2.2, base - h * 0.62)], cls)]


trees = tree(84.4, GY, 18, "tree2")

# ------------------------------------------------------------------ flows (running stitches)
sc("fe", IND, 2); fc("fe_h", IND, IND_D, 1)
sc("fh", TER, 2); fc("fh_h", TER, TER_D, 1)
E = dict(cls="fe", head_cls="fe_h")
H = dict(cls="fh", head_cls="fh_h")
f_pv = stitch_flow("f_pv", [(SUN[0], 40.2), (SUN[0], 51.0)], "pv_kw", gate="pv_kw < 0.05", **E)
f_bat = stitch_flow("f_bat", [(GX0 - 0.4, 69.0), (KX1 + 0.4, 69.0)], "bat_kw", gate="bat_kw < 0.05", both=True,
                    fwd_hidden={"$": "bat_dir", "ne": 1}, rev_hidden={"$": "bat_dir", "eq": 1}, **E)
f_home = stitch_flow("f_home", [(GX0 + 1.2, GY + 0.4), (GX0 + 1.2, 85.6), (39.4, 85.6), (39.4, GY - 1.2)], "home_kw",
                     gate="home_kw < 0.05", **E)
f_grid = stitch_flow("f_grid", [(97.0, 85.6), (GX1 - 1.2, 85.6), (GX1 - 1.2, GY + 0.2)], "grid_kw",
                     gate="grid_kw < 0.05", both=True,
                     fwd_hidden={"$": "grid_dir", "ne": 1}, rev_hidden={"$": "grid_dir", "eq": 1}, **E)
f_ev = stitch_flow("f_ev", [(GX1 + 0.3, 64.0), (PX_, 64.0), (PX_, PYT - 0.3)], "ev_kw",
                   gate="ev_present * ev_plugged * ev_kw < 0.05", **E)
f_chg = stitch_flow("f_chg", [(PX_ + 0.6 + 8 / PXX, 74.0), (66.2, 75.4)], "ev_kw",
                    gate="ev_present * ev_plugged * ev_kw < 0.05", dash=5, gap=3, **E)

f_z2 = stitch_flow("f_z2", [(MX + 2.8, 60.4), (HX0 - 0.2, 60.4)], "hp_kw", gate="hp_on * z2_on < 1", **H)
f_z1 = stitch_flow("f_z1", [(MX + 0.8, 74.0), (HX0 - 0.2, 74.0)], "hp_kw", gate="hp_on * z1_on < 1", **H)
f_dhw = stitch_flow("f_dhw", [(MX - 0.8, 76.0), (KX + 2.4, 76.0)], "hp_kw", gate="hp_on * dhw_on < 1", **H)

# ------------------------------------------------------------------ tituli (readings, stitched words)
tc("v", "label", INK, **{"text-align": "end"})
tc("u", "caption", INK)
tc("n", "caption", TER_D)
tc("s", "caption", IND_D)


def vrow(vid, key, lo, hi, unit, step=0.1, hidden=None, rid=None):
    return row([lab(num(key, lo, hi, step), "v", vid), lab(unit, "u")], hidden=hidden, rid=rid)


def tit(tid, cx, cy, rows, hidden=None):
    return col(rows, cid=tid, at=(cx, cy), hidden=hidden)


e_tit = [
    tit("t_pv", 46.4, 32.4, [vrow("pv", "pv_kw", 0, 99.9, "kW"), lab("SOLAR", "n")]),
    tit("t_inv", 66.4, 49.6, [vrow("inv", "inv_kw", 0, 99.9, "kW"), lab("INVERTER", "n")]),
    tit("t_bat", 48.6, 46.0, [vrow("batp", "bat_pct", 0, 100, "%", 1), vrow("batk", "bat_kw", 0, 99.9, "kW"),
                              lab("BATTERY", "n")]),
    tit("t_home", 31.0, 75.8, [vrow("home", "home_kw", 0, 99.9, "kW"), lab("HOME", "n")]),
    tit("t_car", 74.0, 35.6, [
        row([row([lab(num("ev_kw", 0, 22), "v", "evkw"), lab("kW", "u")],
                 hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}, rid="ev_l1"),
             row([lab(num("ev_soc", 0, 100, 1), "v", "evsoc"), lab("%", "u")], rid="ev_l2")], gap="2mm"),
        lab("CAR CHARGING", "n", "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("CAR PLUGGED IN", "n", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("CAR NOT PLUGGED", "n", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}),
    ], hidden={"$": "ev_present", "eq": 0}),
    tit("t_grid", 92.6, 54.0, [lab("GRID", "n")]),
]


def ztit(tid, cx, cy, z, sp, on):
    return tit(tid, cx, cy, [
        row([lab(f"ZONE {z}", "n"), lab({"$": on, "eq": 1, "then": "heating", "else": "idle"}, "s", f"z{z}st")],
            gap="1.2mm", align="center"),
        row([lab("set", "u"), lab(num(sp, 5, 35), "v", f"z{z}sp"), lab("°C", "u")])])


h_tit = [
    ztit("t_z2", 31.0, 58.4, 2, "z2_sp", "z2_on"),
    ztit("t_z1", 31.0, 75.6, 1, "z1_sp", "z1_on"),
    tit("t_hp", 23.6, 32.6, [vrow("hp", "hp_kw", 0, 99.9, "kW"), lab("HEAT PUMP", "n")]),
    tit("t_dhw", 8.0, 32.6, [vrow("dhw", "dhw_t", 0, 99, "°C", 1), lab("HOT WATER", "n")]),
]
h_lead = shapes("h_lead", [ln([(KX, 37.4), (KX, 66.0)], "leader"), ln([(19.4, 37.4), (MX + 1.4, 45.4)], "leader")])
e_lead = shapes("e_lead", [ln([(94.6, 55.4), (97.4, GY - 9.8)], "leader")])

# ------------------------------------------------------------------ header
tc("tabt", "title", "#f4e9cc")
tc("tabt_q", "title", "#857350")
C["tab"] = {"background-color": OCH_L, "background-opacity": 0, "border-color": LIN_D, "border-width": 2,
            "border-radius": 4, "while": [{"state": "pressed", "background-color": OCH_L, "background-opacity": 100}]}
C["tab_on"] = {"background-color": IND, "background-opacity": 100, "border-color": OCH, "border-width": 2}


def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 9.7], "width": f"{round(x1 - x0)}%", "height": "15%",
            "padding": 0, "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, [{"$": "view", "eq": v, "then": "tabt", "else": "tabt_q"}], at=(50, 50))]}


tc("hw_exp", "title", OLV_D); tc("hw_imp", "title", TER_D)
tc("hn_exp", "numeral", OLV_D, **{"text-align": "end"}); tc("hn_imp", "numeral", TER_D, **{"text-align": "end"})
tc("hu_exp", "body", OLV_D); tc("hu_imp", "body", TER_D)
tc("hsub", "caption", INK)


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

tc("hz1", "numeral", TER_D, **{"text-align": "end"}); tc("hz2", "numeral", IND, **{"text-align": "end"})
tc("hzu", "body", INK); tc("hzn1", "caption", TER_D); tc("hzn2", "caption", IND)


def zt(zid, key, z, ncls, ucls):
    return col([lab(f"ZONE {z}", ucls),
                row([lab(num(key, 0, 99.9), ncls, zid), lab("°C", "hzu")], gap="0.6mm", align="center")],
               align="start")


hero_h = {"type": "box", "id": "hero_h", "at": [72.2, 9.7], "width": "54%", "height": 62, "padding": 0,
          "children": [row([zt("z1t", "z1_t", 1, "hz1", "hzn1"), zt("z2t", "z2_t", 2, "hz2", "hzn2")],
                           gap="1.6mm", align="center", at=[50, 50])]}

# ------------------------------------------------------------------ assemble
art = [
    shapes("weave", weave), shapes("ground", ground), shapes("borders", borders + frame),
    shapes("trees", trees),
    shapes("sun", sun_shapes()), shapes("mill", mill), shapes("cauldron", cauldron), shapes("hall", hall),
    shapes("keep", keep), shapes("gate", gate), shapes("shed", shed), shapes("road", road + grid_marker),
    shapes("mpost", mpost), feast_g, berth_g, nocar, ship_g, rope_g, msg_in, msg_out, msg_quiet,
]
energy = group("energy", [f_pv, f_bat, f_home, f_grid, f_ev, f_chg, e_lead, *e_tit, hero_e], {"$": "view", "ne": 0})
heat = group("heat", [f_z2, f_z1, f_dhw, h_lead, *h_tit, hero_h], {"$": "view", "ne": 1})
tabs = [tab("tab_e", 1.5, 18.5, "Energy", 0), tab("tab_h", 19.5, 44, "Heat pump", 1)]

doc = {"lumilang": 1, "id": "tapestry_house", "classes": C,
       "root": {"type": "box", "id": "linen", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": LIN},
                "children": art + [energy, heat] + tabs}}


# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "15": "#7b5939",
    "21.13": "#efdfc6",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: finished(doc), GROUND))

