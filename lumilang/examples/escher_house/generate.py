#!/usr/bin/env python3
"""Generate escher_house.lumi.json - Escher: a tessellated grey print with an impossible-triangle inverter."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


W, H = 480.0, 320.0
def X(x): return round(x / W * 100, 2)
def Y(y): return round(y / H * 100, 2)
def P(x, y): return [X(x), Y(y)]

# ------------------------------------------------------------------ helpers
def poly(pts, cls, hidden=None):
    n = {"type": "polygon", "points": [P(x, y) for x, y in pts], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, cls, hidden=None):
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], cls, hidden)

def line(pts, cls, hidden=None, width=None):
    n = {"type": "line", "points": [P(x, y) for x, y in pts], "class": cls}
    if width: n["style"] = {"stroke-width": width}
    if hidden is not None: n["hidden"] = hidden
    return n

def shapes(sid, ch, hidden=None):
    out = []
    for i in range(0, len(ch), _art.SHAPES_MAX):           # at most SHAPES_MAX children a group
        g = {"type": "shapes", "id": sid if i == 0 else f"{sid}{i // _art.SHAPES_MAX}",
             "width": "100%", "height": "100%", "at": [50, 50], "children": ch[i:i + _art.SHAPES_MAX]}
        if hidden is not None: g["hidden"] = hidden
        out.append(g)
    return out

def dev(view, cls):
    """A device tone in its own view, the quiet silhouette tone in the other."""
    return {"$": "view", "eq": view, "then": cls, "else": "q" + cls}

def iso(x, y, z, ox, oy, u):
    """Isometric projection, viewer at +(1,1,1): +x right-down, +y left-down, +z up."""
    return (ox + (x - y) * 0.866 * u, oy + (x + y) * 0.5 * u - z * u)

def box3(x0, x1, y0, y1, z0, z1, ox, oy, u):
    """The three visible faces (+z top, +x right, +y left) of an axis box."""
    p = lambda x, y, z: iso(x, y, z, ox, oy, u)
    top = [p(x0, y0, z1), p(x1, y0, z1), p(x1, y1, z1), p(x0, y1, z1)]
    fx = [p(x1, y0, z1), p(x1, y1, z1), p(x1, y1, z0), p(x1, y0, z0)]
    fy = [p(x0, y1, z1), p(x1, y1, z1), p(x1, y1, z0), p(x0, y1, z0)]
    return top, fx, fy

def head(tip, d, cls, hidden=None, L=11, hw=6.5):
    cls = {"fe": "he", "fh": "hh"}.get(cls, cls)
    x, y = tip
    pts = {"r": [(x, y), (x - L, y - hw), (x - L, y + hw)],
           "l": [(x, y), (x + L, y - hw), (x + L, y + hw)],
           "d": [(x, y), (x - hw, y - L), (x + hw, y - L)],
           "u": [(x, y), (x - hw, y + L), (x + hw, y + L)]}[d]
    return poly(pts, cls, hidden)

def stairs(a, b, n, first="h"):
    """A staircase from a to b with n treads, horizontal run first (or vertical)."""
    (x0, y0), (x1, y1) = a, b
    dx, dy = (x1 - x0) / n, (y1 - y0) / n
    pts, x, y = [(x0, y0)], x0, y0
    for _ in range(n):
        if first == "h":
            x += dx; pts.append((x, y)); y += dy; pts.append((x, y))
        else:
            y += dy; pts.append((x, y)); x += dx; pts.append((x, y))
    return pts

def flow(fid, path, key, heads, cls, gate):
    """Three stroke weights: thin below 2 kW, medium to 6 kW, thick above."""
    ch = [line(path, cls, {"expr": hid}, w) for w, hid in (
        ("0.4mm", f"{key} >= 2"), ("0.8mm", f"({key} < 2) + ({key} >= 6)"), ("1.3mm", f"{key} < 6"))]
    return shapes(fid, ch + heads, {"expr": gate})

def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

def lab(text, cls, lid=None, hidden=None):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n

def vrow(rid, value, unit, hidden=None):
    n = {"type": "row", "gap": "0.6mm", "align": "end", "padding": 0,
         "children": [lab(value, "v", rid), lab(unit, "u")]}
    if hidden is not None: n["hidden"] = hidden
    return n

def plaque(at, rows, pid=None, hidden=None):
    """A reading on a small engraved cartouche: dark ground, hairline frame."""
    n = {"type": "col", "at": P(*at), "class": "plq", "align": "center", "gap": 0, "children": rows}
    if pid: n["id"] = pid
    if hidden is not None: n["hidden"] = hidden
    return n

# ------------------------------------------------------------------ classes
fill_of = lambda token: {"fill-color": token}
stroke_of = lambda token: {"stroke-color": token}
CLASSES = {
    # lithograph tones: w white, m light grey, o mid, k black (fills); l* the same for lines
    "w": fill_of("fg"), "m": fill_of("muted"), "o": fill_of("outline"), "k": fill_of("bg"), "s3": fill_of("surface-3"),
    "lw": stroke_of("fg"), "lm": stroke_of("muted"), "lo": stroke_of("outline"),
    # quiet silhouettes of the other view's devices
    "qw": fill_of("outline"), "qm": fill_of("surface-3"), "qo": fill_of("surface-2"), "qs3": fill_of("surface-2"), "qk": fill_of("surface-1"),
    "qlw": stroke_of("outline"), "qlm": stroke_of("surface-3"), "qlo": stroke_of("surface-2"),
    # tessellation
    "t1": fill_of("surface-1"), "t3": fill_of("surface-3"),
    "hatch": {"stroke-color": "outline", "stroke-width": 1},
    "hatchw": {"stroke-color": "muted", "stroke-width": 1},
    "hatchk": {"stroke-color": "bg", "stroke-width": 1},
    "fe": {"stroke-color": "light"}, "he": {"fill-color": "light"},
    "fh": {"stroke-color": "heat"}, "hh": {"fill-color": "heat"},
    "cable": {"stroke-color": "fg", "stroke-width": 2},
        "plq": {"background-color": "bg", "border-color": "outline", "border-width": 1,
            "padding": 1},
    "v": {"font": "label", "color": "fg"},
    "u": {"font": "caption", "color": "muted"},
    "hn_ok": {"font": "numeral", "color": "ok"}, "hn_bad": {"font": "numeral", "color": "danger"},
    "ht_ok": {"font": "title", "color": "ok"}, "ht_bad": {"font": "title", "color": "danger"},
    "hs_ok": {"font": "caption", "color": "ok"}, "hs_bad": {"font": "caption", "color": "danger"},
    "hnum": {"font": "numeral", "color": "fg"},
    "hero": {"background-color": "bg", "border-width": 2, "border-color": "fg"},
    "hero_ok": {"border-color": "ok"}, "hero_bad": {"border-color": "danger"},
    "tab": {"background-color": "bg", "border-color": "outline", "border-width": 1,
            "while": [{"state": "pressed", "background-color": "surface-3"}]},
    "tab_on": {"background-color": "fg", "border-color": "fg"},
    "tabt": {"font": "body", "color": "muted"},
    "tabt_on": {"font": "body", "color": "bg"},
    "wheel": {"background-color": "bg", "border-color": "fg", "border-width": 3, "border-radius": 60},
    "qwheel": {"background-color": "bg", "border-color": "outline", "border-width": 3, "border-radius": 60},
    "bayl": {"stroke-color": "muted", "stroke-width": 1},
}

# ------------------------------------------------------------------ backdrop: tumbling-block tessellation
tess = []
S = 26.0                         # cube edge in px
hx, hy = S * 0.866, S * 0.5
row, yy = 0, 54.0 - hy
while yy < 300:
    xx = -hx if row % 2 else 0.0
    while xx < W + hx:
        c = (xx, yy)            # top vertex of the cube's hexagon
        top = [c, (xx + hx, yy + hy), (xx, yy + 2 * hy), (xx - hx, yy + hy)]
        right = [(xx, yy + 2 * hy), (xx + hx, yy + hy), (xx + hx, yy + hy + S), (xx, yy + 2 * hy + S)]
        tess.append(poly([(min(max(a, 0), W), min(max(b, 52), 292)) for a, b in top], "t3"))
        tess.append(poly([(min(max(a, 0), W), min(max(b, 52), 292)) for a, b in right], "t1"))
        xx += 2 * hx
    yy += hy + S
    row += 1
# drop cells clipped to nothing
tess = [p for p in tess if len({tuple(q) for q in p["points"]}) >= 3]

earth = [rect(0, 292, 480, 320, "k")]
for y in range(296, 320, 4):
    earth.append(line([(0, y), (480, y)], "hatch"))
earth.append(line([(0, 292), (480, 292)], "hatchw", width=2))

# ------------------------------------------------------------------ the house (scenery, both views)
hx0, hx1 = 92, 206                # outer walls
house = [
    rect(hx0, 118, hx1, 292, "w"),                  # stone walls
    rect(hx0 + 5, 123, hx1 - 5, 196, "k"),          # upper floor (zone 2)
    rect(hx0 + 5, 202, hx1 - 5, 288, "k"),          # ground floor (zone 1)
]
# Relativity: a staircase climbing the ground floor, another hanging from the ceiling above
house.append(line(stairs((98, 286), (128, 256), 4, "v"), "hatch"))
house.append(line([(98, 286), (128, 256)], "hatch"))
house.append(line(stairs((200, 125), (170, 150), 4, "v"), "hatch"))
house.append(line([(200, 125), (170, 150)], "hatch"))
house.append(line(stairs((200, 286), (178, 266), 3, "h"), "hatch"))
house.append(line(stairs((98, 125), (122, 145), 3, "h"), "hatch"))
# roof: gable, the left slope hatched like a woodcut
apex, le, re = (149, 56), (84, 118), (214, 118)
roof = [poly([apex, re, le], "o"), line([le, apex, re], "lw", width=2)]
for k in range(1, 7):
    t = k / 7
    a = (apex[0] + (le[0] - apex[0]) * t, apex[1] + (le[1] - apex[1]) * t)
    roof.append(line([a, (apex[0] + 4 * t, a[1])], "hatchk"))
# solar: the right slope is tiled with engraved cells (energy device)
def slope(t): return (apex[0] + (re[0] - apex[0]) * t, apex[1] + (re[1] - apex[1]) * t)
solar = [poly([slope(0.27), slope(0.97), (slope(0.97)[0] - 36, slope(0.97)[1]), (slope(0.27)[0] - 36, slope(0.27)[1])], dev(0, "k"))]
for i in range(4):
    t0, t1 = 0.30 + i * 0.165, 0.30 + i * 0.165 + 0.15
    (ax, ay), (bx, by) = slope(t0), slope(t1)
    for j in range(3):
        d0, d1 = 3 + j * 11, 12 + j * 11       # cells step inward (left) from the slope
        solar.append(poly([(ax - d0, ay + 1), (bx - d0, by + 1), (bx - d1, by + 1), (ax - d1, ay + 1)],
                          dev(0, "w")))

# ------------------------------------------------------------------ grid: a lattice pole
pole = [
    line([(10, 292), (8, 110)], dev(0, "lw"), width=2),
    line([(16, 292), (10, 110)], dev(0, "lw"), width=2),
    line([(9, 280), (15, 262), (8.5, 244), (14.5, 226), (8.5, 208), (14, 190), (8, 172),
          (13, 154), (8, 136), (12, 118)], dev(0, "lm")),
    rect(0, 109, 24, 113, dev(0, "w")),
    rect(2, 113, 4, 118, dev(0, "m")), rect(20, 113, 22, 118, dev(0, "m")),
]

# ------------------------------------------------------------------ inverter: an impossible tribar
u = 8.2
b1 = box3(0, 5, 0, 1, 0, 1, 0, 0, u)
b2 = box3(4, 5, 0, 5, 0, 1, 0, 0, u)
b3 = box3(4, 5, 4, 5, 0, 5, 0, 0, u)
patch = box3(0, 2, 0, 1, 0, 1, 0, 0, u)
faces = []
for top, fx, fy in (b1, b2, b3):
    faces += [(top, "w"), (fx, "m"), (fy, "o")]
faces += [(patch[0], "w"), (patch[2], "o")]
# turn the figure a quarter so it stands on a horizontal base, centre it on the wall
allp = [p for f, _ in faces for p in f]
cx0 = (min(p[0] for p in allp) + max(p[0] for p in allp)) / 2
cy0 = (min(p[1] for p in allp) + max(p[1] for p in allp)) / 2
INV_C = (282, 141)
rot = lambda p: (INV_C[0] + (p[1] - cy0), INV_C[1] - (p[0] - cx0))
tribar = [poly([rot(p) for p in f], dev(0, c)) for f, c in faces]
_tp = [rot(p) for f, _ in faces for p in f]
INV_TOP = min(_tp, key=lambda p: p[1])
INV_BOT = max(p[1] for p in _tp)
INV_L = min(p[0] for p in _tp)
INV_R = max(p[0] for p in _tp)
print("tribar", [round(v) for v in (INV_L, INV_TOP[1], INV_R, INV_BOT)], INV_TOP)

# ------------------------------------------------------------------ battery: a stack of five cubes
bx, by, bu = 280, 269, 14.0
bat_dim, bat_lit = [], []
for k in range(5):
    top, fx, fy = box3(0, 1.6, 0, 1.6, k * 1.0 * 0.8, (k + 1) * 0.8, bx, by, bu)
    bat_dim += [poly(top, dev(0, "o")), poly(fx, dev(0, "o")), poly(fy, dev(0, "s3"))]
    lit = {"expr": f"bat_pct < {k * 20 + 10}"}
    bat_lit += [poly(top, "w", lit), poly(fx, "m", lit), poly(fy, "o", lit)]
    # the joints between cubes, engraved
for k in range(1, 5):
    a = iso(0, 1.6, k * 0.8, bx, by, bu); b = iso(1.6, 1.6, k * 0.8, bx, by, bu); c = iso(1.6, 0, k * 0.8, bx, by, bu)
    bat_lit.append(line([a, b, c], "hatchk"))

# ------------------------------------------------------------------ hot-water tank: a tower with a star
tank = [rect(222, 236, 244, 290, dev(1, "w"))]
for y in range(242, 288, 8):
    tank.append(line([(222, y), (244, y)], dev(1, "lo")))
for y0 in range(236, 288, 16):
    tank.append(line([(233, y0 + 8), (233, y0 + 16)], dev(1, "lo")))
star_c, R1, R2 = (233, 223), 14, 6
pts = []
for k in range(16):
    r = R1 if k % 2 == 0 else R2
    a = math.radians(-90 + k * 22.5)
    pts.append((star_c[0] + r * math.cos(a), star_c[1] + r * math.sin(a) * 0.95))
tank.append(poly(pts, dev(1, "w")))
pts2 = []
for k in range(8):
    r = 8 if k % 2 == 0 else 3
    a = math.radians(-90 + 22.5 + k * 45)
    pts2.append((star_c[0] + r * math.cos(a), star_c[1] + r * math.sin(a)))
tank.append(poly(pts2, dev(1, "o")))

# ------------------------------------------------------------------ garage: an isometric shed
g0, g1, gt, gb = 380, 464, 204, 292
garage = [
    poly([(g0, gt), (g1, gt), (g1 + 14, gt - 10), (g0 + 14, gt - 10)], "m"),     # roof
    poly([(g1, gt), (g1 + 14, gt - 10), (g1 + 14, gb - 10), (g1, gb)], "o"),      # side
    rect(g0, gt, g1, gb, "w"),
    rect(g0 + 4, gt + 4, g1 - 4, gb, "k"),
]
for k in range(1, 6):
    y = gt - 10 + k * 15
    garage.append(line([(g1 + 2, y + 9), (g1 + 13, y)], "hatchk"))
# floor tiles: a small checker tessellation
for i in range(10):
    x = g0 + 4 + i * 7.6
    if i % 2 == 0:
        garage.append(rect(x, 288, x + 7.6, 292, "s3"))
wallbox = [rect(388, 226, 398, 250, dev(0, "w")), rect(390, 232, 396, 238, dev(0, "o")),
           rect(392, 243, 394, 247, dev(0, "o"))]

def car_shape(c):
    body = [(402, 284), (402, 272), (412, 269), (421, 258), (446, 258), (455, 269), (462, 271), (462, 284)]
    win = [(415, 269), (423, 261), (432, 261), (432, 269)]
    win2 = [(435, 269), (435, 261), (444, 261), (451, 269)]
    out = [poly(body, dev(0, c)), poly(win, dev(0, "o")), poly(win2, dev(0, "o"))]
    for cx in (414, 450):
        out.append(poly([(cx + 6 * math.cos(math.radians(a)), 284 + 6 * math.sin(math.radians(a)))
                         for a in range(0, 360, 45)], "k"))
        out.append(poly([(cx + 2.5 * math.cos(math.radians(a)), 284 + 2.5 * math.sin(math.radians(a)))
                         for a in range(0, 360, 90)], dev(0, "m")))
    return out
car = car_shape("w")
bay = [line([(402, 256), (462, 256), (462, 286), (402, 286), (402, 256)], "bayl")]

# ------------------------------------------------------------------ heat pump: a mill wheel
def wheel(view):
    spokes = []
    for k in range(6):
        a = math.radians(k * 30)
        spokes.append({"type": "line", "class": dev(1, "lm"),
                       "points": [[round(50 + 44 * math.cos(a), 2), round(50 + 44 * math.sin(a), 2)],
                                  [round(50 - 44 * math.cos(a), 2), round(50 - 44 * math.sin(a), 2)]]})
    for k in range(12):
        a = math.radians(k * 30 + 15)
        c, s = math.cos(a), math.sin(a)
        pts = [[50 + 50 * c - 6 * s, 50 + 50 * s + 6 * c], [50 + 50 * c + 6 * s, 50 + 50 * s - 6 * c],
               [50 + 38 * c + 6 * s, 50 + 38 * s - 6 * c], [50 + 38 * c - 6 * s, 50 + 38 * s + 6 * c]]
        spokes.append({"type": "polygon", "class": dev(1, "w"),
                       "points": [[round(min(max(p, 0), 100), 2) for p in q] for q in pts]})
    spokes.append({"type": "polygon", "class": dev(1, "w"),
                   "points": [[50 + round(9 * math.cos(math.radians(a)), 2), 50 + round(9 * math.sin(math.radians(a)), 2)]
                              for a in range(0, 360, 45)]})
    return {"type": "box", "id": "hp_wheel", "at": P(44, 260), "width": 50, "height": 50,
            "class": {"$": "view", "eq": 1, "then": "wheel", "else": "qwheel"},
            "when": {"wide": {"width": 78, "height": 78}},
            "children": [{"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50],
                          "children": spokes}]}
hp_stand = [poly([(30, 292), (44, 262), (58, 292)], dev(1, "o")),
            line([(30, 292), (44, 262), (58, 292)], dev(1, "lm"))]

# ------------------------------------------------------------------ energy flows
E = "fe"
f_pv = flow("f_pv", stairs((186, 93), (INV_TOP[0], 107), 3, "h"), "pv_kw",
            [head((INV_TOP[0], 118), "d", E)], E, "pv_kw < 0.05")
f_home = flow("f_home", [(262, 150), (212, 150)], "home_kw",
              [head((207, 150), "l", E)], E, "home_kw < 0.05")
f_bat = flow("f_bat", [(280, 166), (280, 210)], "bat_kw",
             [head((280, 214), "d", E, {"$": "bat_dir", "ne": 1}),
              head((280, 165), "u", E, {"$": "bat_dir", "eq": 1})], E, "bat_kw < 0.05")
grid_path = [(24, 116)] + stairs((24, 116), (78, 160), 3, "h")[1:] + [(92, 160)]
f_grid = flow("f_grid", grid_path, "grid_kw",
              [head((91, 160), "r", E, {"$": "grid_dir", "ne": 1}),
               head((19, 116), "l", E, {"$": "grid_dir", "eq": 1})], E, "grid_kw < 0.05")
f_ev = flow("f_ev", [(180, 288), (180, 306), (393, 306), (393, 258)], "ev_kw",
            [head((393, 252), "u", E)], E, "ev_present * ev_plugged * ev_kw < 0.05")
cable = shapes("cable", [line([(393, 248), (399, 252), (399, 270), (404, 274)], "cable")],
               {"expr": "ev_present * ev_plugged < 1"})

# ------------------------------------------------------------------ heat flows
Hh = "fh"
f_z1 = flow("f_z1", [(69, 266), (88, 266)], "hp_kw", [head((94, 266), "r", Hh)], Hh, "hp_on * z1_on < 1")
f_z2 = flow("f_z2", [(69, 252), (86, 252)] + stairs((86, 252), (89, 170), 3, "v")[1:],
            "hp_kw", [head((96, 170), "r", Hh, L=9)], Hh, "hp_on * z2_on < 1")
f_dhw = flow("f_dhw", [(44, 292), (44, 308), (233, 308), (233, 298)], "hp_kw",
             [head((233, 292), "u", Hh)], Hh, "hp_on * dhw_on < 1")

# ------------------------------------------------------------------ readings
energy_read = [
    plaque((246, 69), [vrow("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar", "u")], "pv_r"),
    plaque((348, 138), [vrow("inv", num("inv_kw", 0, 99.9), "kW"), lab("Inverter", "u")], "inv_r"),
    plaque((340, 240), [vrow("batp", num("bat_pct", 0, 100, 1), "%"),
                        vrow("batk", num("bat_kw", 0, 99.9), "kW"), lab("Battery", "u")], "bat_r"),
    plaque((149, 160), [vrow("home", num("home_kw", 0, 99.9), "kW"), lab("Home", "u")], "home_r"),
    plaque((16, 96), [lab("Grid", "u")], "grid_r"),
    plaque((428, 160), [
        vrow("evkw", num("ev_kw", 0, 22), "kW", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%", {"$": "ev_present", "eq": 0}),
        lab("Car charging", "u", "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Car plugged in", "u", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Car not plugged", "u", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})],
        "ev_r", {"$": "ev_present", "eq": 0}),
]

def zone_read(zid, at, n, on, sp):
    return plaque(at, [
        {"type": "row", "gap": "1.2mm", "padding": 0, "children": [
            lab(f"Zone {n}", "u"), lab({"$": on, "eq": 1, "then": "heating", "else": "idle"}, "v", zid + "st")]},
        {"type": "row", "gap": "0.6mm", "align": "end", "padding": 0, "children": [
            lab("set", "u"), lab(num(sp, 5, 35), "v", zid + "sp"), lab("°C", "u")]}], zid + "_r")

heat_read = [
    plaque((46, 212), [vrow("hp", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump", "u")], "hp_r"),
    plaque((239, 188), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water", "u")], "dhw_r"),
    zone_read("z2", (149, 160), 2, "z2_on", "z2_sp"),
    zone_read("z1", (149, 236), 1, "z1_on", "z1_sp"),
]

# ------------------------------------------------------------------ header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [round((x0 + x1) / 2, 2), 7.5],
            "width": f"{int(x1 - x0)}%", "height": "15%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [{"type": "label", "at": [50, 50], "text": text,
                          "class": {"$": "view", "eq": v, "then": "tabt_on", "else": "tabt"}}]}

ok_bad = lambda base: {"$": "grid_dir", "eq": 1, "then": base + "_bad", "else": base + "_ok"}
hero_e = {"type": "box", "id": "hero_e", "at": [67.25, 7.5], "width": "65%", "height": "15%",
          "class": ["hero", ok_bad("hero")],
          "children": [
              {"type": "col", "at": [26, 50], "align": "start", "gap": 0, "padding": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, ok_bad("ht"), "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, ok_bad("hs"), "hero_sub")]},
              {"type": "row", "at": [74, 50], "gap": "0.8mm", "align": "end", "padding": 0, "children": [
                  lab(num("grid_kw", 0, 99.9), ok_bad("hn"), "grid"),
                  lab("kW", ok_bad("ht"))]}]}

def zone_hero(zid, x0, x1, n, key):
    return {"type": "box", "at": [round((x0 + x1) / 2, 2), 7.5], "width": f"{int(x1 - x0)}%", "height": "15%",
            "class": "hero", "children": [
                {"type": "row", "at": [50, 50], "gap": "0.5mm", "align": "center", "padding": 0, "children": [
                    {"type": "col", "align": "center", "gap": 0, "padding": 0, "children": [
                        lab("Zone", "u"), lab(n, "v")]},
                    lab(num(key, 0, 99.9), "hnum", zid),
                    lab("°C", "u")]}]}

header = [tab("tab_e", 1, 15, "Energy", 0), tab("tab_h", 16, 34, "Heat pump", 1)]

# ------------------------------------------------------------------ document
def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "hidden": hidden, "children": children}

root = [
    *shapes("tess", tess),
    *shapes("earth", earth),
    *shapes("house", house + roof + solar),
    *shapes("pole", pole),
    *shapes("tribar", tribar),
    *shapes("bat", bat_dim),
    *shapes("tank", tank),
    *shapes("garage", garage + wallbox),
    *shapes("bay", bay, {"$": "ev_present", "eq": 1}),
    {"type": "label", "id": "nocar", "class": "u", "text": "No car", "at": P(432, 271),
     "hidden": {"$": "ev_present", "eq": 1}},
    *shapes("car", car, {"$": "ev_present", "eq": 0}),
    *shapes("hpstand", hp_stand),
    wheel(1),
    group("energy", [*shapes("batlit", bat_lit), *f_pv, *f_home, *f_bat, *f_grid, *f_ev, *cable,
                     hero_e, *energy_read], {"$": "view", "ne": 0}),
    group("heat", [*f_z1, *f_z2, *f_dhw, zone_hero("z1t", 35, 67, "1", "z1_t"),
                   zone_hero("z2t", 67.5, 99.5, "2", "z2_t"), *heat_read], {"$": "view", "ne": 1}),
    *header,
]

doc = {"lumilang": 1, "id": "escher_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": "bg"}, "children": root}}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
