#!/usr/bin/env python3
"""Generate hokusai_house.lumi.json, the energy house as hokusai paints it.

A woodblock print: the Great Wave, Fuji and banded clouds in Prussian blue on cream paper, readings in cartouches.

The painter's own builder; the readings and the example's name come from _art.py.
"""
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


# ---------------- palette (Hokusai: Prussian blue, indigo, cream paper) -------------
PAPER = "#f1e4c6"; PAPER2 = "#e8d6ae"; PAPER_HI = "#f8efd9"
PRUSSIAN = "#1f3f6e"; INDIGO = "#22304f"; MIDBLUE = "#4f77a3"; PALEBLUE = "#a9bfd3"
FOAM = "#fbf7ec"; VERMILION = "#b8352a"; PINE = "#3e6b48"; PINE2 = "#2c4f37"
WOOD = "#8a5a3a"; WOOD2 = "#6b4128"; ROOF = "#3a4660"; ROOF2 = "#2b344a"
OCHRE = "#c99a4b"; SAND = "#d9c08e"; SAND2 = "#cbb07a"; STONE = "#9a9584"
QUIET = "#cdbf9c"; QUIET2 = "#bfae88"   # silhouettes of the other view's devices
FUJI = "#5b7aa0"; FUJI2 = "#3f5f88"; CLOUD = "#f6ead0"; CLOUD_EDGE = "#e3cfa6"
HEATC = "#c0422e"; GREEN = "#2f6e43"; RED = "#b02a22"; COPPER = "#b5683c"

def r2(v): return round(v, 2)
def P(pts): return [[r2(x), r2(y)] for x, y in pts]

def sbox(x, y, w, h, color, radius=None, opacity=None, border=None, hidden=None, cls=None):
    style = {"background-color": color}
    if radius is not None: style["border-radius"] = radius
    if opacity is not None: style["opacity"] = opacity
    if border: style["border-color"], style["border-width"] = border
    n = {"type": "box", "at": [r2(x), r2(y)], "width": f"{max(1,round(w))}%" if isinstance(w, (int, float)) else w,
         "height": f"{max(1,round(h))}%" if isinstance(h, (int, float)) else h, "style": style}
    if hidden is not None: n["hidden"] = hidden
    return n

def spoly(pts, fill, stroke=None):
    style = {"fill-color": fill}
    if stroke: style["stroke-color"], style["stroke-width"] = stroke
    return {"type": "polygon", "points": P(pts), "style": style}

def sline(pts, color, w):
    return {"type": "line", "points": P(pts), "style": {"stroke-color": color, "stroke-width": w}}

def shapes(id_, children, hidden=None):
    assert len(children) <= _art.SHAPES_MAX, (id_, len(children))
    n = {"type": "shapes", "id": id_, "width": "100%", "height": "100%", "at": [50, 50], "children": children}
    if hidden is not None: n["hidden"] = hidden
    return n

def group(id_, children, hidden=None):
    n = {"type": "box", "id": id_, "width": "100%", "height": "100%", "at": [50, 50], "padding": 0, "children": children}
    if hidden is not None: n["hidden"] = hidden
    return n

# ---------------- flows ----------------
AL, AW = 2.6, 3.4     # arrow length / half-width (horizontal arrow: x len, y half)
VL, VW = 4.6, 1.8     # vertical arrow: y len, x half

def arrow(x, y, d):
    if d == "r": pts = [(x, y), (x - AL, y - AW), (x - AL, y + AW)]
    elif d == "l": pts = [(x, y), (x + AL, y - AW), (x + AL, y + AW)]
    elif d == "d": pts = [(x, y), (x - VW, y - VL), (x + VW, y - VL)]
    else: pts = [(x, y), (x - VW, y + VL), (x + VW, y + VL)]
    return pts

def flow(id_, pts, key, kind, hidden, ends):
    """ends: list of (x,y,dir,hidden-or-None). Line thickness steps with `key`."""
    out = [{"type": "line", "id": id_ + "_c", "width": "100%", "height": "100%", "at": [50, 50], "points": P(pts),
            "class": ["fcase", {"$": key, "ge": 2, "then": "cmed"}, {"$": key, "gt": 6, "then": "cthick"}],
            "hidden": hidden},
           {"type": "line", "id": id_, "width": "100%", "height": "100%", "at": [50, 50], "points": P(pts),
            "class": [kind, {"$": key, "ge": 2, "then": "fmed"}, {"$": key, "gt": 6, "then": "fthick"}],
            "hidden": hidden}]
    for i, (x, y, d, h) in enumerate(ends):
        hh = hidden if h is None else {"expr": f"({hidden['expr']}) + ({h}) > 0.5"} if "expr" in hidden else h
        out.append({"type": "polygon", "id": f"{id_}_a{i}", "width": "100%", "height": "100%", "at": [50, 50],
                    "points": P(arrow(x, y, d)), "class": kind + "_head", "hidden": hh})
    return out

# ---------------- readings (cartouches) ----------------
def cart(id_, x, y, parts, hidden=None, tall=False):
    """parts: list of label dicts (text + class). A print cartouche: paper fill, indigo rule."""
    kids = []
    for j, (txt, c) in enumerate(parts):
        lab = {"type": "label", "text": txt, "class": c}
        if isinstance(txt, dict) and "$" in txt and "then" not in txt: lab["id"] = f"{id_}_v{j}"
        if isinstance(txt, dict) and "then" in txt: lab["id"] = f"{id_}_t{j}"
        kids.append(lab)
    n = {"type": "row", "id": id_, "class": "cart", "at": [r2(x), r2(y)], "gap": 3, "align": "center", "children": kids}
    if hidden is not None: n["hidden"] = hidden
    return n

def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

# =====================================================================================
# SCENERY (always shown)
# =====================================================================================
sky = {"type": "box", "id": "sky", "width": "100%", "height": "46%", "at": [50, 23], "padding": 0,
       "style": {"background-color": "#8fa9c4", "gradient-to": PAPER, "gradient-direction": "to-bottom"}}

# clouds as flat banded shapes + Mount Fuji
far = shapes("far", [
    sbox(56, 13, 26, 3, CLOUD, "3mm"), sbox(62, 16.5, 34, 3, CLOUD_EDGE, "3mm"), sbox(50, 20, 18, 2.5, CLOUD, "3mm"),
    sbox(40, 7, 16, 2.5, CLOUD, "3mm"), sbox(45, 10, 20, 2.5, CLOUD_EDGE, "3mm"),
    # Fuji body, darker flank, jagged snow cap
    spoly([(52, 58), (66, 30), (73, 17), (76, 12), (80, 12), (83, 17), (90, 30), (100, 46), (100, 58)], FUJI),
    spoly([(78, 12), (80, 12), (83, 17), (90, 30), (100, 46), (100, 58), (84, 58), (82, 34)], FUJI2),
    spoly([(73, 17), (76, 12), (80, 12), (83, 17), (85, 21), (83, 24), (81.5, 20.5), (80, 25), (78, 20), (76.5, 25), (75, 20.5), (72.5, 24), (71, 21)], FOAM),
    # mist band across Fuji's foot
    sbox(78, 47, 44, 3, CLOUD, "3mm", opacity=90), sbox(70, 51, 30, 2.5, CLOUD_EDGE, "3mm"),
])

# the Great Wave: claw crest, inner band, foam lines, spray; sea; torii stays as a device
wave = shapes("wave", [
    spoly([(0, 100), (0, 30), (4, 19), (10, 12), (17, 8.5), (23, 9.5), (27.5, 13.5), (28.5, 19), (25.5, 16.5), (21.5, 16), (17, 19.5), (14, 27), (12, 40), (12.5, 55), (16, 66), (17, 100)], PRUSSIAN),
    spoly([(12, 40), (14, 27), (17, 20.5), (21, 17.5), (18.5, 23), (16.5, 31), (15.5, 44), (16.5, 58), (14, 52)], MIDBLUE),
    spoly([(6, 15), (11, 10.5), (17, 7.5), (23, 8), (27.5, 11.5), (29.5, 17), (29, 21.5), (27, 17.5), (25.8, 19.8), (24.5, 15), (22.3, 17.8), (20.8, 13.3), (18.5, 16.5), (16.3, 12.3), (13, 15.5), (10, 14.5)], FOAM),
    sline([(2, 40), (5, 30), (10, 22), (15, 17)], PALEBLUE, 2),
    sline([(4, 52), (7, 40), (11, 30), (14, 25)], PALEBLUE, 2),
    sline([(2, 70), (5, 60), (9, 50)], PALEBLUE, 2),
    sline([(6, 82), (9, 72), (12, 64)], PALEBLUE, 2),
    sbox(30.5, 9, "1.4mm", "1.4mm", FOAM, "1mm"), sbox(32.5, 14, "1mm", "1mm", FOAM, "1mm"),
    sbox(29, 5, "1mm", "1mm", FOAM, "1mm"), sbox(25, 4.5, "1.2mm", "1.2mm", FOAM, "1mm"),
    # sea at the foot with small claw crests
    spoly([(0, 62), (17, 64), (20, 100), (0, 100)], PRUSSIAN),
    sline([(1, 75), (6, 73), (11, 75), (16, 73)], FOAM, 2),
    sline([(1, 85), (6, 83), (11, 85), (17, 83)], PALEBLUE, 2),
    spoly([(13, 66), (16, 63.5), (18.5, 65), (17, 66.5), (16, 65.5), (15, 67)], FOAM),
])

# ground, pine, garage (kura storehouse)
land = shapes("land", [
    spoly([(16, 86), (100, 86), (100, 100), (19, 100)], SAND),
    sline([(22, 96), (40, 96)], SAND2, 2), sline([(70, 97), (90, 97)], SAND2, 2),
    # pine: leaning trunk and flat layered canopy (top right)
    spoly([(97, 58), (99, 58), (98, 40), (95, 28), (93, 22), (92, 23), (94, 30), (96.5, 42)], WOOD2),
    sbox(92, 22, 13, 5, PINE2, "2mm"), sbox(95, 18, 9, 4, PINE, "2mm"), sbox(88.5, 27, 9, 4, PINE, "2mm"),
    sbox(98, 33, 7, 4, PINE2, "2mm"),
    # garage: roof, plaster walls, dark open front
    spoly([(71, 62), (73.5, 56), (98.5, 56), (100, 60)], ROOF),
    sline([(72, 59), (100, 59)], ROOF2, 1),
    sbox(86, 75, 26, 26, PAPER_HI, border=(INDIGO, 1)),
    sbox(86.5, 76, 22, 22, "#d8c7a0"),
    sbox(73.5, 75, 1, 26, WOOD), sbox(98.5, 75, 1, 26, WOOD),
])

# house: two storeys, irimoya roofs, shoji, engawa
house = shapes("house", [
    # upper roof
    spoly([(30.5, 35), (33, 31), (36.5, 23), (39, 20), (51, 20), (53.5, 23), (57, 31), (59.5, 35), (57, 33.5), (33, 33.5)], ROOF),
    sline([(39, 20), (51, 20)], ROOF2, 3),
    sline([(35.5, 27), (54.5, 27)], ROOF2, 1), sline([(34, 30.5), (56, 30.5)], ROOF2, 1),
    # upper floor walls with posts and shoji grid
    sbox(45, 41, 20, 13, PAPER_HI, border=(INDIGO, 1)),
    sbox(35.5, 41, 1, 13, WOOD), sbox(45, 41, 1, 13, WOOD), sbox(54.5, 41, 1, 13, WOOD),
    sline([(36, 38), (54, 38)], PAPER2, 1), sline([(36, 44), (54, 44)], PAPER2, 1),
    # lower roof skirt
    spoly([(25.5, 58), (28, 53), (31, 47.5), (59, 47.5), (62, 53), (64.5, 58), (62, 56.5), (28, 56.5)], ROOF),
    sline([(29, 51), (61, 51)], ROOF2, 1), sline([(27.5, 54), (62.5, 54)], ROOF2, 1),
    # ground floor walls, posts, shoji grid
    sbox(44.5, 68.5, 31, 23, PAPER_HI, border=(INDIGO, 1)),
    sbox(29.5, 68.5, 1, 23, WOOD), sbox(39.5, 68.5, 1, 23, WOOD), sbox(49.5, 68.5, 1, 23, WOOD), sbox(59.5, 68.5, 1, 23, WOOD),
    sline([(30, 63), (59, 63)], PAPER2, 1), sline([(30, 69), (59, 69)], PAPER2, 1), sline([(30, 75), (59, 75)], PAPER2, 1),
    sline([(34.5, 58), (34.5, 79)], PAPER2, 1), sline([(44.5, 58), (44.5, 79)], PAPER2, 1), sline([(54.5, 58), (54.5, 79)], PAPER2, 1),
    # engawa deck, foundation stones
    sbox(44.5, 82, 37, 3, WOOD), sline([(26.5, 81), (62.5, 81)], WOOD2, 1),
    sbox(44.5, 85.5, 33, 3, STONE),
    sbox(44.5, 88, 8, 2, STONE, "1mm"),
])

# quiet silhouettes of every device (the selected view paints its own over these)
quiet = shapes("quiet", [
    # solar panel on lower roof (left wing)
    spoly([(28.5, 55.5), (30.5, 49), (38.5, 49), (37.5, 55.5)], QUIET2),
    # inverter
    sbox(23, 70, 5, 12, QUIET, "1mm"),
    # battery as stone lantern (toro): cap, body, post, base
    spoly([(11, 68), (14.5, 64), (18, 68)], QUIET2), sbox(14.5, 71.5, 4, 7, QUIET), sbox(14.5, 79, 2, 8, QUIET2), sbox(14.5, 84, 5, 2, QUIET2),
    # torii (grid)
    sbox(3.5, 83, 1, 28, QUIET2), sbox(8, 83, 1, 28, QUIET2),
    spoly([(0.5, 66.5), (11, 66.5), (10.2, 69.5), (1.3, 69.5)], QUIET2), sbox(5.75, 72.5, 9, 1.5, QUIET2),
    # wallbox
    sbox(76.5, 73, 2.5, 9, QUIET2, "1mm"),
    # heat pump outdoor unit
    sbox(66.5, 80, 7, 12, QUIET, "1mm"), sbox(66.5, 80, "4mm", "4mm", QUIET2, "3mm"),
    # hot water tank inside the ground floor
    sbox(55, 72, 4, 15, QUIET, "1.5mm"),
])

car_quiet = shapes("carq", [
    spoly([(80, 87), (80, 81), (83, 80), (85.5, 76.5), (92, 76.5), (94.5, 80), (97.5, 81), (97.5, 87)], QUIET2),
    sbox(83.5, 87, "3mm", "3mm", QUIET, "2mm"), sbox(94, 87, "3mm", "3mm", QUIET, "2mm"),
], hidden={"$": "ev_present", "eq": 0})

parking = {"type": "box", "id": "parking", "at": [88.75, 82], "width": "19%", "height": "12%",
           "style": {"border-color": INDIGO, "border-width": 1, "border-radius": "1mm", "background-opacity": 0},
           "hidden": {"$": "ev_present", "eq": 1}}

# =====================================================================================
# ENERGY VIEW
# =====================================================================================
EV_CHG = "ev_present * ev_plugged * ev_kw < 0.05"
e_dev = shapes("e_dev", [
    # solar panel: Prussian blue with grid, cream rim
    spoly([(28.5, 55.5), (30.5, 49), (38.5, 49), (37.5, 55.5)], PRUSSIAN, (FOAM, 1)),
    sline([(29.5, 52.2), (38, 52.2)], PALEBLUE, 1), sline([(32.5, 49), (31.5, 55.5)], PALEBLUE, 1), sline([(35.5, 49), (34.8, 55.5)], PALEBLUE, 1),
    # inverter: lacquer box with seal mark
    sbox(23, 70, 5, 12, INDIGO, "1mm"), sbox(23, 67.5, 2.5, 3, VERMILION, "0.5mm"), sline([(21.5, 72.5), (24.5, 72.5)], PALEBLUE, 1),
    sline([(21.5, 74.5), (24.5, 74.5)], PALEBLUE, 1),
    # stone lantern battery, lit window
    spoly([(11, 68), (14.5, 64), (18, 68)], ROOF), sbox(14.5, 71.5, 4, 7, STONE), sbox(14.5, 71.5, 2, 4, "#f2b04a"),
    sbox(14.5, 79, 2, 8, STONE), sbox(14.5, 84, 5, 2, ROOF2),
    # torii (grid connection) in the sea
    sbox(3.5, 83, 1, 28, VERMILION), sbox(8, 83, 1, 28, VERMILION),
    spoly([(0.5, 66.5), (11, 66.5), (10.2, 69.5), (1.3, 69.5)], INDIGO), sbox(5.75, 70.5, 10, 1.5, VERMILION), sbox(5.75, 73.5, 9, 1.5, VERMILION),
    # wallbox
    sbox(76.5, 73, 2.5, 9, VERMILION, "1mm"), sbox(76.5, 71.5, "1.2mm", "1.2mm", FOAM, "1mm"),
])
car = shapes("car", [
    spoly([(80, 87), (80, 81), (83, 80), (85.5, 76.5), (92, 76.5), (94.5, 80), (97.5, 81), (97.5, 87)], PRUSSIAN, (INDIGO, 1)),
    spoly([(86, 77.5), (91.5, 77.5), (93.5, 80), (84, 80)], PALEBLUE),
    sline([(81, 83.5), (97, 83.5)], MIDBLUE, 1),
    sbox(83.5, 87, "3mm", "3mm", INDIGO, "2mm"), sbox(94, 87, "3mm", "3mm", INDIGO, "2mm"),
    sbox(83.5, 87, "1.2mm", "1.2mm", STONE, "1mm"), sbox(94, 87, "1.2mm", "1.2mm", STONE, "1mm"),
], hidden={"$": "ev_present", "eq": 0})
cable = {"type": "line", "id": "cable", "width": "100%", "height": "100%", "at": [50, 50],
         "points": P([(76.5, 77.5), (77.5, 84), (79.5, 85), (80.5, 82.5)]), "class": "cable",
         "hidden": {"expr": "ev_present * ev_plugged < 0.5"}}

e_flows = []
e_flows += flow("f_pv", [(28.5, 52), (23, 52), (23, 63.5)], "pv_kw", "fe", {"expr": "pv_kw < 0.05"}, [(23, 63.8, "d", None)])
e_flows += flow("f_home", [(25.5, 70), (31.5, 70)], "home_kw", "fe", {"expr": "home_kw < 0.05"}, [(32, 70, "r", None)])
e_flows += flow("f_bat", [(17, 71), (20.5, 71)], "bat_kw", "fe", {"expr": "bat_kw < 0.05"},
                [(16.6, 71, "l", "bat_dir < 0"), (20.6, 71, "r", "bat_dir > 0")])
e_flows += flow("f_grid", [(33, 88), (33, 95.5), (8.5, 95.5)], "grid_kw", "fe", {"expr": "grid_kw < 0.05"},
                [(8.1, 95.5, "l", "grid_dir > 0"), (33, 88.2, "u", "grid_dir < 0")])
e_flows += flow("f_ev", [(59, 87), (59, 95.5), (76.5, 95.5), (76.5, 78.5)], "ev_kw", "fe", {"expr": EV_CHG}, [(76.5, 78.4, "u", None)])

CC = ["cart_v", "cart_u"]
e_read = [
    cart("r_pv", 22, 40, [(num("pv_kw", 0, 99), "cart_v"), ("kW", "cart_u")]),
    cart("r_inv", 22.5, 85.5, [(num("inv_kw", 0, 99), "cart_v"), ("kW", "cart_u")]),
    {"type": "col", "id": "r_bat", "class": "cart", "at": [14.5, 55.5], "gap": 0, "align": "center", "children": [
        {"type": "row", "gap": 2, "children": [{"type": "label", "id": "r_bat_p", "class": "cart_v", "text": num("bat_pct", 0, 100, 1)}, {"type": "label", "class": "cart_u", "text": "%"}]},
        {"type": "row", "gap": 2, "children": [{"type": "label", "id": "r_bat_k", "class": "cart_v", "text": num("bat_kw", 0, 99)}, {"type": "label", "class": "cart_u", "text": "kW"}]}]},
    cart("r_home", 44.5, 66, [(num("home_kw", 0, 99), "cart_v"), ("kW home", "cart_u")]),
    {"type": "col", "id": "r_ev", "class": "cart", "at": [83, 45], "gap": 0, "align": "center",
     "hidden": {"$": "ev_present", "eq": 0}, "children": [
        {"type": "row", "id": "r_ev_kw", "gap": 2, "hidden": {"expr": EV_CHG}, "children": [
            {"type": "label", "id": "r_ev_k", "class": "cart_v", "text": num("ev_kw", 0, 99)}, {"type": "label", "class": "cart_u", "text": "kW"}]},
        {"type": "row", "gap": 2, "children": [
            {"type": "label", "id": "r_ev_s", "class": "cart_v", "text": num("ev_soc", 0, 100, 1)}, {"type": "label", "class": "cart_u", "text": "%"}]},
        {"type": "label", "id": "r_ev_c", "class": "cart_u", "text": "Charging", "hidden": {"expr": EV_CHG}},
        {"type": "label", "id": "r_ev_p", "class": "cart_u", "text": "Plugged in", "hidden": {"expr": "ev_plugged * (ev_kw < 0.05) < 0.5"}},
        {"type": "label", "id": "r_ev_u", "class": "cart_u", "text": "Not plugged", "hidden": {"$": "ev_plugged", "eq": 1}},
    ]},
    {"type": "label", "id": "r_nocar", "class": "cart_u", "at": [88.75, 82], "text": "No car", "hidden": {"$": "ev_present", "eq": 1}},
]
energy = group("v_energy", [e_dev, car, cable] + e_flows + e_read, hidden={"$": "view", "ne": 0})

# =====================================================================================
# HEAT VIEW
# =====================================================================================
h_dev = shapes("h_dev", [
    # warm wash on the heated floors
    sbox(44.5, 68.5, 30, 22, "#f2b98a", opacity=45, hidden={"$": "z1_on", "eq": 0}),
    sbox(45, 41, 19, 12, "#f2b98a", opacity=45, hidden={"$": "z2_on", "eq": 0}),
    # heat pump: lacquer cabinet, fan as a whirlpool
    sbox(66.5, 80, 7, 12, INDIGO, "1mm"), sbox(66.5, 80, "4mm", "4mm", MIDBLUE, "3mm"), sbox(66.5, 80, "1.6mm", "1.6mm", FOAM, "1mm"),
    sbox(66.5, 74.8, 6, 1, VERMILION),
    # hot-water tank: copper barrel with bands
    sbox(55, 72, 4, 15, COPPER, "1.5mm"), sbox(55, 67.5, 4, 1, WOOD2), sbox(55, 76.5, 4, 1, WOOD2),
])
h_flows = []
h_flows += flow("f_z1", [(64.5, 74), (64.5, 61.5), (52.5, 61.5)], "hp_kw", "fh", {"expr": "z1_on * hp_on < 0.5"}, [(52, 61.5, "l", None)])
h_flows += flow("f_z2", [(68.5, 74), (68.5, 40), (56, 40)], "hp_kw", "fh", {"expr": "z2_on * hp_on < 0.5"}, [(55.5, 40, "l", None)])
h_flows += flow("f_dhw", [(63, 77), (58, 77)], "hp_kw", "fh", {"expr": "dhw_on * hp_on < 0.5"}, [(57.4, 77, "l", None)])
h_read = [
    cart("r_hp", 66.5, 94, [(num("hp_kw", 0, 99), "cart_v"), ("kW", "cart_u")]),
    cart("r_z1", 41, 72, [(num("z1_sp", 5, 40), "cart_v"), ("set", "cart_u")]),
    cart("r_z2", 44.5, 41, [(num("z2_sp", 5, 40), "cart_v"), ("set", "cart_u")]),
    cart("r_dhw", 50, 94, [(num("dhw_t", 0, 99, 1), "cart_v"), ("°C water", "cart_u")]),
]
heat = group("v_heat", [h_dev] + h_flows + h_read, hidden={"$": "view", "ne": 1})

scene = {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0, "class": "print",
         "children": [sky, far, wave, land, house, quiet, car_quiet, parking, energy, heat]}

# =====================================================================================
# HEADER: tabs (cartouches) + hero (seal stamp)
# =====================================================================================
tabs = {"type": "row", "gap": "2mm", "align": "center", "children": [
    {"type": "row", "id": "tab_e", "width": "hug", "min-width": "12mm", "padding": "2mm", "height": "8mm", "align": "center", "justify": "center",
     "class": ["tab", {"$": "view", "eq": 0, "then": "tab_on"}], "on": {"tap": {"set": {"view": 0}}},
     "children": [{"type": "label", "text": "Energy", "class": ["tab_t", {"$": "view", "eq": 0, "then": "tab_ton"}]}]},
    {"type": "row", "id": "tab_h", "width": "hug", "min-width": "12mm", "padding": "2mm", "height": "8mm", "align": "center", "justify": "center",
     "class": ["tab", {"$": "view", "eq": 1, "then": "tab_on"}], "on": {"tap": {"set": {"view": 1}}},
     "children": [{"type": "label", "text": "Heat pump", "class": ["tab_t", {"$": "view", "eq": 1, "then": "tab_ton"}]}]},
]}
hero_e = {"type": "row", "id": "hero_e", "class": "seal", "gap": 4, "align": "end", "hidden": {"$": "view", "ne": 0}, "children": [
    {"type": "col", "gap": 0, "children": [
        {"type": "label", "id": "hero_e1", "class": ["hero_cap", {"$": "grid_dir", "gt": 0, "then": "imp", "else": "exp"}],
         "text": {"$": "grid_dir", "gt": 0, "then": "Importing", "else": "Exporting"}},
        {"type": "label", "id": "hero_e2", "class": ["hero_sub", {"$": "grid_dir", "gt": 0, "then": "imp", "else": "exp"}],
         "text": {"$": "grid_dir", "gt": 0, "then": "from the grid", "else": "to the grid"}}]},
    {"type": "label", "id": "hero_ev", "class": ["hero_num", {"$": "grid_dir", "gt": 0, "then": "imp", "else": "exp"}], "text": num("grid_kw", 0, 99)},
    {"type": "label", "id": "hero_eu", "class": ["hero_sub", {"$": "grid_dir", "gt": 0, "then": "imp", "else": "exp"}], "text": "kW"},
]}
def zone(i, key):
    return {"type": "col", "gap": 0, "align": "center", "children": [
        {"type": "label", "class": "hero_sub", "text": f"Zone {i}"},
        {"type": "row", "gap": 1, "children": [
            {"type": "label", "id": f"hero_z{i}", "class": "hero_num", "text": num(key, 0, 50)},
            {"type": "label", "class": "hero_sub", "text": "°C"}]}]}
hero_h = {"type": "row", "id": "hero_h", "class": "seal", "gap": "1.5mm", "align": "center", "hidden": {"$": "view", "ne": 1},
          "children": [zone(1, "z1_t"), {"type": "box", "width": 1, "height": "8mm", "style": {"background-color": VERMILION}}, zone(2, "z2_t")]}

header = {"type": "row", "id": "header", "width": "fill", "height": 80, "align": "center", "justify": "space-between",
          "children": [tabs, {"type": "box", "padding": 0, "children": [hero_e, hero_h]}]}

classes = {
    "page": {"background-color": PAPER},
    "print": {"background-color": PAPER, "border-color": INDIGO, "border-width": 2, "clip": True},
    "tab": {"background-color": PAPER_HI, "border-color": PRUSSIAN, "border-width": 1, "border-radius": 0,
            "while": [{"state": "pressed", "background-color": PALEBLUE}]},
    "tab_on": {"background-color": PRUSSIAN, "border-color": VERMILION, "border-width": 2},
    "tab_t": {"font": "label", "color": PRUSSIAN}, "tab_ton": {"color": FOAM},
    "seal": {"border-color": VERMILION, "border-width": 2, "border-radius": "1mm", "background-color": PAPER_HI, "padding": "1mm"},
    "hero_cap": {"font": "body", "color": INDIGO},
    "hero_sub": {"font": "caption", "color": INDIGO},
    "hero_num": {"font": "numeral", "color": INDIGO, "text-align": "end"},
    "exp": {"color": GREEN}, "imp": {"color": RED},
    "cart": {"background-color": PAPER_HI, "border-color": PRUSSIAN, "border-width": 1, "padding": 2},
    "cart_v": {"font": "label", "color": INDIGO, "text-align": "end"},
    "cart_u": {"font": "caption", "color": PRUSSIAN},
    "fe": {"stroke-color": PRUSSIAN, "stroke-width": 2},
    "fe_head": {"fill-color": PRUSSIAN, "stroke-color": FOAM, "stroke-width": 1},
    "fcase": {"stroke-color": FOAM, "stroke-width": 5}, "cmed": {"stroke-width": 7}, "cthick": {"stroke-width": 11},
    "fh": {"stroke-color": HEATC, "stroke-width": 2},
    "fh_head": {"fill-color": HEATC, "stroke-color": FOAM, "stroke-width": 1},
    "fmed": {"stroke-width": 4}, "fthick": {"stroke-width": 7},
    "cable": {"stroke-color": INDIGO, "stroke-width": 2},
}

doc = {"lumilang": 1, "id": "hokusai_house", "classes": classes,
       "root": {"type": "col", "id": "page", "class": "page", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1.5mm",
                "children": [header, scene]}}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
