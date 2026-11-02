#!/usr/bin/env python3
"""Generate hopper_house.lumi.json - Hopper: a late-afternoon street, a figure at a lit window."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


PXX, PXY = 4.8, 3.2
def r2(v): return round(v, 2)

# ---------------------------------------------------------------- palette
PAL = {
    "sky": "#17303a", "sky2": "#7d8f78",
    "wood1": "#22382c", "tower": "#263b3c", "wood2": "#2c4532",
    "ground": "#74703f", "gshade": "#454730", "spill": "#b4a259", "gspill": "#9fa778",
    "gravel": "#5b5140", "rail": "#a39a7c", "sleeper": "#382e22",
    "wall": "#d6bf86", "wall2": "#bba46c", "trim": "#eee2bd", "eave": "#8d7a4f",
    "roof": "#434e4b", "roofhi": "#6b7772", "brick": "#8a4a36",
    "frame": "#3a3326", "pane": "#f2cd66", "pane2": "#f9e2a0", "panedim": "#9aa58c",
    "paneheat": "#f4b44e",
    "figure": "#3c2c22", "dress": "#8e3a2c", "skin": "#6b4a35",
    "lean": "#665638", "leanroof": "#363f3b",
    "dev": "#cfc9ab", "devdk": "#59605a", "led": "#86c96e", "batfill": "#86c96e",
    "gwall": "#2e4c3c", "gwall2": "#23392e", "sign": "#ebdfb6", "glass": "#e6e4ad",
    "glass2": "#c4cf96", "counter": "#56604a",
    "car": "#8e3a2c", "carhi": "#a9503d", "carwin": "#2a3936", "tyre": "#1d1c19",
    "tank": "#b0683a", "pv": "#2c3c52", "pvline": "#6f8094",
    "pole": "#4a3a2a", "wire": "#1e1b17",
    "flow": "#f6cf55", "heat": "#e8743c",
    "quiet": "#5a665d",
    "cream": "#f3ead0", "ink": "#2a2418", "green": "#8fd277", "red": "#ef6a52",
    "hdr": "#14221d", "hdrline": "#c9a24a", "tab": "#24392f", "tabon": "#e6c25c",
    "tabpr": "#f5dc8a",
}
CLASSES = {}
for k, v in PAL.items():
    CLASSES["f_" + k] = {"background-color": v, "fill-color": v}
for k in ("tower", "flow", "heat", "wire", "rail", "pvline", "ink", "quiet", "sleeper", "pole", "frame", "trim"):
    CLASSES["s_" + k] = {"stroke-color": PAL[k]}
CLASSES.update({
    "val": {"font": "label", "color": PAL["cream"]},
    "cap": {"font": "caption", "color": PAL["cream"]},
    "vald": {"font": "label", "color": PAL["ink"]},
    "capd": {"font": "caption", "color": PAL["ink"]},
    "hnum_g": {"font": "numeral", "color": PAL["green"]},
    "hnum_r": {"font": "numeral", "color": PAL["red"]},
    "htit_g": {"font": "title", "color": PAL["green"]},
    "htit_r": {"font": "title", "color": PAL["red"]},
    "hcap_g": {"font": "caption", "color": PAL["green"]},
    "hcap_r": {"font": "caption", "color": PAL["red"]},
    "hnum": {"font": "numeral", "color": PAL["tabon"]},
    "hunit": {"font": "body", "color": PAL["cream"]},
    "tab": {"background-color": PAL["tab"], "border-color": PAL["hdrline"], "border-width": 1,
            "border-radius": 2, "color": PAL["cream"],
            "while": [{"state": "pressed", "background-color": PAL["tabpr"]}]},
    "tab_on": {"background-color": PAL["tabon"]},
    "tabt": {"font": "body", "color": PAL["cream"]},
    "tabt_on": {"font": "body", "color": PAL["ink"]},
    "round": {"border-radius": 100},
})

def dev(v, cls):
    """Device paint in its own view, a quiet silhouette in the other."""
    return [{"$": "view", "eq": v, "then": "f_" + cls, "else": "f_quiet"}]

# ---------------------------------------------------------------- primitives
def poly(pts, cls, hidden=None):
    n = {"type": "polygon", "points": [[r2(x), r2(y)] for x, y in pts], "class": cls if isinstance(cls, list) else cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, cls, hidden=None):
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], cls, hidden)

def dot(x, y, size, cls, hidden=None):
    n = {"type": "box", "at": [r2(x), r2(y)], "width": size, "height": size,
         "class": (cls if isinstance(cls, list) else [cls]) + ["round"]}
    if hidden is not None: n["hidden"] = hidden
    return n

def line(pts, cls, w, hidden=None):
    line_node = {"type": "line", "points": [[r2(x), r2(y)] for x, y in pts], "class": cls, "style": {"stroke-width": w}}
    if hidden is not None: line_node["hidden"] = hidden
    return line_node

def shapes(sid, ch, hidden=None):
    """Full-scene shapes groups of at most SHAPES_MAX children each."""
    out = []
    for i in range(0, len(ch), _art.SHAPES_MAX):
        g = {"type": "shapes", "id": f"{sid}{i // _art.SHAPES_MAX}" if len(ch) > _art.SHAPES_MAX else sid, "width": "100%",
             "height": "100%", "at": [50, 50], "children": ch[i:i + _art.SHAPES_MAX]}
        if hidden is not None: g["hidden"] = hidden
        out.append(g)
    return out

def head(tip, ang, cls, hidden=None, L=11, hw=7):
    """Arrowhead, tip in percent, pointing at angle (deg, 0 = right, 90 = down)."""
    x, y = tip
    a = math.radians(ang)
    ux, uy = math.cos(a), math.sin(a)
    bx, by = x * PXX - ux * L, y * PXY - uy * L
    pts = [(x, y), ((bx - uy * hw) / PXX, (by + ux * hw) / PXY), ((bx + uy * hw) / PXX, (by - ux * hw) / PXY)]
    return poly(pts, cls, hidden)

def angle(p, q):
    return math.degrees(math.atan2((q[1] - p[1]) * PXY, (q[0] - p[0]) * PXX))

def shorten(path, px=6):
    """Pull the end of a path back so the line stops inside the arrowhead."""
    (x0, y0), (x1, y1) = path[-2], path[-1]
    dx, dy = (x1 - x0) * PXX, (y1 - y0) * PXY
    d = math.hypot(dx, dy) or 1
    return path[:-1] + [(x1 - dx / d * px / PXX, y1 - dy / d * px / PXY)]

W = ("0.35mm", "0.75mm", "1.2mm")
def flow(fid, path, key, cls, gate, heads=None, rev_heads=None, dirkey=None):
    """A flow of light: one line in three weights (<2, 2-6, >=6 kW) and arrowheads.
    With dirkey, `heads` show when dirkey == 1 (at the path end) and `rev_heads`
    otherwise (at the start)."""
    ch = []
    hid = (f"{key} >= 2", f"({key} < 2) + ({key} >= 6)", f"{key} < 6")
    for w, h in zip(W, hid):
        ch.append(line(path, "s_" + cls, w, {"expr": h}))
    if dirkey is None:
        ch.append(head(path[-1], angle(path[-2], path[-1]), "f_" + cls))
    else:
        ch.append(head(path[-1], angle(path[-2], path[-1]), "f_" + cls, {"$": dirkey, "ne": 1}))
        ch.append(head(path[0], angle(path[1], path[0]), "f_" + cls, {"$": dirkey, "eq": 1}))
    return {"type": "shapes", "id": fid, "width": "100%", "height": "100%", "at": [50, 50],
            "hidden": {"expr": gate}, "children": ch}

def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

def lab(text, cls, lid=None, hidden=None, **kw):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    n.update(kw)
    return n

def vrow(rid, value, unit, dark=False, hidden=None):
    n = {"type": "row", "gap": "0.6mm", "align": "end", "children": [
        lab(value, "vald" if dark else "val", rid, **{"text-align": "end"}), lab(unit, "capd" if dark else "cap")]}
    if hidden is not None: n["hidden"] = hidden
    return n

def reading(at, rows, align="center", hidden=None, rid=None):
    n = {"type": "col", "at": [r2(at[0]), r2(at[1])], "align": align, "gap": 0, "children": rows}
    if hidden is not None: n["hidden"] = hidden
    if rid: n["id"] = rid
    return n

# ---------------------------------------------------------------- scenery
H = 16          # header bottom (percent)
scenery = [
    # far woods along the horizon, darker nearer band
    poly([(0, 86), (0, 69), (6, 66.5), (12, 68), (20, 65), (30, 67), (40, 64.5), (52, 66),
          (60, 63.5), (70, 65.5), (80, 63), (90, 65.5), (100, 64), (100, 86)], "f_wood1"),
    poly([(0, 86), (0, 74), (7, 72), (14, 74), (50, 73), (66, 72), (84, 73.5), (100, 72), (100, 86)], "f_wood2"),
    # ground, the long evening shadow of the house, window light on the ground
    rect(0, 84, 100, 100, "f_ground"),
    poly([(48, 85.2), (66, 85.2), (80, 92.6), (60, 92.6)], "f_gshade"),
    poly([(18.8, 85.2), (35.6, 85.2), (38.6, 92.6), (16.8, 92.6)], "f_spill"),
    poly([(41.5, 85.2), (47, 85.2), (48.5, 92.6), (41, 92.6)], "f_spill"),
    poly([(71, 85.2), (98, 85.2), (100, 92.6), (73, 92.6)], "f_gspill"),
    poly([(5, 89.5), (13, 89.5), (21, 92.6), (11, 92.6)], "f_gshade"),     # heat pump shadow
    # a distant water tower on the right, a dark silhouette against the dusk
    line([(86.4, 43.6), (87.4, 33.4)], "s_tower", 2), line([(93.4, 43.6), (92.4, 33.4)], "s_tower", 2),
    line([(89.9, 43.6), (89.9, 33.4)], "s_tower", 1), line([(86.8, 39), (93, 39)], "s_tower", 1),
    poly([(86.6, 33.6), (86.6, 27.4), (93.2, 27.4), (93.2, 33.6)], "f_tower"),
    poly([(86, 27.6), (89.9, 24.2), (93.8, 27.6)], "f_tower"),
    # railroad embankment along the foreground
    rect(0, 92.6, 100, 100, "f_gravel"),
]
sleepers = [rect(x, 94.2, x + 1.4, 99.4, "f_sleeper") for x in [i * 4.2 + 0.6 for i in range(24)]]
rails = [line([(0, 95.4), (100, 95.4)], "s_rail", 2), line([(0, 98.2), (100, 98.2)], "s_rail", 2)]

# telegraph pole on the left edge (the grid), its long shadow and the wire to the house
pole = [
    poly([(0, 92.8), (1.2, 92.8), (24, 99.6), (22, 99.6)], "f_gshade"),
    rect(0, 24, 1.2, 93, "f_pole"),
    rect(0, 27.5, 4.6, 29.2, "f_pole"),
    rect(3.6, 26.2, 4.2, 27.5, "f_trim"),
    line([(3.9, 27.4), (10.5, 38.4), (17, 46.6)], "s_wire", 1),
]

# heat pump: outdoor unit to the left of the house
hpu = [
    rect(5, 78.5, 13, 89.5, dev(1, "dev")),
    rect(5, 78.5, 13, 79.6, dev(1, "devdk")),
    rect(5.6, 89.5, 6.4, 90.6, "f_frame"), rect(11.6, 89.5, 12.4, 90.6, "f_frame"),
]
hpu_fan = [dot(9, 84.4, "5.5mm", dev(1, "devdk")), dot(9, 84.4, "1.6mm", dev(1, "dev"))]

# the house: mansard roof with solar panels, two lit floors
house = [
    rect(41, 21.6, 44.2, 27, "f_brick"), rect(40.5, 20.8, 44.7, 22, "f_frame"),
    poly([(16, 42.2), (17.6, 27.4), (19, 25.6), (46, 25.6), (47.4, 27.4), (49, 42.2)], "f_roof"),
    poly([(16, 42.2), (17.6, 27.4), (19, 25.6), (19.6, 25.6), (18.4, 27.6), (17.2, 42.2)], "f_roofhi"),
    rect(15.6, 42, 49.4, 44.2, "f_trim"),
    rect(17, 44.2, 48, 85, "f_wall"),
    rect(17, 44.2, 48, 47.4, "f_eave"),                  # the hard eave shadow
    rect(16.6, 61.8, 48.4, 63.4, "f_trim"),
    rect(17, 63.4, 48, 64.8, "f_eave"),
    rect(16.4, 84.2, 48.6, 85.6, "f_frame"),
    # upper windows: A (zone 2) and B (with a figure)
    rect(18.2, 47.6, 37.4, 59.6, "f_frame"), rect(18.8, 48.4, 36.8, 59, "f_pane"),
    rect(17.8, 59.4, 37.8, 60.6, "f_trim"), rect(18.2, 60.6, 37.4, 61.6, "f_eave"),
    rect(39, 47.6, 46.8, 59.6, "f_frame"), rect(39.6, 48.4, 46.2, 59, "f_pane"),
    rect(38.6, 59.4, 47.2, 60.6, "f_trim"), rect(39, 60.6, 46.8, 61.6, "f_eave"),
    # ground floor: big window C (home / zone 1), door, window D (hot water tank)
    rect(18.2, 66.2, 36.2, 81, "f_frame"), rect(18.8, 67, 35.6, 80.4, "f_pane"),
    rect(17.8, 80.8, 36.6, 82, "f_trim"),
    rect(37.2, 67.6, 40.6, 84.2, "f_frame"), rect(37.8, 68.4, 40, 84.2, "f_gwall"),
    rect(37.8, 68.4, 40, 70.8, "f_pane2"),
    rect(41.4, 66.2, 47.2, 81, "f_frame"), rect(42, 67, 46.6, 80.4, "f_pane2"),
    rect(41, 80.8, 47.6, 82, "f_trim"),
]
# figure seated in window B, lit from the lamp at the left
figure = [
    rect(39.6, 56.6, 46.2, 59, "f_pane2"),
    poly([(41.4, 59), (41.8, 54.2), (43, 52.8), (44.2, 54.2), (44.8, 59)], "f_dress"),
    dot(43, 51.2, "2.3mm", "f_skin"),
    poly([(42, 50.4), (42.8, 49.2), (44, 49.6), (44, 50.8), (42.6, 51.4)], "f_figure"),
]
# solar panels on the roof face: 2 rows of 4
pv = []
for r in range(2):
    for c in range(4):
        x0, y0 = 20.4 + c * 6.3, 28.6 + r * 6.4
        pv.append(rect(x0, y0, x0 + 5.8, y0 + 5.6, dev(0, "pv")))
pv_lines = [line([(20.4, 31.4), (45.1, 31.4)], "s_pvline", 1, {"$": "view", "ne": 0}),
            line([(20.4, 37.8), (45.1, 37.8)], "s_pvline", 1, {"$": "view", "ne": 0})]
# hot water tank inside window D
tank = [poly([(42.9, 80.4), (42.9, 69.6), (43.4, 68.6), (44.3, 68.2), (45.2, 68.6), (45.7, 69.6), (45.7, 80.4)],
             dev(1, "tank")),
        rect(42.9, 72.5, 45.7, 73.2, dev(1, "frame"))]

# lean-to with the inverter and the battery
lean = [
    poly([(48, 52.6), (64.6, 56.6), (64.6, 85), (48, 85)], "f_lean"),
    poly([(47.4, 51.2), (65.2, 55.4), (65.2, 56.8), (47.4, 52.6)], "f_leanroof"),
    rect(48, 84.2, 64.6, 85.6, "f_frame"),
    rect(60.2, 58.2, 64, 64.6, dev(0, "dev")),           # inverter
    rect(60.2, 58.2, 64, 59.2, dev(0, "devdk")),
    rect(60.8, 70.2, 63.4, 71.2, dev(0, "devdk")),       # battery terminal
    rect(59.9, 71, 64.3, 84, dev(0, "devdk")),           # battery case
]
inv_led = [dot(62.1, 62.3, "1.2mm", dev(0, "led"))]

# garage in Nighthawks green, a cream sign, a glowing glass front
garage = [
    rect(65.6, 43.4, 99.6, 46, "f_gwall2"),
    rect(66, 46, 99.2, 85, "f_gwall"),
    rect(66.6, 46.8, 98.6, 57.2, "f_sign"),
    rect(66, 57.2, 99.2, 58.2, "f_gwall2"),
    rect(71, 58.2, 98.2, 84.2, "f_glass"),
    poly([(71, 58.2), (98.2, 58.2), (98.2, 63), (71, 61)], "f_glass2"),
    rect(66, 84.2, 99.6, 85.6, "f_frame"),
    rect(71, 82.6, 98.2, 84.2, "f_counter"),
    rect(84.2, 58.2, 84.8, 62.6, "f_frame"),            # mullion above the car
    # wallbox on the left pillar
    rect(66.8, 66.4, 70, 77, dev(0, "devdk")),
    rect(67.4, 67.6, 69.4, 69.6, dev(0, "sign")),
]
wb_led = [dot(68.4, 74.2, "1.2mm", dev(0, "led"))]

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "hidden": hidden, "children": children}

# the car (present), drawn red against the lit glass; parking outline when absent
car = [
    poly([(73.6, 82.2), (73.6, 76.6), (75, 74.6), (78.6, 73.6), (81, 68.8), (83, 67.8), (90.6, 67.8),
          (92.8, 69.2), (95, 73.6), (97, 74.6), (97.4, 76.8), (97.4, 82.2)], dev(0, "car")),
    poly([(73.8, 76.4), (97.2, 76.4), (97.2, 77.4), (73.8, 77.4)], dev(0, "carhi")),
    poly([(79.6, 73.6), (81.6, 69.6), (83.4, 68.8), (86.4, 68.8), (86.4, 73.6)], dev(0, "carwin")),
    poly([(87.2, 73.6), (87.2, 68.8), (90.2, 68.8), (92, 70), (93.6, 73.6)], dev(0, "carwin")),
    dot(78.8, 82.2, "3.6mm", "f_tyre"), dot(92.2, 82.2, "3.6mm", "f_tyre"),
    dot(78.8, 82.2, "1.3mm", "f_dev"), dot(92.2, 82.2, "1.3mm", "f_dev"),
]
car_g = shapes("car", car, {"$": "ev_present", "eq": 0})
bay = shapes("bay", [
    line([(74, 83.6), (75.6, 72), (95.6, 72), (97.2, 83.6)], "s_frame", 2),
], {"$": "ev_present", "eq": 1})
nocar = lab("No car", "capd", "nocar", {"$": "ev_present", "eq": 1}, at=[85.6, 77.4])
cable = shapes("cable", [line([(68.4, 77), (69.4, 80.6), (72.2, 80.6), (73.6, 78.4)], "s_frame", 2)],
               {"expr": "ev_present * ev_plugged < 1"})

bat_fill = {"type": "box", "id": "batlvl", "at": [62.1, {"expr": "83.4 - bat_pct * 0.059"}],
            "width": "3%", "height": {"expr": "bat_pct * 0.118 * 1%"},
            "class": [{"$": "view", "eq": 0, "then": "f_batfill", "else": "f_quiet"}]}

# ---------------------------------------------------------------- energy view
EV_CHG = "ev_present * ev_plugged * ev_kw < 0.05"
f_pv = flow("f_pv", shorten([(47.8, 35), (62.1, 35), (62.1, 57.8)]), "pv_kw", "flow", "pv_kw < 0.05")
f_home = flow("f_home", [(61, 64.8), (61, 67.8), (48.4, 67.8)], "home_kw", "flow", "home_kw < 0.05")
f_bat = flow("f_bat", [(63.2, 64.8), (63.2, 70)], "bat_kw", "flow", "bat_kw < 0.05", dirkey="bat_dir")
f_grid = flow("f_grid", [(3.9, 28.6), (10.5, 39.6), (16.8, 47.6)], "grid_kw", "flow", "grid_kw < 0.05",
              dirkey="grid_dir")
f_ev = flow("f_ev", [(64.2, 61.4), (68.4, 61.4), (68.4, 66.2)], "ev_kw", "flow", EV_CHG)
f_car = flow("f_car", [(70.6, 80.6), (72.4, 80.6), (73.4, 79)], "ev_kw", "flow", EV_CHG)

energy_labels = [
    reading((55.6, 28.6), [vrow("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar", "cap")]),
    reading((54.2, 61.2), [vrow("inv", num("inv_kw", 0, 99.9), "kW"), lab("Inverter", "cap")]),
    reading((54.2, 77.4), [vrow("batp", num("bat_pct", 0, 100, 1), "%"), vrow("batk", num("bat_kw", 0, 99.9), "kW"),
                           lab("Battery", "cap")]),
    reading((27.2, 73.7), [vrow("home", num("home_kw", 0, 99.9), "kW", dark=True), lab("Home", "capd")]),
    lab("Grid", "cap", "gridname", at=[6.4, 24.4]),
    # the garage sign: charge power (charging), charge level, status
    {"type": "col", "id": "evsign", "at": [82.6, 52], "gap": 0, "align": "center", "children": [
        {"type": "row", "gap": "2mm", "align": "end", "children": [
            vrow("evkw", num("ev_kw", 0, 22), "kW", dark=True, hidden={"expr": EV_CHG}),
            vrow("evsoc", num("ev_soc", 0, 100, 1), "%", dark=True, hidden={"$": "ev_present", "eq": 0})]},
        lab("Car charging", "capd", "ev_chg", {"expr": EV_CHG}),
        lab("Car plugged in", "capd", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Car not plugged in", "capd", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}),
        lab("Garage", "capd", "ev_none", {"$": "ev_present", "eq": 1})]},
]

hero_e = {"type": "row", "id": "hero_e", "at": [68.4, 9.7], "gap": "2.4mm", "align": "center", "children": [
    {"type": "col", "align": "end", "gap": 0, "children": [
        lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"},
            {"$": "grid_dir", "eq": 1, "then": "htit_r", "else": "htit_g"}, "hero_word"),
        lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"},
            {"$": "grid_dir", "eq": 1, "then": "hcap_r", "else": "hcap_g"}, "hero_sub")]},
    {"type": "row", "gap": "0.8mm", "align": "end", "children": [
        lab(num("grid_kw", 0, 99.9), {"$": "grid_dir", "eq": 1, "then": "hnum_r", "else": "hnum_g"}, "grid", **{"text-align": "end"}),
        lab("kW", {"$": "grid_dir", "eq": 1, "then": "htit_r", "else": "htit_g"}, "grid_u")]}]}

# ---------------------------------------------------------------- heat view
HP = "hp_kw"
f_z2 = flow("f_z2", [(13.2, 80), (15.6, 80), (15.6, 53.6), (17.2, 53.6)], HP, "heat", "hp_on * z2_on < 1")
f_z1 = flow("f_z1", [(13.2, 87.6), (25.4, 87.6), (25.4, 85.8)], HP, "heat", "hp_on * z1_on < 1")
f_dhw = flow("f_dhw", [(13.2, 91), (44.3, 91), (44.3, 85.8)], HP, "heat", "hp_on * dhw_on < 1")
panes = shapes("zpanes", [
    rect(18.8, 48.4, 36.8, 59, [{"$": "z2_on", "eq": 1, "then": "f_paneheat", "else": "f_panedim"}]),
    rect(18.8, 67, 35.6, 80.4, [{"$": "z1_on", "eq": 1, "then": "f_paneheat", "else": "f_panedim"}]),
])

def zone(n, at, key_on, key_sp, rid):
    return reading(at, [
        {"type": "row", "gap": "0.8mm", "align": "end", "children": [
            lab(f"Zone {n}", "capd"),
            lab({"$": key_on, "eq": 1, "then": "heating", "else": "idle"}, "capd", rid + "st")]},
        {"type": "row", "gap": "0.6mm", "align": "end", "children": [
            lab("set", "capd"), lab(num(key_sp, 5, 35), "vald", rid + "sp"), lab("°C", "capd")]}])

heat_labels = [
    reading((7.6, 69.6), [vrow("hp", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump", "cap")]),
    zone(2, (27.8, 53.7), "z2_on", "z2_sp", "z2"),
    zone(1, (27.2, 73.7), "z1_on", "z1_sp", "z1"),
    reading((54.2, 74), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water", "cap")]),
    shapes("dhw_leader", [line([(47.8, 74), (49.2, 74)], "s_trim", 1)])[0],
]

def zone_hero(n, key, zid):
    return {"type": "col", "align": "center", "gap": 0, "children": [
        lab(f"Zone {n}", "cap"),
        {"type": "row", "gap": "0.4mm", "align": "start", "children": [
            lab(num(key, 0, 99.9), "hnum", zid, **{"text-align": "end"}), lab("°C", "hunit")]}]}
hero_h = {"type": "row", "id": "hero_h", "at": [68.4, 9.7], "gap": "5mm", "align": "center", "children": [
    zone_hero("1", "z1_t", "z1t"), zone_hero("2", "z2_t", "z2t")]}

# ---------------------------------------------------------------- header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 8.8],
            "width": f"{x1 - x0}%", "height": "16%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, {"$": "view", "eq": v, "then": "tabt_on", "else": "tabt"}, at=[50, 50])]}

header = shapes("hdr", [rect(0, 0, 100, 19.4, "f_hdr"), rect(0, 19.4, 100, 20, "f_hdrline")])

root_children = [
    *shapes("land", scenery + pole),
    *shapes("rail", sleepers + rails),
    *shapes("house", house + figure),
    *shapes("pvs", pv + pv_lines + tank),
    *shapes("hpu", hpu + hpu_fan),
    *shapes("lean", lean + inv_led),
    *shapes("garage", garage + wb_led),
    bat_fill,
    *car_g, *bay, nocar, *cable,
    *header,
    tab("tab_e", 1, 15, "Energy", 0),
    tab("tab_h", 16, 36, "Heat pump", 1),
    group("energy", [f_pv, f_home, f_bat, f_grid, f_ev, f_car, hero_e, *energy_labels], {"$": "view", "ne": 0}),
    group("heat", [*panes, f_z2, f_z1, f_dhw, hero_h, *heat_labels], {"$": "view", "ne": 1}),
]

doc = {"lumilang": 1, "id": "hopper_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": PAL["sky"], "gradient-to": PAL["sky2"],
                          "gradient-direction": "to-bottom"},
                "children": root_children}}

def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o: o["padding"] = 0
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)
used = set()
def walk(o):
    if isinstance(o, dict):
        for k, v in o.items():
            if k == "class": walk_cls(v)
            else: walk(v)
    elif isinstance(o, list):
        for v in o: walk(v)
def walk_cls(c):
    if isinstance(c, str): used.add(c)
    elif isinstance(c, list):
        for v in c: walk_cls(v)
    elif isinstance(c, dict):
        for k in ("then", "else"):
            if k in c: walk_cls(c[k])
walk(doc["root"])
doc["classes"] = {k: v for k, v in CLASSES.items() if k in used}

# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "10": "#e7e7ad",
    "15.6": "#102018",
    "15.10": "#f7cf63",
    "15.12": "#efdfb5",
    "16.6": {"$": "z2_on", "eq": 1, "then": "#f7b64a", "else": "#9ca68c"},
    "16.7": {"$": "z1_on", "eq": 1, "then": "#f7b64a", "else": "#9ca68c"},
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
