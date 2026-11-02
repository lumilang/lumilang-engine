#!/usr/bin/env python3
"""Generate blackmetal_house.lumi.json - black metal: white line art on black with a spiky band logo."""
import math
import random
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


PXX, PXY = 4.8, 3.2
FROST, GREY, DIM, DARK, BLACK = "#e9eff2", "#9ca7ad", "#3a4248", "#20272c", "#000000"
GREEN, RED = "#7ee08f", "#ff5a4f"


def r2(v): return round(v, 2)
def P(pts): return [[r2(min(100, max(0, x))), r2(min(100, max(0, y)))] for x, y in pts]
def line(pts, cls): return {"type": "line", "points": P(pts), "class": cls}
def poly(pts, cls): return {"type": "polygon", "points": P(pts), "class": cls}
def rect(x0, y0, x1, y1): return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
def dot(x, y, size, cls):
    return {"type": "box", "at": [r2(x), r2(y)], "width": size, "height": size, "class": cls}
def dv(v, base):
    """Device look: lit in its own view, a quiet silhouette in the other."""
    return [{"$": "view", "eq": v, "then": base + "_on", "else": base + "_off"}]

CLASSES = {
    # strokes and fills
    "ln": {"stroke-color": FROST, "stroke-width": 2},
    "ln1": {"stroke-color": FROST, "stroke-width": 1},
    "pf": {"fill-color": BLACK, "stroke-color": FROST, "stroke-width": 2},
    "ln_on": {"stroke-color": FROST, "stroke-width": 2},
    "ln_off": {"stroke-color": DIM, "stroke-width": 1},
    "pf_on": {"fill-color": BLACK, "stroke-color": FROST, "stroke-width": 2},
    "pf_off": {"fill-color": BLACK, "stroke-color": DIM, "stroke-width": 1},
    "pv_on": {"fill-color": "#5d686f", "stroke-color": FROST, "stroke-width": 1},
    "pv_off": {"fill-color": BLACK, "stroke-color": DIM, "stroke-width": 1},
    "pine": {"stroke-color": "#2b3338", "stroke-width": 1},
    "pine2": {"stroke-color": "#3f494f", "stroke-width": 2},
    "logo": {"stroke-color": FROST, "stroke-width": 3},
    "logo1": {"stroke-color": FROST, "stroke-width": 1},
    "moon": {"background-color": "#dfe7eb", "border-radius": 512},
    "crater": {"background-color": "#b9c4ca", "border-radius": 512},
    "halo": {"background-color": "#11171b", "border-radius": 512},
    "halo2": {"background-color": "#0a0e11", "border-radius": 512},
    "star": {"background-color": "#59646b"},
    "ring_on": {"background-color": FROST, "border-radius": 512},
    "ring_off": {"background-color": DIM, "border-radius": 512},
    "hole": {"background-color": BLACK, "border-radius": 512},
    "batfill": {"background-color": "#353e44"},
    "flow": {"stroke-color": FROST},
    "barb": {"stroke-color": FROST, "stroke-width": 1},
    "head": {"fill-color": FROST},
    "ice": {"fill-color": "#cfd9de"},
    "bay": {"stroke-color": DIM, "stroke-width": 1},
    # text
    "v": {"font": "label", "color": FROST},
    "c": {"font": "caption", "color": GREY},
    "cw": {"font": "caption", "color": FROST},
    "hn": {"font": "numeral", "color": FROST, "text-align": "end"},
    "ht": {"font": "title", "color": FROST},
    "exp_t": {"font": "title", "color": GREEN}, "imp_t": {"font": "title", "color": RED},
    "exp_c": {"font": "caption", "color": GREEN}, "imp_c": {"font": "caption", "color": RED},
    "exp_n": {"font": "numeral", "color": GREEN, "text-align": "end"},
    "imp_n": {"font": "numeral", "color": RED, "text-align": "end"},
    # tabs: corpse paint, white face on the selected one
    "tab": {"background-color": BLACK, "border-color": FROST, "border-width": 1,
            "while": [{"state": "pressed", "background-color": "#4a555c"}]},
    "tab_on": {"background-color": FROST},
    "tabt": {"font": "body", "color": FROST},
    "tabt_on": {"font": "body", "color": BLACK},
}

# ------------------------------------------------------------------ scenery
rnd = random.Random(666)

def dead_pine(x, top, base, w, cls):
    """A dead pine: trunk plus a broken zigzag of drooping, uneven branches."""
    levels = 7
    pts = [(x, top)]
    for k in range(1, levels + 1):
        y = top + (base - top) * 0.62 * k / levels
        span = w * (0.25 + 0.75 * k / levels) * rnd.uniform(0.35, 1.0)
        side = -1 if k % 2 else 1
        pts += [(x + side * span, y + rnd.uniform(0.6, 2.2)), (x, y + 0.6)]
    return [line([(x, top), (x, base)], cls), line(pts[:16], cls)]

forest = []
for i in range(26):
    x = 1 + i * 3.9 + rnd.uniform(-1.2, 1.2)
    top = rnd.uniform(40, 56)
    forest += dead_pine(x, top, 91, rnd.uniform(1.6, 2.6), "pine")
# a nearer row of taller, thicker dead pines at the edges and in the gaps
for x, top in ((0.8, 36), (16.5, 44), (61.5, 41), (72.5, 47), (99.2, 39)):
    forest += dead_pine(x, top, 91, 2.6, "pine2")

stars = [dot(x, y, 2, "star") for x, y in
         ((4, 20), (9, 27), (13, 21), (71, 21), (75, 33), (96, 22), (69, 28), (2, 31),
          (15, 30), (98, 44), (93, 47), (64, 25))]

def mdot(x, y, mm, cls):
    """Moon parts: 1.45x larger on the 7-inch board, which has the room."""
    n = dot(x, y, f"{mm}mm", cls)
    n["when"] = {"wide": {"width": f"{round(mm * 1.45, 1)}mm", "height": f"{round(mm * 1.45, 1)}mm"}}
    return n
moon = [mdot(86, 31, 17, "halo2"), mdot(86, 31, 14.5, "halo"), mdot(86, 31, 12, "moon"),
        mdot(83.6, 28.5, 2.4, "crater"), mdot(88.5, 34.5, 1.6, "crater"),
        mdot(89, 27, 1.1, "crater"), mdot(84.2, 35.2, 1, "crater")]

# ground: a jagged frost line, the snow crust
gx = [i * 100 / 15 for i in range(16)]
ground = [line([(x, 91 + (0.7 if i % 2 else -0.5) * rnd.uniform(0.4, 1.2)) for i, x in enumerate(gx)], "ln")]

# ------------------------------------------------------------------ the wordmark
# KALDVOLT, drawn as thorny strokes; the frame (end spikes, central thorn, underline) is
# mirror-symmetric. Logo box percent: letters span x 10-90, bodies y 28-70.
LET = {
    "K": [[(0.12, -0.35), (0.12, 1.35)], [(0.95, -0.05), (0.15, 0.52), (0.95, 1.12)], [(0.5, 0.25), (0.75, 0.05)]],
    "A": [[(-0.05, 1.2), (0.5, -0.25), (1.05, 1.2)], [(0.18, 0.62), (0.82, 0.62)], [(0.5, -0.25), (0.5, -0.5)]],
    "L": [[(0.15, -0.3), (0.15, 1.0), (1.0, 1.0), (1.2, 1.3)], [(0.15, 0.4), (-0.1, 0.25)]],
    "D": [[(0.12, -0.25), (0.12, 1.25)], [(0.12, 0.0), (0.92, 0.28), (0.92, 0.72), (0.12, 1.0)], [(0.92, 0.5), (1.12, 0.5)]],
    "V": [[(-0.08, -0.3), (0.5, 1.3), (1.08, -0.3)], [(0.24, 0.35), (0.04, 0.45)], [(0.76, 0.35), (0.96, 0.45)]],
    "O": [[(0.5, -0.25), (0.98, 0.5), (0.5, 1.25), (0.02, 0.5), (0.5, -0.25)], [(0.5, 0.2), (0.5, 0.8)]],
    "T": [[(-0.15, -0.2), (0.0, 0.0), (1.0, 0.0), (1.15, -0.2)], [(0.5, 0.0), (0.5, 1.35)]],
}
def wordmark():
    word, x0, x1, y0, y1 = "KALDVOLT", 11, 89, 30, 68
    BW, BH = 0.52 * 480, 0.16 * 320          # logo box in px on the base board
    cw = (x1 - x0) / len(word)
    lines, thorns = [], []
    k = 0
    for i, ch in enumerate(word):
        lx = x0 + i * cw + cw * 0.14
        w = cw * 0.72
        for stroke in LET[ch]:
            pts = [(lx + u * w, y0 + v * (y1 - y0)) for u, v in stroke]
            lines.append(line(pts, "logo"))
            thorns.append(line([(a + rnd.uniform(-0.5, 0.5), b + rnd.uniform(-3, 3)) for a, b in pts], "logo1"))
            # thorns: short barbs off every long segment, alternating side, raked forward
            for (ax, ay), (bx, by) in zip(pts, pts[1:]):
                dx, dy = (bx - ax) * BW / 100, (by - ay) * BH / 100
                L = (dx * dx + dy * dy) ** 0.5
                if L < 12: continue
                ux, uy = dx / L, dy / L
                for f in ((0.5,) if L < 26 else (0.3, 0.68)):
                    k += 1
                    s = 1 if k % 2 else -1
                    px, py = ax + (bx - ax) * f, ay + (by - ay) * f
                    tx, ty = (-uy * s * 0.8 + ux * 0.6) * 7, (ux * s * 0.8 + uy * 0.6) * 7
                    thorns.append(line([(px, py), (px + tx * 100 / BW, py + ty * 100 / BH)], "logo1"))
    # symmetric frame: long tapering end spikes, central thorn, a jagged underline, drips
    for s in (1, -1):
        m = lambda x, s=s: 50 + s * (x - 50)
        lines += [line([(m(10), 50), (m(0), 43)], "logo"), line([(m(10), 58), (m(3), 70)], "logo1"),
                  line([(m(10), 40), (m(4), 26)], "logo1"),
                  line([(m(50), 90), (m(40), 80), (m(33), 92), (m(24), 82), (m(15), 94), (m(9), 86), (m(5), 99)], "logo1")]
        for x in (20, 31, 42):
            thorns.append(line([(m(x), 72), (m(x + 0.4), 80 + (x % 7))], "logo1"))
    lines += [line([(50, 24), (50, 0)], "logo"), line([(50, 76), (50, 100)], "logo"),
              line([(48.4, 16), (50, 5), (51.6, 16)], "logo1"), line([(48.4, 84), (50, 95), (51.6, 84)], "logo1")]
    ch = lines + thorns
    return [{"type": "shapes", "id": f"logo{j // _art.SHAPES_MAX}", "at": [43, 26], "width": "52%", "height": "16%",
             "children": ch[j:j + _art.SHAPES_MAX]} for j in range(0, len(ch), _art.SHAPES_MAX)]

# ------------------------------------------------------------------ devices
# grid pylon (energy), x 2-13, y 36-66
pylon = [line([(3.5, 66), (7.5, 34)], dv(0, "ln")), line([(11.5, 66), (7.5, 34)], dv(0, "ln")),
         line([(4.2, 61), (10.8, 56), (5.0, 51), (10.0, 46.5), (5.7, 42.5), (9.3, 39)], dv(0, "ln")),
         line([(2.4, 40.5), (12.6, 40.5)], dv(0, "ln")), line([(3.6, 46.5), (11.4, 46.5)], dv(0, "ln")),
         line([(2.6, 40.5), (2.6, 43)], dv(0, "ln")), line([(12.4, 40.5), (12.4, 43)], dv(0, "ln")),
         line([(3.8, 46.5), (3.8, 49)], dv(0, "ln")), line([(11.2, 46.5), (11.2, 49)], dv(0, "ln")),
         line([(7.5, 34), (7.5, 30.5)], dv(0, "ln"))]

# house: steep black gable with frost edges, two floors
house = [poly(rect(15, 52, 57, 91), "pf"), poly([(36, 35), (59.5, 52.5), (12.5, 52.5)], "pf"),
         line([(15, 71.5), (57, 71.5)], "ln"),
         poly([(34.6, 45.5), (36, 43), (37.4, 45.5), (36, 48)], "pf")]   # attic vent, a diamond slit

# icicles: frost spikes hanging from the eaves
icicles = []
for i, x in enumerate([13.2 + k * 2.1 for k in range(21)]):
    if 57.5 < x < 58.6: continue
    L = (1.6, 3.2, 2.2, 4.0, 1.8, 2.8)[i % 6]
    icicles.append(poly([(x - 0.55, 52.5), (x + 0.55, 52.5), (x + 0.1, 52.5 + L)], "ice"))
for x in (97.6, 99.2):
    icicles.append(poly([(x - 0.5, 58.5 - (0 if x > 90 else 0)), (x + 0.5, 58.5), (x, 61.5 + (x % 2))], "ice"))

def slope(t): return (36 + 23.5 * t, 35 + 17.5 * t)
nx, ny = 0.434 / PXX, -0.901 / PXY        # unit normal of the right roof slope, per px
panels = []
for t1, t2 in ((0.22, 0.43), (0.47, 0.68), (0.72, 0.93)):
    a, b = slope(t1), slope(t2)
    o1, o2 = 1.5, 7
    panels.append(poly([(a[0] + nx * o1, a[1] + ny * o1), (b[0] + nx * o1, b[1] + ny * o1),
                        (b[0] + nx * o2, b[1] + ny * o2), (a[0] + nx * o2, a[1] + ny * o2)], dv(0, "pv")))

annex = [poly(rect(58.5, 53, 71.5, 64), dv(0, "pf")),                         # inverter
         poly(rect(58.5, 69, 71.5, 91), dv(0, "pf")),                         # battery
         poly(rect(63, 67.6, 67, 69), dv(0, "pf"))]                          # battery terminal

garage = [line([(72.6, 58.9), (86.5, 46), (100, 58.9)], "ln"),
          line([(74, 58.5), (74, 91)], "ln"), line([(99.2, 58.5), (99.2, 91)], "ln"),
          poly(rect(75, 64.5, 78, 76), dv(0, "pf")),                         # wallbox
          dot(76.5, 67.5, 3, dv(0, "ring"))]

# heat pump, x 2-13, y 79-91: fan ring with a spiked rotor, grille
star = []
for k in range(16):
    r = 3.0 if k % 2 == 0 else 1.1
    a = math.radians(k * 22.5)
    star.append((6.4 + r * math.cos(a) * PXY / PXX * 1.0, 85 + r * math.sin(a)))
heatpump = [poly(rect(2, 79, 13, 91), dv(1, "pf")),
            dot(6.4, 85, "5.4mm", dv(1, "ring")), dot(6.4, 85, "4.8mm", "hole"),
            poly(star, dv(1, "pf")),
            line([(10.6, 81), (10.6, 89)], dv(1, "ln")), line([(11.8, 81), (11.8, 89)], dv(1, "ln"))]

# hot-water tank, in the house's right side
tank = [poly([(51, 61.5), (52, 59.5), (54, 59.5), (55, 61.5), (55, 87.5), (54, 89.5), (52, 89.5), (51, 87.5)],
             dv(1, "pf")),
        line([(51, 67), (55, 67)], dv(1, "ln")), line([(51, 82), (55, 82)], dv(1, "ln"))]

# car: an angular coupé in the garage
car_body = [(80, 88.5), (80, 84.5), (82.5, 83.2), (85.5, 79.2), (91.5, 78.6), (94.8, 82.6), (98, 83.6), (98, 88.5)]
car = [poly(car_body, dv(0, "pf")), line([(86.5, 82.8), (88.4, 79.6), (91, 79.4), (93.2, 82.8)], dv(0, "ln")),
       dot(83.8, 88.8, "3.4mm", dv(0, "ring")), dot(83.8, 88.8, "2.2mm", "hole"),
       dot(94.2, 88.8, "3.4mm", dv(0, "ring")), dot(94.2, 88.8, "2.2mm", "hole")]
bay = []
for x0, y0, x1, y1 in ((80, 77, 98, 77), (80, 90, 98, 90), (80, 77, 80, 90), (98, 77, 98, 90)):
    n = 6
    for k in range(n):
        a, b = k / n, (k + 0.55) / n
        bay.append(line([(x0 + (x1 - x0) * a, y0 + (y1 - y0) * a), (x0 + (x1 - x0) * b, y0 + (y1 - y0) * b)], "bay"))

# ------------------------------------------------------------------ flows: barbed wire
def along(path, step):
    out, carry = [], step / 2
    for (x0, y0), (x1, y1) in zip(path, path[1:]):
        dx, dy = (x1 - x0) * PXX, (y1 - y0) * PXY
        seg = (dx * dx + dy * dy) ** 0.5
        t = carry
        while t < seg - 5:
            out.append((x0 + (x1 - x0) * t / seg, y0 + (y1 - y0) * t / seg, dx / seg, dy / seg))
            t += step
        carry = t - seg
    return out

def head(tip, d, hidden=None, L=11, hw=6):
    """A spearhead: long, narrow, barbed."""
    x, y = tip
    Lx, Ly, hx, hy = L / PXX, L / PXY, hw / PXX, hw / PXY
    if d == "r": pts = [(x, y), (x - Lx, y - hy), (x - Lx * 0.7, y), (x - Lx, y + hy)]
    if d == "l": pts = [(x, y), (x + Lx, y - hy), (x + Lx * 0.7, y), (x + Lx, y + hy)]
    if d == "d": pts = [(x, y), (x - hx, y - Ly), (x, y - Ly * 0.7), (x + hx, y - Ly)]
    if d == "u": pts = [(x, y), (x - hx, y + Ly), (x, y + Ly * 0.7), (x + hx, y + Ly)]
    return (poly(pts, "head"), hidden)

def flow(fid, path, key, heads, gate, step=16):
    """A flow in three weights (thin < 2, medium < 6, thick >= 6 kW), barbs every step px,
    spearheads at the tip(s). heads: list of (node, hidden-binding or None)."""
    ch = []
    for w, hid in (("0.3mm", f"{key} >= 2"), ("0.65mm", f"({key} < 2) + ({key} >= 6)"),
                   ("1.1mm", f"{key} < 6")):
        ch.append({"type": "line", "points": P(path), "class": "flow",
                   "style": {"stroke-width": w}, "hidden": {"expr": hid}})
    for i, (x, y, ux, uy) in enumerate(along(path, step)[:18]):
        # a barb: a short stroke crossing the wire at 60 degrees, alternating
        s = 1 if i % 2 else -1
        bx, by = (ux * 0.5 - uy * 0.87 * s) * 4, (uy * 0.5 + ux * 0.87 * s) * 4
        ch.append(line([(x - bx / PXX, y - by / PXY), (x + bx / PXX, y + by / PXY)], "barb"))
    nodes = [ch_ for ch_ in ch]
    g = {"type": "shapes", "id": fid, "width": "100%", "height": "100%", "at": [50, 50],
         "hidden": {"expr": gate}, "children": nodes}
    out = [g]
    # heads that depend on direction go into their own groups (shapes children take no hidden)
    plain = [n for n, h in heads if h is None]
    g["children"] += plain
    for k, (n, h) in enumerate([(n, h) for n, h in heads if h is not None]):
        out.append({"type": "shapes", "id": f"{fid}_h{k}", "width": "100%", "height": "100%", "at": [50, 50],
                    "hidden": {"expr": f"({gate}) + ({h})"}, "children": [n]})
    return out

f_pv = flow("f_pv", [(58.2, 49.5), (65, 49.5), (65, 52.6)], "pv_kw", [head((65, 52.6), "d")], "pv_kw < 0.05")
f_bat = flow("f_bat", [(65, 64.5), (65, 68.5)], "bat_kw",
             [head((65, 67.4), "d", "bat_dir < 0"), head((65, 64.6), "u", "bat_dir > 0")], "bat_kw < 0.05", step=40)
f_home = flow("f_home", [(58.2, 58.5), (45, 58.5)], "home_kw", [head((45, 58.5), "l")], "home_kw < 0.05")
f_grid = flow("f_grid", [(12.8, 58.5), (24, 58.5)], "grid_kw",
              [head((24, 58.5), "r", "grid_dir < 0"), head((12.8, 58.5), "l", "grid_dir > 0")], "grid_kw < 0.05")
f_ev = flow("f_ev", [(71.8, 61), (76.5, 61), (76.5, 64.2)], "ev_kw", [head((76.5, 64.2), "d")],
            "ev_present * ev_plugged * ev_kw < 0.05")
f_car = flow("f_car", [(78.3, 72), (79.2, 72), (79.2, 85.5), (79.8, 85.5)], "ev_kw", [head((80.2, 85.5), "r")],
             "ev_present * ev_plugged * ev_kw < 0.05", step=60)
cable_in = {"type": "shapes", "id": "cable", "width": "100%", "height": "100%", "at": [50, 50],
            "hidden": {"expr": "ev_present * ev_plugged < 1"},
            "children": [line([(78, 72), (79.2, 72), (79.2, 85.5), (80, 85.5)], "ln1")]}
cable_out = {"type": "shapes", "id": "cable_h", "width": "100%", "height": "100%", "at": [50, 50],
             "hidden": {"expr": "ev_present * (ev_plugged < 1) < 1"},
             "children": [line([(76.5, 76), (76.5, 81), (77.6, 82), (77.6, 79.5)], "ln1")]}

f_z2 = flow("f_z2", [(13.4, 82), (17, 82), (17, 62), (20.5, 62)], "hp_kw", [head((20.5, 62), "r")],
            "hp_on * z2_on < 1")
f_z1 = flow("f_z1", [(13.4, 86.5), (20.5, 86.5)], "hp_kw", [head((20.5, 86.5), "r")], "hp_on * z1_on < 1")
f_dhw = flow("f_dhw", [(7.5, 91.6), (7.5, 95.5), (53, 95.5), (53, 90.2)], "hp_kw", [head((53, 90.2), "u")],
             "hp_on * dhw_on < 1", step=22)

# ------------------------------------------------------------------ readings
def lab(text, cls, lid=None, hidden=None, **kw):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    n.update(kw)
    return n

def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}

def vu(rid, value, unit, hidden=None):
    n = {"type": "row", "gap": "0.6mm", "align": "end", "children": [lab(value, "v", rid), lab(unit, "c")]}
    if hidden is not None: n["hidden"] = hidden
    return n

def col(at, children, hidden=None, cid=None):
    n = {"type": "col", "at": [r2(at[0]), r2(at[1])], "align": "center", "gap": 0, "children": children}
    if hidden is not None: n["hidden"] = hidden
    if cid: n["id"] = cid
    return n

energy_labels = [
    col((65.3, 41.5), [vu("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar", "c")]),
    col((65, 58.5), [vu("inv", num("inv_kw", 0, 99.9), "kW"), lab("Inverter", "c")]),
    col((65, 77), [vu("batp", num("bat_pct", 0, 100, 1), "%"), vu("batk", num("bat_kw", 0, 99.9), "kW"),
                   lab("Battery", "c")]),
    col((34.5, 61.5), [vu("home", num("home_kw", 0, 99.9), "kW"), lab("Home", "c")]),
    lab("Grid", "c", "gridname", at=[7.5, 70]),
    col((88.5, 65), [
        vu("evkw", num("ev_kw", 0, 22), "kW", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        vu("evsoc", num("ev_soc", 0, 100, 1), "%", {"$": "ev_present", "eq": 0}),
        lab("Charging", "c", "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Plugged in", "c", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Not plugged", "c", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})]),
    lab("No car", "c", "nocar", {"$": "ev_present", "eq": 1}, at=[89, 83.5]),
]

def zone(zid, at, n, on, sp):
    return col(at, [
        lab(f"Zone {n}", "cw"),
        {"type": "row", "gap": "0.6mm", "align": "end", "children": [
            lab("set", "c"), lab(num(sp, 5, 35), "v", zid + "sp"), lab("°C", "c")]},
        lab({"$": on, "eq": 1, "then": "heating", "else": "idle"}, "c", zid + "st")])

heat_labels = [
    col((7.5, 73.5), [vu("hp", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump", "c")]),
    col((44.3, 63.5), [vu("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water", "c")]),
    zone("z2", (28, 61.5), 2, "z2_on", "z2_sp"),
    zone("z1", (28, 81.5), 1, "z1_on", "z1_sp"),
]

# ------------------------------------------------------------------ header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 8.5], "width": f"{x1 - x0}%", "height": "7.5mm",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, {"$": "view", "eq": v, "then": "tabt_on", "else": "tabt"}, at=[50, 50])]}

g = lambda c: {"$": "grid_dir", "eq": 1, "then": "imp_" + c, "else": "exp_" + c}
hero_e = {"type": "row", "id": "hero_e", "at": [70, 8.5], "width": "58%", "justify": "end",
          "align": "end", "gap": "2mm", "children": [
              {"type": "col", "align": "end", "gap": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, g("t"), "hero_w"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, g("c"), "hero_s")]},
              {"type": "row", "gap": "0.8mm", "align": "end", "children": [
                  lab(num("grid_kw", 0, 99.9), g("n"), "grid"), lab("kW", g("t"), "grid_u")]}]}

def zhero(zid, n, key):
    return {"type": "row", "gap": "0.8mm", "align": "center", "children": [
        lab(num(key, -9.9, 99.9), "hn", zid),
        {"type": "col", "align": "start", "gap": 0, "children": [lab("°C", "c"), lab(f"Zone {n}", "cw")]}]}
hero_h = {"type": "row", "id": "hero_h", "at": [68, 8.5], "width": "63%", "justify": "end",
          "align": "center", "gap": "1.5mm", "children": [zhero("z1t", 1, "z1_t"), zhero("z2t", 2, "z2_t")]}

# ------------------------------------------------------------------ assemble
def shapes(sid, ch):
    out = []
    for k in range(0, len(ch), _art.SHAPES_MAX):
        out.append({"type": "shapes", "id": f"{sid}{k // _art.SHAPES_MAX}", "width": "100%", "height": "100%", "at": [50, 50],
                    "children": ch[k:k + _art.SHAPES_MAX]})
    return out

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
            "hidden": hidden, "children": children}

bat_fill = {"type": "box", "id": "batfill", "class": "batfill", "at": [65, {"expr": "90.6 - bat_pct * 0.105"}],
            "width": "12%", "height": {"expr": "bat_pct * 0.21 * 1%"}}

art = forest + stars + ground + pylon + house + icicles + panels + annex + garage + heatpump + tank
root_children = [
    *shapes("art", art),
    *moon,
    *wordmark(),
    group("car_g", shapes("car", car), {"$": "ev_present", "eq": 0}),
    group("bay_g", shapes("bay", bay), {"$": "ev_present", "eq": 1}),
    tab("tab_e", 1, 15, "Energy", 0),
    tab("tab_h", 17, 36, "Heat pump", 1),
    group("energy", [bat_fill, *f_pv, *f_bat, *f_home, *f_grid, *f_ev, cable_in, cable_out, *f_car,
                     hero_e, *energy_labels], {"$": "view", "ne": 0}),
    group("heat", [*f_z2, *f_z1, *f_dhw, hero_h, *heat_labels], {"$": "view", "ne": 1}),
]

doc = {"lumilang": 1, "id": "blackmetal_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": BLACK}, "children": root_children}}

def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o: o["padding"] = 0
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)

# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "13.13": "#000000",
    "13.14": "#000000",
    "13.15": "#000000",
    "13.16": "#000000",
    "13.17": "#000000",
    "13.18": "#000000",
    "13.19": "#000000",
    "13.20": "#000000",
    "14.3": "#000000",
    "14.4": "#000000",
    "14.5": "#000000",
    "14.6": "#000000",
    "14.7": "#000000",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
