#!/usr/bin/env python3
"""Generate lichtenstein_house.lumi.json, the energy house as lichtenstein paints it.

A comic panel: black-outlined primaries, speech bubble readings, a sky of Ben-Day dots as hundreds of boxes in shapes groups.

The painter's own builder; the readings and the example's name come from _art.py.
"""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


K, W, P = "#111111", "#FFFFFF", "#FFFDF4"
Y, R, B = "#FFD91A", "#E2231A", "#1C4FB5"
LB, PINK = "#86BCEA", "#F6A6A0"
G = "#138A36"
WALL, GAR = "#FFF1A8", "#D3E6F8"
SIL, SILE = "#ECE6D8", "#CFC6B2"


def r2(v):
    return round(v, 2)


def poly(pts, cls, **kw):
    n = {"type": "polygon", "at": [50, 50], "width": "100%", "height": "100%",
         "class": cls, "points": [[r2(x), r2(y)] for x, y in pts]}
    n.update(kw)
    return n


def rect(x0, y0, x1, y1, cls, **kw):
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], cls, **kw)


def line(pts, cls, **kw):
    n = {"type": "line", "at": [50, 50], "width": "100%", "height": "100%",
         "class": cls, "points": [[r2(x), r2(y)] for x, y in pts]}
    n.update(kw)
    return n


def dot(x, y, cls, **kw):
    n = {"type": "box", "class": cls, "at": [r2(x), r2(y)]}
    n.update(kw)
    return n


_gid = [0]


def shapes(children, prefix, hidden=None):
    """Chunk children into shapes groups of <= SHAPES_MAX."""
    out = []
    for i in range(0, len(children), _art.SHAPES_MAX):
        _gid[0] += 1
        g = {"type": "shapes", "id": f"{prefix}{_gid[0]}", "width": "100%", "height": "100%",
             "at": [50, 50], "children": children[i:i + _art.SHAPES_MAX]}
        if hidden is not None:
            g["hidden"] = hidden
        out.append(g)
    return out


# ---- arrowheads -------------------------------------------------------------
AX, AY = 1.6, 3.0  # half arrow size in % of the scene (16 px on 480x255)
ARROW = {"r": [[0, 0], [100, 50], [0, 100]], "l": [[100, 0], [0, 50], [100, 100]],
         "d": [[0, 0], [100, 0], [50, 100]], "u": [[50, 0], [100, 100], [0, 100]]}


def arrow(tip, d, cls, hidden, key=None):
    x, y = tip
    if key:
        cls = [cls, {"$": key, "lt": 2, "then": cls + "_t"}, {"$": key, "gt": 6, "then": cls + "_k"}]
    cx, cy = {"r": (x - AX, y), "l": (x + AX, y), "d": (x, y - AY), "u": (x, y + AY)}[d]
    return {"type": "polygon", "class": cls, "at": [r2(cx), r2(cy)], "points": ARROW[d], "hidden": hidden}


def flow(pts, kind, key, hidden):
    """Outline + inner line, thickness stepped by `key` (<2 thin, 2-6 medium, >6 thick)."""
    o, i = f"{kind}o", f"{kind}i"
    return [
        line(pts, [o, {"$": key, "lt": 2, "then": o + "_t"}, {"$": key, "gt": 6, "then": o + "_k"}], hidden=hidden),
        line(pts, [i, {"$": key, "lt": 2, "then": i + "_t"}, {"$": key, "gt": 6, "then": i + "_k"}], hidden=hidden),
    ]


def hx(e):
    return {"expr": e}


# ---- text helpers -----------------------------------------------------------
def bal(id_, at, value, unit, extra=None, hidden=None, cls="bal"):
    kids = [{"type": "label", "id": id_ + "_v", "class": "val", "text": value}]
    if unit:
        kids.append({"type": "label", "class": "unit", "text": unit})
    if extra:
        kids.append({"type": "label", "id": id_ + "_x", "class": "unit", "text": extra})
    n = {"type": "row", "id": id_, "class": cls, "at": at, "gap": 3, "align": "end", "children": kids}
    if hidden is not None:
        n["hidden"] = hidden
    return n


def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}


# =============================================================================
classes = {
    # polygon paints (comic ink: black outline)
    "p_red": {"fill-color": R, "stroke-color": K, "stroke-width": 3},
    "p_yel": {"fill-color": Y, "stroke-color": K, "stroke-width": 3},
    "p_blue": {"fill-color": B, "stroke-color": K, "stroke-width": 3},
    "p_wht": {"fill-color": W, "stroke-color": K, "stroke-width": 3},
    "p_blk": {"fill-color": K, "stroke-color": K, "stroke-width": 1},
    "p_wall": {"fill-color": WALL, "stroke-color": K, "stroke-width": 4},
    "p_gar": {"fill-color": GAR, "stroke-color": K, "stroke-width": 4},
    "p_sil": {"fill-color": SIL, "stroke-color": SILE, "stroke-width": 2},
    "p_hot": {"fill-color": R, "stroke-color": K, "stroke-width": 2},
    # lines
    "l_ink": {"stroke-color": K, "stroke-width": 3},
    "l_ink2": {"stroke-color": K, "stroke-width": 2},
    "l_wht": {"stroke-color": W, "stroke-width": 3},
    "l_sil": {"stroke-color": SILE, "stroke-width": 3},
    "l_blue": {"stroke-color": B, "stroke-width": 2},
    "l_yel": {"stroke-color": Y, "stroke-width": 5},
    # flows: energy (yellow on black), heat (red on black)
    "eo": {"stroke-color": K, "stroke-width": 11, "when": {"wide": {"stroke-width": 15}}},
    "eo_t": {"stroke-width": 7, "when": {"wide": {"stroke-width": 9}}},
    "eo_k": {"stroke-width": 16, "when": {"wide": {"stroke-width": 22}}},
    "ei": {"stroke-color": Y, "stroke-width": 6, "when": {"wide": {"stroke-width": 9}}},
    "ei_t": {"stroke-width": 3, "when": {"wide": {"stroke-width": 4}}},
    "ei_k": {"stroke-width": 11, "when": {"wide": {"stroke-width": 16}}},
    "ho": {"stroke-color": K, "stroke-width": 11, "when": {"wide": {"stroke-width": 15}}},
    "ho_t": {"stroke-width": 7, "when": {"wide": {"stroke-width": 9}}},
    "ho_k": {"stroke-width": 16, "when": {"wide": {"stroke-width": 22}}},
    "hi": {"stroke-color": R, "stroke-width": 6, "when": {"wide": {"stroke-width": 9}}},
    "hi_t": {"stroke-width": 3, "when": {"wide": {"stroke-width": 4}}},
    "hi_k": {"stroke-width": 11, "when": {"wide": {"stroke-width": 16}}},
    "ae_t": {"width": 13, "height": 13, "when": {"wide": {"width": 18, "height": 18}}},
    "ae_k": {"width": 24, "height": 24, "when": {"wide": {"width": 34, "height": 34}}},
    "ae": {"width": 18, "height": 18, "fill-color": Y, "stroke-color": K, "stroke-width": 2,
           "when": {"wide": {"width": 26, "height": 26}}},
    "ah_t": {"width": 13, "height": 13, "when": {"wide": {"width": 18, "height": 18}}},
    "ah_k": {"width": 24, "height": 24, "when": {"wide": {"width": 34, "height": 34}}},
    "ah": {"width": 18, "height": 18, "fill-color": R, "stroke-color": K, "stroke-width": 2,
           "when": {"wide": {"width": 24, "height": 24}}},
    # Ben-Day dots
    "d_sky": {"width": 5, "height": 5, "border-radius": 5, "background-color": LB,
              "when": {"wide": {"width": 7, "height": 7}}},
    "d_red": {"width": 4, "height": 4, "border-radius": 4, "background-color": "#B0140E",
              "when": {"wide": {"width": 6, "height": 6}}},
    "d_wht": {"width": 4, "height": 4, "border-radius": 4, "background-color": W,
              "when": {"wide": {"width": 6, "height": 6}}},
    "d_blue": {"width": 4, "height": 4, "border-radius": 4, "background-color": "#0E2F75",
               "when": {"wide": {"width": 6, "height": 6}}},
    "d_pink": {"width": 5, "height": 5, "border-radius": 5, "background-color": PINK,
               "when": {"wide": {"width": 7, "height": 7}}},
    # round things (px)
    "wheel": {"width": 16, "height": 16, "border-radius": 16, "background-color": K,
              "when": {"wide": {"width": 26, "height": 26}}},
    "hub": {"width": 6, "height": 6, "border-radius": 6, "background-color": W,
            "when": {"wide": {"width": 10, "height": 10}}},
    "wheel_s": {"width": 16, "height": 16, "border-radius": 16, "background-color": SILE,
                "when": {"wide": {"width": 26, "height": 26}}},
    "sun": {"width": 30, "height": 30, "border-radius": 30, "background-color": Y,
            "border-color": K, "border-width": 3, "when": {"wide": {"width": 48, "height": 48}}},
    "fan": {"width": 30, "height": 30, "border-radius": 30, "background-color": GAR,
            "border-color": K, "border-width": 3, "when": {"wide": {"width": 46, "height": 46}}},
    "fan_s": {"width": 30, "height": 30, "border-radius": 30, "background-color": SIL,
              "border-color": SILE, "border-width": 2, "when": {"wide": {"width": 46, "height": 46}}},
    "led": {"width": 6, "height": 6, "border-radius": 6, "background-color": G,
            "when": {"wide": {"width": 9, "height": 9}}},
    "led_on": {"background-color": Y},
    "rays": {"width": 46, "height": 46, "fill-color": R, "stroke-color": K, "stroke-width": 2,
             "when": {"wide": {"width": 74, "height": 74}}},
    "bladeh": {"width": 22, "height": 6, "border-radius": 3, "background-color": K,
               "when": {"wide": {"width": 34, "height": 9}}},
    "bladev": {"width": 6, "height": 22, "border-radius": 3, "background-color": K,
               "when": {"wide": {"width": 9, "height": 34}}},
    "park": {"width": "17%", "height": "16%", "border-color": K, "border-width": 2,
             "border-radius": 4, "background-opacity": 0},
    # widgets
    "bal": {"background-color": W, "border-color": K, "border-width": 2, "border-radius": 8, "padding": 3},
    "val": {"font": "body", "color": K, "text-align": "end"},
    "unit": {"font": "caption", "color": K},
    "tab": {"background-color": W, "border-color": K, "border-width": 2, "color": K, "font": "label",
            "padding": "1mm", "when": {"wide": {"font": "body"}}, "border-radius": 0,
            "while": [{"state": "pressed", "background-color": R, "color": W}]},
    "tab_on": {"background-color": Y, "border-width": 4},
    "tabt": {"color": K, "font": "label", "when": {"wide": {"font": "body"}}},
}

# ---- common scenery ---------------------------------------------------------
sky = []
row = 0
y = 4.0
while y < 46:
    off = 1.25 if row % 2 else 0.0
    x = 1.0 + off
    while x < 99.5:
        sky.append(dot(x, y, "d_sky"))
        x += 2.5
    y += 4.4
    row += 1

scen = []
# sun (top left): red ray burst behind a yellow disc
star = []
for k in range(16):
    rr = 50 if k % 2 == 0 else 26
    a = math.radians(k * 22.5 - 90)
    star.append([r2(50 + rr * math.cos(a)), r2(50 + rr * math.sin(a))])
scen.append({"type": "polygon", "class": "rays", "at": [6.5, 15], "points": star})
scen.append(dot(6.5, 15, "sun"))
# ground band
scen.append(rect(0, 95.5, 100, 100, "p_yel"))
for i in range(25):
    scen.append(dot(2 + i * 4, 97.8, "d_red"))
# garage: body + roof slab
scen.append(rect(2, 51, 26, 95.5, "p_gar"))
scen.append(rect(1, 47, 27, 51, "p_blk"))
# garage interior ben-day dots strip (top band)
for i in range(9):
    scen.append(dot(4.5 + i * 2.5, 54.5, "d_pink"))
# house walls (cutaway interior), slabs, roof, chimney
scen.append(rect(62, 9, 67, 24, "p_red"))
scen.append(rect(36, 35, 72, 95.5, "p_wall"))
scen.append(poly([(32.5, 35.5), (54, 5), (75.5, 35.5)], "p_red"))
scen.append(line([(39, 32), (54, 10), (69, 32)], "l_wht"))
scen.append(rect(36, 62.5, 72, 65.5, "p_blk"))
scen.append(rect(36, 92.5, 72, 95.5, "p_blk"))
# roof Ben-Day shading: white dots along the right slope
for i in range(7):
    t = 0.2 + i * 0.1
    scen.append(dot(54 + 21.5 * t - 1.5, 5 + 30.5 * t + 1.5, "d_wht"))

# ---- energy devices (full) and their silhouettes ----------------------------
def pylon(sil):
    c = "l_sil" if sil else "l_ink"
    return [
        line([(93, 95.5), (96, 20), (99, 95.5)], c),
        line([(91.5, 28), (100, 28)], c),
        line([(92.5, 38), (99.5, 38)], c),
        line([(94, 70), (98.3, 52), (94.8, 52), (98.7, 80)], c),
    ]


PANEL = [(38.25, 27.75), (45.6, 17.6), (47.1, 21.4), (39.7, 31.55)]


def panel(sil):
    if sil:
        return [poly(PANEL, "p_sil")]
    out = [poly(PANEL, "p_blue")]
    for t in (0.33, 0.66):
        a = (38.25 + (45.6 - 38.25) * t, 27.75 + (17.6 - 27.75) * t)
        b = (a[0] + 1.48, a[1] + 3.8)
        out.append(line([a, b], "l_wht"))
    out.append(line([(38.97, 29.65), (46.35, 19.5)], "l_wht"))
    return out


def inverter(sil):
    if sil:
        return [rect(37.5, 48, 43.5, 60, "p_sil")]
    return [rect(37.5, 48, 43.5, 60, "p_wht"),
            line([(38.6, 54), (39.4, 51.5), (40.2, 54), (41, 56.5), (41.8, 54), (42.4, 52.5)], "l_blue"),
            rect(39, 57.5, 42, 58.5, "p_blk")]


def tv(sil):
    if sil:
        return [rect(58.5, 47, 67.5, 58, "p_sil"), rect(62, 58, 64, 61, "p_sil")]
    return [rect(62.2, 58, 63.8, 61.5, "p_blk"),
            rect(58.5, 47, 67.5, 58, "p_blk"),
            rect(59.5, 49, 66.5, 56, "p_blue"),
            line([(60.5, 54.5), (63, 50)], "l_wht"),
            line([(62, 55), (64, 51.5)], "l_wht")]


BAT = (37.5, 71, 43.5, 91)


def battery(sil):
    x0, y0, x1, y1 = BAT
    if sil:
        return [rect(39.3, 69, 41.7, 71, "p_sil"), rect(x0, y0, x1, y1, "p_sil")]
    return [rect(39.3, 69, 41.7, 71.5, "p_blk")]


def wallbox(sil):
    if sil:
        return [rect(22, 65, 25, 77, "p_sil")]
    return [rect(22, 65, 25, 77, "p_blue"), rect(23, 67, 24, 70, "p_wht")]


def car_body(cls, sil=False):
    body = [(3.5, 91.5), (3.5, 86.5), (5.5, 85), (8.5, 84.5), (10.5, 79.5), (16, 79.5),
            (18.5, 84.5), (21, 85.5), (21.5, 88), (21, 91.5)]
    out = [poly(body, cls)]
    if not sil:
        out += [poly([(9.6, 84.3), (11.2, 81), (13, 81), (13, 84.3)], "p_blue"),
                poly([(14, 84.3), (14, 81), (15.4, 81), (17.2, 84.3)], "p_blue"),
                line([(5, 87.3), (19.5, 87.3)], "l_wht"),
                rect(19.8, 86, 21.3, 87.6, "p_yel")]
    return out


def car_wheels(sil=False):
    if sil:
        return [dot(7.5, 91.5, "wheel_s"), dot(17, 91.5, "wheel_s")]
    return [dot(7.5, 91.5, "wheel"), dot(17, 91.5, "wheel"), dot(7.5, 91.5, "hub"), dot(17, 91.5, "hub")]


def heatpump(sil):
    if sil:
        return [rect(79, 68, 89.5, 95.5, "p_sil"), dot(84.25, 78, "fan_s")]
    out = [rect(79, 68, 89.5, 95.5, "p_wht"), dot(84.25, 78, "fan"),
           dot(84.25, 78, "bladeh"), dot(84.25, 78, "bladev")]
    for i in range(4):
        out.append(line([(80.5, 87 + i * 2), (88, 87 + i * 2)], "l_ink2"))
    return out


TANK = (62.5, 70, 69, 91.5)


def tank(sil):
    x0, y0, x1, y1 = TANK
    if sil:
        return [rect(x0, y0, x1, y1, "p_sil")]
    return [rect(x0, y0, x1, y1, "p_blue"), rect(x0, y0, x1, 80, "p_red"),
            dot(64, 74, "d_wht"), dot(66.5, 76.5, "d_wht"), dot(64, 79, "d_wht"),
            dot(66.5, 84, "d_blue"), dot(64, 87, "d_blue")]


# ---- energy group -----------------------------------------------------------
E_HID = {"$": "view", "ne": 0}
H_HID = {"$": "view", "ne": 1}

e_shapes = []
e_shapes += heatpump(True) + tank(True)          # heat devices as quiet silhouettes
e_shapes.append(poly([(28, 15), (32, 15), (37.6, 24.5)], "p_wht", hidden={"$": "pv_kw", "lt": 0.05}))
e_shapes += pylon(False) + panel(False) + inverter(False) + tv(False) + battery(False) + wallbox(False)
# flows
e_shapes += flow([(40.5, 31.5), (40.5, 46)], "e", "pv_kw", {"$": "pv_kw", "lt": 0.05})
e_shapes.append(arrow((40.5, 47.5), "d", "ae", {"$": "pv_kw", "lt": 0.05}, "pv_kw"))
e_shapes += flow([(43.5, 54), (57, 54)], "e", "inv_kw", {"$": "inv_kw", "lt": 0.05})
e_shapes.append(arrow((58.3, 54), "r", "ae", {"$": "inv_kw", "lt": 0.05}, "inv_kw"))
e_shapes += flow([(40.5, 60), (40.5, 68.5)], "e", "bat_kw", {"$": "bat_kw", "lt": 0.05})
e_shapes.append(arrow((40.5, 68.8), "d", "ae", hx("(bat_dir > 0.5) * (bat_kw >= 0.05) < 1"), "bat_kw"))
e_shapes.append(arrow((40.5, 60.2), "u", "ae", hx("(bat_dir < -0.5) * (bat_kw >= 0.05) < 1"), "bat_kw"))
e_shapes += flow([(72, 51), (93.4, 51)], "e", "grid_kw", {"$": "grid_kw", "lt": 0.05})
e_shapes.append(arrow((72.3, 51), "l", "ae", hx("(grid_dir > 0.5) * (grid_kw >= 0.05) < 1"), "grid_kw"))
e_shapes.append(arrow((93.4, 51), "r", "ae", hx("(grid_dir < -0.5) * (grid_kw >= 0.05) < 1"), "grid_kw"))
EVC = "ev_present * ev_plugged * (ev_kw >= 0.05) < 1"
e_shapes += flow([(36, 71), (27.2, 71)], "e", "ev_kw", hx(EVC))
e_shapes.append(arrow((25.3, 71), "l", "ae", hx(EVC), "ev_kw"))

# car: four states
car = []
car.append({"type": "box", "class": "park", "at": [12.5, 86.5], "hidden": {"$": "ev_present", "eq": 1}})
CARH = {"$": "ev_present", "eq": 0}
car += [dict(n, hidden=CARH) for n in car_body("p_red") + car_wheels()]
# cable: plugged (wallbox -> charge port) or hanging on the wallbox
car.append(line([(23.5, 77), (23.5, 81), (21.4, 86.8)],
                ["l_ink", {"$": "ev_kw", "ge": 0.05, "then": "l_yel"}], hidden=hx("ev_present * ev_plugged < 1")))
car.append(line([(23.5, 77), (24.2, 84), (25, 84), (25.2, 79)], "l_ink", hidden=hx("ev_present * ev_plugged > 0")))
car.append(dot(23.5, 72, ["led", {"$": "ev_kw", "ge": 0.05, "then": "led_on"}]))

# battery as a widget (fill level follows bat_pct), with comic shading
bat_w = {"type": "box", "id": "bat", "at": [40.5, 81], "width": "6%", "height": "20%",
         "style": {"background-color": W, "border-color": K, "border-width": 3, "border-radius": 3, "clip": True},
         "children": [
             {"type": "box", "id": "bat_fill", "width": "fill", "height": {"expr": "bat_pct * 1%"},
              "at": {"x": 50, "y": {"expr": "100 - bat_pct / 2"}},
              "style": {"background-color": B}},
             {"type": "shapes", "id": "bat_dots", "width": "100%", "height": "100%", "at": [50, 50],
              "children": [dot(75, 12 + i * 11, "d_blue") for i in range(8)] +
                          [{"type": "box", "at": [28, 50], "width": "12%", "height": "84%",
                            "style": {"background-color": W, "opacity": 70}}]},
         ]}

e_labels = [
    # solar: ZAP! balloon with a tail toward the panel
    {"type": "row", "id": "pv", "class": "bal", "at": [25.5, 13], "gap": 3, "align": "end",
     "hidden": {"$": "pv_kw", "lt": 0.05},
     "children": [{"type": "label", "class": "val", "style": {"color": R, "font": "title"}, "text": "ZAP!"},
                  {"type": "label", "id": "pv_v", "class": "val", "text": num("pv_kw", 0, 99.9)},
                  {"type": "label", "class": "unit", "text": "kW"}]},
    {"type": "row", "id": "pv0", "class": "bal", "at": [25.5, 13], "gap": 3, "align": "end",
     "hidden": {"$": "pv_kw", "ge": 0.05},
     "children": [{"type": "label", "class": "val", "text": "0.0"}, {"type": "label", "class": "unit", "text": "kW  zzz"}]},
    bal("inv", [49, 40], num("inv_kw", 0, 99.9), "kW"),
    bal("home", [64.5, 41], num("home_kw", 0, 99.9), "kW"),
    bal("bsoc", [50.5, 76], num("bat_pct", 0, 100, 1), "%"),
    bal("bkw", [51, 85.5], num("bat_kw", 0, 99.9), "kW",
        None),
    # EV
    bal("evkw", [13, 60], num("ev_kw", 0, 99.9), "kW", hidden=hx(EVC)),
    {"type": "label", "id": "evst", "class": ["unit", "bal"], "at": [13, 60], "style": {"font": "label"},
     "text": {"$": "ev_plugged", "eq": 1, "then": "Plugged in", "else": "Not plugged"},
     "hidden": hx("ev_present * (ev_plugged * (ev_kw >= 0.05) < 1) < 1")},
    bal("evsoc", [13, 71.5], num("ev_soc", 0, 100, 1), "%", hidden={"$": "ev_present", "eq": 0}),
    {"type": "label", "id": "nocar", "at": [12.5, 86.5], "text": "No car",
     "style": {"font": "caption", "color": K}, "hidden": {"$": "ev_present", "eq": 1}},
]

energy = {"type": "box", "id": "g_energy", "width": "100%", "height": "100%", "at": [50, 50],
          "hidden": E_HID,
          "children": shapes(e_shapes, "es") + shapes(car, "ec") + [bat_w] + e_labels}

# ---- heat group -------------------------------------------------------------
h_shapes = []
h_shapes += pylon(True) + panel(True) + inverter(True) + tv(True) + battery(True) + wallbox(True)
h_shapes += [dict(n, hidden=CARH) for n in car_body("p_sil", True) + car_wheels(True)]
h_shapes += heatpump(False) + tank(False)


def slab(y0, y1, key):
    out = [rect(36.3, y0, 71.7, y1, "p_hot", hidden={"$": key, "eq": 0})]
    for i in range(14):
        out.append(dot(38 + i * 2.5, (y0 + y1) / 2, "d_wht", hidden={"$": key, "eq": 0}))
    return out


h_shapes += slab(62.5, 65.5, "z2_on") + slab(92.5, 95.5, "z1_on")
Z2 = "hp_on * z2_on < 1"
Z1 = "hp_on * z1_on < 1"
DH = "hp_on * dhw_on < 1"
h_shapes += flow([(79, 73), (75.5, 73), (75.5, 59.5), (71.5, 59.5)], "h", "hp_kw", hx(Z2))
h_shapes.append(arrow((70, 59.5), "l", "ah", hx(Z2), "hp_kw"))
h_shapes += flow([(79, 81), (71.5, 81)], "h", "hp_kw", hx(DH))
h_shapes.append(arrow((69.3, 81), "l", "ah", hx(DH), "hp_kw"))
h_shapes += flow([(79, 90), (75, 90)], "h", "hp_kw", hx(Z1))
h_shapes.append(arrow((73, 90), "l", "ah", hx(Z1), "hp_kw"))


def zone(id_, at, sp):
    return {"type": "row", "id": id_, "class": "bal", "at": at, "gap": 3, "align": "end", "children": [
        {"type": "label", "id": id_ + "_v", "class": "val", "text": num(sp, 0, 99.9)},
        {"type": "label", "class": "unit", "text": "°C set"}]}


h_labels = [
    zone("z2", [54, 41.5], "z2_sp"),
    zone("z1", [53, 70], "z1_sp"),
    {"type": "col", "id": "dhw", "class": "bal", "at": [53, 84], "gap": 0, "align": "center", "children": [
        {"type": "row", "gap": 3, "align": "end", "children": [
            {"type": "label", "id": "dhw_v", "class": "val", "text": num("dhw_t", 0, 99, 1)},
            {"type": "label", "class": "unit", "text": "°C"}]},
        {"type": "label", "class": "unit", "text": "hot water"}]},
    bal("hp", [86.3, 62], num("hp_kw", 0, 99.9), {"$": "hp_on", "eq": 1, "then": "kW", "else": "kW off"}),
]

heat = {"type": "box", "id": "g_heat", "width": "100%", "height": "100%", "at": [50, 50],
        "hidden": H_HID, "children": shapes(h_shapes, "hs") + h_labels}

# ---- header -----------------------------------------------------------------
def tab(id_, text, v, w, ww):
    return {"type": "row", "id": id_, "height": "8mm", "width": w, "when": {"wide": {"width": ww}}, "align": "center", "justify": "center",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [{"type": "label", "text": text, "class": "tabt"}]}


burst = []
for k in range(16):
    rr = 50 if k % 2 == 0 else 34
    a = math.radians(k * 22.5 - 90)
    burst.append([r2(50 + rr * math.cos(a)), r2(50 + rr * math.sin(a))])


def hero_grid(id_, word, sub, color, hidden):
    return {"type": "row", "id": id_, "gap": 4, "align": "center", "hidden": hidden, "children": [
        {"type": "col", "gap": 0, "align": "end", "children": [
            {"type": "label", "text": word, "style": {"font": "title", "color": color}},
            {"type": "label", "text": sub, "style": {"font": "caption", "color": K}}]},
        {"type": "label", "id": id_ + "_v", "text": num("grid_kw", 0, 99.9),
         "style": {"font": "numeral", "color": color, "text-align": "end"}},
        {"type": "label", "text": "kW", "style": {"font": "body", "color": color}}]}


hero_e = {"type": "box", "id": "hero_e", "width": "fill", "height": "fill", "hidden": E_HID, "children": [
    {"type": "shapes", "id": "burst", "width": "100%", "height": "100%", "at": [50, 50],
     "hidden": {"$": "grid_dir", "lt": 1},
     "children": [{"type": "polygon", "at": [50, 50], "width": "100%", "height": "100%",
                   "class": "p_yel", "points": [[2, 50], [10, 8], [24, 30], [38, 0], [50, 24], [64, 2],
                                                [74, 26], [92, 6], [88, 36], [100, 50], [88, 64],
                                                [94, 96], [72, 76], [50, 100], [30, 76], [8, 92]]}]},
    {"type": "box", "id": "hero_eb", "width": "fill", "height": "fill", "children": [
        dict(hero_grid("imp", "Importing", "from the grid", R, {"$": "grid_dir", "lt": 1}), at=[50, 50]),
        dict(hero_grid("exp", "Exporting", "to the grid", G, {"$": "grid_dir", "gt": -1}), at=[50, 50]),
        dict(hero_grid("idl", "Balanced", "with the grid", K, {"$": "grid_dir", "ne": 0}), at=[50, 50]),
    ]}]}


def zt(id_, key, name):
    return {"type": "col", "gap": 0, "align": "end", "children": [
        {"type": "label", "text": name + " °C", "style": {"font": "caption", "color": K}},
        {"type": "label", "id": id_, "text": num(key, 0, 99.9), "style": {"font": "numeral", "color": B}}]}


hero_h = {"type": "row", "id": "hero_h", "width": "fill", "height": "fill", "gap": "4mm", "align": "center",
          "justify": "end", "hidden": H_HID,
          "children": [zt("z1t", "z1_t", "Ground"), zt("z2t", "z2_t", "Upstairs")]}

header = {"type": "row", "id": "header", "width": "fill", "height": 76, "gap": "2mm", "align": "center",
          "padding": "1mm",
          "children": [tab("tab_e", "Energy", 0, "12mm", "17mm"), tab("tab_h", "Heat pump", 1, "18mm", "23mm"),
                       {"type": "box", "id": "hero", "width": "fill", "height": "fill",
                        "children": [dict(hero_e, at=[50, 50], width="100%", height="100%"),
                                     dict(hero_h, at=[50, 50], width="100%", height="100%")]}]}

scene = {"type": "box", "id": "scene", "width": "fill", "height": "fill",
         "style": {"background-color": W, "border-color": K, "border-width": 4, "clip": True},
         "children": shapes(sky, "sky") + shapes(scen, "sc") + [energy, heat]}

doc = {"lumilang": 1, "id": "lichtenstein_house", "classes": classes,
       "root": {"type": "col", "id": "page", "width": "fill", "height": "fill", "padding": "1mm", "gap": "1mm",
                "style": {"background-color": P}, "children": [header, scene]}}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
