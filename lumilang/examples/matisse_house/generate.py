#!/usr/bin/env python3
"""Generate matisse_house.lumi.json - Matisse: paper cut-outs in flat colour, flows as thick black strokes."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


PXX, PXY = 4.8, 3.2


def r2(v): return round(v, 2)


def P(pts): return [[r2(min(max(x, 0), 100)), r2(min(max(y, 0), 100))] for x, y in pts]


def rect(x0, y0, x1, y1, cls, hidden=None):
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)],
         "width": f"{round(x1 - x0)}%" if abs((x1 - x0) - round(x1 - x0)) < 1e-6 else None,
         "height": None, "class": cls}
    # sizes in px of the 480x320 base would not scale, so whole percents when possible, else a polygon
    w, h = x1 - x0, y1 - y0
    if abs(w - round(w)) < 1e-6 and abs(h - round(h)) < 1e-6:
        n["width"], n["height"] = f"{round(w)}%", f"{round(h)}%"
        if hidden is not None: n["hidden"] = hidden
        return n
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], cls, hidden)


def poly(pts, cls, hidden=None):
    n = {"type": "polygon", "points": P(pts), "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n


def torn(x0, y0, x1, y1, seed, j=0.6, n_top=5, n_side=2):
    """A rectangle cut freehand with scissors: corners and edges wobble a little (<=16 pts)."""
    rnd = __import__("random").Random(seed)
    def jx(): return rnd.uniform(-j, j)
    def jy(): return rnd.uniform(-j, j) * PXX / PXY
    pts = []
    for i in range(n_top + 1):
        pts.append((x0 + (x1 - x0) * i / n_top + (jx() if 0 < i < n_top else 0), y0 + jy()))
    for i in range(1, n_side + 1):
        pts.append((x1 + jx(), y0 + (y1 - y0) * i / (n_side + 1)))
    for i in range(n_top, -1, -1):
        pts.append((x0 + (x1 - x0) * i / n_top + (jx() if 0 < i < n_top else 0), y1 + jy()))
    for i in range(n_side, 0, -1):
        pts.append((x0 + jx(), y0 + (y1 - y0) * i / (n_side + 1)))
    pts = [(min(max(x, 0), 100), min(max(y, 0), 100)) for x, y in pts]
    return pts[:16]


def star(cx, cy, r_px, cls, rot=-90, k=5, inner=0.42):
    pts = []
    for i in range(2 * k):
        r = r_px if i % 2 == 0 else r_px * inner
        a = math.radians(rot + i * 180 / k)
        pts.append((cx + r * math.cos(a) / PXX, cy + r * math.sin(a) / PXY))
    return poly(pts, cls)


def frond(cx, y0, y1, w_px, amp_px, cls, phase=0.0, lobes=4):
    """A seaweed frond: a ribbon that waves sideways, pointed at the top (<=16 pts)."""
    n = 7
    left, right = [], []
    for i in range(n + 1):
        t = i / n
        y = y1 - (y1 - y0) * t
        off = amp_px * math.sin(phase + t * lobes * math.pi / 2 * 2) / PXX
        half = w_px * (1 - t) ** 0.7 / 2 / PXX
        lob = (1 if i % 2 else -1) * w_px * 0.18 / PXX * (1 - t)
        left.append((cx + off - half - lob, y))
        right.append((cx + off + half + lob, y))
    return poly(left + right[::-1][1:], cls)


def leaf(cx, cy, len_px, wid_px, ang, cls, lobes=3):
    """A Matisse leaf: a pointed blade with scalloped edges (<=16 pts)."""
    pts = []
    n = 2 * lobes + 1
    for side in (1, -1):
        rng = range(n + 1) if side == 1 else range(n, -1, -1)
        for i in rng:
            t = i / n
            if side == -1 and i in (0, n): continue
            wv = math.sin(math.pi * t) * wid_px / 2 * (1.0 if i % 2 else 0.62)
            u, v = (t - 0.5) * len_px, side * wv
            a = math.radians(ang)
            x = cx + (u * math.cos(a) - v * math.sin(a)) / PXX
            y = cy + (u * math.sin(a) + v * math.cos(a)) / PXY
            pts.append((x, y))
    return poly(pts[:16], cls)


def dev(view, cls, kind="b"):
    """A device piece: its colour in its own view, a quiet silhouette in the other."""
    return {"$": "view", "eq": view, "then": f"{kind}_{cls}", "else": f"{kind}_quiet"}


def shapes(sid, ch, hidden=None):
    assert len(ch) <= _art.SHAPES_MAX, (sid, len(ch))
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
    if hidden is not None: n["hidden"] = hidden
    return n


# ---------------------------------------------------------------- paint
COL = {"paper": "fg", "blue": "cool", "red": "danger", "green": "ok", "olive": "grass",
       "yellow": "light", "orange": "heat", "violet": "shade", "ink": "bg", "teal": "water",
       "quiet": "muted"}
CLASSES = {}
for k, tok in COL.items():
    CLASSES[f"b_{k}"] = {"background-color": tok}
    CLASSES[f"p_{k}"] = {"fill-color": tok}
CLASSES["b_quiet"] = {"background-color": "muted", "opacity": 70}
CLASSES.update({
    "val": {"font": "label", "color": "on-accent"},
    "cap": {"font": "caption", "color": "on-accent"},
    "hnum": {"font": "numeral", "color": "on-accent"},
    "htit": {"font": "title", "color": "on-accent"},
    "tab": {"background-color": "fg", "border-color": "bg", "border-width": 2, "border-radius": 3,
            "while": [{"state": "pressed", "background-color": "light"}]},
    "tab_on": {"background-color": "cool"},
    "tabt": {"font": "body", "color": "on-accent"},
    "bay": {"border-color": "bg", "border-width": 2, "border-radius": 4},
    "wheel": {"background-color": "bg", "border-radius": "3mm"},
    "dot": {"border-radius": "2mm"},
    "fl_e": {"stroke-color": "bg"},
    "fl_h": {"stroke-color": "danger"},
    "hd_e": {"fill-color": "bg"},
    "hd_h": {"fill-color": "danger"},
    "cable": {"stroke-color": "bg", "stroke-width": 2},
})

# ---------------------------------------------------------------- geometry (percent)
HOUSE = (13.5, 35.5, 59.5, 93)
UP = (15.5, 38.5, 38.5, 61.5)          # zone 2
GR = (15.5, 65, 38.5, 90.5)            # zone 1
INV = (41, 38.5, 57.5, 50.5)
BAT = (41, 53, 57.5, 72.5)
TANK = (41, 75, 57.5, 90.5)
GAR = (63, 55, 98, 93)
GIN = (65, 58, 96, 93)
WBX = (65.5, 63, 68.5, 79)
HP = (1, 66, 12, 90.5)

# ---------------------------------------------------------------- scenery: paper cut-outs
sky = [
    frond(5.5, 30, 50, 22, 7, "p_green", phase=0.4, lobes=3),
    frond(9.5, 36, 50, 14, 5, "p_teal", phase=2.0, lobes=3),
    star(84, 28, 13, "p_yellow", rot=-80),
    star(94, 34, 10, "p_yellow", rot=-100),
    star(87.5, 40, 7, "p_yellow", rot=-70),
    star(78, 31, 6, "p_yellow", rot=-95),
    star(56, 28, 6, "p_yellow", rot=-60),
    leaf(19, 22, 22, 9, -30, "p_blue", lobes=2),
    leaf(27, 20.5, 18, 8, 20, "p_red", lobes=2),
]
house = [
    poly([(10, 36.5), (36, 18), (62, 36.5)], "p_red"),                     # roof
    poly(torn(*HOUSE, seed=3, j=0.35, n_top=4, n_side=2), "p_blue"),     # house body
    poly(torn(*UP, seed=5, j=0.3, n_top=3, n_side=2), "p_paper"),
    poly(torn(*GR, seed=6, j=0.3, n_top=3, n_side=2), "p_paper"),
    poly(torn(*INV, seed=7, j=0.25, n_top=2, n_side=1), dev(0, "yellow", "p")),
    poly(torn(*BAT, seed=8, j=0.25, n_top=2, n_side=1), dev(0, "paper", "p")),
    poly(torn(*TANK, seed=9, j=0.25, n_top=2, n_side=1), dev(1, "orange", "p")),
]
# solar: two panels cut along the left roof slope (eave (10,36.5) -> apex (36,18))
def on_slope(t, d):  # point at fraction t along the slope, d px inward (down-right normal)
    x, y = 10 + 26 * t, 36.5 - 18.5 * t
    nx, ny = 18.5 * PXY, 26 * PXX
    L = math.hypot(nx, ny)
    return (x + d * nx / L / PXX, y + d * ny / L / PXY)
for t0, t1 in ((0.2, 0.4), (0.44, 0.64), (0.68, 0.88)):
    house.append(poly([on_slope(t0, 3), on_slope(t1, 3), on_slope(t1, 19), on_slope(t0, 19)], dev(0, "yellow", "p")))
# garage: green frame, paper inside, a wavy green roof
house += [
    poly([(62, 56), (62, 52), (70, 50.5), (78, 52), (86, 50.3), (93, 52), (99, 50.6), (99, 56)], "p_green"),
    rect(*GAR, "b_green"),
    poly(torn(*GIN, seed=11, j=0.25, n_top=3, n_side=2), "p_paper"),
    rect(*WBX, dev(0, "ink")),
]
# pylon: a black cut-out
house.append(poly([(64.2, 47), (66.6, 27), (63.2, 27), (63.2, 24.6), (66.9, 24.6), (68, 18.5), (69.1, 24.6),
                   (72.8, 24.6), (72.8, 27), (69.4, 27), (71.8, 47), (69.8, 47), (68, 33), (66.2, 47)],
                  dev(0, "ink", "p")))
# battery charge: green paper rising from the bottom of the battery
bat_h = BAT[3] - BAT[1] - 2
bat_fill = {"type": "box", "id": "batfill", "at": [r2((BAT[0] + BAT[2]) / 2), {"expr": f"{BAT[3] - 1} - bat_pct * {bat_h / 200:.4f}"}],
            "width": f"{round(BAT[2] - BAT[0] - 2)}%", "height": {"expr": f"bat_pct * {bat_h / 100:.4f} * 1%"},
            "class": dev(0, "green")}

# the heat pump: a snail of paper pieces spiralling inward
x0, y0, x1, y1 = HP
def frac(fx, fy): return (x0 + (x1 - x0) * fx, y0 + (y1 - y0) * fy)
SNAIL = [((0, 0), (1, 0.42), "orange"), ((0.56, 0.42), (1, 1), "green"), ((0, 0.78), (0.56, 1), "violet"),
         ((0, 0.42), (0.27, 0.78), "red"), ((0.27, 0.42), (0.56, 0.58), "blue"),
         ((0.41, 0.58), (0.56, 0.78), "yellow"), ((0.27, 0.58), (0.41, 0.78), "ink")]
snail = []
for i, ((fa, fb), (fc, fd), c) in enumerate(SNAIL):
    ax, ay = frac(fa, fb); bx, by = frac(fc, fd)
    g = 0.35
    rnd = __import__("random").Random(20 + i)
    q = [(ax + g + rnd.uniform(0, .4), ay + g * 1.5 + rnd.uniform(0, .5)), (bx - g - rnd.uniform(0, .4), ay + g * 1.5),
         (bx - g, by - g * 1.5 - rnd.uniform(0, .5)), (ax + g + rnd.uniform(0, .3), by - g * 1.5)]
    snail.append(poly(q, dev(1, c, "p")))
snail.insert(0, poly(torn(x0 - 0.4, y0 - 0.6, x1 + 0.4, y1 + 0.6, seed=31, j=0.2, n_top=2, n_side=1), dev(1, "orange", "p")))
snail[0]["class"] = {"$": "view", "eq": 1, "then": "p_paper", "else": "p_quiet"}

# the car: a red cut-out with black wheels and a paper window
car = shapes("car", [
    poly([(71, 89), (71, 82), (74.5, 79), (79, 78), (81.5, 72.5), (88.5, 71.8), (92.5, 77.5),
          (96.5, 79), (97, 84.5), (97, 89)], dev(0, "red", "p")),
    poly([(82.6, 74), (88, 73.5), (90.8, 77.6), (81.3, 77.8)], "p_paper"),
    {"type": "box", "class": "wheel", "at": [76.5, 89.5], "width": "4mm", "height": "4mm"},
    {"type": "box", "class": "wheel", "at": [91.5, 89.5], "width": "4mm", "height": "4mm"},
], hidden={"$": "ev_present", "eq": 0})
nocar = [
    {"type": "box", "id": "bay", "class": "bay", "at": [84, 82.5], "width": "25%", "height": "17%",
     "hidden": {"$": "ev_present", "eq": 1}},
    {"type": "label", "id": "nocar", "class": "cap", "text": "No car", "at": [84, 82.5],
     "hidden": {"$": "ev_present", "eq": 1}},
]

# energy-only: a leaf spray in a red pot in the upper room
room_deco = shapes("vase", [
    leaf(23, 47, 34, 13, -115, "p_green"),
    leaf(27.5, 45.5, 36, 13, -75, "p_olive"),
    leaf(31, 50, 30, 12, -25, "p_green"),
    poly([(23.5, 53.5), (31.5, 53.5), (30.2, 59.5), (24.8, 59.5)], "p_red"),
])

# ---------------------------------------------------------------- flows
def head(tip, d, cls, hidden=None, L=16, hw=9):
    x, y = tip
    Lx, Ly, hx, hy = L / PXX, L / PXY, hw / PXX, hw / PXY
    pts = {"r": [(x, y), (x - Lx, y - hy), (x - Lx, y + hy)], "l": [(x, y), (x + Lx, y - hy), (x + Lx, y + hy)],
           "d": [(x, y), (x - hx, y - Ly), (x + hx, y - Ly)], "u": [(x, y), (x - hx, y + Ly), (x + hx, y + Ly)]}[d]
    return poly(pts, cls, hidden)


def flow(fid, path, key, heads, kind, gate):
    """One flow: the line in three weights (thin < 2 kW, medium < 6, thick from 6) and arrowheads."""
    ch = []
    for w, hid in (("0.45mm", f"{key} >= 2"), ("0.8mm", f"({key} < 2) + ({key} >= 6)"), ("1.3mm", f"{key} < 6")):
        ch.append({"type": "line", "points": P(path), "class": f"fl_{kind}", "style": {"stroke-width": w},
                   "hidden": {"expr": hid}})
    ch += heads
    return shapes(fid, ch, hidden={"expr": gate})


f_pv = flow("f_pv", [(25, 30.5), (25, 37), (39.75, 37), (39.75, 41.5), (41.5, 41.5)], "pv_kw",
            [head((44.2, 41.5), "r", "hd_e")], "e", "pv_kw < 0.05")
f_home = flow("f_home", [(41, 47.5), (39.75, 47.5), (39.75, 80), (37, 80)], "home_kw",
              [head((35.5, 80), "l", "hd_e")], "e", "home_kw < 0.05")
f_grid = flow("f_grid", [(64.4, 41.8), (58, 41.8)], "grid_kw",
              [head((57.6, 41.8), "l", "hd_e", {"$": "grid_dir", "ne": 1}),
               head((64.9, 41.8), "r", "hd_e", {"$": "grid_dir", "eq": 1})], "e", "grid_kw < 0.05")
f_bat = flow("f_bat", [(57.5, 49.2), (61, 49.2), (61, 63), (58, 63)], "bat_kw",
             [head((57.6, 63), "l", "hd_e", {"$": "bat_dir", "ne": 1}),
              head((57.6, 49.2), "l", "hd_e", {"$": "bat_dir", "eq": 1})], "e", "bat_kw < 0.05")
f_ev = flow("f_ev", [(58.5, 91.5), (58.5, 96.5), (67, 96.5), (67, 80.5)], "ev_kw",
            [head((67, 79.4), "u", "hd_e")], "e", "ev_present * ev_plugged * ev_kw < 0.05")
cable = shapes("cable", [{"type": "line", "points": [[68.5, 74], [70, 74], [70, 84], [71.5, 84]], "class": "cable"}],
               hidden={"expr": "ev_present * ev_plugged < 1"})
f_car = flow("f_car", [(68.5, 74), (70, 74), (70, 84), (71, 84)], "ev_kw",
             [head((73.6, 84), "r", "hd_e")], "e", "ev_present * ev_plugged * ev_kw < 0.05")

f_z1 = flow("f_z1", [(12, 86.5), (17.5, 86.5)], "hp_kw", [head((19.2, 86.5), "r", "hd_h")], "h", "hp_on * z1_on < 1")
f_z2 = flow("f_z2", [(12, 69), (14.5, 69), (14.5, 50), (16.5, 50)], "hp_kw",
            [head((18.3, 50), "r", "hd_h")], "h", "hp_on * z2_on < 1")
f_dhw = flow("f_dhw", [(6.5, 91), (6.5, 96.5), (49.25, 96.5), (49.25, 92)], "hp_kw",
             [head((49.25, 90.9), "u", "hd_h")], "h", "hp_on * dhw_on < 1")

# ---------------------------------------------------------------- readings
def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}


def lab(text, cls="cap", lid=None, hidden=None, at=None):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    if at is not None: n["at"] = at
    return n


def vrow(rid, value, unit, hidden=None):
    n = {"type": "row", "gap": "0.6mm", "align": "end", "children": [lab(value, "val", rid), lab(unit)]}
    if hidden is not None: n["hidden"] = hidden
    return n


def col(at, children, hidden=None, cid=None):
    n = {"type": "col", "at": [r2(at[0]), r2(at[1])], "align": "center", "gap": 0, "children": children}
    if hidden is not None: n["hidden"] = hidden
    if cid: n["id"] = cid
    return n


def mid(b): return ((b[0] + b[2]) / 2, (b[1] + b[3]) / 2)


energy_labels = [
    col((6.5, 23.5), [vrow("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar")]),
    col(mid(INV), [vrow("inv", num("inv_kw", 0, 99.9), "kW"), lab("Inverter")]),
    col(mid(BAT), [vrow("batp", num("bat_pct", 0, 100, 1), "%"), vrow("batk", num("bat_kw", 0, 99.9), "kW"), lab("Battery")]),
    col((27, 78), [vrow("home", num("home_kw", 0, 99.9), "kW"), lab("Home")]),
    lab("Grid", at=[76.5, 42], lid="gridname"),
    col((82.5, 65), [
        {"type": "row", "gap": "2mm", "align": "end", "children": [
            vrow("evkw", num("ev_kw", 0, 22), "kW", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
            vrow("evsoc", num("ev_soc", 0, 100, 1), "%", {"$": "ev_present", "eq": 0})]},
        lab("Car charging", lid="ev_chg", hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Car plugged in", lid="ev_idle", hidden={"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Car not plugged in", lid="ev_unpl", hidden={"expr": "ev_present * (ev_plugged < 1) < 1"}),
        lab("Garage", lid="ev_gar", hidden={"$": "ev_present", "eq": 1})]),
]


def zone(n, key_on, key_sp, at, zid):
    return col(at, [
        {"type": "row", "gap": "1.2mm", "children": [lab(f"Zone {n}", "val"),
                                                    lab({"$": key_on, "eq": 1, "then": "heating", "else": "idle"}, lid=f"{zid}st")]},
        {"type": "row", "gap": "0.6mm", "align": "end", "children": [lab("set"), lab(num(key_sp, 5, 35), "val", f"{zid}sp"), lab("°C")]}])


heat_labels = [
    col((6.5, 57.5), [vrow("hp", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump")]),
    col(mid(TANK), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water")]),
    zone(2, "z2_on", "z2_sp", (28.5, 50), "z2"),
    zone(1, "z1_on", "z1_sp", (28.5, 77), "z1"),
]

# ---------------------------------------------------------------- header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 8.5], "width": f"{x1 - x0}%", "height": "15%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}], "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, "tabt", at=[50, 50])]}


HERO = (41, 1, 99, 16)
def paper_bg(seed, cls, hidden=None):
    n = {"type": "polygon", "at": [50, 50], "width": "100%", "height": "100%",
         "points": P(torn(1, 3, 99, 97, seed, j=0.9, n_top=5, n_side=2)), "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n


hero_e = {"type": "box", "id": "hero_e", "at": [r2(mid(HERO)[0]), r2(mid(HERO)[1])], "width": "58%", "height": "15%",
          "children": [
              paper_bg(41, "p_green", {"$": "grid_dir", "eq": 1}),
              paper_bg(42, "p_red", {"$": "grid_dir", "ne": 1}),
              {"type": "col", "at": [27, 50], "align": "start", "gap": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "htit", "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "cap", "hero_sub")]},
              {"type": "row", "at": [73, 50], "gap": "0.8mm", "align": "end", "children": [
                  lab(num("grid_kw", 0, 99.9), "hnum", "grid"), lab("kW", "htit")]}]}


def zone_hero(zid, x0, x1, n, key, seed, cls):
    return {"type": "box", "at": [r2((x0 + x1) / 2), 8.5], "width": f"{x1 - x0}%", "height": "15%", "children": [
        paper_bg(seed, cls),
        {"type": "row", "at": [50, 50], "gap": "0.8mm", "align": "end", "children": [
            lab(num(key, 0, 99.9), "hnum", zid), lab("°C", "htit")]}]}


heat_head = [zone_hero("z1t", 41, 70, "1", "z1_t", 51, "p_orange"),
             zone_hero("z2t", 71, 99, "2", "z2_t", 52, "p_violet"),
             lab("Zone 1 · ground floor", at=[53.5, 19.4]), lab("Zone 2 · upper floor", at=[85, 19.4])]

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "hidden": hidden,
            "children": children}

root_children = [
    shapes("sky", sky),
    shapes("house", house),
    bat_fill,
    shapes("snail", snail),
    car, *nocar,
    tab("tab_e", 1, 18, "Energy", 0),
    tab("tab_h", 19, 39, "Heat pump", 1),
    group("energy", [room_deco, f_pv, f_home, f_grid, f_bat, f_ev, cable, f_car, hero_e, *energy_labels],
          {"$": "view", "ne": 0}),
    group("heat", [f_z1, f_z2, f_dhw, *heat_head, *heat_labels], {"$": "view", "ne": 1}),
]

doc = {"lumilang": 1, "id": "matisse_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": "fg"}, "children": root_children}}


def fix(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col", "box") and "padding" not in o and o.get("type") != "box": o["padding"] = 0
        for v in o.values(): fix(v)
    elif isinstance(o, list):
        for v in o: fix(v)
fix(doc)

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
