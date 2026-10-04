#!/usr/bin/env python3
"""Generate picasso_house.lumi.json, the energy house as picasso paints it.

Cubist planes seen from several sides, each device drawn vivid over a quiet silhouette in its own view.

The painter's own builder; the readings and the example's name come from _art.py.
"""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


W, H = 480, 320  # aspect used to shape arrowheads

def P(pts, cls=None, **kw):
    n = {"type": "polygon", "points": [[round(x, 2), round(y, 2)] for x, y in pts]}
    if cls: n["class"] = cls
    n.update(kw); return n

def L(pts, cls, **kw):
    n = {"type": "line", "points": [[round(x, 2), round(y, 2)] for x, y in pts], "class": cls}
    n.update(kw); return n

def rect(x0, y0, x1, y1): return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]

def head(p0, p1, ln=13, hw=7):
    # triangle with tip at p1 pointing from p0 to p1 (lengths in px on 480x320)
    dx, dy = (p1[0]-p0[0])*W/100, (p1[1]-p0[1])*H/100
    d = math.hypot(dx, dy); ux, uy = dx/d, dy/d
    tx, ty = p1[0]*W/100, p1[1]*H/100
    bx, by = tx-ux*ln, ty-uy*ln
    pts = [(tx, ty), (bx-uy*hw, by+ux*hw), (bx+uy*hw, by-ux*hw)]
    return [(x*100/W, y*100/H) for x, y in pts]

def thick(base, key):
    return [base, {"$": key, "ge": 2, "then": "t2"}, {"$": key, "gt": 6, "then": "t3"}]

def flow(p0, p1, base, key, hid, fwd_hidden=None, rev_hidden=None, hcls="ah"):
    """line + arrowhead at p1 (forward) and optionally at p0 (reverse)"""
    out = [L([p0, p1], thick(base, key), hidden=hid)]
    if fwd_hidden is not None:
        out.append(P(head(p0, p1), hcls, hidden=fwd_hidden))
    if rev_hidden is not None:
        out.append(P(head(p1, p0), hcls, hidden=rev_hidden))
    return out

def chip(id_, at, parts, hidden=None, leader=None):
    ch = []
    for i, p in enumerate(parts):
        kind = p[0]
        if kind == "v":
            ch.append({"type": "label", "id": f"{id_}_{i}", "class": "cv",
                       "text": {"$": p[1], "min": p[2], "max": p[3], "step": p[4]}})
        elif kind == "u":
            ch.append({"type": "label", "class": "cu", "text": p[1]})
        elif kind == "w":
            n = {"type": "label", "class": "cw", "text": p[1]}
            if isinstance(p[1], dict): n["id"] = f"{id_}_{i}"
            if len(p) > 2: n["hidden"] = p[2]; n["id"] = f"{id_}_{i}"
            ch.append(n)
    n = {"type": "row", "id": id_, "class": "chip", "at": at, "align": "end", "gap": 2, "children": ch}
    if at is None: del n["at"]; del n["class"]
    if hidden is not None: n["hidden"] = hidden
    return n

KW = (0, 99.9, 0.1)

# ---------------- scenery (always) ----------------
sky = [
    P(rect(0, 0, 100, 18), "hdr"),
    P([(0, 18), (40, 18), (24, 88), (0, 88)], "s2"),
    P([(40, 18), (72, 18), (60, 50), (30, 46)], "s1"),
    P([(72, 18), (100, 18), (100, 52), (60, 50)], "s3"),
    P([(24, 88), (30, 46), (60, 50), (64, 88)], "s1"),
    P([(60, 50), (100, 52), (100, 88), (64, 88)], "s2"),
    P([(2, 22), (14, 20), (18, 36), (4, 40)], "sb"),        # a muted-blue plane
    L([(40, 18), (24, 88)], "k2"), L([(72, 18), (60, 50)], "k2"), L([(30, 46), (60, 50), (100, 52)], "k2"),
    L([(0, 18), (100, 18)], "k3"),
    # sun: the Guernica lamp-eye, an almond with a angular disc for its iris
    P([(83, 28), (88, 22.5), (93, 21.5), (98, 24), (99.5, 28), (98, 32), (93, 34.5), (88, 33.5)], "eye"),
    P([(93, 23), (96, 24.5), (97, 28), (93, 28)], "sun1"),
    P([(93, 28), (97, 28), (96, 31.5), (93, 33), (90, 31.5)], "sun2"),
    P([(93, 23), (93, 28), (90, 31.5), (89, 28), (90, 24.5)], "sun3"),
    L([(83, 28), (88, 22.5), (93, 21.5), (98, 24), (99.5, 28), (98, 32), (93, 34.5), (88, 33.5), (83, 28)], "k2"),
    L([(93, 23), (96, 24.5), (97, 28), (96, 31.5), (93, 33), (90, 31.5), (89, 28), (90, 24.5), (93, 23)], "k2"),
    L([(86, 21.5), (84.5, 19)], "k2"), L([(91, 20.5), (90.5, 18.5)], "k2"), L([(97, 22), (98.5, 19)], "k2"),
    # faces breaking the facade into planes
    # ground: brown planes
    P([(0, 88), (100, 87), (100, 100), (0, 100)], "gr1"),
    P([(30, 88), (70, 87.5), (55, 100), (20, 100)], "gr2"),
    L([(0, 88), (100, 87)], "k3"),
]
house = [
    P(rect(20, 48, 46, 88), "fac"),                           # front facade (flesh)
    P([(46, 48), (56, 42), (56, 84), (46, 88)], "side"),       # side facade, second viewpoint
    P([(18, 48), (33, 26), (48, 48)], "gable"),                # front gable
    P([(33, 26), (48, 48), (58, 42), (43, 20.5)], "roofq"),     # side roof (quiet panels)
    P([(20, 48), (31, 48), (20, 60)], "face1"),
    P([(46, 70), (46, 88), (36, 88)], "face2"),
    P([(18, 48), (25.5, 37), (28, 48)], "face3"),
    # attic window as a Demoiselles mask eye: almond seen frontally, pupil in profile, a wedge nose
    P([(22.5, 43), (25.5, 40.6), (29, 41.2), (30.5, 43), (27.5, 45.4), (24, 45)], "eye"),
    P([(25.5, 41.2), (28, 41.6), (28, 44.8), (25.5, 44.6)], "pupil"),
    L([(22.5, 43), (25.5, 40.6), (29, 41.2), (30.5, 43), (27.5, 45.4), (24, 45), (22.5, 43)], "k2"),
    P([(31.5, 35.5), (34, 44), (31.5, 45)], "nose"),
    # window seen from two angles on the side facade
    P([(47.5, 53), (54.5, 49.5), (54.5, 59), (47.5, 62)], "win1"),
    P([(49.5, 52), (55, 52), (55, 60), (49.5, 60)], "win2"),
    L([(49.5, 56), (55, 56)], "k1"),
    # door, green synthetic accent, two angles
    # contours
    L([(20, 48), (46, 48), (46, 88), (20, 88), (20, 48)], "k3"),
    L([(46, 48), (56, 42), (56, 84), (46, 88)], "k3"),
    L([(18, 48), (33, 26), (48, 48)], "k3"),
    L([(33, 26), (43, 20.5), (58, 42), (48, 48)], "k3"),
    L([(20, 67.5), (46, 67.5)], "k2"),
    # garage: front and flat roof seen from above
    P(rect(64, 54, 97, 88), "gar"),
    P([(62, 54), (66, 48), (99, 48), (97, 54)], "garr"),
    P([(64, 54), (72, 54), (72, 88), (64, 88)], "garw"),
    P(rect(72, 62, 95.5, 88), "gopen"),
    L([(64, 54), (97, 54), (97, 88), (64, 88), (64, 54)], "k3"),
    L([(62, 54), (66, 48), (99, 48), (97, 54)], "k3"),
    L([(72, 88), (72, 62), (95.5, 62), (95.5, 88)], "k2"),
]
# quiet silhouettes of every device (vivid versions are drawn over them in their view)
PYLON = [[(3, 88), (6.5, 30), (10, 88)], [(1.5, 40), (11.5, 40)], [(2.5, 51), (10.5, 51)], [(4, 70), (9, 51), (4.5, 51), (9.5, 70)]]
BAT = [((12, 82), (19, 82)), ((12, 76), (19, 76)), ((12, 70), (19, 70))]
def battery(cf, ct):
    out = []
    for y in [88, 82, 76]:
        out.append(P([(12, y), (17, y), (17, y-5.5), (12, y-5.5)], cf))           # front
        out.append(P([(17, y), (19.5, y-1.5), (19.5, y-7), (17, y-5.5)], ct))      # side
    out.append(P([(12, 70.5), (17, 70.5), (19.5, 69), (14.5, 69)], ct))           # top
    return out
def inverter(c1, c2):
    return [P(rect(22, 52, 28, 63), c1), P([(22, 52), (28, 52), (22, 63)], c2)]
def wallbox(c1, c2):
    return [P(rect(65.5, 60, 70, 72), c1), P([(65.5, 60), (70, 60), (70, 66)], c2)]
CAR_BODY = [(73.5, 86), (73.5, 79), (78, 77.5), (81, 71.5), (89, 71.5), (93, 76.5), (95, 79), (95, 86)]
CAR_34 = [(89, 71.5), (95, 75), (95, 86), (91, 86)]
def car(cb, c34, cw):
    return [P(CAR_BODY, cb), P(CAR_34, c34), P([(81.8, 73), (87.5, 73), (87.5, 77.5), (79.5, 77.5)], cw),
            L(CAR_BODY + [CAR_BODY[0]], "k2")]
def heatpump(c1, c2):
    return [P(rect(57.5, 75, 63.5, 88), c1), P([(57.5, 75), (63.5, 75), (63.5, 81)], c2)]
def tank(c1, c2):
    return [P([(39.5, 76), (44.5, 76), (44.5, 87), (39.5, 87)], c1), P([(42, 76), (44.5, 76), (44.5, 87), (42, 87)], c2)]

quiet = []
quiet += [L(p, "q1") for p in PYLON]
quiet += battery("qf", "qs") + inverter("qf", "qs") + wallbox("qf", "qs") + heatpump("qf", "qs") + tank("qf", "qs")
qcar = car("qf", "qs", "qs")
for n in qcar: n["hidden"] = {"$": "ev_present", "eq": 0}
quiet += qcar

# ---------------- energy view ----------------
e_dev = []
e_dev += [L(p, "pyl") for p in PYLON]
e_dev.append(P([(33, 26), (48, 48), (58, 42), (43, 20.5)], "pv"))
e_dev.append(P([(38, 23.3), (53, 45), (58, 42), (43, 20.5)], "pv2"))
e_dev += [L([(36, 33), (51, 26.7)], "k1"), L([(40.5, 39.5), (55.5, 33.3)], "k1"), L([(33, 26), (43, 20.5), (58, 42), (48, 48), (33, 26)], "k3")]
e_dev += battery("batf", "bats")
e_dev += [L([(12, 88), (12, 70.5), (14.5, 69), (19.5, 69), (19.5, 86.5), (17, 88), (12, 88)], "k2"), L([(12, 82.5), (17, 82.5), (19.5, 81)], "k1"), L([(12, 76.5), (17, 76.5), (19.5, 75)], "k1")]
e_dev += inverter("invf", "invs") + [L([(23, 59), (24.5, 56), (25.5, 59), (27, 56)], "k1"), L([(22, 52), (28, 52), (28, 63), (22, 63), (22, 52)], "k2")]
e_dev += [L([(59.5, 29), (53.5, 34)], "lead")]
e_dev += wallbox("wbf", "wbs") + [L([(65.5, 60), (70, 60), (70, 72), (65.5, 72), (65.5, 60)], "k2")]

on_ = lambda k: {"expr": f"{k} < 0.05"}
e_flow = []
# solar panels -> inverter
e_flow += flow((40, 37), (26.5, 51), "fe", "pv_kw", on_("pv_kw"), fwd_hidden=on_("pv_kw"))
# inverter <-> grid (export = toward the pylon)
e_flow += flow((21.5, 57), (11, 57), "fe", "grid_kw", on_("grid_kw"),
               fwd_hidden={"expr": "grid_dir * grid_kw > -0.05"}, rev_hidden={"expr": "grid_dir * grid_kw < 0.05"})
# inverter <-> battery (charge = toward battery)
e_flow += flow((22.5, 63.5), (18.5, 68.5), "fe", "bat_kw", on_("bat_kw"),
               fwd_hidden={"expr": "bat_dir * bat_kw < 0.05"}, rev_hidden={"expr": "bat_dir * bat_kw > -0.05"})
# inverter -> home
e_flow += flow((25, 63.5), (25, 72.5), "fe", "home_kw", on_("home_kw"), fwd_hidden=on_("home_kw"))
# inverter -> wallbox along the floor line
e_flow += flow((28.5, 64), (65, 64), "fe", "ev_kw", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"},
               fwd_hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"})

car_v = car("carb", "car34", "carw")
def rnd(id_, cls, at, w, h, hidden=None):
    n = {"type": "box", "id": id_, "class": cls, "at": at, "width": w, "height": h,
         "when": {"wide": {"width": round(w * 1.6), "height": round(h * 1.6)}}}
    if hidden is not None: n["hidden"] = hidden
    return n
wheels = [rnd("wh1", "wheel", [77.5, 86.5], 20, 20, {"$": "ev_present", "eq": 0}),
          rnd("wh2", "wheel", [91, 86.5], 20, 20, {"$": "ev_present", "eq": 0})]
cable = [L([(81, 45.5), (81, 48)], "lead", hidden={"$": "ev_present", "eq": 0}),
         L([(68, 72), (68.5, 80), (73.5, 81)], "cable", hidden={"expr": "ev_present * ev_plugged < 0.5"}),
         L([(68, 72), (68.5, 80), (73.5, 81)], thick("fe", "ev_kw"), hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
         P(head((68.5, 80), (73.5, 81)), "ah", hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"})]

energy_group = {"type": "box", "id": "g_energy", "width": "100%", "height": "100%", "at": [50, 50],
  "hidden": {"$": "view", "ne": 0}, "children": [
    {"type": "shapes", "id": "e_dev", "width": "100%", "height": "100%", "at": [50, 50], "children": e_dev},
    {"type": "shapes", "id": "e_car", "width": "100%", "height": "100%", "at": [50, 50],
     "hidden": {"$": "ev_present", "eq": 0}, "children": car_v},
    {"type": "shapes", "id": "e_flow", "width": "100%", "height": "100%", "at": [50, 50], "children": e_flow + cable},
    *wheels,
    {"type": "box", "id": "nocar", "class": "park", "at": [84, 80], "width": "22%", "height": "20%",
     "hidden": {"$": "ev_present", "eq": 1}, "children": [
        {"type": "label", "class": "cw", "style": {"color": "muted"}, "text": "No car", "at": [50, 50]}]},
    chip("c_pv", [66, 27], [("v", "pv_kw", *KW), ("u", "kW"), ("w", "solar")]),
    chip("c_inv", [36.5, 57.5], [("v", "inv_kw", *KW), ("u", "kW"), ("w", "inv")]),
    chip("c_home", [32.5, 79], [("v", "home_kw", *KW), ("u", "kW"), ("w", "home")]),
    chip("c_bat", [16, 94], [("v", "bat_pct", 0, 100, 1), ("u", "%"), ("v", "bat_kw", *KW), ("u", "kW")]),
    chip("c_ev", [81, 42.5], [("v", "ev_soc", 0, 100, 1), ("u", "%"),
        ("w", {"$": "ev_plugged", "eq": 1, "then": "plugged", "else": "unplugged"}, {"expr": "ev_plugged * ev_kw > 0.05"}),
        ("w", "charging", {"expr": "ev_plugged * ev_kw < 0.05"})], hidden={"$": "ev_present", "eq": 0}),
    chip("c_evkw", [81, 35.5], [("v", "ev_kw", *KW), ("u", "kW")], hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
    # hero: grid import / export
    {"type": "row", "id": "hero_ew", "at": [49, 9], "width": "96%", "justify": "end", "children": [{"type": "col", "id": "hero_e", "align": "end", "gap": 0, "children": [
        {"type": "label", "id": "hero_e1", "class": ["hero", {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}],
         "text": {"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}},
        {"type": "row", "gap": 3, "align": "end", "children": [
            {"type": "label", "id": "hero_e2", "class": ["herow", {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}],
             "text": {"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}},
            {"type": "label", "id": "hero_e3", "class": ["hero", {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}],
             "text": {"$": "grid_kw", "min": 0, "max": 99.9, "step": 0.1}},
            {"type": "label", "id": "hero_e4", "class": ["herow", {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}], "text": "kW"}]}]}]},
]}

# ---------------- heat view ----------------
h_dev = [
    P(rect(20, 67.5, 46, 88), "zone", hidden={"$": "z1_on", "eq": 0}),
    P(rect(20, 48, 46, 67.5), "zone", hidden={"$": "z2_on", "eq": 0}),
    L([(20, 48), (46, 48), (46, 88), (20, 88), (20, 48)], "k3"), L([(20, 67.5), (46, 67.5)], "k2"),
]
h_dev += heatpump("hpf", "hps") + [L([(57.5, 75), (63.5, 75), (63.5, 88), (57.5, 88), (57.5, 75)], "k2")]

h_dev += tank("tkf", "tks") + [L([(39.5, 76), (44.5, 76), (44.5, 87), (39.5, 87), (39.5, 76)], "k2")]
h_flow = []
h_flow += flow((57.5, 77), (46.5, 64.5), "fh", "hp_kw", {"expr": "hp_on * z2_on < 0.5"}, fwd_hidden={"expr": "hp_on * z2_on < 0.5"})
h_flow += flow((57.5, 73), (33, 73), "fh", "hp_kw", {"expr": "hp_on * z1_on < 0.5"}, fwd_hidden={"expr": "hp_on * z1_on < 0.5"})
h_flow += flow((57.5, 82), (44.8, 82), "fh", "hp_kw", {"expr": "hp_on * dhw_on < 0.5"}, fwd_hidden={"expr": "hp_on * dhw_on < 0.5"})

def zone_hero(i, key):
    return [{"type": "label", "id": f"hero_z{i}", "class": "num", "text": {"$": key, "min": 0, "max": 99.9, "step": 0.1}},
            {"type": "col", "children": [{"type": "label", "class": "herow2", "text": "°C"},
                                         {"type": "label", "class": "herow2", "text": "Z%d" % i}]}]
heat_group = {"type": "box", "id": "g_heat", "width": "100%", "height": "100%", "at": [50, 50],
  "hidden": {"$": "view", "ne": 1}, "children": [
    {"type": "shapes", "id": "h_dev", "width": "100%", "height": "100%", "at": [50, 50], "children": h_dev},
    {"type": "shapes", "id": "h_flow", "width": "100%", "height": "100%", "at": [50, 50], "children": h_flow},
    rnd("fan", "fan", [60.5, 82.5], 20, 20),
    {"type": "col", "id": "c_z2", "class": "chip", "at": [37, 57.5], "align": "end", "children": [
        chip("c_z2r", None, [("w", "set"), ("v", "z2_sp", 5, 30, 0.5), ("u", "°C")]),
        {"type": "label", "id": "c_z2s", "class": "cw", "text": {"$": "z2_on", "eq": 1, "then": "heating", "else": "idle"}}]},
    chip("c_z1", [29.5, 81.5], [("w", "set"), ("v", "z1_sp", 5, 30, 0.5), ("u", "°C"),
         ("w", {"$": "z1_on", "eq": 1, "then": "heating", "else": "idle"})]),
    chip("c_dhw", [37, 94], [("v", "dhw_t", 0, 99, 1), ("u", "°C"), ("w", "hot water")]),
    chip("c_hp", [64, 94], [("v", "hp_kw", *KW), ("u", "kW"), ("w", "heat pump")]),
    {"type": "row", "id": "hero_hw", "at": [49, 9], "width": "97%", "justify": "end", "children": [
      {"type": "row", "id": "hero_h", "gap": 3, "align": "center",
       "children": zone_hero(1, "z1_t") + zone_hero(2, "z2_t")}]},
]}

tabs = {"type": "row", "id": "tabs", "at": [21, 9], "gap": "2mm", "children": [
    {"type": "button", "id": "tab_energy", "class": ["tab", {"$": "view", "eq": 0, "then": "tab_on"}], "text": "Energy",
     "height": "7.5mm", "on": {"tap": {"set": {"view": 0}}}},
    {"type": "button", "id": "tab_heat", "class": ["tab", {"$": "view", "eq": 1, "then": "tab_on2"}], "text": "Heat pump",
     "height": "7.5mm", "on": {"tap": {"set": {"view": 1}}}},
]}

classes = {
    "hdr": {"fill_color": "bg"},
    "s1": {"fill_color": "surface_1"}, "s2": {"fill_color": "surface_2"}, "s3": {"fill_color": "surface_3"},
    "sb": {"fill_color": "outline"},
    "sun1": {"fill_color": "light"}, "sun2": {"fill_color": "warn"}, "sun3": {"fill_color": "heat"},
    "gr1": {"fill_color": "accent_container"}, "gr2": {"fill_color": "surface_3"},
    "k1": {"stroke_color": "bg", "stroke_width": 1}, "k2": {"stroke_color": "bg", "stroke_width": 3}, "k3": {"stroke_color": "bg", "stroke_width": 4},
    "fac": {"fill_color": "muted"}, "side": {"fill_color": "accent_container"}, "gable": {"fill_color": "surface_3"},
    "roofq": {"fill_color": "outline"}, "win1": {"fill_color": "cool"}, "win2": {"fill_color": "light"},
    "face1": {"fill_color": "light"}, "face2": {"fill_color": "surface_3"}, "face3": {"fill_color": "outline"}, "eye": {"fill_color": "fg"}, "pupil": {"fill_color": "bg"}, "nose": {"fill_color": "danger"},
    "gar": {"fill_color": "light"}, "garw": {"fill_color": "warn"}, "garr": {"fill_color": "heat"}, "gopen": {"fill_color": "bg"},
    "q1": {"stroke_color": "outline", "stroke_width": 2}, "qf": {"fill_color": "surface_3"}, "qs": {"fill_color": "outline"},
    "pyl": {"stroke_color": "fg", "stroke_width": 2},
    "pv": {"fill_color": "cool"}, "pv2": {"fill_color": "water"},
    "batf": {"fill_color": "grass"}, "bats": {"fill_color": "ok"},
    "invf": {"fill_color": "surface_3"}, "invs": {"fill_color": "fg"},
    "wbf": {"fill_color": "water"}, "wbs": {"fill_color": "cool"},
    "carb": {"fill_color": "cool"}, "car34": {"fill_color": "danger"}, "carw": {"fill_color": "fg"},
    "wheel": {"background_color": "bg", "border_radius": "3mm", "border_color": "outline", "border_width": 2},
    "lead": {"stroke_color": "fg", "stroke_width": 1}, "cable": {"stroke_color": "surface_3", "stroke_width": 2},
    "fe": {"stroke_color": "fg", "stroke_width": 2}, "fh": {"stroke_color": "danger", "stroke_width": 2},
    "t2": {"stroke_width": 4}, "t3": {"stroke_width": 7},
    "ah": {"fill_color": "fg"}, "ahh": {"fill_color": "danger"},
    "zone": {"fill_color": "heat"},
    "hpf": {"fill_color": "fg"}, "hps": {"fill_color": "surface_3"},
    "fan": {"background_color": "danger", "border_radius": "3mm", "border_color": "bg", "border_width": 2},
    "tkf": {"fill_color": "water"}, "tks": {"fill_color": "cool"},
    "chip": {"background_color": "fg", "border_color": "bg", "border_width": 1, "padding": 2},
    "cv": {"font": "label", "color": "on_accent", "text_align": "end"}, "cu": {"font": "caption", "color": "on_accent"}, "cw": {"font": "caption", "color": "on_accent"},
    "park": {"border_color": "muted", "border_width": 2},
    "hero": {"font": "title", "text_align": "end"}, "herow": {"font": "caption"}, "imp": {"color": "danger"}, "exp": {"color": "ok"},
    "num": {"font": "numeral", "color": "fg", "text_align": "end"}, "herow2": {"font": "caption", "color": "muted"},
    "tab": {"background_color": "surface_2", "color": "fg", "font": "label", "border_color": "outline", "border_width": 2,
            "border_radius": 0, "padding": "1mm", "while": [{"state": "pressed", "background_color": "surface_3"}]},
    "tab_on": {"background_color": "light", "color": "on_accent", "border_color": "fg"},
    "tab_on2": {"background_color": "heat", "color": "on_accent", "border_color": "fg"},
}
# heat flow arrowheads in red
for n in heat_group["children"][1]["children"]:
    if n["type"] == "polygon": n["class"] = "ahh"

doc = {"lumilang": 1, "id": "picasso_house", "classes": classes, "root": {
    "type": "box", "width": "fill", "height": "fill", "style": {"background_color": "bg"}, "children": [
        {"type": "shapes", "id": "sky", "width": "100%", "height": "100%", "at": [50, 50], "children": sky},
        {"type": "shapes", "id": "house", "width": "100%", "height": "100%", "at": [50, 50], "children": house},
        {"type": "shapes", "id": "quiet", "width": "100%", "height": "100%", "at": [50, 50], "children": quiet},
        energy_group, heat_group, tabs]}}
for s in doc["root"]["children"]:
    if s["type"] == "shapes": assert len(s["children"]) <= _art.SHAPES_MAX, (s["id"], len(s["children"]))
for g in (energy_group, heat_group):
    for s in g["children"]:
        if s["type"] == "shapes": assert len(s["children"]) <= _art.SHAPES_MAX, (s["id"], len(s["children"]))

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
