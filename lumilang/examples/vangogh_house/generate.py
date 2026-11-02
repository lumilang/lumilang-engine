#!/usr/bin/env python3
"""Generate vangogh_house.lumi.json, the energy house as vangogh paints it.

The Starry Night over the Yellow House: swirls as lines, flows whose stroke thickens with their power.

The painter's own builder; the readings and the example's name come from _art.py.
"""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


# ---------------- palette (pre-mixed, post-impressionist) ----------------
C = dict(
    ultra="#132a6e", ultra_dk="#0b1a4e", cobalt="#2b54b0", cobalt_lt="#4f7fd0",
    sky_pale="#9cc0ea", sky_white="#dbe8f2", star_core="#fbe98a", star_ring="#e9c84a",
    star_halo="#3e68bf", moon="#f4b42c", moon_halo="#d6c45a",
    hill="#22407c", hill_lt="#35589a", wheat="#d8a62a", wheat_dk="#a8741a",
    wheat_lt="#f1cf55", grass="#5d8a3a", path="#c9a45c",
    cyp="#0e2a1c", cyp2="#1f4a2c", cyp3="#3a6a3c",
    house="#f2c53c", house_dk="#c08f1c", roof="#c4572b", roof_dk="#933d1c",
    shutter="#2f8a4f", glass="#2a3f7a", door="#2b7a48",
    garage="#e4a06a", garage_dk="#b06a3a", garage_roof="#9c4628", interior="#231f3c",
    shed="#b98a52", shed_dk="#7f5a30", shed_roof="#8a3f22",
    pole="#5a3a1e", pv="#1d3a8c", pv_lt="#6f95dc",
    flow="#f8dc4a", heat="#ff8a3a", under="#0b1640",
    tag="#0b1640", tag_line="#e9c84a", txt="#fdf3c4", txt2="#a9c6ec",
    sil="#4a5880", sil_dk="#36426a", sil_lt="#6a78a0",
    dev="#e8e2c8", led="#57d17a", car="#2e8a96", car_dk="#1d5f6a", wheel="#14142a",
    warm="#ffb347", dim="#3a5384",
)

def Y(y):
    """Vertical squeeze of the scene: leaves a ground strip for the bottom readings, field still reaches the edge."""
    return 100 if y >= 99.9 else round(y * 0.95, 2)

def r2(v):
    return round(v + 0.0, 2)

def bbox(pts, minspan=1.0):
    xs = [p[0] for p in pts]; ys = [p[1] for p in pts]
    x0, y0 = min(xs), min(ys)
    w = max(minspan, math.ceil(max(xs) - x0 - 1e-9)); h = max(minspan, math.ceil(max(ys) - y0 - 1e-9))
    w, h = int(w), int(h)
    if max(xs) - x0 < minspan: x0 = (min(xs) + max(xs)) / 2 - w / 2
    if max(ys) - y0 < minspan: y0 = (min(ys) + max(ys)) / 2 - h / 2
    local = [[r2((x - x0) / w * 100), r2((y - y0) / h * 100)] for x, y in pts]
    return dict(at=[r2(x0 + w / 2), r2(y0 + h / 2)], width=f"{w}%", height=f"{h}%"), local

def strokes(pts, color, w):
    """A long brushstroke as chained segments of at most 16 points (the line limit)."""
    out, i = [], 0
    while i < len(pts) - 1:
        out.append(line(pts[i:i + 16], color, w)); i += 15
    return out

def line(pts, color=None, w=None, cls=None, hidden=None):
    b, local = bbox([[x, Y(y)] for x, y in pts])
    n = {"type": "line", **b, "points": local}
    if cls: n["class"] = cls
    if color: n["style"] = {"stroke-color": C.get(color, color), "stroke-width": w or 2}
    if hidden is not None: n["hidden"] = hidden
    return n

def poly(pts, color, cls=None, hidden=None, stroke=None):
    b, local = bbox([[x, Y(y)] for x, y in pts])
    n = {"type": "polygon", **b, "points": local}
    if cls: n["class"] = cls
    else:
        n["style"] = {"fill-color": C.get(color, color)}
        if stroke: n["style"].update(**{"stroke-color": C[stroke[0]]}, **{"stroke-width": stroke[1]})
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, color=None, radius=None, cls=None, hidden=None):
    y0, y1 = Y(y0), Y(y1)
    w = max(1, round(x1 - x0)); h = max(1, round(y1 - y0))
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)], "width": f"{w}%", "height": f"{h}%"}
    if cls: n["class"] = cls
    else:
        n["style"] = {"background-color": C.get(color, color)}
        if radius is not None: n["style"]["border-radius"] = radius
    if hidden is not None: n["hidden"] = hidden
    return n

def group(gid, children, hidden=None, at=(50, 50), w="100%", h="100%", when=None):
    assert len(children) <= _art.SHAPES_MAX, (gid, len(children))
    g = {"type": "shapes", "id": gid, "width": w, "height": h, "at": list(at), "children": children}
    if hidden is not None: g["hidden"] = hidden
    if when: g["when"] = when
    return g

def wave(x0, x1, y, amp, n, phase=0.0, tilt=0.0):
    return [[x0 + (x1 - x0) * i / (n - 1), y + amp * math.sin(phase + i * math.pi * 2 / (n - 1) * 1.0) + tilt * i / (n - 1)] for i in range(n)]

def spiral(cx, cy, rx, ry, turns=1.6, n=40, start=0.0, shrink=0.75):
    pts = []
    for i in range(n):
        t = i / (n - 1)
        a = start + t * turns * 2 * math.pi
        k = 1 - shrink * t
        pts.append([cx + rx * k * math.cos(a), cy + ry * k * math.sin(a)])
    return pts

def roundel(gid, at, px, rings, hidden=None, wide=1.6):
    """A px-sized square shapes group of concentric circles: stays round on every board."""
    kids = []
    for frac, color, dx, dy in rings:
        s = int(round(frac))
        kids.append({"type": "box", "at": [50 + dx, 50 + dy], "width": f"{s}%", "height": f"{s}%",
                     "style": {"background-color": C.get(color, color), "border-radius": 400}})
    return group(gid, kids, hidden=hidden, at=[at[0], Y(at[1])], w=px, h=px,
                 when={"wide": {"width": int(px * wide), "height": int(px * wide)}})

# ---------------- flows ----------------
def tclass(key, base):
    # thin < 2 kW, medium 2..6 kW, thick > 6 kW
    return [base, {"$": key, "gt": 2, "then": base + "_m"}, {"$": key, "gt": 6, "then": base + "_t"}]

def flow(pts, key, kind="flow", hidden=None):
    return [line(pts, cls=tclass(key, "u"), hidden=hidden), line(pts, cls=tclass(key, kind), hidden=hidden)]

def arrow(tip, direction, kind="flow", hidden=None, size=(2.6, 5.2)):
    x, y = tip; w, h = size
    if direction == "r": pts = [[x, y], [x - w, y - h / 2], [x - w, y + h / 2]]
    elif direction == "l": pts = [[x, y], [x + w, y - h / 2], [x + w, y + h / 2]]
    elif direction == "d": pts = [[x, y], [x - h / 2.6, y - w * 1.9], [x + h / 2.6, y - w * 1.9]]
    else: pts = [[x, y], [x - h / 2.6, y + w * 1.9], [x + h / 2.6, y + w * 1.9]]
    return poly(pts, None, cls="a_" + kind, hidden=hidden)

def lt(k): return {"expr": k}

# ---------------- reading tags ----------------
def tag(tid, at, parts, hidden=None):
    kids = []
    for p in parts:
        if isinstance(p, tuple):  # bound value
            key, lo, hi, step = p
            kids.append({"type": "label", "id": f"{tid}_{key}", "class": "v",
                         "text": {"$": key, "min": lo, "max": hi, "step": step}})
        else:
            kids.append({"type": "label", "class": "u", "text": p})
    n = {"type": "row", "id": tid, "class": "tag", "at": [at[0], r2(Y(at[1]))], "children": kids}
    if hidden is not None: n["hidden"] = hidden
    return n

# =====================================================================
# SCENERY (always drawn)
# =====================================================================
sky_strokes = []
# long wind bands across the sky, three blues
bands = [
    (0, 100, 30, 2.2, 0.0, "cobalt", 6), (5, 95, 22, 2.5, 1.2, "cobalt_lt", 4),
    (0, 70, 40, 2.0, 2.4, "cobalt", 5), (30, 100, 44, 1.8, 0.6, "hill_lt", 4),
    (10, 60, 13, 2.0, 0.3, "sky_pale", 3), (55, 100, 6, 1.6, 2.0, "cobalt_lt", 4),
    (0, 45, 6, 1.6, 1.0, "cobalt", 4), (20, 90, 35, 1.5, 1.7, "sky_pale", 2),
    (40, 100, 16, 2.0, 2.9, "cobalt", 5), (0, 35, 18, 1.8, 0.8, "cobalt_lt", 3),
]
for x0, x1, y, a, ph, col, w in bands:
    sky_strokes.append(line(wave(x0, x1, y, a, 16, ph), col, w))
# the great swirl (two interlocking spirals, as in The Starry Night)
sky_strokes += strokes(spiral(56, 22, 10, 9, turns=1.7, start=3.3), "sky_pale", 5)
sky_strokes += strokes(spiral(56, 22, 13, 12, turns=1.2, start=0.4, shrink=0.4), "cobalt_lt", 4)
sky_strokes += strokes(spiral(56, 22, 6, 5.5, turns=1.4, start=1.0), "sky_white", 3)
sky_strokes += strokes(spiral(40, 26, 7, 6.5, turns=1.3, start=0.2), "sky_pale", 4)
sky_strokes += strokes(spiral(40, 26, 4, 3.6, turns=1.2, start=3.0), "sky_white", 2)
# a long comet-like curl from the swirl to the left
sky_strokes.append(line([[46, 30], [38, 34], [28, 34], [20, 30], [16, 24], [20, 19], [26, 19], [28, 23]], "sky_pale", 3))
sky_strokes.append(line([[66, 30], [74, 34], [82, 33], [88, 28]], "sky_pale", 3))

hills = [
    poly([[0, 58], [12, 52], [26, 55], [40, 50], [56, 54], [72, 49], [88, 53], [100, 50], [100, 64], [0, 64]], "hill"),
    line([[0, 56], [12, 52.5], [26, 55.5], [40, 51], [56, 54.5], [72, 50], [88, 53.5], [100, 51]], "hill_lt", 3),
    line([[4, 59], [20, 57], [38, 58], [60, 57]], "cobalt", 3),
]
field = [
    poly([[0, 62], [20, 60], [45, 62], [70, 60], [100, 62], [100, 100], [0, 100]], "wheat"),
    poly([[0, 86], [30, 88], [60, 86], [100, 89], [100, 100], [0, 100]], "wheat_dk"),
    rect(9, 87.5, 100, 90.5, "path"),
]
for x0, y0, ph, col in ([
        (2, 66, 0.0, "wheat_lt"), (22, 64, 1.0, "wheat_dk"), (58, 65, 2.0, "wheat_lt"), (80, 66, 0.5, "wheat_dk"),
        (2, 74, 1.5, "wheat_dk"), (84, 75, 2.5, "wheat_lt"), (4, 94, 0.4, "wheat_lt"), (30, 95, 1.9, "wheat_lt"),
        (56, 94, 0.9, "wheat"), (78, 96, 2.2, "wheat_lt"), (88, 84, 1.3, "grass"), (60, 61.5, 0.2, "grass")]):
    field.append(line(wave(x0, x0 + 16, y0, 1.2, 6, ph, tilt=-1.0), col, 3))

def cypress(cx, base, top, wdt):
    # a flame: wide at the foot, licking up into the sky, plus three inner strokes
    lft = [[cx - wdt * 0.5, base], [cx - wdt * 0.55, base - (base - top) * 0.25], [cx - wdt * 0.42, base - (base - top) * 0.5],
           [cx - wdt * 0.3, base - (base - top) * 0.72], [cx - wdt * 0.12, base - (base - top) * 0.9], [cx, top]]
    rgt = [[cx + wdt * 0.15, base - (base - top) * 0.88], [cx + wdt * 0.35, base - (base - top) * 0.7],
           [cx + wdt * 0.42, base - (base - top) * 0.48], [cx + wdt * 0.5, base - (base - top) * 0.25], [cx + wdt * 0.45, base]]
    pts = lft + rgt
    kids = [poly(pts, "cyp")]
    h = base - top
    kids.append(line([[cx - wdt * 0.3, base - 2], [cx - wdt * 0.36, base - h * 0.3], [cx - wdt * 0.22, base - h * 0.6], [cx - wdt * 0.05, base - h * 0.85], [cx + wdt * 0.02, top + 3]], "cyp2", 4))
    kids.append(line([[cx + wdt * 0.25, base - 3], [cx + wdt * 0.3, base - h * 0.35], [cx + wdt * 0.15, base - h * 0.62], [cx, base - h * 0.8]], "cyp3", 3))
    kids.append(line([[cx - wdt * 0.05, base - 4], [cx + wdt * 0.05, base - h * 0.4], [cx - wdt * 0.1, base - h * 0.7]], "cyp2", 3))
    kids.append(line([[cx - wdt * 0.42, base - h * 0.2], [cx - wdt * 0.2, base - h * 0.42], [cx - wdt * 0.32, base - h * 0.55]], "cyp3", 2))
    return kids

# Yellow House (x 31..55), shed (x 10..21), garage (x 60..82), pole (x 93)
HX0, HX1, HY_UP, HY_GR, HY_BOT = 31, 55, 41, 63, 88
house = [
    rect(HX0, HY_UP, HX1, HY_BOT, "house"),
    line([[HX0, HY_GR], [HX1, HY_GR]], "house_dk", 3),
    line([[HX0 + 1, HY_UP + 6], [HX0 + 4, HY_UP + 3], [HX0 + 8, HY_UP + 5]], "#f7d86a", 3),  # wall brushwork
    line([[HX1 - 9, HY_GR + 14], [HX1 - 6, HY_GR + 11], [HX1 - 2, HY_GR + 13]], "#f7d86a", 3),
    poly([[HX0 - 1.5, HY_UP + 0.5], [HX0 + 2, 33], [HX1 - 2, 33], [HX1 + 1.5, HY_UP + 0.5]], "roof"),
    line([[HX0 - 1.5, HY_UP + 0.5], [HX1 + 1.5, HY_UP + 0.5]], "roof_dk", 3),
    rect(HX1 - 6, 28, HX1 - 4, 34, "roof_dk"),  # chimney
]
# upper floor: three windows with green shutters
for wx in (35.5, 43, 50.5):
    house += [rect(wx - 3.2, 43, wx - 1.8, 53, "shutter"), rect(wx + 1.8, 43, wx + 3.2, 53, "shutter"),
              rect(wx - 1.8, 43, wx + 1.8, 53, "glass")]
# ground floor: green door, two shop windows, a dark doorway on the right (hot-water room)
house += [rect(33, 70, 37, 87, "door"), rect(39, 70, 45, 79, "glass"),
          rect(38.5, 79, 45.5, 80.5, "shutter"), rect(47, 68, 54, 87, "interior")]

shed = [
    rect(10, 50, 21, 88, "shed"),
    poly([[9, 51], [22, 47], [22, 49.5], [9, 53.5]], "shed_roof"),
    line([[11, 58], [14, 56], [17, 57.5]], "shed_dk", 2),
    line([[11.5, 84], [15, 82.5], [19, 84]], "shed_dk", 2),
]
garage = [
    rect(60, 54, 82, 88, "garage"),
    poly([[59, 55], [83, 55], [83, 51.5], [59, 51.5]], "garage_roof"),
    rect(62.5, 62, 79.5, 88, "interior"),
    line([[61, 58], [65, 57], [70, 58.5]], "garage_dk", 2),
    line([[74, 59], [78, 57.5], [81, 59]], "garage_dk", 2),
]
pole = [
    rect(92.4, 30, 93.6, 89, "pole"),
    rect(89, 33, 97, 34.6, "pole"),
    rect(89.2, 31, 90, 33, "sky_white"), rect(96, 31, 96.8, 33, "sky_white"),
    line([[93, 88], [90, 89.5]], "pole", 2), line([[93, 88], [96, 89.5]], "pole", 2),
]

# device silhouettes (always present; each view overlays its own devices in full colour)
SIL_DEV = [
    rect(12.5, 57, 18.5, 66, "sil", radius=2),            # inverter
    rect(12.5, 72, 18.5, 86, "sil", radius=2),            # battery
    rect(63.5, 70, 66, 77, "sil", radius=2),              # wallbox
    rect(23, 74, 30, 87.5, "sil", radius=2),              # heat pump
    rect(49, 69, 52.5, 86, "sil", radius=6),              # hot-water tank
]
PV_PTS = [[HX0 + 3, 39.5], [HX0 + 5.5, 34.5], [HX1 - 8, 34.5], [HX1 - 5.5, 39.5]]

def pv_panels(colour, grid):
    kids = [poly(PV_PTS, colour)]
    for t in (0.33, 0.66):
        x0 = PV_PTS[0][0] + (PV_PTS[3][0] - PV_PTS[0][0]) * t
        kids.append(line([[x0, 39.3], [x0 + 2.5, 34.7]], grid, 1))
    kids.append(line([[HX0 + 4.3, 37], [HX1 - 6.8, 37]], grid, 1))
    return kids

# stars and moon: px-sized roundels, round on every board
stars = [
    roundel("star1", [20, 11], 22, [(100, "star_halo", 0, 0), (62, "star_ring", 0, 0), (34, "star_core", 0, 0)]),
    roundel("star2", [33, 6], 16, [(100, "star_halo", 0, 0), (60, "star_ring", 0, 0), (32, "star_core", 0, 0)]),
    roundel("star3", [72, 9], 18, [(100, "star_halo", 0, 0), (60, "star_ring", 0, 0), (32, "star_core", 0, 0)]),
    roundel("star4", [47, 6], 14, [(100, "star_halo", 0, 0), (58, "star_ring", 0, 0), (30, "star_core", 0, 0)]),
    roundel("star5", [29.5, 31], 12, [(100, "star_halo", 0, 0), (55, "star_ring", 0, 0), (30, "star_core", 0, 0)]),
    roundel("star6", [12, 21], 12, [(100, "star_halo", 0, 0), (55, "star_ring", 0, 0), (30, "star_core", 0, 0)]),
    roundel("moon", [89, 14], 42, [(100, "star_halo", 0, 0), (80, "cobalt_lt", 0, 0), (62, "moon_halo", 0, 0),
                                    (44, "moon", 0, 0), (36, "moon_halo", 7, -5)]),
]

# =====================================================================
# ENERGY VIEW (hidden unless view == 0)
# =====================================================================
inv_live = [
    rect(12.5, 57, 18.5, 66, "dev", radius=2), rect(13.5, 58.5, 17.5, 61, "ultra"),
    rect(16, 63, 17.2, 64.5, "led", radius=4),
]
bat_live = [
    rect(12.5, 72, 18.5, 86, "dev", radius=2), rect(14.5, 70.8, 16.5, 72.4, "dev"),
    rect(13.5, 73.5, 17.5, 84.5, "ultra"),
]
EV = "ev_present"
nocar_h = {"$": EV, "eq": 1}
car_h = {"$": EV, "eq": 0}
plug_h = lt("ev_present * ev_plugged < 1")
chg_h = lt("ev_present * ev_plugged * (ev_kw > 0.05) < 1")
wallbox_live = [rect(63.5, 70, 66, 77, "dev", radius=2), rect(64.2, 71.5, 65.3, 73, "led", radius=4)]
ev_parts = [
    # empty parking outline (no car)
    line([[67, 86.5], [67, 73], [78, 73], [78, 86.5]], "sky_pale", 2, hidden=nocar_h),
    line([[67, 80], [78, 80]], "sky_pale", 1, hidden=nocar_h),
    # cable from wallbox to the car's charge port
    line([[64.8, 77], [65.5, 83], [67.4, 82.5], [68.6, 81]], "dev", 3, hidden=plug_h),
]
car_group = {"type": "shapes", "id": "car", "at": [73.5, Y(81.5)], "width": 66, "height": 30,
             "when": {"wide": {"width": 104, "height": 47}}, "hidden": car_h, "children": [
    poly([[2, 70], [4, 46], [20, 38], [34, 14], [70, 12], [86, 38], [98, 46], [98, 78], [2, 80]], "car"),
    poly([[37, 20], [52, 18], [52, 38], [28, 38]], "sky_pale"),
    poly([[56, 18], [68, 18], [80, 38], [56, 38]], "sky_pale"),
    line([[8, 56], [40, 50], [92, 52]], "car_dk", 2),
    {"type": "box", "at": [24, 78], "width": "26%", "height": "57%", "style": {"background-color": C["wheel"], "border-radius": 400}},
    {"type": "box", "at": [76, 78], "width": "26%", "height": "57%", "style": {"background-color": C["wheel"], "border-radius": 400}},
    {"type": "box", "at": [24, 78], "width": "10%", "height": "22%", "style": {"background-color": C["sil_lt"], "border-radius": 400}},
    {"type": "box", "at": [76, 78], "width": "10%", "height": "22%", "style": {"background-color": C["sil_lt"], "border-radius": 400}},
]}
pv_on = lt("pv_kw < 0.05")
bat_on = lt("bat_kw < 0.05")
grid_on = lt("grid_kw < 0.05")
energy_flows = []
energy_flows += flow([[HX0 + 4, 39.5], [28, 43], [22, 46.5], [17.5, 50], [17.5, 55.6]], "pv_kw", hidden=pv_on)
energy_flows.append(arrow([17.5, 56.8], "d", hidden=pv_on, size=(1.4, 4.4)))
energy_flows += flow([[15.5, 66.5], [15.5, 70.5]], "bat_kw", hidden=bat_on)
energy_flows.append(arrow([15.5, 71.2], "d", hidden=lt("(bat_kw < 0.05) + (bat_dir < 1) > 0"), size=(1.3, 4)))
energy_flows.append(arrow([15.5, 65.6], "u", hidden=lt("(bat_kw < 0.05) + (bat_dir > -1) > 0"), size=(1.3, 4)))
energy_flows += flow([[19, 63.5], [23, 63], [27, 65.5], [30.4, 65.5]], "inv_kw", hidden=lt("inv_kw < 0.05"))
energy_flows.append(arrow([31.2, 65.5], "r", hidden=lt("inv_kw < 0.05")))
energy_flows += flow([[HX1 + 0.5, 74], [58, 73], [61, 74], [63.3, 73.5]], "ev_kw", hidden=chg_h)
energy_flows.append(arrow([63.5, 73.5], "r", hidden=chg_h, size=(2.0, 4.4)))
# grid: an overhead wire from the pole to the house, arrow follows grid_dir
energy_flows += flow([[HX1 + 1, 34.5], [66, 34.6], [78, 34.3], [88.5, 33.6]], "grid_kw", hidden=grid_on)
energy_flows.append(arrow([88.8, 33.6], "r", hidden=lt("(grid_kw < 0.05) + (grid_dir > -1) > 0")))
energy_flows.append(arrow([HX1 + 0.4, 34.5], "l", hidden=lt("(grid_kw < 0.05) + (grid_dir < 1) > 0")))

energy_tags = [
    tag("t_pv", [42, 21.5], [("pv_kw", 0, 99.9, 0.1), "kW solar"]),
    tag("t_inv", [13.5, 34], [("inv_kw", 0, 99.9, 0.1), "kW inverter"]),
    tag("t_bat", [15, 94.2], [("bat_pct", 0, 100, 1), "%", ("bat_kw", 0, 99.9, 0.1), "kW"]),
    tag("t_home", [44, 61.5], [("home_kw", 0, 99.9, 0.1), "kW home"]),
    tag("t_ev", [71, 45.5], [("ev_kw", 0, 99.9, 0.1), "kW", ("ev_soc", 0, 100, 1), "% car"], hidden=chg_h),
    tag("t_ev2", [71, 45.5], [("ev_soc", 0, 100, 1), {"$": "ev_plugged", "eq": 1, "then": "% plugged in", "else": "% unplugged"}],
        hidden=lt("ev_present * (1 - ev_plugged * (ev_kw > 0.05)) < 1")),
    tag("t_nocar", [71, 45.5], ["No car"], hidden=nocar_h),
]

energy = {"type": "box", "id": "v_energy", "width": "100%", "height": "100%", "at": [50, 50],
          "hidden": {"$": "view", "ne": 0}, "children": [
    group("e_dev", inv_live + bat_live + wallbox_live + pv_panels("pv", "pv_lt") + ev_parts),
    car_group,
    group("e_flow", energy_flows[:24]),
] + ([group("e_flow2", energy_flows[24:])] if len(energy_flows) > 24 else []) + energy_tags}

# =====================================================================
# HEAT VIEW (hidden unless view == 1)
# =====================================================================
heat_dev = [
    rect(23, 74, 30, 87.5, "dev", radius=2), rect(23.6, 86.6, 29.4, 88, "sil_dk"),
    line([[24, 76], [29, 76]], "sil", 1),
]
fan = roundel("hp_fan", [26.5, 81.3], 22, [(100, "sil_dk", 0, 0), (70, "dim", 0, 0), (26, "sil", 0, 0)])
fan_on = roundel("hp_fan_on", [26.5, 81.3], 22, [(100, "sil_dk", 0, 0), (70, "heat", 0, 0), (26, "warm", 0, 0)],
                 hidden={"$": "hp_on", "eq": 0})
tank = [rect(49, 69, 52.5, 86, "dev", radius=6), rect(49.6, 71, 51.9, 74,
        None, cls=["tk", {"$": "dhw_on", "eq": 1, "then": "tk_on"}])]
zones = []
for wx in (35.5, 43, 50.5):
    zones.append(rect(wx - 1.8, 43, wx + 1.8, 53, None, cls=["zw", {"$": "z2_on", "eq": 1, "then": "zw_on"}]))
zones.append(rect(39, 70, 45, 79, None, cls=["zw", {"$": "z1_on", "eq": 1, "then": "zw_on"}]))
heat_flows = []
heat_flows += flow([[27, 74], [27, 71], [30.4, 71]], "hp_kw", kind="heat", hidden=lt("hp_on * z1_on < 1"))
heat_flows.append(arrow([31.6, 71], "r", kind="heat", hidden=lt("hp_on * z1_on < 1"), size=(2.0, 4.0)))
heat_flows += flow([[25, 74], [25, 58], [28, 50], [30.4, 48.5]], "hp_kw", kind="heat", hidden=lt("hp_on * z2_on < 1"))
heat_flows.append(arrow([31.6, 48.5], "r", kind="heat", hidden=lt("hp_on * z2_on < 1"), size=(2.0, 4.0)))
heat_flows += flow([[30, 84.5], [38, 84.5], [44, 85], [48, 84]], "hp_kw", kind="heat", hidden=lt("hp_on * dhw_on < 1"))
heat_flows.append(arrow([48.9, 84], "r", kind="heat", hidden=lt("hp_on * dhw_on < 1"), size=(1.8, 3.6)))

def zone_txt(k):
    return "°C set"

heat_tags = [
    tag("t_hp", [18, 94.2], [("hp_kw", 0, 99.9, 0.1), {"$": "hp_on", "eq": 1, "then": "kW heat pump", "else": "kW heat pump off"}]),
    tag("t_z2", [65, 45], [("z2_sp", 0, 99.9, 0.1), zone_txt("z2_on")]),
    tag("t_z1", [44.5, 94.2], [("z1_sp", 0, 99.9, 0.1), zone_txt("z1_on")]),
    tag("t_dhw", [75, 94.2], [("dhw_t", 0, 99, 1), {"$": "dhw_on", "eq": 1, "then": "°C hot water", "else": "°C hot water"}]),
]
heat = {"type": "box", "id": "v_heat", "width": "100%", "height": "100%", "at": [50, 50],
        "hidden": {"$": "view", "ne": 1}, "children": [
    group("h_dev", heat_dev + tank + zones + [line([[55.4, 48.5], [60, 46.5]], "tag_line", 1)]), fan, fan_on, group("h_flow", heat_flows)] + heat_tags}

# silhouettes of the other view's devices that need extra detail
sil_car = {"type": "shapes", "id": "car_sil", "at": [73.5, Y(81.5)], "width": 66, "height": 30,
           "when": {"wide": {"width": 104, "height": 47}}, "hidden": lt("(view < 1) + (ev_present < 1) > 0"),
           "children": [poly([[2, 70], [4, 46], [20, 38], [34, 14], [70, 12], [86, 38], [98, 46], [98, 78], [2, 80]], "sil"),
                        {"type": "box", "at": [24, 78], "width": "26%", "height": "57%", "style": {"background-color": C["sil_dk"], "border-radius": 400}},
                        {"type": "box", "at": [76, 78], "width": "26%", "height": "57%", "style": {"background-color": C["sil_dk"], "border-radius": 400}}]}

scene = {"type": "box", "id": "scene", "width": "fill", "height": "fill", "style": {"clip": True}, "children": [
    group("sky", sky_strokes),
    *stars,
    group("land", hills + field),
    group("cypress", cypress(5, 99, 6, 9) + cypress(97.5, 99, 60, 4)),
    group("house", house + pv_panels("sil_dk", "sil")),
    group("build", shed + garage + pole + SIL_DEV),
    sil_car,
    energy,
    heat,
]}

# =====================================================================
# HEADER: tabs left, hero right
# =====================================================================
def tab(tid, text, v):
    return {"type": "button", "id": tid, "text": text, "height": "8mm",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}}}

hero_energy = {"type": "row", "id": "hero_e", "gap": "1.5mm", "align": "center", "hidden": {"$": "view", "ne": 0},
               "class": ["hero", {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}], "children": [
    {"type": "col", "align": "end", "children": [
        {"type": "label", "id": "g_word", "style": {"font": "body", "text-align": "end"},
         "text": {"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}},
        {"type": "label", "id": "g_sub", "style": {"font": "caption", "text-align": "end"},
         "text": {"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}}]},
    {"type": "label", "id": "g_kw", "style": {"font": "numeral", "text-align": "end"}, "text": {"$": "grid_kw", "min": 0, "max": 99.9, "step": 0.1}},
    {"type": "label", "style": {"font": "body"}, "text": "kW"}]}

def zone_hero(z, name, sub):
    return [{"type": "col", "align": "end", "children": [
                {"type": "label", "class": "hzs", "text": f"{name} · {sub}"},
                {"type": "row", "align": "end", "gap": "0.5mm", "children": [
                    {"type": "label", "id": f"h_{z}", "class": "hnum", "text": {"$": f"{z}_t", "min": 0, "max": 99.9, "step": 0.1}},
                    {"type": "label", "class": "hz", "text": "°C"}]}]}]

hero_heat = {"type": "row", "id": "hero_h", "gap": "3mm", "align": "center", "hidden": {"$": "view", "ne": 1},
             "children": zone_hero("z1", "Zone 1", "ground") + zone_hero("z2", "Zone 2", "upper")}

header = {"type": "row", "id": "header", "width": "fill", "height": 92, "padding": "1.2mm", "gap": "1mm", "align": "center",
          "justify": "space-between",
          "children": [{"type": "row", "gap": "2mm", "align": "center", "children": [tab("tab_e", "Energy", 0), tab("tab_h", "Heat pump", 1)]},
                       hero_energy, hero_heat]}

doc = {
    "lumilang": 1, "id": "vangogh_house",
    "classes": {
        "tab": {"background-color": C["ultra_dk"], "color": C["sky_pale"], "font": "label", "border-radius": "4mm",
                "border-width": 0, "padding": "1.2mm",
                "while": [{"state": "pressed", "background-color": C["cobalt"]}]},
        "tab_on": {"background-color": C["star_ring"], "color": C["ultra_dk"]},
        "hero": {"color": C["txt"]},
        "exp": {"color": "#8be08a"}, "imp": {"color": "#ff7a62"},
        "hz": {"font": "body", "color": C["txt"], "text-align": "end"},
        "hzs": {"font": "caption", "color": C["sky_pale"]},
        "hnum": {"font": "numeral", "color": C["star_core"], "text-align": "end"},
        "tag": {"background-color": C["tag"], "border-color": C["tag_line"], "border-width": 1, "border-radius": "1mm",
                "padding": "0.6mm", "gap": "0.8mm", "align": "center"},
        "v": {"font": "body", "color": C["txt"], "text-align": "end"},
        "u": {"stroke-color": C["under"], "stroke-width": 5}, "u_m": {"stroke-width": 8}, "u_t": {"stroke-width": 12},
        "flow": {"stroke-color": C["flow"], "stroke-width": 2}, "flow_m": {"stroke-width": 4}, "flow_t": {"stroke-width": 8},
        "heat": {"stroke-color": C["heat"], "stroke-width": 2}, "heat_m": {"stroke-width": 4}, "heat_t": {"stroke-width": 8},
        "a_flow": {"fill-color": C["flow"], "stroke-color": C["under"], "stroke-width": 1},
        "a_heat": {"fill-color": C["heat"], "stroke-color": C["under"], "stroke-width": 1},
        "zw": {"background-color": C["dim"]}, "zw_on": {"background-color": C["warm"]},
        "tk": {"background-color": C["dim"], "border-radius": 3}, "tk_on": {"background-color": C["heat"]},
    },
    "root": {"type": "col", "width": "fill", "height": "fill", "style": {"background-color": C["ultra"]},
             "children": [header, scene]},
}
# 'u' was defined twice above (text unit vs under-stroke): split them
doc["classes"]["unit"] = {"font": "caption", "color": C["sky_pale"]}
def fix_units(n):
    if isinstance(n, dict):
        if n.get("type") == "label" and n.get("class") == "u": n["class"] = "unit"
        for v in n.values(): fix_units(v)
    elif isinstance(n, list):
        for v in n: fix_units(v)
fix_units(doc["root"])


# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "0.1": "#10286b",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
