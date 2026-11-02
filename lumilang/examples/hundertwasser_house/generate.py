#!/usr/bin/env python3
"""Generate hundertwasser_house.lumi.json, the energy house as hundertwasser paints it.

No straight lines: patchwork facade, onion domes, trees growing from the roof.

The painter's own builder; the readings and the example's name come from _art.py.
"""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


A = 1.92  # scene width / height in px, so 1 y-unit = A x-units on glass

# Hundertwasser palette (pre-mixed, no opacity)
SKY = "#1c3366"; SKY2 = "#24427f"
RED = "#d8352a"; YEL = "#f3c623"; BLUE = "#2e6fd3"; GREEN = "#2f9a48"; LGREEN = "#79c043"
WHITE = "#f6f0e1"; OCHRE = "#df8f2c"; GOLD = "#e9b520"; TEAL = "#17a39b"; PINK = "#e46a9c"
INK = "#1b1b22"; BROWN = "#7b4a28"; DGREEN = "#1d6b34"; GLASS = "#203047"
QUIET = "#5d6a86"; QUIET2 = "#47536e"  # silhouettes of the other view's devices
HEAT = "#ff6a2a"; FLOW_E = "#ffd23a"; FLOW_G = "#3ddc84"; FLOW_R = "#ff5a4e"

def r2(v): return round(v, 2)
def P(pts): return [[r2(min(100, max(0, x))), r2(min(100, max(0, y)))] for x, y in pts]

def poly(pts, fill, stroke=None, sw=None, hidden=None, cls=None):
    n = {"type": "polygon", "points": P(pts)}
    style = {"fill-color": fill}
    if stroke: style["stroke-color"] = stroke; style["stroke-width"] = sw or 1
    n["style"] = style
    if cls: n["class"] = cls
    if hidden is not None: n["hidden"] = hidden
    return n

def line(pts, color=None, w=2, cls=None, hidden=None):
    n = {"type": "line", "points": P(pts)}
    if cls: n["class"] = cls
    else: n["style"] = {"stroke-color": color, "stroke-width": w}
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, color, radius=None, hidden=None, cls=None):
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)],
         "width": f"{max(1, round(x1 - x0))}%", "height": f"{max(1, round(y1 - y0))}%"}
    if cls: n["class"] = cls
    else:
        n["style"] = {"background-color": color}
        if radius is not None: n["style"]["border-radius"] = radius
    if hidden is not None: n["hidden"] = hidden
    return n

def ell(cx, cy, ry, n=14, wob=0.0, rot=0.0):
    rx = ry / A; out = []
    for i in range(n):
        a = 2 * math.pi * i / n + rot
        k = 1 + (wob * math.sin(3 * a + 1.3) if wob else 0)
        out.append((cx + rx * k * math.cos(a), cy + ry * k * math.sin(a)))
    return out

def onion(cx, by, w, h):
    hw = w / 2
    prof = [(0.55, 0), (1.0, 0.22), (0.95, 0.45), (0.62, 0.68), (0.3, 0.84), (0.1, 0.94)]
    left = [(cx - hw * a, by - h * b) for a, b in prof]
    right = [(cx + hw * a, by - h * b) for a, b in reversed(prof)]
    return left + [(cx, by - h)] + right

def spiral(cx, cy, ry, turns=2.2, n=16):
    pts = []
    for i in range(n):
        t = i / (n - 1)
        a = t * turns * 2 * math.pi
        r = ry * (0.12 + 0.88 * t)
        pts.append((cx + r / A * math.cos(a), cy + r * math.sin(a)))
    return pts

def wave(x0, x1, y, amp, n, phase=0.0):
    return [(x0 + (x1 - x0) * i / (n - 1), y + amp * math.sin(phase + i * 2.1)) for i in range(n)]

def arrow(tip, direction, size=3.2):
    """Triangle arrowhead with its tip at `tip`; direction in degrees (0 = right, 90 = down)."""
    x, y = tip; a = math.radians(direction)
    L = size; Wd = size * 0.62
    # work in px-like space: x units, y units * A
    ux, uy = math.cos(a), math.sin(a)
    px, py = -uy, ux
    pts = [(0, 0), (-ux * L + px * Wd, -uy * L + py * Wd), (-ux * L - px * Wd, -uy * L - py * Wd)]
    return [(x + dx, y + dy / A) for dx, dy in pts]

def shapes(sid, children, hidden=None):
    assert len(children) <= _art.SHAPES_MAX, (sid, len(children))
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": children}
    if hidden is not None: n["hidden"] = hidden
    return n

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "width": "100%", "height": "100%", "at": [50, 50], "hidden": hidden,
            "children": children}

def num(key, mx, step=0.1, mn=0):
    return {"$": key, "step": step, "min": mn, "max": mx}

def tag(tid, at, parts, hidden=None, cls="tag"):
    """A solid reading tag: parts = [(text_or_binding, class)] value first."""
    kids = []
    for i, (t, c) in enumerate(parts):
        k = {"type": "label", "text": t, "class": c}
        if isinstance(t, dict): k["id"] = f"{tid}_v{i}"
        kids.append(k)
    n = {"type": "row", "id": tid, "at": at, "class": cls, "align": "center", "children": kids}
    if hidden is not None: n["hidden"] = hidden
    return n

V0 = {"$": "view", "ne": 0}  # hidden unless energy view
V1 = {"$": "view", "ne": 1}  # hidden unless heat view

# ---------------------------------------------------------------- scenery
sky = shapes("sky", [
    poly([(0, 0), (100, 0), (100, 2.4), (88, 3.6), (76, 1.6), (63, 3.4), (50, 1.4), (37, 3.2), (24, 1.6), (12, 3.6), (0, 2)], WHITE),
    poly([(0, 62), (8, 55), (17, 58), (26, 50), (40, 54), (55, 47), (70, 52), (82, 46), (92, 51), (100, 48), (100, 100), (0, 100)], SKY2),
    line(spiral(91, 13, 9, 2.4), GOLD, 3),
    poly(ell(91, 13, 2.2, 10), GOLD),
    line(spiral(5, 12, 5, 1.8, 12), PINK, 2),
])

ground = shapes("ground", [
    poly([(0, 89), (10, 86.5), (22, 88.5), (35, 87), (50, 89), (63, 86.8), (75, 88.6), (88, 87), (100, 88.5), (100, 100), (0, 100)], GREEN),
    poly([(0, 95), (14, 92.5), (30, 95), (46, 92.8), (62, 95.5), (80, 93), (100, 95.2), (100, 100), (0, 100)], DGREEN),
    line(wave(2, 98, 97.2, 0.8, 14), LGREEN, 2),
])

body = [(19.5, 88), (66.5, 88), (67.2, 72), (65.6, 52), (66.8, 31), (62, 26.5), (55, 28.5), (47, 25.5),
        (39, 28), (31, 25), (27, 27.5), (20.5, 28), (21.4, 47), (19.4, 67)]
house = shapes("house", [
    poly(body, WHITE, INK, 2),
    # facade patches: irregular coloured fields
    poly([(19.6, 62), (24, 60.5), (29, 63), (31.5, 70), (29.5, 79), (31, 88), (19.5, 88), (19.4, 67)], RED),
    poly([(43, 27), (47, 25.6), (53, 28.2), (54.5, 36), (52.2, 45), (54, 52), (44.5, 51), (42.2, 41), (44, 33)], YEL),
    poly([(57.5, 58), (61, 56), (65.8, 55), (67.2, 72), (66.5, 88), (58.5, 88), (59.6, 77), (56.8, 67)], BLUE),
    poly([(20.7, 29), (26, 28.2), (30, 31), (28.5, 40), (30.5, 46), (21.2, 46)], TEAL),
    poly([(31.5, 47), (37, 46.2), (40.5, 50), (38, 55.5), (32, 56)], OCHRE),
    poly([(45, 79.5), (50, 77.5), (55.5, 80), (56, 88), (44, 88)], PINK),
    # a ceramic band under the roof: two wavy stripes
    line(wave(21.5, 66, 29.6, 0.7, 12, 0.5), RED, 3),
    line(wave(21.5, 66, 31.2, 0.7, 12, 1.7), BLUE, 2),
    # painted spiral on the facade
    # uneven floor slab (wavy line)
    line([(20, 57.5), (27, 56.2), (34, 58.4), (41, 56.6), (48, 58.6), (55, 56.4), (61, 58.2), (66.6, 57)], INK, 3),
    # roof garden: grass along the wavy roof
    poly([(27, 27.6), (31, 25), (39, 28), (47, 25.5), (55, 28.5), (62, 26.5), (62, 23), (55, 24.2), (48, 21.5),
          (40, 23.5), (31, 21), (27, 23.5)], GREEN),
    line([(27.5, 23), (31, 20.8), (39, 23.3), (47, 21.3), (55, 24), (61.5, 22.6)], LGREEN, 3),
])

# windows: all different, frames in bright colours, some arched
WINS = [  # x0,y0,x1,y1, frame, radius
    (22.5, 32, 25.6, 41, RED, "3mm"), (31.5, 31, 34.5, 36.5, BLUE, 0), (36.2, 33.5, 40, 42.5, GREEN, "1mm"),
    (45.2, 31, 48.6, 39, BLUE, "4mm"), (50, 40, 52.4, 45.5, RED, 0), (56.5, 31.5, 60, 38, OCHRE, "1mm"),
    (61.5, 40, 64.6, 50.5, YEL, "3mm"), (56, 44, 58.3, 49, TEAL, 0), (23.5, 49.5, 26.5, 54, YEL, 0),
    (42, 62, 45.2, 69, RED, "3mm"), (62.3, 61, 64.8, 66, YEL, 0), (52.5, 60.8, 55.5, 64.8, GREEN, "1mm"),
]
win_kids = []
for x0, y0, x1, y1, fr, rad in WINS:
    win_kids.append(rect(x0 - 0.7, y0 - 1.3, x1 + 0.7, y1 + 1.3, fr, rad))
    win_kids.append(rect(x0, y0, x1, y1, GLASS, rad))
windows = shapes("windows", win_kids)

def tree(cx, cy, ry, trunk_to, col=LGREEN, col2=GREEN):
    return [line([(cx, cy + ry * 0.4), (cx + 0.4, trunk_to)], BROWN, 3),
            poly(ell(cx, cy, ry, 14, 0.12), col2),
            poly(ell(cx - 0.6, cy - ry * 0.15, ry * 0.62, 12, 0.1, 0.4), col)]

crown = shapes("crown", [
    # left tower with golden onion dome
    poly([(20.6, 30), (20.4, 19.5), (27.4, 19.9), (27, 29)], RED, INK, 2),
    line([(20.5, 22.4), (27.3, 23.2)], YEL, 3), line([(20.5, 25.8), (27.2, 26.4)], BLUE, 3),
    poly(onion(24, 20, 9.2, 14), GOLD, INK, 2),
    line([(24, 6.2), (24, 4.2)], INK, 2),
    poly(ell(24, 4.4, 0.9, 8), GOLD),
    # right tower with a smaller dome
    poly([(60.6, 29), (60.8, 19), (66, 19.4), (66.4, 30)], BLUE, INK, 2),
    line([(60.7, 23), (66.2, 24)], WHITE, 3),
    poly(onion(63.4, 19.5, 7, 12), GOLD, INK, 2),
    line([(63.4, 7.6), (63.4, 5.5)], INK, 2),
    # tree tenants on the roof and out of windows
    *tree(51, 13, 7.5, 24), *tree(56.5, 17.8, 4.2, 25.5, LGREEN, DGREEN),
    *tree(28.2, 18, 3.6, 22.5, GREEN, DGREEN),
    # tree growing out of an upper window
    line([(60, 34.5), (68.6, 31)], BROWN, 3),
    poly(ell(69.2, 28.5, 3.8, 12, 0.14), GREEN), poly(ell(68.6, 27.6, 2.3, 10), LGREEN),
])

garage = shapes("garage", [
    poly([(69.2, 88), (69.6, 70), (68.8, 60.5), (74, 57.5), (80, 59.6), (86, 56.8), (92, 59), (97, 57.2),
          (97.6, 72), (96.8, 88)], OCHRE, INK, 2),
    poly([(73.5, 66), (78, 64.2), (77, 74), (72.5, 75)], YEL),
    poly([(90.5, 63), (96.8, 61), (97.4, 76), (91.2, 77.5)], TEAL),
    line(spiral(94, 69.5, 4.4, 1.9, 13), YEL, 2),
    # roof grass + a tree tenant
    poly([(68.8, 60.5), (74, 57.5), (80, 59.6), (86, 56.8), (92, 59), (97, 57.2), (97, 53.5), (92, 55.3),
          (86, 53), (80, 55.6), (74, 53.8), (69, 56.5)], GREEN),
    *tree(93.5, 47, 4.8, 55),
    # colourful irregular arch door
    poly([(76.6, 88), (76.2, 76), (78.2, 69.5), (82, 66), (86.2, 65.4), (89.6, 69), (91.6, 76.5), (91.2, 88)], RED, INK, 2),
    poly([(78.4, 88), (78.2, 77), (80, 71.5), (83, 68.6), (86, 68.6), (88.4, 71.6), (89.6, 77.5), (89.4, 88)], YEL),
    poly([(80.2, 88), (80.2, 78), (81.6, 74), (84, 71.8), (86.4, 73.2), (87.8, 78.4), (87.8, 88)], BLUE),
    # driveway
    poly([(75, 88), (93, 88), (98, 100), (71, 100)], "#8a7a6a"),
    line([(84.5, 89), (84.8, 99.5)], WHITE, 2),
])

# ---------------------------------------------------------------- device geometry (shared by both looks)
INV = (35.5, 64.5, 39.5, 74.5)      # inverter box on the ground floor wall
BAT = (24.6, 67.5, 28.4, 84)        # battery (a vertical bar)
WB = (71.4, 66.5, 74.4, 75.5)       # wallbox on the garage wall
PANELS = [[(31, 21.5), (33.4, 13.8), (38.4, 15.6), (36.6, 23)], [(37.4, 23.4), (39.4, 15.9), (44.6, 17.6), (43, 24.8)]]
POLE = [(6.4, 88), (6.0, 60), (6.6, 34)]
HP = (7.5, 74.5, 15.5, 87)          # heat pump unit beside the house
RAD1 = (45, 72.5, 52, 77.5)         # zone 1 radiator (ground floor)
RAD2 = (41.5, 46.5, 48.5, 51.5)     # zone 2 radiator (upper floor)
TANK = (59.5, 60.5, 64.5, 84.5)     # hot-water tank
CAR = (77.5, 78, 91.5, 87.5)

def car_shape(col, glass, wheel):
    x0, y0, x1, y1 = CAR
    w = x1 - x0; h = y1 - y0
    body = [(x0, y1 - h * 0.25), (x0 + w * 0.02, y0 + h * 0.45), (x0 + w * 0.2, y0 + h * 0.35), (x0 + w * 0.32, y0),
            (x0 + w * 0.7, y0 + h * 0.02), (x0 + w * 0.84, y0 + h * 0.36), (x1, y0 + h * 0.5), (x1, y1 - h * 0.22)]
    win = [(x0 + w * 0.36, y0 + h * 0.12), (x0 + w * 0.66, y0 + h * 0.13), (x0 + w * 0.77, y0 + h * 0.38), (x0 + w * 0.3, y0 + h * 0.38)]
    return [poly(body, col, INK, 2), poly(win, glass),
            poly(ell(x0 + w * 0.23, y1 - h * 0.2, h * 0.24, 10), wheel), poly(ell(x0 + w * 0.78, y1 - h * 0.2, h * 0.24, 10), wheel)]

def pole_shape(col, w=3):
    return [line(POLE, col, w), line([(3.2, 37), (6.5, 35.5), (9.8, 37.4)], col, w), line([(3.6, 43), (9.4, 43.6)], col, w)]

def hp_shape(col, fan):
    x0, y0, x1, y1 = HP
    return [rect(x0, y0, x1, y1, col, "2mm"), line(spiral((x0 + x1) / 2, (y0 + y1) / 2, 4.6, 2.0, 14), fan, 2)]

def tank_shape(col, band):
    x0, y0, x1, y1 = TANK
    return [rect(x0, y0, x1, y1, col, "3mm"), rect(x0, y0 + 4, x1, y0 + 6.5, band), rect(x0, y1 - 7, x1, y1 - 4.5, band)]

def rad_shape(r, col, rib):
    x0, y0, x1, y1 = r
    k = [rect(x0, y0, x1, y1, col, "1mm")]
    for i in range(1, 4):
        x = x0 + (x1 - x0) * i / 4
        k.append(line([(x, y0 + 0.8), (x, y1 - 0.8)], rib, 2))
    return k

# silhouettes: the other view's devices, quiet and unlabelled
ev_sil = shapes("e_sil", [
    *[poly(p, QUIET2, QUIET, 1) for p in PANELS],
    rect(*INV, QUIET, "1mm"), rect(*BAT, QUIET, "1mm"), rect(*WB, QUIET, "1mm"),
    *pole_shape(QUIET),
    *[dict(n, hidden={"$": "ev_present", "eq": 0}) for n in car_shape(QUIET, QUIET2, QUIET2)],
], hidden={"$": "view", "eq": 0})
ht_sil = shapes("h_sil", [
    *hp_shape(QUIET, QUIET2), *tank_shape(QUIET, QUIET2), *rad_shape(RAD1, QUIET, QUIET2), *rad_shape(RAD2, QUIET, QUIET2),
], hidden={"$": "view", "eq": 1})

# ---------------------------------------------------------------- flows
def fcls(key, base):
    return [base, {"$": key, "ge": 2, "then": "fm"}, {"$": key, "gt": 6, "then": "fh"}]

def flow(key, pts, base, head_dir, hidden, rev=None, rev_hidden=None):
    """line + arrowhead at the end (and an optional reverse arrowhead at the start)."""
    out = [line(pts, cls=fcls(key, base), hidden=hidden)]
    col = {"fe": FLOW_E, "fg": FLOW_G, "fr": FLOW_R, "fhp": HEAT}[base]
    out.append(poly(arrow(pts[-1], head_dir), col, hidden=hidden if rev is None else rev_hidden[0]))
    if rev is not None:
        out.append(poly(arrow(pts[0], rev), col, hidden=rev_hidden[1]))
    return out

# energy flows
inv_x = (INV[0] + INV[2]) / 2
F_PV = [(40.8, 24.6), (39.4, 32), (41.4, 40), (39.6, 48), (40.6, 56), (38.6, 63.2)]
F_HOME = [(35.4, 65.5), (32.6, 61), (31.6, 55), (30.2, 50.6)]
F_BAT = [(35.3, 71.5), (32, 73), (29.4, 72.4)]
F_GRID = [(7.4, 42), (11, 50), (15, 56.5), (19.5, 61), (25, 63), (30, 64.6)]
F_GRID2 = [(30, 64.6), (35.2, 67.6)]
F_EV = [(39.6, 72.5), (41, 80), (44, 85.4), (56, 86), (66, 85.6), (70.2, 84), (72.6, 77)]
F_CAB = [(74.4, 74), (76.2, 76.6), (78.6, 80.2)]

energy_shapes = []
energy_shapes += [poly(p, "#1f3f8f", "#9fc4ff", 2) for p in PANELS]
energy_shapes += [line([(32.2, 18.5), (37.4, 20.2)], "#9fc4ff", 1), line([(38.4, 20.6), (43.8, 22.1)], "#9fc4ff", 1)]
energy_shapes += [rect(*INV, INK, "1mm"), rect(INV[0] + 0.8, INV[1] + 1.6, INV[2] - 0.8, INV[1] + 4, LGREEN, "1mm")]
energy_shapes += [rect(BAT[0] - 1, BAT[1] - 1.8, BAT[2] + 1, BAT[3] + 1.8, INK, "1mm"), rect(BAT[0] + 0.6, BAT[1] - 3.4, BAT[2] - 0.6, BAT[1] - 1.6, INK)]
energy_shapes += [rect(*WB, INK, "1mm"), rect(WB[0] + 0.6, WB[1] + 1.4, WB[2] - 0.6, WB[1] + 3.4, LGREEN, "1mm")]
energy_shapes += pole_shape(INK, 4)
energy_shapes += flow("pv_kw", F_PV, "fe", 90, {"$": "pv_kw", "lt": 0.05})
energy_shapes += flow("home_kw", F_HOME, "fe", -100, {"$": "home_kw", "lt": 0.05})
energy_shapes += flow("bat_kw", F_BAT, "fe", 175, None, rev=-15,
                      rev_hidden=[{"expr": "(bat_dir < 1) + (bat_kw < 0.05) > 0"}, {"expr": "(bat_dir > -1) + (bat_kw < 0.05) > 0"}])
# the grid line: green when exporting, red when importing, arrowhead follows grid_dir
g_hide = {"$": "grid_kw", "lt": 0.05}
energy_shapes += [line(F_GRID + F_GRID2[1:], cls=fcls("grid_kw", "fg") + [{"$": "grid_dir", "eq": 1, "then": "fr"}], hidden=g_hide)]
energy_shapes += [poly(arrow(F_GRID[0], -112), FLOW_G, hidden={"expr": "(grid_dir > -1) + (grid_kw < 0.05) > 0"}),
                  poly(arrow(F_GRID2[-1], 30), FLOW_R, hidden={"expr": "(grid_dir < 1) + (grid_kw < 0.05) > 0"})]
ev_flow_hide = {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}
energy_shapes += flow("ev_kw", F_EV, "fe", -75, ev_flow_hide)
energy_e = shapes("e_dev", energy_shapes)

# the car: four states
car_kids = [*[dict(n, hidden={"$": "ev_present", "eq": 0}) for n in car_shape(RED, "#bfe3ff", INK)],
            # parking outline when there is no car
            line([(77.4, 87.4), (77.6, 77.6), (91.6, 77.4), (91.4, 87.4)], WHITE, 3) | {"hidden": {"$": "ev_present", "ne": 0}},
            # charge cable when plugged in
            line(F_CAB, INK, 3) | {"hidden": {"expr": "ev_present * ev_plugged < 1"}},
            poly(arrow(F_CAB[-1], 55, 2.2), FLOW_E, hidden=ev_flow_hide),
            # leader from the car's reading down to the car
            line([(84, 50.5), (84.6, 60), (84.2, 77.6)], WHITE, 2) | {"hidden": {"$": "ev_present", "eq": 0}},
            ]
car = shapes("car", car_kids)

# heat flows: from the heat pump into the house
F_Z1 = [(15.6, 83), (22, 86.3), (32, 86.8), (40, 86.4), (46, 85.2), (48.4, 78.8)]
F_Z2 = [(15.6, 78), (18, 70), (20.5, 62), (24, 57), (31, 54.4), (38, 52.8), (41.2, 50.6)]
F_DHW = [(46, 85.6), (53, 86.8), (57, 86.2), (59.2, 82.4)]
hp_off = {"$": "hp_on", "eq": 0}
heat_shapes = []
heat_shapes += hp_shape("#e9e2d0", HEAT)
heat_shapes += tank_shape(RED, WHITE)
heat_shapes += [dict(n, **({"class": ["rad", {"$": "z1_on", "eq": 1, "then": "rad_on"}]} if i == 0 else {}))
                for i, n in enumerate(rad_shape(RAD1, None, INK))]
heat_shapes += [dict(n, **({"class": ["rad", {"$": "z2_on", "eq": 1, "then": "rad_on"}]} if i == 0 else {}))
                for i, n in enumerate(rad_shape(RAD2, None, INK))]
for n in heat_shapes:
    if n.get("class") and "style" in n: del n["style"]
heat_shapes += flow("hp_kw", F_Z1, "fhp", -80, {"expr": "hp_on * z1_on < 1"})
heat_shapes += flow("hp_kw", F_Z2, "fhp", -20, {"expr": "hp_on * z2_on < 1"})
heat_shapes += flow("hp_kw", F_DHW, "fhp", -60, {"expr": "hp_on * dhw_on < 1"})
heat_h = shapes("h_dev", heat_shapes)

# ---------------------------------------------------------------- readings (value first, solid tags)
KW = ("kW", "unit")
e_tags = [
    tag("t_pv", [40, 7.5], [(num("pv_kw", 99.9), "val"), KW, ("solar", "name")]),
    tag("t_home", [27.2, 45], [(num("home_kw", 99.9), "val"), KW, ("home", "name")]),
    tag("t_inv", [47, 64.5], [(num("inv_kw", 99.9), "val"), KW]),
    tag("t_bat", [27, 94], [(num("bat_pct", 100, 1), "val"), ("%", "unit"), (num("bat_kw", 99.9), "val"), KW]),
    tag("t_ev", [83, 46.5], [(num("ev_kw", 99.9), "val"), KW, (num("ev_soc", 100, 1), "val"), ("%", "unit")],
        hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
    tag("t_evp", [83, 46.5], [(num("ev_soc", 100, 1), "val"), ("%", "unit"), ("plugged in", "name")],
        hidden={"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
    tag("t_evu", [83, 46.5], [(num("ev_soc", 100, 1), "val"), ("%", "unit"), ("not plugged", "name")],
        hidden={"expr": "ev_present * (ev_plugged < 1) < 1"}),
    tag("t_noev", [84.4, 72], [("No car", "name")], hidden={"$": "ev_present", "ne": 0}, cls="tag_q"),
]
bat_bar = {"type": "bar", "id": "bat_bar", "at": [r2((BAT[0] + BAT[2]) / 2), r2((BAT[1] + BAT[3]) / 2)],
           "width": f"{round(BAT[2] - BAT[0])}%", "height": f"{round(BAT[3] - BAT[1])}%", "class": "batt",
           "value": {"$": "bat_pct", "min": 0, "max": 100}}

h_tags = [
    tag("t_hp", [11.5, 94], [(num("hp_kw", 99.9), "val"), KW]),
    tag("t_z2", [45, 40.5], [(num("z2_sp", 40), "val"), ("°C set", "unit")]),
    tag("t_z1", [49.5, 65.5], [(num("z1_sp", 40), "val"), ("°C set", "unit")]),
    tag("t_dhw", [62, 54.5], [(num("dhw_t", 99, 1), "val"), ("°C", "unit"), ("water", "name")]),
]

scene_children = [sky, ground, house, windows, crown, garage, ev_sil, ht_sil,
                  group("energy", [energy_e, car, bat_bar] + e_tags, V0),
                  group("heat", [heat_h] + h_tags, V1)]
scene = {"type": "box", "id": "scene", "width": "fill", "height": "fill", "style": {"background-color": SKY, "clip": True},
         "children": scene_children}

# ---------------------------------------------------------------- header
tabs = {"type": "row", "gap": "2mm", "align": "center", "children": [
    {"type": "row", "id": "tab_e", "width": "12mm", "height": "7.5mm", "align": "center", "justify": "center",
     "class": ["tab", {"$": "view", "eq": 0, "then": "tab_on_e"}], "on": {"tap": {"set": {"view": 0}}},
     "children": [{"type": "label", "class": ["tabt", {"$": "view", "eq": 0, "then": "tabt_on"}], "text": "Energy"}]},
    {"type": "row", "id": "tab_h", "width": "17mm", "height": "7.5mm", "align": "center", "justify": "center",
     "class": ["tab", {"$": "view", "eq": 1, "then": "tab_on_h"}], "on": {"tap": {"set": {"view": 1}}},
     "children": [{"type": "label", "class": ["tabt", {"$": "view", "eq": 1, "then": "tabt_on"}], "text": "Heat pump"}]},
]}
def hero_block(hid, cap_text, cap_cls, key, unit, mx, mn, num_cls, hidden=None):
    n = {"type": "col", "id": hid, "align": "end", "gap": 0, "children": [
        {"type": "label", "id": hid + "_c", "class": cap_cls, "text": cap_text},
        {"type": "row", "align": "end", "gap": "0.6mm", "children": [
            {"type": "label", "id": hid + "_n", "class": num_cls, "text": num(key, mx, 0.1, mn)},
            {"type": "label", "class": "hunit", "text": unit}]}]}
    if hidden is not None: n["hidden"] = hidden
    return n

GD = {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}
hero_e = hero_block("hero_e", {"$": "grid_dir", "eq": 1, "then": "Importing from the grid", "else": "Exporting to the grid"},
                    ["hcap", GD], "grid_kw", "kW", 99.9, 0, ["hnum", GD], V0)
hero_h = {"type": "row", "id": "hero_h", "gap": "2mm", "align": "center", "hidden": V1, "children": [
    hero_block("h_z1", "Zone 1 · ground", "hcap", "z1_t", "°C", 50, 0, "hnum"),
    hero_block("h_z2", "Zone 2 · upper", "hcap", "z2_t", "°C", 50, 0, "hnum")]}

header = {"type": "row", "id": "header", "width": "fill", "padding": "0.8mm", "align": "center",
          "justify": "space-between", "class": "head", "children": [tabs, hero_e, hero_h]}

classes = {
    "head": {"background-color": WHITE},
    "tabt": {"color": INK, "font": "label"}, "tabt_on": {"color": "#ffffff"},
    "tab": {"background-color": "#fffaf0", "border-color": INK, "border-width": 2,
            "border-radius": "4mm", "while": [{"state": "pressed", "background-color": YEL}]},
    "tab_on_e": {"background-color": RED},
    "tab_on_h": {"background-color": BLUE},
    "hcap": {"font": "caption", "color": INK},
    "hsub": {"font": "caption", "color": "#5a5248"},
    "hnum": {"font": "numeral", "color": INK, "text-align": "end"},
    "hunit": {"font": "body", "color": "#5a5248"},
    "exp": {"color": "#16803a"},
    "imp": {"color": "#c42318"},
    "tag": {"background-color": "#fffaf0", "border-color": INK, "border-width": 2, "border-radius": "2mm",
            "padding": "0.6mm", "gap": "0.6mm"},
    "tag_q": {"background-color": "#fffaf0", "border-color": QUIET, "border-width": 1, "border-radius": "2mm", "padding": "0.6mm"},
    "val": {"font": "label", "color": INK, "text-align": "end"},
    "unit": {"font": "caption", "color": "#5a5248"},
    "name": {"font": "caption", "color": "#5a5248"},
    "fe": {"stroke-color": FLOW_E, "stroke-width": 2},
    "fg": {"stroke-color": FLOW_G, "stroke-width": 2},
    "fr": {"stroke-color": FLOW_R},
    "fhp": {"stroke-color": HEAT, "stroke-width": 2},
    "fm": {"stroke-width": 4},
    "fh": {"stroke-width": 7},
    "rad": {"background-color": QUIET, "border-radius": "1mm"},
    "rad_on": {"background-color": HEAT},
    "batt": {"background-color": INK, "border-radius": "1mm"},
}

doc = {"lumilang": 1, "id": "hundertwasser_house", "classes": classes,
       "root": {"type": "col", "width": "fill", "height": "fill", "gap": 0, "style": {"background-color": SKY}, "children": [header, scene]}}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
