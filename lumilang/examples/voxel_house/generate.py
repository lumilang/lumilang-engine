#!/usr/bin/env python3
"""Generate voxel_house.lumi.json - DOC."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402
import _vox as vox  # noqa: E402
from _vox import Box, S, P, pc, r2  # noqa: E402



# ------------------------------------------------------------------ projection
# grid extents (x 0..23, y 0..15, z -4.4..9.2) fitted under the header: top 60 px, bottom 314 px
U_, HZ_ = 8.5, 9.8
_top = min((x + y) * U_ / 2 - z * HZ_ for x, y, z in [(2, 5, 9.2), (1.5, 4.5, 9.2), (0, 0, 0), (0.7, 12.4, 8.4)])
_bot = max((x + y) * U_ / 2 - z * HZ_ for x, y, z in [(24, 15, -2.7), (16, 15, -3.3), (9, 15, -4.3), (11, 15, -4.3)])
vox.setup(U_, HZ_, 236.0, 60 - _top + (254 - (_bot - _top)) / 2)
U, HZ = vox.U, vox.HZ

# ------------------------------------------------------------------ palette (top, left, right)
M = {
    "grass": ("#7cc24e", "#64a83e", "#4f8a30"),
    "gside": ("#7cc24e", "#5e9c3a", "#4a7e2c"),
    "dirt":  ("#9a6b40", "#8a5c33", "#6b4526"),
    "stone": ("#8f949b", "#787d85", "#5d6168"),
    "deep":  ("#6f737a", "#62666d", "#4b4e54"),
    "wall":  ("#f3ecdb", "#e6dbc0", "#bfb193"),
    "wood":  ("#b47c46", "#996433", "#764b24"),
    "dkwood": ("#8a5a30", "#734a26", "#58381c"),
    "roof":  ("#b8553e", "#a04632", "#7d3526"),
    "pv":    ("#24468a", "#1b3670", "#142854"),
    "gar":   ("#bdb8ae", "#a7a196", "#868076"),
    "gdoor": ("#d8d2c4", "#c9c1ae", "#a0988a"),
    "car":   ("#4a8fe6", "#3474c8", "#265aa0"),
    "cglass": ("#3b4656", "#2c3542", "#222a35"),
    "tyre":  ("#3a3c42", "#2d2f34", "#222428"),
    "inv":   ("#f2f5f7", "#d9e0e5", "#adb7bf"),
    "batoff": ("#636a75", "#525862", "#40454d"),
    "baton": ("#93f06e", "#6fd24e", "#4fae36"),
    "leaf":  ("#4ea83a", "#3f8f2e", "#2f7023"),
    "leaf2": ("#5cb845", "#4a9c36", "#387a28"),
    "hp":    ("#e8ecee", "#d2d8dc", "#a9b1b7"),
    "tank":  ("#f4f4f2", "#e0e0dc", "#b7b7b2"),
    "copper": ("#d98a4a", "#c27438", "#9a5a2a"),
    "cloud": ("#ffffff", "#eef4f9", "#d5e1ea"),
    "sun":   ("#fff3a0", "#ffe066", "#f5c842"),
    "fl_e":  ("#fff38a", "#ffd23f", "#e2a52a"),
    "fl_h":  ("#ffb27a", "#ff7c3c", "#d8561f"),
    "q":     ("#cdd0d5", "#b7bbc1", "#9ca0a7"),
    "flower": ("#ff6f8a", "#e2566f", "#bb4058"),
    "flower2": ("#ffe15a", "#e9c63d", "#c49e2a"),
}
def _mix(h, k=0.4):
    c = [int(h[i:i + 2], 16) for i in (1, 3, 5)]
    return "#" + "".join(f"{round(v + (255 - v) * k):02x}" for v in c)
C = {}
for m, (t, l, r) in M.items():
    C[f"{m}_h"] = {"stroke-color": _mix(t), "stroke-width": 1}
    C[f"{m}_t"] = {"fill-color": t}
    C[f"{m}_l"] = {"fill-color": l}
    C[f"{m}_r"] = {"fill-color": r}
C.update({
    "shadow": {"fill-color": "#5a9439"},
    "ao": {"fill-color": "#4e8530"},
    "eave_l": {"fill-color": "#c9bb9b"}, "eave_r": {"fill-color": "#9d8f72"},
    "shadow_st": {"fill-color": "#a39a86"},
    "gravel": {"fill-color": "#c8bea6"},
    "flag": {"fill-color": "#d9cfb5"},
    "seam_g": {"stroke-color": "#73b648", "stroke-width": 1},
    "seam_d": {"stroke-color": "#7a5130", "stroke-width": 1},
    "seam_s": {"stroke-color": "#6a6e75", "stroke-width": 1},
    "seam_w": {"stroke-color": "#d6caae", "stroke-width": 1},
    "seam_wr": {"stroke-color": "#a99c80", "stroke-width": 1},
    "seam_r": {"stroke-color": "#8f3e2c", "stroke-width": 1},
    "seam_gar": {"stroke-color": "#958f84", "stroke-width": 1},
    "seam_gd": {"stroke-color": "#aaa290", "stroke-width": 1},
    "cell": {"stroke-color": "#6d8fd6", "stroke-width": 1},
    "glass": {"fill-color": "#a9dcf3"},
    "glass_r": {"fill-color": "#86bcd8"},
    "warm": {"fill-color": "#ffcf5a"},
    "warm_r": {"fill-color": "#f0a93a"},
    "recess": {"fill-color": "#55697a"},
    "recess_w": {"fill-color": "#9a6a24"},
    "frame": {"fill-color": "#8a5a30"},
    "dark": {"fill-color": "#2a2e35"},
    "fan": {"fill-color": "#3a4048"},
    "blade": {"stroke-color": "#8d969e", "stroke-width": 2},
    "screen": {"fill-color": "#2b3a46"},
    "led": {"fill-color": "#59e08a"},
    "light": {"fill-color": "#fff6c8"},
    "tail": {"fill-color": "#e04a3a"},
    "wire": {"stroke-color": "#2e2a26", "stroke-width": 1},
    "cable": {"stroke-color": "#2e2a26", "stroke-width": 2},
    "plug_t": {"fill-color": "#3e4450"},
    "bay": {"stroke-color": "#f2f2ea", "stroke-width": 2},
})


# ------------------------------------------------------------------ scene objects
boxes = []
ground = []          # flat polygons on the slab top, drawn before every box

def add(b):
    boxes.append(b); return b

def vq(view, cls):
    """A deco class in its own view, a quiet grey in the other."""
    return [cls, {"$": "view", "ne": view, "then": "q_r"}]

GX, GY = 25.0, 15.0
# the floating chunk: grass skin, dirt, stone, with a few blocks hanging below
slab_g = add(Box(0, 0, -0.45, GX, GY, 0, "gside", name="grass"))
slab_g.seams("t", "a", [i for i in range(1, int(GX))], "seam_g")
slab_g.seams("t", "v", [i for i in range(1, int(GY))], "seam_g")
slab_d = add(Box(0, 0, -1.9, GX, GY, -0.45, "dirt", faces="lr", name="dirt"))
slab_s = add(Box(0, 0, -2.7, GX, GY, -1.9, "stone", faces="lr", name="stone"))
for b in (slab_d, slab_s, slab_g):
    sc = {"dirt": "seam_d", "stone": "seam_s", "grass": "seam_d"}[b.name]
    b.seams("l", "a", [i for i in range(1, int(GX))], sc)
    b.seams("r", "a", [i for i in range(1, int(GY))], sc)
for (x0, y0, x1, y1, z0) in [(5, 13, 12, 15, -3.5), (16, 11, 25, 15, -3.3), (21, 7, 25, 11, -3.6), (9, 14, 11, 15, -4.3),
                             (23, 9, 25, 10, -4.4), (0, 12, 3, 15, -3.2), (19, 14, 21, 15, -4.1)]:
    add(Box(x0, y0, z0, x1, y1, -2.7, "deep", faces="lr", name="hang"))

# --- house: x 2..10, y 2..8, two storeys of 3
HX0, HY0, HX1, HY1, HZ1 = 2.0, 2.0, 10.0, 8.0, 6.0
house = add(Box(HX0, HY0, 0, HX1, HY1, HZ1, "wall", faces="lr", name="house"))
house.seams("l", "v", [1, 2, 4, 5], "seam_w")
house.seams("r", "v", [1, 2, 4, 5], "seam_wr")
for a0, a1 in ((HX0, HX0 + 0.45), (HX1 - 0.45, HX1)):
    house.deco_poly(vox.on_face(house.b, "l", a0, a1, 0, HZ1), "wood_l")
for a0, a1 in ((HY0, HY0 + 0.45), (HY1 - 0.45, HY1)):
    house.deco_poly(vox.on_face(house.b, "r", a0, a1, 0, HZ1), "wood_r")
house.deco_poly(vox.on_face(house.b, "l", HX0, HX1, HZ1 - 0.45, HZ1), "eave_l")
house.deco_poly(vox.on_face(house.b, "r", HY0, HY1, HZ1 - 0.45, HZ1), "eave_r")
house.deco_poly(vox.on_face(house.b, "l", HX0, HX1, 2.85, 3.3), "wood_l")
house.deco_poly(vox.on_face(house.b, "r", HY0, HY1, 2.85, 3.3), "wood_r")

def window(b, f, a0, a1, v0, v1, zone=None):
    """A recessed window: glass, a reveal shadow on its top and sunward side, a mullion.
    In the heat view a zone's windows glow while that zone heats."""
    g = "glass" if f == "l" else "glass_r"
    w = "warm" if f == "l" else "warm_r"
    cls = g if zone is None else [g, {"$": f"{zone}_on", "eq": 1, "then": w}, {"$": "view", "eq": 0, "then": g}]
    b.decos.append({"type": "polygon", "points": P(vox.on_face(b.b, f, a0, a1, v0, v1)), "class": cls})
    m = vox.face_map(b.b, f)
    d = 0.22
    L = [m(a0, v1), m(a1, v1), m(a1, v1 - d), m(a0 + d, v1 - d), m(a0 + d, v0), m(a0, v0)]
    b.decos.append({"type": "polygon", "points": P(L), "class": "recess" if zone is None else
                    ["recess", {"$": f"{zone}_on", "eq": 1, "then": "recess_w"}, {"$": "view", "eq": 0, "then": "recess"}]})
    am = (a0 + a1) / 2
    b.deco_line([m(am, v1 - d), m(am, v0)], "seam_wr" if f == "r" else "seam_w")

# front face (y = 8): ground floor window, door, window; upper floor three windows
window(house, "l", 2.65, 3.75, 0.9, 2.3, "z1")
window(house, "l", 6.3, 7.6, 0.9, 2.3, "z1")
window(house, "l", 2.6, 3.9, 3.85, 5.3, "z2")
window(house, "l", 4.45, 5.75, 3.85, 5.3, "z2")
window(house, "l", 6.3, 7.6, 3.85, 5.3, "z2")
# right face (x = 10)
window(house, "r", 2.7, 4.0, 0.9, 2.3, "z1")
window(house, "r", 2.7, 4.0, 3.85, 5.3, "z2")
window(house, "r", 4.7, 6.0, 3.85, 5.3, "z2")
# door
mf = vox.face_map(house.b, "l")
house.deco_poly(vox.on_face(house.b, "l", 4.45, 5.75, 0, 2.5), "wood_l")
house.deco_poly([mf(a, v) for a, v in ((4.45, 2.5), (5.75, 2.5), (5.75, 2.3), (4.67, 2.3), (4.67, 0), (4.45, 0))], "dkwood_r")
house.deco_poly(vox.on_face(house.b, "l", 5.4, 5.55, 1.15, 1.35), "flower2_t")

# stepped roof, solar slabs on the sunny front steps
ROOF = []
for L in range(4):
    z0 = HZ1 + 0.8 * L
    rb = add(Box(HX0 - 0.5, HY0 - 0.5 + L, z0, HX1 + 0.5, HY1 + 0.5 - L, z0 + 0.8, "roof", name=f"roof{L}"))
    rb.seams("l", "a", [HX0 + i for i in range(0, 9)], "seam_r")
    ROOF.append(rb)
PV = []
for L in range(3):
    top = HZ1 + 0.8 * (L + 1)
    y1 = HY1 + 0.5 - L - 0.12
    pb = add(Box(HX0 + 0.3, y1 - 0.8, top, HX1 - 0.2, y1, top + 0.18, "pv", view=0, name=f"pv{L}"))
    pb.seams("t", "a", [HX0 + 0.3 + 1.5 * i for i in range(1, 6)], "cell")
    PV.append(pb)

# inverter on the right wall; battery: a tower of five cubes against the wall behind it
IY0, IY1, IZ0, IZ1 = 6.45, 7.95, 1.25, 3.0
INV = add(Box(HX1, IY0, IZ0, HX1 + 0.55, IY1, IZ1, "inv", view=0, name="inv"))
INV.deco_poly(vox.on_face(INV.b, "r", 6.75, 7.65, 2.2, 2.7, 0.01), vq(0, "screen"))
INV.deco_poly(vox.on_face(INV.b, "r", 6.9, 7.2, 2.35, 2.55, 0.02), vq(0, "led"))
INV.deco_line([vox.face_map(INV.b, "r")(a, 1.75) for a in (6.75, 7.65)], "seam_s")
BX0, BY0, BS = HX1 + 0.02, 2.55, 0.9
BAT = []
for i in range(5):
    z0 = i * BS
    BAT.append(add(Box(BX0 + 0.04, BY0 + 0.04, z0 + 0.12, BX0 + BS - 0.04, BY0 + BS - 0.04, z0 + BS, "batoff", view=0,
                       picks=[("bat_pct", "ge", 20 * i + 10, "baton")], name=f"bat{i}")))
BATCAP = add(Box(BX0 + 0.15, BY0 + 0.15, 5 * BS, BX0 + BS - 0.15, BY0 + BS - 0.15, 5 * BS + 0.18, "batoff",
                 view=0, name="batcap"))
BAT_TOP = 5 * BS + 0.18

# garage, its door and the wallbox
GX0, GY0, GX1, GY1, GZ1 = 15.0, 1.0, 21.8, 6.5, 3.4
GAR = add(Box(GX0, GY0, 0, GX1, GY1, GZ1, "gar", name="garage"))
GAR.seams("l", "v", [0.85, 1.7, 2.55], "seam_gar")
GAR.seams("r", "v", [0.85, 1.7, 2.55], "seam_gar")
GAR.seams("t", "a", [GX0 + i * 1.2 for i in range(1, 6)], "seam_gar")
DX0, DX1, DZ1 = 16.0, 20.0, 2.35
GAR.deco_poly(vox.on_face(GAR.b, "l", DX0, DX1, 0, DZ1), "gdoor_l")
m = vox.face_map(GAR.b, "l")
GAR.deco_poly([m(DX0, DZ1), m(DX1, DZ1), m(DX1, DZ1 - 0.2), m(DX0 + 0.22, DZ1 - 0.2), m(DX0 + 0.22, 0), m(DX0, 0)], "recess")
GAR.deco_line([m(DX0 + 0.22, 0.55), m(DX1, 0.55), m(DX1, 1.1), m(DX0 + 0.22, 1.1), m(DX0 + 0.22, 1.65), m(DX1, 1.65)], "seam_gd")
WX0, WX1, WZ0, WZ1 = 20.55, 21.3, 0.9, 2.15
WB = add(Box(WX0, GY1, WZ0, WX1, GY1 + 0.35, WZ1, "inv", view=0, name="wallbox"))
WB.deco_poly(vox.on_face(WB.b, "l", 20.75, 21.1, 1.6, 1.9, 0.01), vq(0, "led"))
WB.deco_poly(vox.on_face(WB.b, "l", 20.8, 21.05, 1.05, 1.3, 0.01), "dark")

# the car, nose into the garage (hidden when ev_present = 0)
CAR_H = {"$": "ev_present", "eq": 0}
CX0, CX1, CY0, CY1 = 16.3, 20.0, 8.4, 13.4
car = []
for wx in (CX0 - 0.15, CX1 - 0.75):
    for wy in (CY0 + 0.7, CY1 - 1.9):
        car.append(add(Box(wx, wy, 0, wx + 0.9, wy + 1.2, 1.0, "tyre", hidden=CAR_H, name="wheel")))
body = add(Box(CX0, CY0, 0.35, CX1, CY1, 1.45, "car", view=0, hidden=CAR_H, name="body"))
cab = add(Box(CX0 + 0.35, CY0 + 1.1, 1.45, CX1 - 0.35, CY1 - 1.5, 2.35, "cglass", hidden=CAR_H, name="cabin"))
roofc = add(Box(CX0 + 0.45, CY0 + 1.35, 2.35, CX1 - 0.45, CY1 - 1.75, 2.55, "car", view=0, hidden=CAR_H, name="carroof"))
body.deco_poly(vox.on_face(body.b, "l", CX0 + 0.3, CX0 + 1.0, 0.8, 1.15, 0.01), "tail")
body.deco_poly(vox.on_face(body.b, "l", CX1 - 1.0, CX1 - 0.3, 0.8, 1.15, 0.01), "tail")
body.deco_poly(vox.on_face(body.b, "l", CX0 + 1.3, CX1 - 1.3, 0.55, 0.75, 0.01), "dark")
mc = vox.face_map(cab.b, "r")
cab.deco_line([mc(CY0 + 2.6, 1.45), mc(CY0 + 2.6, 2.35)], "seam_s")
mb = vox.face_map(body.b, "r")
body.deco_line([mb(CY0 + 2.6, 0.45), mb(CY0 + 2.6, 1.4)], "seam_s")
PORT = (CX1, 9.6, 1.0)
body.deco_poly(vox.on_face(body.b, "r", 9.3, 9.9, 0.75, 1.25, 0.01), vq(0, "plug_t"))

# heat pump and hot-water tank, standing in front of the house on the left
HPX0, HPY0, HPX1, HPY1, HPZ1 = 3.0, 10.6, 5.3, 11.8, 1.9
HPB = add(Box(HPX0, HPY0, 0, HPX1, HPY1, HPZ1, "hp", view=1, name="hp"))
fm = vox.face_map(HPB.b, "l")
FC = (3.95, 0.95)
oct_ = [fm(FC[0] + 0.72 * math.cos(math.radians(a)), FC[1] + 0.72 * math.sin(math.radians(a))) for a in range(0, 360, 30)]
HPB.decos.append({"type": "polygon", "points": P(oct_), "class": vq(1, "fan")})
HPB.deco_line([fm(FC[0] - 0.55, FC[1]), fm(FC[0] + 0.55, FC[1])], "blade")
HPB.deco_line([fm(FC[0], FC[1] - 0.55), fm(FC[0], FC[1] + 0.55)], "blade")
HPB.seams("l", "a", [4.85, 5.05], "seam_s")
HPB.seams("r", "v", [0.4, 0.8, 1.2, 1.6], "seam_s")
TX0, TY0, TX1, TY1, TZ1 = 0.4, 12.6, 1.6, 13.8, 2.6
TANK = add(Box(TX0, TY0, 0, TX1, TY1, TZ1, "tank", view=1, name="tank"))
for v0 in (0.45, 1.85):
    TANK.deco_poly(vox.on_face(TANK.b, "l", TX0, TX1, v0, v0 + 0.32, 0.01), vq(1, "copper_l"))
    TANK.deco_poly(vox.on_face(TANK.b, "r", TY0, TY1, v0, v0 + 0.32, 0.01), vq(1, "copper_r"))
TANKCAP = add(Box(TX0 + 0.25, TY0 + 0.25, TZ1, TX1 - 0.25, TY1 - 0.25, TZ1 + 0.2, "copper", view=1, name="tankcap"))

# grid pole with its cross-arm, at the front-left corner
PX0, PY0 = 0.4, 11.6
POLE = add(Box(PX0, PY0, 0, PX0 + 0.6, PY0 + 0.6, 7.0, "dkwood", name="pole"))
ARM = add(Box(PX0 - 0.6, PY0 + 0.05, 6.2, PX0 + 1.2, PY0 + 0.55, 6.55, "dkwood", name="arm"))
for xi in (PX0 - 0.4, PX0 + 0.85):
    add(Box(xi, PY0 + 0.15, 6.55, xi + 0.25, PY0 + 0.45, 6.9, "tank", name="insul"))
POLE_TOP = (PX0 + 0.97, PY0 + 0.3, 6.9)

# trees
def tree(x, y, h=2.4, big=True):
    add(Box(x, y, 0, x + 0.8, y + 0.8, h, "wood", name="trunk"))
    lv = add(Box(x - 1.0, y - 1.0, h, x + 1.8, y + 1.8, h + 1.8, "leaf", name="leaves"))
    lv.deco_poly(vox.on_face(lv.b, "l", x - 0.6, x + 0.1, h + 0.5, h + 1.1, 0.01), "leaf2_l")
    lv.deco_poly(vox.on_face(lv.b, "l", x + 0.8, x + 1.4, h + 0.2, h + 0.7, 0.01), "leaf_r")
    lv.deco_poly(vox.on_face(lv.b, "r", y - 0.4, y + 0.3, h + 0.9, h + 1.5, 0.01), "leaf_l")
    lv.deco_poly(vox.on_face(lv.b, "t", x - 0.6, x + 0.4, y + 0.6, y + 1.5, 0.01), "leaf2_t")
    if big:
        add(Box(x - 0.3, y - 0.3, h + 1.8, x + 1.1, y + 1.1, h + 2.6, "leaf2", name="crown"))

# a bush at the front-right corner
bush = add(Box(0.3, 0.4, 0, 1.7, 1.8, 1.1, "leaf", name="leaves"))
bush.deco_poly(vox.on_face(bush.b, "l", 0.6, 1.1, 0.4, 0.8, 0.01), "leaf2_l")
add(Box(0.7, 0.8, 1.1, 1.4, 1.5, 1.6, "leaf2", name="crown"))
tree(22.6, 2.0, 3.0)
tree(0.9, 3.0, 2.6, big=False)

# ground: paths, shadows, the empty bay
def gpoly(pts3, cls, hidden=None):
    n = {"type": "polygon", "points": P(pts3), "class": cls}
    if hidden is not None: n["hidden"] = hidden
    ground.append(n)

gpoly([(4.45, 8, 0), (5.75, 8, 0), (5.75, GY, 0), (4.45, GY, 0)], "flag")
gpoly([(DX0, GY1, 0), (DX1, GY1, 0), (DX1, GY, 0), (DX0, GY, 0)], "gravel")
for b in [house, GAR, HPB, TANK, POLE, BATCAP] + ROOF:
    x0, y0, z0, x1, y1, z1 = b.b
    if b is BATCAP: x0, y0, x1, y1 = BX0, BY0, BX0 + BS, BY0 + BS
    gpoly(vox.shadow(x0, y0, x1, y1, z1), "shadow")
for b in boxes:
    if b.name in ("leaves", "trunk"):
        x0, y0, z0, x1, y1, z1 = b.b
        gpoly(vox.shadow(x0 + 0.3, y0 + 0.3, x1 - 0.3, y1 - 0.3, z1), "shadow")
gpoly(vox.shadow(CX0, CY0, CX1, CY1, 2.55), "shadow", CAR_H)
# contact shadows (ambient occlusion) along the lit front base of everything standing on the grass
for b in boxes:
    x0, y0, z0, x1, y1, z1 = b.b
    if z0 <= 0.12 and z0 >= 0 and b.name not in ("flower",) and (x1 - x0) > 0.5:
        gpoly([(x0 - 0.05, y1, 0), (x1, y1, 0), (x1 + 0.2, y1 + 0.28, 0), (x0 + 0.15, y1 + 0.28, 0)], "ao", b.hidden)
gpoly([(CX0, CY1, 0), (CX1, CY1, 0), (CX1 + 0.2, CY1 + 0.3, 0), (CX0 + 0.15, CY1 + 0.3, 0)], "ao", CAR_H)
bay_pts = [(CX0 - 0.2, CY0 - 0.2, 0), (CX1 + 0.2, CY0 - 0.2, 0), (CX1 + 0.2, CY1 + 0.2, 0), (CX0 - 0.2, CY1 + 0.2, 0),
           (CX0 - 0.2, CY0 - 0.2, 0)]
bay = {"type": "line", "points": P(bay_pts), "class": "bay", "hidden": {"$": "ev_present", "eq": 1}}
for (fx, fy, c) in [(1.9, 11.4, "flower"), (23.4, 13.6, "flower2"), (24.0, 14.2, "flower"), (23.6, 7.0, "flower2"),
                    (4.6, 13.6, "flower"), (8.6, 13.2, "flower2")]:
    add(Box(fx, fy, 0, fx + 0.35, fy + 0.35, 0.35, c, name="flower"))

# clouds far behind the island
clouds = []

# ------------------------------------------------------------------ flows: trains of cubes
TK = "floor(g.uptime / 150)"
CUBE_T, CUBE_L, CUBE_R = vox.cube_pts()
STEP_PX, GAP_PX = 2.6, 15.0

def proj(p): return S(*p)

def plen(a, b):
    (x0, y0), (x1, y1) = proj(a), proj(b)
    return math.hypot(x1 - x0, y1 - y0)

def lerp3(a, b, t): return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))

def trim3(path, cells, end=True):
    """Shorten a 3D path at its end (or start) by `cells` grid units."""
    p = list(path) if end else list(reversed(path))
    a, b = p[-2], p[-1]
    d = math.dist(a, b)
    p[-1] = lerp3(a, b, max(0.0, (d - cells) / d))
    return p if end else list(reversed(p))

def size_expr(key, base, axis):
    w, h = vox.cube_box_pct(base)
    v = w if axis == "w" else h
    return {"expr": f"({r2(v)} + {r2(v * 0.45)} * ({key} >= 2) + {r2(v * 0.45)} * ({key} >= 6)) * 1%"}

def pos_expr(pts, fr, g):
    """Piecewise-linear position along screen points `pts` (percent) at fraction g."""
    out = []
    for ax in (0, 1):
        e = f"{pts[0][ax]}"
        for i in range(len(pts) - 1):
            d = r2(pts[i + 1][ax] - pts[i][ax])
            if abs(d) < 0.01: continue
            w = fr[i + 1] - fr[i]
            e += f" + {d} * clamp(({g} - {round(fr[i], 3)}) / {round(w, 3)}, 0, 1)"
        out.append({"expr": e})
    return {"x": out[0], "y": out[1]}

def arrow3(tip, frm, n, cls_side, cls_top, hidden, L=1.05, hw=0.7, th=0.25):
    """A flat arrowhead lying in the plane with normal n (unit axis), raised by th."""
    d = [tip[i] - frm[i] for i in range(3)]
    k = math.sqrt(sum(c * c for c in d)); d = [c / k for c in d]
    w = [n[1] * d[2] - n[2] * d[1], n[2] * d[0] - n[0] * d[2], n[0] * d[1] - n[1] * d[0]]
    base = [tip[i] - d[i] * L for i in range(3)]
    tri = [tuple(tip), tuple(base[i] + w[i] * hw for i in range(3)), tuple(base[i] - w[i] * hw for i in range(3))]
    up = [tuple(p[i] + n[i] * th for i in range(3)) for p in tri]
    out = []
    for pts, c in ((tri, cls_side), (up, cls_top)):
        node = {"type": "polygon", "points": P(pts), "class": c}
        if hidden is not None: node["hidden"] = hidden
        out.append(node)
    return out

def flow_rails(path, key, kind):
    """The cable: three weights by power."""
    return [{"type": "line", "points": P(path), "class": f"rail_{kind}", "style": {"stroke-width": width},
             "hidden": {"expr": hidden}}
            for width, hidden in ((2, f"{key} >= 2"), (3, f"({key} < 2) + ({key} >= 6)"), (5, f"{key} < 6"))]

def cube_at(start, end, phase, forward_expression):
    """The `at` of one cube on a segment from `start` to `end` (screen points): a moving axis steps with `phase`."""
    at = {}
    for axis, name in ((0, "x"), (1, "y")):
        delta = r2(end[axis] - start[axis])
        if forward_expression is None:
            at[name] = {"expr": f"{start[axis]} + {delta} * {phase}"} if abs(delta) >= 0.01 else start[axis]
        else:
            at[name] = ({"expr": f"{start[axis]} + {delta} * (1 - {forward_expression}) + {delta} * (2 * {forward_expression} - 1) * {phase}"}
                        if abs(delta) >= 0.01 else start[axis])
    return at

def flow_cubes(path, key, kind, forward_expression, base):
    """One train of cubes per straight segment (an expression holds at most 200 characters)."""
    cubes = []
    for start, end in zip(path, path[1:]):
        length = plen(start, end)
        if length < 7: continue
        screen_start, screen_end = pc(proj(start)), pc(proj(end))
        period = max(4, round(length / STEP_PX))
        count = max(1, round(length / GAP_PX))
        for cube in range(count):
            offset = round(cube * period / count)
            at = cube_at(screen_start, screen_end, f"(({TK} + {offset}) % {period}) / {period}", forward_expression)
            for points, face in ((CUBE_T, "t"), (CUBE_L, "l"), (CUBE_R, "r")):
                cubes.append({"type": "polygon", "points": points, "class": f"fl_{kind}_{face}", "at": at,
                              "width": size_expr(key, base, "w"), "height": size_expr(key, base, "h")})
    return cubes

def flow(fid, path, key, kind, gate, normals, fwd=None, back=None, dirx=None, base=0.42):
    """A cable (three weights by power) with a train of cubes stepping along it every
    150 ms, and 3D arrowheads. `normals` = surface normal at the start and the end.
    `fwd`/`back` are the hidden conditions of the heads at the end / start; `dirx` is
    an expression that is 1 when the flow runs start -> end (else it runs backwards)."""
    p = path
    if fwd is not None: p = trim3(p, 0.8)
    if back is not None: p = trim3(p, 0.8, end=False)
    children = flow_rails(p, key, kind) + flow_cubes(p, key, kind, dirx, base)
    if fwd is not None:
        children += arrow3(path[-1], path[-2], normals[1], f"hd_{kind}", f"hdc_{kind}", fwd)
    if back is not None:
        children += arrow3(path[0], path[1], normals[0], f"hd_{kind}", f"hdc_{kind}", back)
    groups = [children[start:start + _art.SHAPES_MAX] for start in range(0, len(children), _art.SHAPES_MAX)]
    return [shapes(f"{fid}{index}" if index else fid, group, {"expr": gate}) for index, group in enumerate(groups)]

def shapes(sid, ch, hidden=None):
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
    if hidden is not None: n["hidden"] = hidden
    return n

NZ, NY, NX = (0, 0, 1), (0, 1, 0), (1, 0, 0)
FY = HY1 + 0.12        # just proud of the front wall
RX = HX1 + 0.12        # just proud of the right wall
# solar: from the eave down the right wall into the inverter
P_PV = [(RX + 0.1, 7.35, HZ1 - 0.1), (RX + 0.1, 7.35, IZ1 + 0.05)]
# home: from the inverter round the corner along the floor beam, down into the door
BEAM = 3.07
P_HOME = [(RX, IY1 - 0.35, IZ1 + 0.02), (RX, IY1 - 0.35, BEAM), (RX, FY, BEAM), (5.1, FY, BEAM), (5.1, FY, 2.55)]
P_HOME = [(RX, IY1 + 0.05, 2.3), (RX, FY, 2.3), (RX - 0.1, FY, BEAM), (5.1, FY, BEAM), (5.1, FY, 2.55)]
P_HOME = [(HX1 - 0.05, FY, BEAM), (5.1, FY, BEAM), (5.1, FY, 2.55)]
# battery: along the wall into the tower's front face
P_BAT = [(RX, IY0 - 0.05, 2.25), (RX, BY0 + BS + 0.05, 2.25)]
# car: a conduit from the inverter's face straight across to the wallbox, then the cord to the car
EVY = IY0 + 0.25
P_EV = [(HX1 + 0.6, EVY, 2.45), (WX0 + 0.37, EVY, 2.45), (WX0 + 0.37, EVY, WZ1 + 0.05)]
P_CORD = [(WX0 + 0.37, GY1 + 0.4, WZ0), (WX0 + 0.37, GY1 + 0.5, 0.05), (WX0 + 0.37, PORT[1], 0.05),
          (CX1 + 0.1, PORT[1], 0.05), (CX1 + 0.1, PORT[1], 0.75)]
# grid: along the wire from the pole to the house
def sag(a, b, s, n=8):
    return [lerp3(a, b, t / n)[:2] + (lerp3(a, b, t / n)[2] - s * math.sin(math.pi * t / n),) for t in range(n + 1)]
WIRE_END = (2.7, FY, 5.2)
P_GRID = sag(POLE_TOP, WIRE_END, 0.55, n=3)

# heat: pipes from the heat pump's top back to the wall, and across to the tank
P_Z1 = [(3.3, HPY0 + 0.45, HPZ1 + 0.02), (3.3, HPY0 + 0.45, 2.5), (3.3, FY + 0.05, 2.5)]
P_Z2 = [(4.2, HPY0 + 0.45, HPZ1 + 0.02), (4.2, FY + 0.05, HPZ1 + 0.02), (4.2, FY + 0.05, 3.75)]
P_DHW = [(3.35, HPY1 + 0.05, 0.4), (3.35, 14.35, 0.05), ((TX0 + TX1) / 2, 14.35, 0.05), ((TX0 + TX1) / 2, TY1 + 0.05, 0.4)]

G = lambda key: f"{key} < 0.05"
ev_gate = "ev_present * ev_plugged * ev_kw < 0.05"
E_FLOWS = (
    flow("f_pv", P_PV, "pv_kw", "e", G("pv_kw"), (NX, NX), fwd={"$": "view", "ne": 0})
    + flow("f_home", P_HOME, "home_kw", "e", G("home_kw"), (NY, NY), fwd={"$": "view", "ne": 0})
    + flow("f_bat", P_BAT, "bat_kw", "e", G("bat_kw"), (NX, NX), fwd={"$": "bat_dir", "ne": 1},
           back={"$": "bat_dir", "eq": 1}, dirx="(bat_dir > 0)")
    + flow("f_ev", P_EV, "ev_kw", "e", ev_gate, (NY, NY), fwd={"$": "view", "ne": 0})
    + flow("f_cord", P_CORD, "ev_kw", "e", ev_gate, (NY, NX), fwd={"$": "view", "ne": 0})
    + flow("f_grid", P_GRID, "grid_kw", "e", G("grid_kw"), (NY, NY), fwd={"$": "grid_dir", "ne": 1},
           back={"$": "grid_dir", "eq": 1}, dirx="(grid_dir > 0)")
)
H_FLOWS = (
    flow("f_z1", P_Z1, "hp_kw", "h", "hp_on * z1_on < 1", (NZ, NZ), fwd={"$": "view", "ne": 1})
    + flow("f_z2", P_Z2, "hp_kw", "h", "hp_on * z2_on < 1", (NZ, NY), fwd={"$": "view", "ne": 1})
    + flow("f_dhw", P_DHW, "hp_kw", "h", "hp_on * dhw_on < 1", (NY, NZ), fwd={"$": "view", "ne": 1})
)
# static cords that exist whatever the power: the plugged-in cable
CORD_STATIC = shapes("cord", [{"type": "line", "points": P(P_CORD), "class": "cable"}],
                     {"expr": "ev_present * ev_plugged < 1"})
WIRE_STATIC = shapes("wire", [{"type": "line", "points": P(P_GRID), "class": "wire"}])

C.update({
    "rail_e": {"stroke-color": "#3b3328"}, "rail_h": {"stroke-color": "#7a2e14"},
    "fl_e_t": {"fill-color": M["fl_e"][0]}, "fl_e_l": {"fill-color": M["fl_e"][1]}, "fl_e_r": {"fill-color": M["fl_e"][2]},
    "fl_h_t": {"fill-color": M["fl_h"][0]}, "fl_h_l": {"fill-color": M["fl_h"][1]}, "fl_h_r": {"fill-color": M["fl_h"][2]},
    "hd_e": {"fill-color": "#9a6a10"}, "hdc_e": {"fill-color": "#ffd23f"},
    "hd_h": {"fill-color": "#8a3010"}, "hdc_h": {"fill-color": "#ff7c3c"},
})

# ------------------------------------------------------------------ readings: extruded callout cards
INK, INK2, CARD = "#262a31", "#59606a", "#fbfaf5"
C.update({
    "card": {"background-color": CARD, "border-color": INK, "border-width": 1, "border-radius": 3, "padding": 3},
    "card_s": {"background-color": INK, "border-color": INK, "border-width": 1, "border-radius": 3, "padding": 3},
    "val": {"font": "label", "color": INK}, "unit": {"font": "caption", "color": INK2},
    "cap": {"font": "caption", "color": INK2},
    "val_s": {"font": "label", "color": INK}, "unit_s": {"font": "caption", "color": INK},
    "cap_s": {"font": "caption", "color": INK},
    "leader": {"stroke-color": INK, "stroke-width": 1},
    "pin": {"background-color": INK, "border-radius": 2},
    "pin3": {"background-color": INK, "border-radius": 3},
    # header
    "tab": {"background-color": "#9c9584", "border-radius": 5, "while": [{"state": "pressed", "background-color": "#6f6a5e"}]},
    "tab_on": {"background-color": "#4f8a30"},
    "tabf": {"background-color": "#f3efe6", "border-radius": 5, "border-color": "#9c9584", "border-width": 1},
    "tabf_on": {"background-color": "#93d465", "border-color": "#4f8a30"},
    "tabt": {"font": "body", "color": "#3b4048"}, "tabt_on": {"color": "#16240c"},
    "hero_ok": {"background-color": "#23863a", "border-radius": 5}, "hero_ok_s": {"background-color": "#145224", "border-radius": 5},
    "hero_bad": {"background-color": "#c8372d", "border-radius": 5}, "hero_bad_s": {"background-color": "#7a1d17", "border-radius": 5},
    "hero_h": {"background-color": "#3d4450", "border-radius": 5}, "hero_h_s": {"background-color": "#1e2228", "border-radius": 5},
    "hnum": {"font": "numeral", "color": "#ffffff"}, "htit": {"font": "title", "color": "#ffffff"},
    "hcap": {"font": "caption", "color": "#e8f5ea"}, "htit_s": {"font": "body", "color": "#ffffff"}, "hcap_h": {"font": "caption", "color": "#c9d0da"},
})

def pct_xy(x, y): return [r2(x / vox.W * 100), r2(y / vox.H * 100)]

def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}

def _rows(rows, sh):
    sfx = "_s" if sh else ""
    out = []
    for r in rows:
        kind = r[0]
        if kind == "v":            # ("v", id, binding, unit, hidden)
            _, vid, b, unit, *h = r
            n = {"type": "row", "gap": "0.5mm", "align": "end", "width": "fill", "justify": "center", "children": [
                {"type": "label", "id": vid + sfx, "class": "val" + sfx, "text": b, "text-align": "end"},
                {"type": "label", "class": "unit" + sfx, "text": unit}]}
            if h and h[0] is not None: n["hidden"] = h[0]
        else:                       # ("c", text, id, hidden)
            _, text, *rest = r
            n = {"type": "label", "class": "cap" + sfx, "text": text}
            if rest and rest[0]: n["id"] = rest[0] + sfx
            if len(rest) > 1 and rest[1] is not None: n["hidden"] = rest[1]
        out.append(n)
    return out

SH_E, SH_H = [], []

def _cap_w(t):
    if isinstance(t, dict): return max(_cap_w(t["then"]), _cap_w(t["else"]))
    return round(5.7 * len(t) + 2)

def _size(rows):
    """Card size in px from the measured fonts: label 16 px tall (30 px for 99.9), caption 15 px."""
    w, h = 0, 0
    for r in rows:
        if r[0] == "v":
            b = r[2]
            digits = len(f"{b['max']:.{1 if b['step'] < 1 else 0}f}")
            w = max(w, digits * 7.5 + 3 + _cap_w(r[3]) - 2); h += 16
        else:
            w = max(w, _cap_w(r[1])); h += 15
    return round(w + 18), round(h + 8)

def card(pid, cx, cy, rows, hidden=None, size=None, sh=None):
    """A reading on an extruded card. The card is one col; its dark extrusion (2.5 px down
    and right) is a px-sized box child of the view's shapes group, so it costs no widget."""
    n = {"type": "col", "id": pid, "at": pct_xy(cx, cy), "class": "card", "align": "center",
         "justify": "center", "gap": 0, "_keep_pad": True, "children": _rows(rows, False)}
    size = size or _size(rows)
    if size:
        n["width"], n["height"] = size
        sb = {"type": "box", "at": pct_xy(cx + 2.5, cy + 2.5), "width": size[0], "height": size[1], "class": "pin3"}
        if hidden is not None: sb["hidden"] = hidden
        (sh if sh is not None else SH_E).append(sb)
    if hidden is not None: n["hidden"] = hidden
    return [n]

def leaders(segs, hidden=None):
    """Leader lines (px pairs) with a pin on the device end: shapes children."""
    ch = []
    for (a, b) in segs:
        ch.append({"type": "line", "points": [pc(a), pc(b)], "class": "leader"})
        ch.append({"type": "box", "at": pc(b), "width": 4, "height": 4, "class": "pin"})
    if hidden is not None:
        for c in ch: c["hidden"] = hidden
    return ch

A = lambda x, y, z: tuple(round(c, 1) for c in S(x, y, z))

# anchors on the devices
AN = {
    "pv": A(2.9, 7.0, 7.0),
    "pole": A(PX0 + 0.3, PY0 + 0.6, 6.4),
    "door": A(5.1, HY1, 0.5),
    "inv": A(HX1 + 0.55, 7.6, IZ0 + 0.15),
    "bat": A(BX0 + BS / 2, BY0 + BS / 2, BAT_TOP),
    "car": A(CX1 - 1.2, CY1, 0.75),
    "hp": A(HPX0 + 0.3, HPY1, 1.0),
    "z2": A(HX0 + 1.2, HY1, 5.0),
    "z1": A(6.95, HY1, 1.2),
    "tank": A(TX0 + 0.3, TY1, 1.6),
}

ev_chg = "ev_present * ev_plugged * ev_kw < 0.05"
READ_E = (
    card("r_pv", 136, 76, [("v", "pv", num("pv_kw", 0, 99.9), "kW"), ("c", "Solar")])
    + card("r_grid", 88, 118, [("c", "Grid")])
    + card("r_home", 154, 236, [("v", "home", num("home_kw", 0, 99.9), "kW"), ("c", "Home")])
    + card("r_inv", 228, 214, [("v", "inv", num("inv_kw", 0, 99.9), "kW"), ("c", "Inverter")])
    + card("r_bat", 372, 92, [("v", "batp", num("bat_pct", 0, 100, 1), "%"), ("v", "batk", num("bat_kw", 0, 99.9), "kW"),
                              ("c", {"$": "bat_dir", "eq": 1, "then": "Battery charging", "else": "Battery discharging"}, "batst")])
    + card("r_ev", 340, 290, [
        ("v", "evkw", num("ev_kw", 0, 22), "kW", {"expr": ev_chg}),
        ("v", "evsoc", num("ev_soc", 0, 100, 1), "%"),
        ("c", "Car charging", "ev_chg", {"expr": ev_chg}),
        ("c", "Car plugged in", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        ("c", "Car not plugged in", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})],
        {"$": "ev_present", "eq": 0}, size=(120, 56))
    + card("r_nocar", *[round(c) for c in S((CX0 + CX1) / 2, (CY0 + CY1) / 2, 0)], [("c", "No car")], {"$": "ev_present", "eq": 1})
)
LEAD_E = (leaders([((160, 84), AN["pv"]), ((104, 118), AN["pole"]), ((166, 222), AN["door"]),
                    ((246, 202), AN["inv"]), ((350, 112), AN["bat"])])
          + leaders([((306, 262), AN["car"])], {"$": "ev_present", "eq": 0}))

READ_H = (
    card("r_hp", 70, 236, [("v", "hp", num("hp_kw", 0, 99.9), "kW"),
                           ("c", {"$": "hp_on", "eq": 1, "then": "Heat pump on", "else": "Heat pump off"}, "hpst")], sh=SH_H)
    + card("r_z2", 120, 76, [("c", "Zone 2 upstairs"), ("v", "z2sp", num("z2_sp", 5, 35), "°C set"),
                             ("c", {"$": "z2_on", "eq": 1, "then": "heating", "else": "idle"}, "z2st")], sh=SH_H)
    + card("r_z1", 196, 266, [("c", "Zone 1 ground floor"), ("v", "z1sp", num("z1_sp", 5, 35), "°C set"),
                             ("c", {"$": "z1_on", "eq": 1, "then": "heating", "else": "idle"}, "z1st")], sh=SH_H)
    + card("r_dhw", 62, 150, [("v", "dhw", num("dhw_t", 0, 99, 1), "°C"),
                               ("c", {"$": "dhw_on", "eq": 1, "then": "Hot water heating", "else": "Hot water"}, "dhwst")], sh=SH_H)
)
LEAD_H = leaders([((100, 228), AN["hp"]), ((150, 92), AN["z2"]), ((214, 240), AN["z1"]), ((96, 152), AN["tank"])])

# ------------------------------------------------------------------ header: extruded tabs and hero blocks
def tab(tid, cx, w, text, v):
    sel = "(view < 0.5)" if v == 0 else "(view > 0.5)"
    return {"type": "box", "id": tid, "at": pct_xy(cx, 25), "width": w, "height": "7mm", "padding": 0,
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [{"type": "box", "at": {"x": 50, "y": {"expr": f"44 + 6 * {sel}"}}, "width": "100%",
                          "height": "86%", "padding": 0, "class": ["tabf", {"$": "view", "eq": v, "then": "tabf_on"}],
                          "children": [{"type": "label", "at": [50, 50], "text": text,
                                        "class": ["tabt", {"$": "view", "eq": v, "then": "tabt_on"}]}]}]}

def block(bid, cx, w, face, side, children, sh, face_pick=None, side_pick=None, **kw):
    """A header block; its darker extrusion 4 px below is a box child of the view's shapes group."""
    sh.append({"type": "box", "at": pct_xy(cx, 29), "width": w, "height": 50, "class": side_pick or side})
    fc = {"type": "row", "id": bid, "at": pct_xy(cx, 25), "width": w, "height": 50, "padding": 0, "gap": 0,
          "align": "center", "class": face_pick or face, "children": children, "_keep_pad": True}
    fc.update(kw)
    return [fc]

HERO_E = block("hero_e", 346, 260, "hero_ok", "hero_ok_s", [
    {"type": "col", "gap": 0, "width": 116, "padding": 4, "_keep_pad": True, "children": [
        {"type": "label", "id": "hero_word", "class": "htit", "text": {"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}},
        {"type": "label", "id": "hero_sub", "class": "hcap", "text": {"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}}]},
    {"type": "row", "gap": "0.8mm", "align": "end", "children": [
        {"type": "label", "id": "grid", "class": "hnum", "text": num("grid_kw", 0, 99.9), "text-align": "end"},
        {"type": "label", "class": "htit", "text": "kW"}], "width": 140}],
    SH_E, face_pick={"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
    side_pick={"$": "grid_dir", "eq": 1, "then": "hero_bad_s", "else": "hero_ok_s"}, justify="space-between")

def zone_hero(zid, n, key):
    return {"type": "row", "gap": 3, "align": "center", "children": [
        {"type": "label", "id": zid, "class": "hnum", "text": num(key, 0, 99.9), "text-align": "end"},
        {"type": "col", "gap": 0, "children": [
            {"type": "label", "class": "htit_s", "text": "°C"}, {"type": "label", "class": "hcap_h", "text": f"Zone {n}"}]}]}

HERO_H = block("hero_h", 330, 292, "hero_h", "hero_h_s", [zone_hero("z1t", "1", "z1_t"), zone_hero("z2t", "2", "z2_t")],
               SH_H, justify="center", gap=12)

HEADER = [tab("tab_e", 40, 72, "Energy", 0), tab("tab_h", 128, 96, "Heat pump", 1)]
def _chunks(prefix, ch):
    return [shapes(f"{prefix}{i // _art.SHAPES_MAX}", ch[i:i + _art.SHAPES_MAX]) for i in range(0, len(ch), _art.SHAPES_MAX)]
READ_E = _chunks("sh_e", LEAD_E + SH_E) + READ_E + HERO_E
READ_H = _chunks("sh_h", LEAD_H + SH_H) + READ_H + HERO_H

# ------------------------------------------------------------------ assemble
order = vox.depth_sort(boxes)

def chunked(prefix, nodes, size=_art.SHAPES_MAX):
    return [shapes(f"{prefix}{i // size}", nodes[i:i + size]) for i in range(0, len(nodes), size)]

slab_nodes, scene_nodes = [], []
for b in order:
    (slab_nodes if b.name in ("grass", "dirt", "stone", "hang") else scene_nodes).extend(b.nodes())
cloud_nodes = []
for b in clouds: cloud_nodes.extend(b.nodes())
SUNC = (40, 92)
sun = [{"type": "polygon", "points": [pc(p) for p in [(SUNC[0] - 12, SUNC[1] - 12), (SUNC[0] + 12, SUNC[1] - 12), (SUNC[0] + 12, SUNC[1] + 12), (SUNC[0] - 12, SUNC[1] + 12)]], "class": "sun_t"},
       {"type": "polygon", "points": [pc(p) for p in [(SUNC[0] - 7, SUNC[1] - 7), (SUNC[0] + 7, SUNC[1] - 7), (SUNC[0] + 7, SUNC[1] + 7), (SUNC[0] - 7, SUNC[1] + 7)]], "class": "light"}]

VIEW_E, VIEW_H = {"$": "view", "ne": 0}, {"$": "view", "ne": 1}
def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
            "hidden": hidden, "children": children}

scene_children = (
    chunked("sky", sun + cloud_nodes)
    + chunked("slab", slab_nodes)
    + chunked("gnd", ground + [bay])
    + chunked("vx", scene_nodes)
    + [WIRE_STATIC, CORD_STATIC]
    + [group("energy", E_FLOWS + READ_E, VIEW_E), group("heat", H_FLOWS + READ_H, VIEW_H)]
    + HEADER
)

doc = {"lumilang": 1, "id": "voxel_house", "classes": C,
       "root": {"type": "box", "id": "root", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": "#8ccaf0", "gradient-to": "#e4f3fb", "gradient-direction": "to-bottom"},
                "children": [{"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                              "at": [50, 50], "when": {"wide": {"width": "90%"}},
                              "children": scene_children}]}}

def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o and not o.get("_keep_pad"):
            o["padding"] = 0
        o.pop("_keep_pad", None)
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)


__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))

