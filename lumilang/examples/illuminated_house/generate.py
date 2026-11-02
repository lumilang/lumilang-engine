#!/usr/bin/env python3
"""Generate illuminated_house.lumi.json - DOC."""
import math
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


# ------------------------------------------------------------------ palette (hex: a manuscript's pigments)
INK, INK2 = "#2b1d10", "#5a4630"
RUB = "#a3231a"                       # rubric red / vermilion
GOLD, GOLD_L, GOLD_D = "#c9a227", "#e6c350", "#8a6a12"
AZ, AZ_L, AZ_D = "#22408c", "#3a5cae", "#172d66"
VEL, VEL_L, VEL_D, VEL_DD = "#efe2c2", "#f9f1dc", "#e0cca0", "#c9b284"
GRN, GRN_D, GRN_L = "#5d8a35", "#41672a", "#7da84a"
EARTH = "#c4a577"
PLA, PLA_S = "#ecd9b5", "#d6be93"      # plaster, plaster in shade
TIM = "#5a3a22"                       # timber
TILE, TILE_D = "#a8321e", "#74220f"
ROOM, FLOOR = "#f4e6c6", "#b98a52"
WARM = "#f6c27a"
COP, COP_D = "#b8692e", "#7d4219"
STONE, STONE_D = "#d8d0bd", "#9f9580"
THATCH, THATCH_D = "#c79f4c", "#8f6d2a"
BARN = "#5f412a"
CAR, CAR_D = "#b0281c", "#6e150c"
GLASS = "#cfe0e6"
EXP, IMP = "#2f7a3a", "#b52a1c"
Q, Q_D, Q_S = "#d3c4a2", "#b9a882", "#a8977a"   # quiet (other view) silhouette

C = {}


def fc(name, fill, stroke=None, sw=1):
    """A paint class usable on shapes polygons (fill) and boxes (background)."""
    fill_style = {"fill-color": fill, "background-color": fill}
    if stroke:
        fill_style["stroke-color"] = stroke
        fill_style["stroke-width"] = sw
    C[name] = fill_style
    return name


def sc(name, stroke, w=1):
    C[name] = {"stroke-color": stroke, "stroke-width": w}
    return name


def tc(name, font, color, **kw):
    C[name] = {"font": font, "color": color, **kw}
    return name


def dv(view, cls, q="q"):
    """Device paint: its colours in its own view, a quiet silhouette in the other."""
    return [{"$": "view", "eq": view, "then": cls, "else": q}]


fc("q", Q, Q_S)
fc("qd", Q_D)
sc("ql", Q_S, 1)

# scenery
fc("sky", AZ); sc("lat", AZ_L, 1); fc("bez", GOLD_L)
fc("hill", GRN); fc("hill_d", GRN_D); fc("path", EARTH); sc("tuft", GRN_D, 1)
fc("fl_r", RUB); fc("fl_w", VEL_L); fc("fl_b", AZ_L)
fc("sun", GOLD_L, GOLD_D); fc("ray", GOLD); fc("ray2", RUB); fc("ink", INK); sc("inkl", INK, 1)
fc("pla", PLA, TIM); fc("pla_s", PLA_S, TIM); fc("tim", TIM); sc("timl", TIM, 2)
fc("tile", TILE, TILE_D); sc("tilel", TILE_D, 1); sc("barge", "#6b2a14", 4)
fc("room", ROOM); fc("floor", FLOOR); fc("warm", WARM); fc("win", AZ_D, TIM); fc("rose", GOLD, TIM)
fc("thatch", THATCH, THATCH_D); sc("straw", THATCH_D, 1); fc("barn", BARN); fc("post", TIM)
sc("leader", INK, 1)
# devices
fc("pv", AZ_D, GOLD); sc("pvl", GOLD, 1)
fc("inv", "#e9dfc6", INK); fc("inv_d", GOLD)
fc("chest", "#7a4a24", INK); fc("iron", "#3a2a1a"); fc("coin", GOLD_L); fc("slot", "#2a1a0c")
fc("pole", TIM); sc("wire", INK, 1)
fc("wb", "#2f5a3a", INK); fc("wb_l", GOLD_L)
fc("hp", STONE, INK); fc("fan", "#3a2f25"); fc("blade", RUB); sc("grill", STONE_D, 1)
fc("tank", COP, COP_D); fc("tank_b", COP_D)
fc("car", CAR, CAR_D); fc("glass", GLASS, CAR_D); fc("wheel", INK); fc("hub", GOLD)
sc("cable", INK, 2); sc("chalk", "#efe4c8", 2)
# flows
sc("fe", GOLD_L); sc("fe_edge", INK); fc("fe_h", GOLD_L, INK)
sc("fh", "#d8462c"); sc("fh_edge", INK); fc("fh_h", "#d8462c", INK)
# text
tc("v", "label", INK, **{"text-align": "end"})
tc("u", "caption", INK)
tc("n", "caption", RUB)
tc("s", "caption", INK2)
tc("nocar", "caption", VEL_L)
# frame, border
fc("frame_gold", GOLD); fc("frame_red", RUB)
fc("band", VEL_L, "#7a5a3a")

# ------------------------------------------------------------------ the miniature
FX0, FY0, FX1, FY1 = 5.0, 19.4, 97.5, 94.6          # frame outside
IX0, IY0, IX1, IY1 = 5.7, 20.5, 96.8, 93.6          # painted field

HILL = [(IX0, 66), (12, 63.5), (20, 64.5), (30, 62), (42, 64), (55, 63), (68, 64.5), (80, 62.5),
        (90, 64), (IX1, 63), (IX1, IY1), (IX0, IY1)]


def hill_y(x):
    for (x0, y0), (x1, y1) in zip(HILL, HILL[1:10]):
        if x0 <= x <= x1:
            return y0 + (y1 - y0) * (x - x0) / (x1 - x0)
    return 64


def lattice_ends(slope, offset, x0, x1, y0, y1):
    """The two ends of y = slope*x + offset clipped to the rectangle, or None when it leaves less than a visible stroke."""
    points = []
    for x in (x0, x1):
        y = slope * x + offset
        if y0 <= y <= y1:
            points.append((x, y))
    for y in (y0, y1):
        x = (y - offset) * slope
        if x0 <= x <= x1:
            points.append((x, y))
    points = sorted(set((round(x, 2), round(y, 2)) for x, y in points))
    if len(points) < 2:
        return None
    (first_x, first_y), (last_x, last_y) = points[0], points[-1]
    return ((first_x, first_y), (last_x, last_y)) if abs(first_x - last_x) + abs(first_y - last_y) > 3 else None


def diaper_lines(x0, x1, y0, y1, spacing):
    lines = []
    for slope in (1, -1):
        first_step = math.floor(((y0 - slope * x1) if slope == 1 else (y0 + x0)) / spacing) - 1
        for step in range(int(first_step), int(first_step) + 60):
            ends = lattice_ends(slope, step * spacing, x0, x1, y0, y1)
            if ends:
                (first_x, first_y), (last_x, last_y) = ends
                lines.append(ln([(first_x / PXX, first_y / PXY), (last_x / PXX, last_y / PXY)], "lat"))
    return lines


def diaper_dots(x0, x1, y0, y1, spacing):
    dots = []
    for column in range(-30, 60):
        for row in range(-30, 60):
            left, right = (column + 0.5) * spacing, (row + 0.5) * spacing
            x, y = (right - left) / 2, (right + left) / 2
            if x0 + 4 < x < x1 - 4 and y0 + 4 < y < y1 - 4 and (column + row) % 2 == 0:
                if y / PXY < hill_y(x / PXX) - 1.5:
                    dots.append(dot(x / PXX, y / PXY, 3, "bez"))
    return dots


def diaper():
    """Ultramarine ground with a lozenge lattice and gold bezants (the classic Gothic diaper)."""
    x0, x1, y0, y1 = IX0 * PXX, IX1 * PXX, IY0 * PXY, 66 * PXY
    spacing = 22.0
    return diaper_lines(x0, x1, y0, y1, spacing), diaper_dots(x0, x1, y0, y1, spacing)


def sun(cx, cy):
    ch = []
    for i in range(12):
        a = 2 * math.pi * i / 12
        L = 21 if i % 2 == 0 else 17
        tip = (cx + L * math.cos(a) / PXX, cy + L * math.sin(a) / PXY)
        b1 = (cx + 11 * math.cos(a - 0.22) / PXX, cy + 11 * math.sin(a - 0.22) / PXY)
        b2 = (cx + 11 * math.cos(a + 0.22) / PXX, cy + 11 * math.sin(a + 0.22) / PXY)
        ch.append(poly([tip, b1, b2], "ray" if i % 2 == 0 else "ray2"))
    ch.append(poly(circ_pts(cx, cy, 12.5, 16), "sun"))
    ch += [dot(cx - 4 / PXX, cy - 2.5 / PXY, 3, "ink"), dot(cx + 4 / PXX, cy - 2.5 / PXY, 3, "ink"),
           ln([(cx - 4.5 / PXX, cy + 3.5 / PXY), (cx, cy + 5.5 / PXY), (cx + 4.5 / PXX, cy + 3.5 / PXY)], "inkl")]
    return ch


lat, bez = diaper()
sky = [rectp(IX0, IY0, IX1, 70, "sky")] + lat
sky2 = bez + sun(11.5, 29.0)

ground = [poly(HILL, "hill"),
          poly([(IX0, 76), (30, 74), (60, 75.5), (IX1, 74), (IX1, IY1), (IX0, IY1)], "hill_d"),
          poly([(IX0, 89.2), (40, 88.8), (IX1, 89.4), (IX1, IY1), (IX0, IY1)], "path")]
for i, x in enumerate([8, 14, 21, 33, 41, 47, 58, 66, 79, 87, 93]):
    y = 91.3 + (0.9 if i % 2 else -0.4)
    ground.append(dot(x, y, 4, ["fl_r", "fl_w", "fl_b"][i % 3]))
    ground.append(ln([(x - 0.8, y + 1.6), (x, y + 0.6), (x + 0.8, y + 1.6)], "tuft"))

# --- grid: a timber pole with a wire to the gable
PX = 95.4
grid_dev = [
    rectp(PX - 0.5, 31.5, PX + 0.5, 89, dv(0, "pole")),
    rectp(PX - 2.6, 32.4, PX + 1.4, 33.6, dv(0, "pole")),
    dot(PX - 2.2, 31.6, 4, dv(0, "ink", "qd")), dot(PX + 1.0, 31.6, 4, dv(0, "ink", "qd")),
]
WIRE = [(PX - 2.2, 32.6), (86, 39.5), (78, 44.2), (71.6, 46.2)]
grid_dev.append(ln(WIRE, dv(0, "wire", "ql")))
grid_dev.append(ln([(PX + 1.0, 32.6), (IX1, 33.6)], dv(0, "wire", "ql")))

# --- house: side wall (left) under the roof plane, front gable (right) cut away into two rooms
GX0, GX1, GPK, GY = 53.0, 74.0, 63.5, 53.0          # gable
RX = 20.5                                           # roof plane depth (to the left)
house = [
    rectp(32.5, 53, 53, 88.6, "pla_s"),
    ln([(32.5, 70.4), (53, 70.4)], "timl"), ln([(32.5, 53.4), (53, 53.4)], "timl"),
    ln([(32.9, 53), (32.9, 88.6)], "timl"),
    poly([(GPK - RX, 30), (GPK, 30), (GX0, GY), (GX0 - RX, GY)], "tile"),
]
for v in (0.2, 0.4, 0.6, 0.8):
    house.append(ln([(GPK - RX - 10.5 * v, 30 + 23 * v), (GPK - 10.5 * v, 30 + 23 * v)], "tilel"))
house += [
    rectp(GX0, GY, GX1, 88.6, "pla"),
    poly([(GX0, GY), (GX1, GY), (GPK, 31)], "pla"),
    poly(circ_pts(GPK, 44.5, 6.5, 12), "rose"),
    dot(GPK, 44.5, 6, "win"),
    ln([(GX0 - 1.2, GY + 1.6), (GPK, 29.4), (GX1 + 1.2, GY + 1.6)], "barge"),
    ln([(GPK - RX, 29.6), (GPK, 29.6)], "barge"),
    # rooms
    rectp(54.2, 54.2, 72.8, 69.8, "room"), rectp(54.2, 71.4, 72.8, 87.6, "room"),
    rectp(54.2, 67.6, 72.8, 69.8, "floor"), rectp(54.2, 85.4, 72.8, 87.6, "floor"),
    rectp(54.2, 54.2, 72.8, 69.8, "warm", {"expr": "view * z2_on < 1"}),
    rectp(54.2, 71.4, 72.8, 85.4, "warm", {"expr": "view * z1_on < 1"}),
    rectp(53, 69.8, 74, 71.4, "tim"),
    ln([(53.3, 53), (53.3, 88.6)], "timl"), ln([(73.7, 53), (73.7, 88.6)], "timl"),
    rectp(31.8, 88.2, 74.6, 89.6, "tim"),
]


def pv_pt(u, v):
    return (GPK - RX + RX * u - 10.5 * v, 30 + 23 * v)


pv = []
for r in range(2):
    for c in range(3):
        u0, u1 = 0.08 + c * 0.29, 0.08 + c * 0.29 + 0.26
        v0, v1 = 0.14 + r * 0.36, 0.14 + r * 0.36 + 0.32
        pv.append(poly([pv_pt(u0, v0), pv_pt(u1, v0), pv_pt(u1, v1), pv_pt(u0, v1)], dv(0, "pv")))
        um = (u0 + u1) / 2
        pv.append(ln([pv_pt(um, v0), pv_pt(um, v1)], dv(0, "pvl", "ql")))
        vm = (v0 + v1) / 2
        pv.append(ln([pv_pt(u0, vm), pv_pt(u1, vm)], dv(0, "pvl", "ql")))

# inverter on the side wall; battery as a strong-box (coffer) below it
INV = (37.5, 57.5)
inv_dev = [
    poly([(INV[0] - 2.7, INV[1] - 3.1), (INV[0] + 2.7, INV[1] - 3.1), (INV[0] + 2.7, INV[1] + 3.1),
          (INV[0] - 2.7, INV[1] + 3.1)], dv(0, "inv")),
    rectpx(INV[0], INV[1] - 1.0, 14, 4, dv(0, "inv_d", "qd")),
    dot(INV[0] - 1.2, INV[1] + 1.5, 3, dv(0, "ink", "qd")), dot(INV[0] + 1.2, INV[1] + 1.5, 3, dv(0, "ink", "qd")),
]
BX, BY0, BY1 = 37.0, 78.0, 86.6
BW = 3.9
bat_dev = [
    poly([(BX - BW, BY0 + 1.2), (BX - BW + 0.8, BY0 - 0.6), (BX, BY0 - 1.4), (BX + BW - 0.8, BY0 - 0.6),
          (BX + BW, BY0 + 1.2), (BX + BW, BY1), (BX - BW, BY1)], dv(0, "chest")),
    rectp(BX - BW, BY0 + 1.2, BX + BW, BY0 + 2.0, dv(0, "iron", "qd")),
    rectp(BX - 2.4, BY0 - 1.0, BX - 1.7, BY1, dv(0, "iron", "qd")),
    rectp(BX + 1.7, BY0 - 1.0, BX + 2.4, BY1, dv(0, "iron", "qd")),
    rectp(BX - 3.3, 81.6, BX + 3.3, 84.6, dv(0, "slot", "qd")),
    {"type": "box", "class": dv(0, "coin", "q"), "height": "2%",
     "width": {"expr": "bat_pct * 0.064 * 1%"},
     "at": [{"expr": f"{BX - 3.2} + bat_pct * 0.032"}, 83.1]},
]

# heat pump: a stone housing with a fan; hot-water tank: a copper cylinder
HPX, HPY = 81.2, 82.0
hp_dev = [
    poly([(77.0, 76.0), (85.4, 76.0), (85.4, 88.4), (77.0, 88.4)], dv(1, "hp")),
    poly(circ_pts(HPX - 0.3, HPY + 0.8, 11, 14), dv(1, "fan", "qd")),
]
for k in range(4):
    a = math.pi / 4 + k * math.pi / 2
    c0 = (HPX - 0.3, HPY + 0.8)
    tip = (c0[0] + 9.5 * math.cos(a) / PXX, c0[1] + 9.5 * math.sin(a) / PXY)
    s1 = (c0[0] + 6 * math.cos(a + 0.6) / PXX, c0[1] + 6 * math.sin(a + 0.6) / PXY)
    hp_dev.append(poly([c0, s1, tip], dv(1, "blade", "q")))
hp_dev += [ln([(77.8, 77.4 + i * 0.9), (84.6, 77.4 + i * 0.9)], dv(1, "grill", "ql")) for i in range(1)]
hp_dev.append(dot(HPX - 0.3, HPY + 0.8, 4, dv(1, "hub", "q")))

TX0, TX1, TY0, TY1 = 88.5, 91.6, 70.0, 88.4
tank_dev = [
    poly([(TX0, TY0 + 1.6), (TX0 + 0.5, TY0 + 0.4), ((TX0 + TX1) / 2, TY0), (TX1 - 0.5, TY0 + 0.4),
          (TX1, TY0 + 1.6), (TX1, TY1), (TX0, TY1)], dv(1, "tank")),
    rectp(TX0, 75.5, TX1, 76.3, dv(1, "tank_b", "qd")), rectp(TX0, 82.5, TX1, 83.3, dv(1, "tank_b", "qd")),
]

# garage: a thatched timber stable with a wallbox on its right post
garage = [
    rectp(7.6, 59.8, 30.0, 88.6, "barn"),
    rectp(6.4, 58.5, 7.6, 88.6, "post"), rectp(30.0, 58.5, 31.2, 88.6, "post"),
    poly([(5.6, 61.2), (31.8, 61.2), (28.6, 51.6), (8.8, 51.6)], "thatch"),
]
for i in range(1, 9):
    xb = 5.6 + i * 26.2 / 9
    xt = 8.8 + i * 19.8 / 9
    garage.append(ln([(xt, 52.2), (xb, 60.8)], "straw"))
WBX, WBY = 28.4, 66.0
wb_dev = [poly([(WBX - 1.2, WBY - 2.8), (WBX + 1.2, WBY - 2.8), (WBX + 1.2, WBY + 2.8), (WBX - 1.2, WBY + 2.8)],
               dv(0, "wb")),
          dot(WBX, WBY - 1.0, 4, dv(0, "wb_l", "qd"))]

car_body = [
    poly([(8.6, 85.6), (8.6, 81.6), (10.6, 80.0), (13.2, 76.6), (21.0, 76.6), (24.0, 79.8), (26.6, 80.8),
          (26.6, 85.6)], dv(0, "car")),
    poly([(13.8, 77.6), (17.2, 77.6), (17.2, 80.0), (11.6, 80.0)], dv(0, "glass", "qd")),
    poly([(18.0, 77.6), (20.6, 77.6), (23.0, 80.0), (18.0, 80.0)], dv(0, "glass", "qd")),
    dot(12.4, 86.0, 13, dv(0, "wheel", "qd")), dot(22.6, 86.0, 13, dv(0, "wheel", "qd")),
    dot(12.4, 86.0, 5, dv(0, "hub", "q")), dot(22.6, 86.0, 5, dv(0, "hub", "q")),
]
car_g = shapes("car", car_body, {"$": "ev_present", "eq": 0})
cable_g = shapes("cable", [ln([(WBX, WBY + 2.8), (WBX, 72.5), (27.6, 79.0), (26.6, 81.2)], dv(0, "cable", "ql"))],
                 {"expr": "ev_present * ev_plugged < 1"})
bay = []
for (a, b) in [((8.6, 76.0), (27.0, 76.0)), ((27.0, 76.0), (27.0, 88.0)), ((27.0, 88.0), (8.6, 88.0)),
               ((8.6, 88.0), (8.6, 76.0))]:
    n = 6
    for i in range(n):
        t0, t1 = i / n, (i + 0.55) / n
        bay.append(ln([(a[0] + (b[0] - a[0]) * t0, a[1] + (b[1] - a[1]) * t0),
                       (a[0] + (b[0] - a[0]) * t1, a[1] + (b[1] - a[1]) * t1)], "chalk"))
bay_g = shapes("bay", bay, {"$": "ev_present", "eq": 1})
nocar = lab("No car", "nocar", "nocar", {"$": "ev_present", "eq": 1}, at=(17.8, 82))

# frame: thin rubric line outside, gold leaf band, ink hairline inside
frame = [
    {"type": "box", "at": [r2((FX0 + FX1) / 2), r2((FY0 + FY1) / 2)], "width": f"{round(FX1 - FX0 + 0.6)}%",
     "height": f"{round(FY1 - FY0 + 1)}%", "style": {"border-color": RUB, "border-width": 1, "background-opacity": 0}},
    {"type": "box", "at": [r2((FX0 + FX1) / 2), r2((FY0 + FY1) / 2)], "width": f"{round(FX1 - FX0)}%",
     "height": f"{round(FY1 - FY0)}%", "style": {"border-color": GOLD, "border-width": 3, "background-opacity": 0}},
]

# ------------------------------------------------------------------ flows
ef = dict(line_cls="fe", edge_cls="fe_edge", head_cls="fe_h")
hf = dict(line_cls="fh", edge_cls="fh_edge", head_cls="fh_h")
f_pv = flow("f_pv", [(38.6, 45.0), (37.6, 54.0)], "pv_kw", gate="pv_kw < 0.05", **ef)
f_home = flow("f_home", [(39.4, 60.9), (39.4, 66.0), (56.2, 66.0)], "home_kw", gate="home_kw < 0.05", **ef)
f_bat = flow("f_bat", [(35.8, 61.0), (35.8, 77.4)], "bat_kw", gate="bat_kw < 0.05", both=True,
             fwd_hidden={"$": "bat_dir", "ne": 1}, rev_hidden={"$": "bat_dir", "eq": 1}, **ef)
f_grid = flow("f_grid", [(PX - 3.4, 33.6), (86, 40.0), (78, 44.7), (72.4, 46.9)], "grid_kw",
              gate="grid_kw < 0.05", both=True,
              fwd_hidden={"$": "grid_dir", "ne": 1}, rev_hidden={"$": "grid_dir", "eq": 1}, **ef)
f_ev = flow("f_ev", [(34.6, 57.5), (WBX, 57.5), (WBX, 62.9)], "ev_kw",
            gate="ev_present * ev_plugged * ev_kw < 0.05", **ef)
f_chg = flow("f_chg", [(WBX - 1.6, 70.0), (25.0, 76.4)], "ev_kw",
             gate="ev_present * ev_plugged * ev_kw < 0.05", **ef)

f_z1 = flow("f_z1", [(77.0, 82.6), (72.6, 82.6)], "hp_kw", gate="hp_on * z1_on < 1", **hf)
f_z2 = flow("f_z2", [(77.0, 78.2), (75.6, 78.2), (75.6, 61.6), (72.6, 61.6)], "hp_kw",
            gate="hp_on * z2_on < 1", **hf)
f_dhw = flow("f_dhw", [(85.4, 84.4), (88.4, 84.4)], "hp_kw", gate="hp_on * dhw_on < 1", **hf)


# ------------------------------------------------------------------ banderoles (readings)
def band(bid, cx, cy, wpx, rows, hpx, hidden=None):
    notch = round(700 / wpx, 2)
    return {"type": "box", "id": bid, "at": [r2(cx), r2(cy)], "width": wpx, "height": hpx, "padding": 0,
            "hidden": hidden,
            "children": [
                {"type": "polygon", "class": "band", "at": [50, 50], "width": "100%", "height": "100%",
                 "points": [[0, 0], [100, 0], [r2(100 - notch), 50], [100, 100], [0, 100], [notch, 50]]},
                col(rows, at=(50, 50))]}


def vrow(vid, key, lo, hi, unit, step=0.1, hidden=None, rid=None):
    return row([lab(num(key, lo, hi, step), "v", vid), lab(unit, "u")], hidden=hidden, rid=rid)


e_bands = [
    band("b_pv", 53.0, 25.4, 100, [row([lab(num("pv_kw", 0, 99.9), "v", "pv"), lab("kW", "u"),
                                         lab("Solar", "n")])], 22),
    band("b_inv", 47.0, 57.0, 62, [vrow("inv", "inv_kw", 0, 99.9, "kW"), lab("Inverter", "n")], 34),
    band("b_bat", 47.8, 81.0, 60, [vrow("batp", "bat_pct", 0, 100, "%", 1), vrow("batk", "bat_kw", 0, 99.9, "kW"),
                                   lab("Battery", "n")], 48),
    band("b_home", 63.5, 61.6, 62, [vrow("home", "home_kw", 0, 99.9, "kW"), lab("Home", "n")], 34),
    band("b_grid", 86.0, 26.4, 44, [lab("Grid", "n")], 18),
    band("b_car", 18.6, 41.5, 112, [
        row([row([lab(num("ev_kw", 0, 22), "v", "evkw"), lab("kW", "u")],
                 hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}, rid="ev_l1"),
             row([lab(num("ev_soc", 0, 100, 1), "v", "evsoc"), lab("%", "u")], rid="ev_l2")], gap="2mm"),
        lab("Car charging", "n", "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Car plugged in", "n", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Car not plugged", "n", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}),
    ], 34, hidden={"$": "ev_present", "eq": 0}),
]
e_leaders = shapes("e_lead", [ln([(89.6, 27.6), (PX - 1.6, 31.2)], "leader")])


def zone_band(bid, cx, cy, z, sp, on):
    return band(bid, cx, cy, 74, [
        lab(f"Zone {z}", "n"),
        row([lab("set", "u"), lab(num(sp, 5, 35), "v", f"z{z}sp"), lab("°C", "u")]),
        lab({"$": on, "eq": 1, "then": "heating", "else": "idle"}, "s", f"z{z}st")], 46)


h_bands = [
    zone_band("b_z2", 63.5, 61.8, 2, "z2_sp", "z2_on"),
    zone_band("b_z1", 63.5, 78.8, 1, "z1_sp", "z1_on"),
    band("b_hp", 84.2, 63.4, 70, [vrow("hp", "hp_kw", 0, 99.9, "kW"), lab("Heat pump", "n")], 34),
    band("b_dhw", 84.6, 51.6, 70, [vrow("dhw", "dhw_t", 0, 99, "°C", 1), lab("Hot water", "n")], 34),
]
h_leaders = shapes("h_lead", [ln([(91.6, 52.6), (92.6, 52.6), (92.6, 73.0), (TX1 + 0.1, 73.0)], "leader")])

# ------------------------------------------------------------------ header: initials as tabs, rubric hero
fc("ini_frame", GOLD, GOLD_D); fc("ini_ground", AZ); fc("ini_let", GOLD_L, INK); fc("ini_dot", VEL_L)
fc("ini_frame_q", VEL_D, VEL_DD); fc("ini_ground_q", "#d9c9a5"); fc("ini_let_q", "#b7a27a", "#9a8662")
fc("ini_dot_q", VEL_L)
tc("tabt", "body", INK)
tc("tabt_q", "body", "#9a8662")
C["tab"] = {"background-color": VEL_D, "background-opacity": 0, "border-radius": 3,
            "while": [{"state": "pressed", "background-color": VEL_D, "background-opacity": 100}]}
C["tab_on"] = {"background-color": VEL_L, "background-opacity": 100, "border-color": GOLD, "border-width": 2}

LET_E = [(28, 16), (72, 16), (79, 24), (72, 32), (45, 32), (45, 43), (61, 43), (67, 50), (61, 57), (45, 57),
         (45, 68), (72, 68), (79, 76), (72, 84), (28, 84), (22, 50)]
LET_H = [(22, 16), (40, 16), (40, 43), (60, 43), (60, 16), (78, 16), (78, 79), (69, 88), (60, 79), (60, 57),
         (40, 57), (40, 79), (31, 88), (22, 79)]


def initial(v, pts):
    def k(c):
        return [{"$": "view", "eq": v, "then": c, "else": c + "_q"}]
    ch = [{"type": "polygon", "points": [[0, 0], [100, 0], [100, 100], [0, 100]], "class": k("ini_frame")},
          {"type": "polygon", "points": [[9, 9], [91, 9], [91, 91], [9, 91]], "class": k("ini_ground")},
          {"type": "polygon", "points": [[round(x, 2), round(y, 2)] for x, y in pts], "class": k("ini_let")}]
    for (x, y) in [(15, 15), (85, 15), (15, 85), (85, 85), (88, 50), (50, 92)]:
        ch.append({"type": "box", "at": [x, y], "width": 3, "height": 3, "class": k("ini_dot")})
    return {"type": "box", "width": 34, "height": 34, "padding": 0,
            "children": [{"type": "shapes", "id": f"ini{v}", "width": "100%", "height": "100%", "at": [50, 50],
                          "children": ch}]}


def tab(tid, x0, x1, rest, v, pts):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 9.7], "width": f"{round(x1 - x0)}%", "height": "15%",
            "padding": 0, "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [row([initial(v, pts),
                              lab(rest, [{"$": "view", "eq": v, "then": "tabt", "else": "tabt_q"}])],
                             gap="0.4mm", align="center", at=[50, 50])]}


tc("hw_exp", "title", EXP); tc("hw_imp", "title", IMP)
tc("hn_exp", "numeral", EXP, **{"text-align": "end"}); tc("hn_imp", "numeral", IMP, **{"text-align": "end"})
tc("hu_exp", "body", EXP); tc("hu_imp", "body", IMP)
tc("hsub", "caption", INK2)
tc("pilcrow", "title", AZ)


def gd(a, b):
    return [{"$": "grid_dir", "eq": 1, "then": b, "else": a}]


hero_e = {"type": "box", "id": "hero_e", "at": [72.5, 9.7], "width": "53%", "height": 62, "padding": 0,
          "children": [row([
              lab("¶", "pilcrow"),
              col([lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, gd("hw_exp", "hw_imp"),
                       "hero_word"),
                   lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hsub", "hero_sub")],
                  align="end"),
              lab(num("grid_kw", 0, 99.9), gd("hn_exp", "hn_imp"), "grid"),
              lab("kW", gd("hu_exp", "hu_imp"))], gap="0.8mm", align="center", at=[50, 50])]}

tc("hz1", "numeral", RUB, **{"text-align": "end"}); tc("hz2", "numeral", AZ, **{"text-align": "end"}); tc("hzu", "body", INK); tc("hzn", "caption", RUB)
tc("hzn2", "caption", AZ)


def zt(zid, key, z, ncls, ucls):
    return col([lab(f"Zone {z}", ucls),
                row([lab(num(key, 0, 99.9), ncls, zid), lab("°C", "hzu")], gap="0.6mm", align="center")],
               align="start")


hero_h = {"type": "box", "id": "hero_h", "at": [72.5, 9.7], "width": "53%", "height": 62, "padding": 0,
          "children": [row([zt("z1t", "z1_t", 1, "hz1", "hzn"), zt("z2t", "z2_t", 2, "hz2", "hzn2")],
                           gap="3mm", align="center", at=[50, 50])]}

# ------------------------------------------------------------------ the bar-border with vines
fc("bar_gold", GOLD); fc("bar_red", RUB); sc("vine", GRN_D, 2)
fc("leaf_g", GOLD_L, GOLD_D); fc("leaf_b", AZ_L, AZ_D); fc("leaf_r", RUB, "#6b1810"); fc("leaf_v", GRN_L, GRN_D)
border = [rectp(1.5, 19.4, 2.4, 96.6, "bar_gold"), rectp(2.4, 19.4, 2.7, 96.6, "bar_red"),
          rectp(1.5, 96.6, 97.5, 97.6, "bar_gold"), rectp(1.5, 97.6, 97.5, 97.9, "bar_red")]
vpts = [(3.7 + 0.9 * math.sin(i * 1.15), 20.4 + i * 5.0) for i in range(16)]
border.append(ln(vpts, "vine"))
hpts = [(4 + i * 6.2, 95.4 + 1.0 * math.sin(i * 1.3)) for i in range(16)]
border.append(ln(hpts, "vine"))


def leaf(x, y, ang, cls, s=6.5):
    a = ang
    tip = (x + s * math.cos(a) / PXX, y + s * math.sin(a) / PXY)
    l1 = (x + 0.45 * s * math.cos(a - 0.9) / PXX, y + 0.45 * s * math.sin(a - 0.9) / PXY)
    l2 = (x + 0.45 * s * math.cos(a + 0.9) / PXX, y + 0.45 * s * math.sin(a + 0.9) / PXY)
    return poly([(x, y), l1, tip, l2], cls)


LC = ["leaf_g", "leaf_b", "leaf_r", "leaf_v"]
for i, (x, y) in enumerate(vpts[1:-1]):
    side = 1 if i % 2 == 0 else -1
    border.append(leaf(x, y, math.pi / 2 + side * 1.2 + (0 if side > 0 else 0), LC[i % 4]))
    if i % 2 == 1:
        border.append(dot(x + 1.3 * side, y + 2.2, 4, "bez"))
for i, (x, y) in enumerate(hpts[1:-1]):
    side = 1 if i % 2 == 0 else -1
    border.append(leaf(x, y, -side * 1.0, LC[(i + 1) % 4], 6))
    if i % 2 == 1:
        border.append(dot(x + 1.6, y - 1.8 * side, 4, "bez"))
border.append(poly(circ_pts(2.0, 97.1, 6, 8), "leaf_r"))

# ------------------------------------------------------------------ assemble
art = [
    shapes("sky", sky), shapes("sky2", sky2), shapes("ground", ground),
    shapes("house", house), shapes("garage", garage),
    shapes("pv_art", pv), shapes("dev_e", grid_dev + inv_dev + bat_dev + wb_dev),
    shapes("dev_h", hp_dev + tank_dev),
    bay_g, nocar, car_g, cable_g,
    *frame,
    shapes("border", border),
]
energy = group("energy", [f_pv, f_home, f_bat, f_grid, f_ev, f_chg, e_leaders, *e_bands, hero_e],
               {"$": "view", "ne": 0})
heat = group("heat", [f_z1, f_z2, f_dhw, h_leaders, *h_bands, hero_h], {"$": "view", "ne": 1})
tabs = [tab("tab_e", 2.5, 20, "nergy", 0, LET_E), tab("tab_h", 21, 45, "eat pump", 1, LET_H)]

doc = {"lumilang": 1, "id": "illuminated_house", "classes": C,
       "root": {"type": "box", "id": "page", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": VEL},
                "children": art + [energy, heat] + tabs}}


# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "9": "#5a4129",
    "15.13": "#efe3c6",
    "17.0.1": "#fff3de",
    "18.0.1": "#efe3c6",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: finished(doc), GROUND))

