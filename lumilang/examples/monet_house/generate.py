#!/usr/bin/env python3
"""Generate monet_house.lumi.json, the energy house as monet paints it.

An impression: haze, willow and water-lily pond as hundreds of seeded dabs, the house reflected in the water.

The painter's own builder; the readings and the example's name come from _art.py.
"""
import math
import random
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


W, H = 480, 320          # base board for arrowhead geometry
R = random.Random(1872)  # Impression, soleil levant

def r2(v): return round(v, 2)
def pct(v): return f"{max(1, min(100, int(round(v))))}%"

# ---- palette (Monet: lilac, sage, rose, pale gold, water blues) ----
P = dict(
    sky_top="#c9bfe2", sky_low="#f3ddb4", haze="#fbf3e4",
    lilac="#b8a6d9", lilac2="#d6c8ec", rose="#efc4cc", rose2="#e4a6b4", gold="#f4d98f", peach="#f6c49a",
    sage="#a8c09a", sage2="#86a87e", leaf="#5f8f5a", leaf2="#7aa86a", deepgreen="#3f6d4c",
    water="#8fb6cc", water2="#a9c9d8", water3="#6f97b8", waterdeep="#5a7fa6",
    house="#eab8b2", house2="#f3cdc4", roof="#b98790", shutter="#4f9a6c", bridge="#3f8a5c",
    gravel="#d9cfc4", ink="#2d2840", tag="#fffaf0", sil="#b9b0c8",
    solar="#5d6aa8", flow_pv="#d68a12", flow_grid="#6a4fb0", flow_bat="#3f8a4a", flow_home="#c2456a",
    flow_heat="#d2552e", ok="#2f8a45", bad="#c23a3a",
)

classes = {
    # tags (solid over the soft scene)
    "tag": {"background-color": P["tag"], "border-radius": 5, "padding": 3, "gap": 2, "border-color": "#d8cbe6", "border-width": 1},
    "tv": {"font": "label", "color": P["ink"], "text-align": "end"},
    "tu": {"font": "caption", "color": "#6b6080"},
    # tabs
    "tab": {"background-color": "#f7f0e6", "color": "#5e5578", "font": "body", "border-radius": 16,
            "while": [{"state": "pressed", "background-color": P["lilac2"]}]},
    "tab_on": {"background-color": "#6d5fa6", "color": "#ffffff", "border-color": "#6d5fa6"},
    # flows
    "f1": {"stroke-width": 2}, "f2": {"stroke-width": 4}, "f3": {"stroke-width": 7},
    "sil": {"background-color": P["sil"], "fill-color": P["sil"], "opacity": 55},
    "sil_l": {"stroke-color": "#c4bcd2"},
}


def colclass(kind, color, extra=None):
    key = {"bg": "background-color", "fill": "fill-color", "stroke": "stroke-color"}[kind]
    name = f"{kind}_{color.lstrip('#')}" + (f"_{extra[0]}" if extra else "")
    st = {key: color}
    if extra: st.update(extra[1])
    classes[name] = st
    return name

def fix_cls(n, kind, color, keys):
    """when a node carries a state class, its own colour must live in a class too (style beats class)"""
    if n.get("class"):
        cname = colclass(kind, color)
        for k in keys: n["style"].pop(k, None)
        if not n["style"]: n.pop("style")
        n["class"] = [cname] + list(n["class"])
    return n

def sh(children, sid, hidden=None):
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": children}
    if hidden is not None: n["hidden"] = hidden
    return n

def box(x, y, w, h, color, op=None, rad=None, cls=None, hidden=None, pxsize=False):
    style = {"background-color": color}
    if op is not None: style["opacity"] = op
    if rad is not None: style["border-radius"] = rad
    box_node = {"type": "box", "at": [r2(x), r2(y)], "width": (w if pxsize else pct(w)), "height": (h if pxsize else pct(h)), "style": style}
    if cls: box_node["class"] = cls
    if hidden is not None: box_node["hidden"] = hidden
    return fix_cls(box_node, "bg", color, ["background-color"])

def poly(pts, color, cls=None, hidden=None, stroke=None):
    style = {"fill-color": color}
    if stroke: style.update({"stroke-color": stroke[0], "stroke-width": stroke[1]})
    box_node = {"type": "polygon", "points": [[r2(x), r2(y)] for x, y in pts], "style": style}
    if cls: box_node["class"] = cls
    if hidden is not None: box_node["hidden"] = hidden
    return fix_cls(box_node, "fill", color, ["fill-color"])

def line(pts, color, width=None, cls=None, hidden=None):
    style = {"stroke-color": color}
    if width: style["stroke-width"] = width
    box_node = {"type": "line", "points": [[r2(x), r2(y)] for x, y in pts], "style": style}
    if cls: box_node["class"] = cls
    if hidden is not None: box_node["hidden"] = hidden
    return fix_cls(box_node, "stroke", color, ["stroke-color"])

def sil_if(view):  # silhouette class when the other view is up
    return {"$": "view", "eq": view, "then": "sil"}

def arrowhead(p_from, p_to, color, size=9, hidden=None):
    # triangle at p_to pointing away from p_from, built in px on the base board
    x1, y1 = p_from[0] * W / 100, p_from[1] * H / 100
    x2, y2 = p_to[0] * W / 100, p_to[1] * H / 100
    a = math.atan2(y2 - y1, x2 - x1)
    tip = (x2, y2)
    bl = (x2 - size * math.cos(a) + size * 0.6 * math.sin(a), y2 - size * math.sin(a) - size * 0.6 * math.cos(a))
    br = (x2 - size * math.cos(a) - size * 0.6 * math.sin(a), y2 - size * math.sin(a) + size * 0.6 * math.cos(a))
    pts = [(p[0] * 100 / W, p[1] * 100 / H) for p in (tip, bl, br)]
    return poly(pts, color, hidden=hidden)

def thick(key):
    return ["f1", {"$": key, "ge": 2, "then": "f2"}, {"$": key, "gt": 6, "then": "f3"}]

def flow(pts, key, color, hide_expr, fwd_hidden=None, back_hidden=None):
    """A flow line with arrowheads; fwd arrow at the end, optional back arrow at the start."""
    out = [line(pts, color, cls=thick(key), hidden=hide_expr)]
    def comb(h):
        if h is None: return hide_expr
        return {"expr": f"({h_expr(hide_expr)}) + ({h}) > 0"}
    out.append(arrowhead(pts[-2], pts[-1], color, hidden=comb(fwd_hidden)))
    if back_hidden is not None:
        out.append(arrowhead(pts[1], pts[0], color, hidden=comb(back_hidden)))
    return out

def h_expr(h):
    return h["expr"]

# ---------------------------------------------------------------- backdrop
def soft(n, xr, yr, wr, hr, cols, opr=(30, 60), rad=12):
    out = []
    for _ in range(n):
        out.append(box(R.uniform(*xr), R.uniform(*yr), R.uniform(*wr), R.uniform(*hr), R.choice(cols),
                       op=R.randint(*opr), rad=rad))
    return out

sky = []
sky += soft(70, (0, 100), (2, 50), (5, 20), (1, 4), [P["rose"], P["lilac2"], P["gold"], P["peach"], "#ffffff", P["lilac"]], (25, 55))
# hazy sun (Impression, soleil levant): px so it stays round
sky.append(box(88, 29, 56, 56, P["gold"], op=35, rad=35, pxsize=True))
sky.append(box(88, 29, 34, 34, P["peach"], op=70, rad=20, pxsize=True))
sky.append(box(88, 29, 22, 22, "#f7a96b", op=85, rad=13, pxsize=True))

garden = []
# far tree line, soft sage masses behind the house
garden += soft(26, (0, 100), (38, 54), (6, 16), (6, 14), [P["sage"], P["sage2"], P["leaf2"], "#9db7a8", P["lilac"]], (40, 75), rad=20)
# bank / ground band
garden.append(box(50, 59, 100, 12, "#b9c99a", op=100, rad=0))
garden += soft(30, (0, 100), (54, 64), (3, 9), (2, 4), [P["leaf2"], P["sage2"], P["rose2"], P["gold"], P["lilac"], "#e8899f"], (45, 85), rad=8)
# weeping willow, left
garden += soft(22, (0, 22), (18, 56), (4, 9), (8, 18), [P["leaf2"], P["sage2"], "#94b47a", P["sage"], P["leaf"]], (45, 80), rad=14)
garden += [line([(x, 20 + R.uniform(0, 6)), (x + R.uniform(-1.5, 1.5), 50 + R.uniform(0, 10))], "#6f9a5c", 2) for x in (3, 7, 10, 14, 18)]

pond = []
pond.append(box(36, 82, 72, 36, P["water"], op=100, rad=0))
# gravel driveway on the right
pond.append(box(86, 82, 28, 36, P["gravel"], op=100, rad=0))
pond += soft(14, (74, 100), (66, 99), (4, 10), (1, 3), ["#c9bdb4", "#e9e0d6", P["lilac2"]], (40, 80), rad=6)
# house reflection (inverted, broken by water strokes)
for i, yy in enumerate(range(66, 96, 3)):
    wv = 26 - i * 0.6
    pond.append(box(53 + R.uniform(-1.5, 1.5), yy, wv, 2, P["house"], op=55 - i * 3, rad=4))
pond.append(poly([(41, 75), (65, 75), (53, 94)], P["roof"], None))  # placeholder replaced below
pond[-1]["style"]["fill-color"] = "#c7a7b6"
for yy in range(66, 100, 2):
    pond.append(box(R.uniform(2, 70), yy, R.uniform(6, 18), 1, R.choice([P["water2"], P["lilac2"], P["water3"], "#ffffff", P["rose"]]), op=R.randint(30, 60), rad=3))
pond += soft(10, (0, 70), (66, 99), (8, 18), (2, 3), [P["waterdeep"], P["water3"]], (30, 50), rad=6)
pond += soft(40, (0, 70), (66, 99), (2, 6), (1, 2), [P["lilac"], P["rose"], "#ffffff", P["water2"], P["sage"]], (35, 65), rad=3)

for yy in range(66, 98, 2):
    pond.append(box(66 + R.uniform(-2, 2), yy, R.uniform(2, 6), 1, R.choice(["#f7a96b", "#f6c49a", "#f4d98f"]), op=R.randint(60, 90), rad=2))
lilies = []
for _ in range(16):
    x, y = R.uniform(4, 68), R.uniform(70, 98)
    s = R.randint(18, 34)
    lilies.append(box(x, y, s, int(s * 0.45), R.choice([P["leaf"], P["leaf2"], "#6e9b55"]), op=R.randint(75, 95), rad=s, pxsize=True))
    if R.random() < 0.55:
        lilies.append(box(x + R.uniform(-1, 1), y - 0.8, 7, 5, R.choice(["#f39ab6", "#fbe3ea", "#f6c2d2", "#ffffff"]), op=95, rad=3, pxsize=True))

# Japanese footbridge over the pond (left), with wisteria
def arch(x0, x1, ybase, rise, n=9, dy=0):
    return [(x0 + (x1 - x0) * i / (n - 1), ybase + dy - rise * math.sin(math.pi * i / (n - 1))) for i in range(n)]
bridge = []
bridge.append(line(arch(2, 34, 90, 7), P["bridge"], 5))
bridge.append(line(arch(2, 34, 84, 7), P["bridge"], 3))
for i in range(1, 8):
    xa = 2 + 32 * i / 8
    yb = 90 - 7 * math.sin(math.pi * i / 8)
    bridge.append(line([(xa, yb), (xa, yb - 6)], P["bridge"], 2))
# its reflection
bridge.append(line([(p[0], 2 * 86 - p[1]) for p in arch(2, 34, 90, 7)], "#7fae8f", 3))
bridge += soft(12, (4, 32), (76, 85), (2, 5), (2, 4), [P["lilac"], "#a690d0", P["lilac2"], "#c3a6e0"], (55, 85), rad=6)

# ---------------------------------------------------------------- devices (silhouette in the other view)
E, Hv = 1, 0   # sil_if(E): silhouette when view==1 (energy devices); sil_if(Hv): when view==0
def sil(view): return sil_if(view)
def sill(view): return {"$": "view", "eq": view, "then": "sil_l"}

house = []
# Giverny pink house: two floors, green shutters
house.append(poly([(37, 35), (65, 35), (61.5, 27), (40.5, 27)], P["roof"]))
house.append(box(51, 48.5, 26, 27, P["house"], rad=0))
house.append(box(51, 49, 26, 1, "#d39c98", rad=0))  # floor line
for fx in (42, 47.5, 54.5, 60):
    for fy in (41, 55):
        house.append(box(fx, fy, 3, 7, "#e9f0f5", rad=1))
        house.append(box(fx - 2.1, fy, 1, 7, P["shutter"], rad=0))
        house.append(box(fx + 2.1, fy, 1, 7, P["shutter"], rad=0))
house.append(box(51, 57, 4, 10, P["shutter"], rad=2))   # door
house += soft(6, (38, 64), (36, 61), (3, 6), (2, 4), [P["house2"], "#f0a8b8", P["lilac2"]], (35, 60), rad=6)  # broken colour on facade
house += [box(x, 25 + R.uniform(-1, 1), R.uniform(3, 6), 3, R.choice(["#a690d0", "#c3a6e0", "#8f7cc4"]), op=R.randint(60, 85), rad=6) for x in (39, 43, 47, 56, 60, 63)]
house += soft(14, (38, 64), (60, 64), (3, 6), (2, 4), ["#e8899f", P["gold"], P["leaf2"], P["lilac"]], (60, 90), rad=6)  # flower beds
house.append(box(51, 26.5, 22, 1, "#a07b86", rad=0))

solar = [poly([(43.5, 33.8), (50, 33.8), (50, 28.3), (45, 28.3)], P["solar"], cls=[sil(E)], stroke=("#e8e4f4", 1)),
         poly([(51.5, 33.8), (58, 33.8), (57, 28.3), (51.5, 28.3)], P["solar"], cls=[sil(E)], stroke=("#e8e4f4", 1))]

pylon = [
    line([(4, 62), (7, 30), (10, 62)], "#6c5a8e", 3, cls=[sill(E)]),
    line([(5.2, 47), (8.8, 47)], "#6c5a8e", 2, cls=[sill(E)]),
    line([(5.7, 40), (8.3, 40)], "#6c5a8e", 2, cls=[sill(E)]),
    line([(3, 33), (11, 33)], "#6c5a8e", 3, cls=[sill(E)]),
]
inverter = [box(27, 47, 6, 11, "#f2ece0", rad=3, cls=[sil(E)]), box(27, 45, 3, 2, "#7aa86a", rad=1, cls=[sil(E)])]
battery = [box(27, 59, 6, 7, "#e9e6f2", rad=3, cls=[sil(E)]),
           box(27, 59, 4, 4, P["flow_bat"], rad=1, cls=[sil(E)])]
garage = [poly([(72, 38), (98, 38), (99, 44), (71, 44)], P["roof"], cls=[sil(E)]),
          box(85, 53.5, 26, 19, P["house"], rad=0, cls=[sil(E)]),
          box(87, 56, 15, 14, "#7e7290", rad=0, cls=[sil(E)]),
          box(87, 50, 15, 1, P["shutter"], rad=0, cls=[sil(E)])]
wallbox = [box(76, 54, 3, 7, "#f6f1e8", rad=2, cls=[sil(E)]), box(76, 53, 1, 2, P["flow_bat"], rad=0, cls=[sil(E)])]
car_hidden = {"$": "ev_present", "eq": 0}
car = [
    poly([(77, 77), (78, 71), (82, 70), (85, 66), (92, 66), (95, 70), (98, 71), (98.5, 77)], "#5d74b0", cls=[sil(E)], hidden=car_hidden),
    poly([(85.8, 70), (87.5, 67.3), (91.5, 67.3), (93.6, 70)], "#d9e6f2", cls=[sil(E)], hidden=car_hidden),
    box(81.5, 77.5, 14, 14, "#2d2840", rad=7, cls=[sil(E)], hidden=car_hidden, pxsize=True),
    box(93.5, 77.5, 14, 14, "#2d2840", rad=7, cls=[sil(E)], hidden=car_hidden, pxsize=True),
]
cable = [line([(76, 57.5), (76, 66), (77.5, 73)], "#2d2840", 2, cls=[sill(E)],
              hidden={"expr": "ev_present * ev_plugged == 0"})]
nocar = [{"type": "box", "at": [87.5, 72], "width": "22%", "height": "12%",
          "style": {"background-color": "#000000", "background-opacity": 0, "border-color": "#8c80a0", "border-width": 2, "border-radius": 4, "opacity": 80},
          "hidden": {"$": "ev_present", "eq": 1}}]

heatpump = [box(68, 59.5, 5, 7, "#f2ece0", rad=2, cls=[sil(Hv)]),
            box(68, 59.5, 18, 18, "#9fb8c8", rad=9, cls=[sil(Hv)], pxsize=True)]
tank = [box(61, 58, 3, 7, "#f3f0ea", rad=4, cls=[sil(Hv)])]
# zone tints (heat view only)
zones = [box(51, 42.3, 26, 13, "#f4a27a", op=45, rad=0, hidden={"expr": "(view != 1) + (z2_on == 0) > 0"}),
         box(51, 55.5, 26, 13, "#f4a27a", op=45, rad=0, hidden={"expr": "(view != 1) + (z1_on == 0) > 0"})]

# ---------------------------------------------------------------- flows
ev0 = {"expr": "view != 0"}
def V0(e): return {"expr": f"(view != 0) + ({e}) > 0"}
def V1(e): return {"expr": f"(view != 1) + ({e}) > 0"}
eflows = [line([(24.5, 65.2), (26, 62.6)], "#8c80a0", 1, hidden={"expr": "view != 0"})]
eflows += flow([(44, 33.8), (30.8, 42.5)], "pv_kw", P["flow_pv"], V0("pv_kw <= 0"))
eflows += flow([(30.5, 47), (37.6, 47)], "inv_kw", P["flow_home"], V0("inv_kw <= 0"))
# battery: bat_dir 1 = charging (inverter -> battery)
eflows += flow([(27, 52.8), (27, 55.2)], "bat_kw", P["flow_bat"], V0("bat_kw <= 0"),
               fwd_hidden="bat_dir != 1", back_hidden="bat_dir != -1")
# grid: grid_dir 1 = import (pylon -> inverter)
eflows += flow([(9.6, 47), (23.6, 47)], "grid_kw", P["flow_grid"], V0("grid_kw <= 0"),
               fwd_hidden="grid_dir != 1", back_hidden="grid_dir != -1")
eflows += flow([(64.2, 54), (74.3, 54)], "ev_kw", P["flow_pv"], V0("ev_plugged * (ev_kw > 0) == 0"))
hflows = []
hflows += flow([(65.4, 60.5), (62.8, 60.5)], "hp_kw", P["flow_heat"], V1("dhw_on * hp_on == 0"))
hflows += flow([(67, 56.4), (67, 52.5), (57, 52.5)], "hp_kw", P["flow_heat"], V1("z1_on * hp_on == 0"))
hflows += flow([(69.5, 56.4), (69.5, 42), (60, 42)], "hp_kw", P["flow_heat"], V1("z2_on * hp_on == 0"))
# idle heat lines (thin, pale) so the plumbing is always visible in heat view
for pts in ([(65.4, 60.5), (62.8, 60.5)], [(67, 56.4), (67, 52.5), (57, 52.5)], [(69.5, 56.4), (69.5, 42), (60, 42)]):
    hflows.insert(0, line(pts, "#c9b8b0", 2, hidden={"expr": "view != 1"}))

# ---------------------------------------------------------------- readings (tags)
def num(key, mx=99.9, step=0.1):
    return {"$": key, "step": step, "min": 0, "max": mx}

def tag(tid, x, y, parts):
    kids = []
    for p in parts:
        if isinstance(p, tuple):
            kind, val = p
            kids.append({"type": "label", "class": "tv" if kind == "v" else "tu", "text": val} | ({"id": f"{tid}_{len(kids)}"} if isinstance(val, dict) else {}))
        else:
            kids.append(p)
    return {"type": "row", "id": tid, "class": "tag", "align": "center", "at": [x, y], "children": kids}

energy_tags = [
    tag("t_pv", 33, 30, [("v", num("pv_kw")), ("u", "kW")]),
    tag("t_inv", 17.5, 39.5, [("v", num("inv_kw")), ("u", "kW")]),
    tag("t_bat", 21, 68.5, [("v", {"$": "bat_pct", "step": 1, "min": 0, "max": 100}), ("u", "%"),
                          ("v", num("bat_kw")), ("u", "kW")]),
    tag("t_home", 51, 66.8, [("v", num("home_kw")), ("u", "kW home")]),
]
ev_tag = {"type": "row", "id": "t_ev", "class": "tag", "align": "center", "at": [87, 86], "hidden": {"$": "ev_present", "eq": 0},
          "children": [
              {"type": "label", "id": "t_ev_kw", "class": "tv", "text": num("ev_kw", 22), "hidden": {"expr": "ev_plugged * (ev_kw > 0) == 0"}},
              {"type": "label", "id": "t_ev_kwu", "class": "tu", "text": "kW", "hidden": {"expr": "ev_plugged * (ev_kw > 0) == 0"}},
              {"type": "label", "id": "t_ev_soc", "class": "tv", "text": {"$": "ev_soc", "step": 1, "min": 0, "max": 100}},
              {"type": "label", "class": "tu", "text": "%"},
              {"type": "label", "id": "t_ev_st", "class": "tu", "text": {"$": "ev_plugged", "eq": 1, "then": "plugged in", "else": "unplugged"},
               "hidden": {"expr": "ev_plugged * (ev_kw > 0) == 1"}},
          ]}
nocar_tag = {"type": "label", "id": "t_nocar", "at": [87.5, 72], "text": "No car", "style": {"font": "caption", "color": "#5e5578"},
             "hidden": {"$": "ev_present", "eq": 1}}

heat_tags = [
    tag("t_hp", 74, 67.5, [("v", num("hp_kw")), ("u", "kW")]),
    tag("t_dhw", 60, 69, [("v", {"$": "dhw_t", "step": 1, "min": 0, "max": 99}), ("u", "°C water")]),
]

# ---------------------------------------------------------------- header
tabs = {"type": "row", "gap": "2mm", "align": "center", "children": [
    {"type": "button", "id": "tab_e", "text": "Energy", "height": "8mm", "padding": "2mm",
     "class": ["tab", {"$": "view", "eq": 0, "then": "tab_on"}], "on": {"tap": {"set": {"view": 0}}}},
    {"type": "button", "id": "tab_h", "text": "Heat pump", "height": "8mm", "padding": "2mm",
     "class": ["tab", {"$": "view", "eq": 1, "then": "tab_on"}], "on": {"tap": {"set": {"view": 1}}}},
]}
hero_e = {"type": "row", "id": "hero_e", "gap": "1.5mm", "align": "center", "hidden": {"$": "view", "ne": 0},
          "class": ["hero", {"$": "grid_dir", "eq": -1, "then": "hero_ok", "else": "hero_bad"}],
          "children": [
              {"type": "col", "align": "end", "children": [
                  {"type": "label", "id": "hero_e1", "class": "hcap", "text": {"$": "grid_dir", "eq": -1, "then": "Exporting", "else": "Importing"}},
                  {"type": "label", "id": "hero_e2", "class": "hcap", "text": {"$": "grid_dir", "eq": -1, "then": "to the grid", "else": "from the grid"}}]},
              {"type": "label", "id": "hero_ev", "class": ["hnum", {"$": "grid_dir", "eq": -1, "then": "c_ok", "else": "c_bad"}], "text": num("grid_kw")},
              {"type": "label", "class": "hunit", "text": "kW"}]}
def zone_hero(zid, key, sp, name):
    return {"type": "col", "align": "end", "children": [
        {"type": "row", "gap": 3, "children": [
            {"type": "label", "class": "hcap", "text": name},
            {"type": "label", "id": zid + "_sp", "class": "hsp", "text": {"$": sp, "step": 0.1, "min": 5, "max": 35}}]},
        {"type": "row", "align": "start", "children": [
            {"type": "label", "id": zid, "class": "hnum", "text": {"$": key, "step": 0.1, "min": 0, "max": 50}},
            {"type": "label", "class": "hunit", "text": "°"}]}]}
hero_h = {"type": "row", "id": "hero_h", "gap": "3mm", "align": "center", "hidden": {"$": "view", "ne": 1},
          "class": ["hero", "hero_h"],
          "children": [zone_hero("hero_z1", "z1_t", "z1_sp", "Z1 ground · set"), zone_hero("hero_z2", "z2_t", "z2_sp", "Z2 upper · set")]}
classes.update({
    "hero": {"background-color": P["tag"], "border-radius": 10, "padding": 2, "border-width": 2},
    "hero_ok": {"border-color": P["ok"]},
    "c_ok": {"color": P["ok"]}, "c_bad": {"color": P["bad"]},
    "hero_bad": {"border-color": P["bad"]},
    "hcap": {"font": "caption", "color": "#5e5578"},
    "hsp": {"font": "caption", "color": P["ink"]},
    "hero_h": {"border-color": "#c06a4a"},
    "hnum": {"font": "numeral", "color": P["ink"], "text-align": "end"},
    "hunit": {"font": "title", "color": "#5e5578"},
})
header = {"type": "col", "width": "100%", "height": "100%", "at": [50, 50], "padding": "1.5mm", "children": [
    {"type": "row", "width": "fill", "align": "start", "justify": "space-between",
     "children": [tabs, {"type": "col", "align": "end", "children": [hero_e, hero_h]}]}]}

doc = {
    "lumilang": 1, "id": "monet_house", "classes": classes,
    "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
             "style": {"background-color": P["sky_top"], "gradient-to": P["sky_low"], "gradient-direction": "to-bottom"},
             "children": [
                 sh(sky, "sky"), sh(garden, "garden"), sh(pond, "pond"), sh(lilies, "lilies"), sh(bridge, "bridge"),
                 sh(house + solar + zones, "house"),
                 sh(pylon + inverter + battery + garage + wallbox + heatpump + tank, "devices"),
                 sh(nocar + car + cable, "car"),
                 sh(eflows, "eflows"), sh(hflows, "hflows"),
                 {"type": "box", "id": "etags", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0,
                  "hidden": {"$": "view", "ne": 0}, "children": energy_tags + [ev_tag, nocar_tag]},
                 {"type": "box", "id": "htags", "width": "100%", "height": "100%", "at": [50, 50], "padding": 0,
                  "hidden": {"$": "view", "ne": 1}, "children": heat_tags},
                 header,
             ]},
}

# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "10.5": "#decfc6",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
