#!/usr/bin/env python3
"""Generate magritte_house.lumi.json - Magritte: a night street under a day sky, floating bowler hats."""
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


PXX, PXY = 4.8, 3.2


def r2(v): return round(v, 2)
def P(pts): return [[r2(x), r2(y)] for x, y in pts]


def rect(x0, y0, x1, y1, cls, hidden=None, box=False, **kw):
    if not box:
        n = {"type": "polygon", "points": P([(x0, y0), (x1, y0), (x1, y1), (x0, y1)]), "class": cls}
        if hidden is not None: n["hidden"] = hidden
        return n
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)],
         "width": f"{max(1, round(x1 - x0))}%", "height": f"{max(1, round(y1 - y0))}%", "class": cls}
    if hidden is not None: n["hidden"] = hidden
    n.update(kw)
    return n


def disc(x, y, wpx, hpx, cls, hidden=None):
    """A round thing sized in px on the base board (stays round on 480x320)."""
    n = {"type": "box", "at": [r2(x), r2(y)], "width": wpx, "height": hpx, "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n


def poly(pts, cls, hidden=None):
    n = {"type": "polygon", "points": P(pts), "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n


def line(pts, cls, hidden=None, style=None):
    n = {"type": "line", "points": P(pts), "class": cls}
    if style: n["style"] = style
    if hidden is not None: n["hidden"] = hidden
    return n


def shapes(sid, ch, hidden=None):
    assert len(ch) <= _art.SHAPES_MAX, (sid, len(ch))
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
    if hidden is not None: n["hidden"] = hidden
    return n


def group(gid, ch, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "padding": 0, "hidden": hidden, "children": ch}


def dev(view, cls):
    """Device paint in its own view, a quiet silhouette in the other."""
    return [{"$": "view", "eq": view, "then": cls, "else": "quiet"}]


# ------------------------------------------------------------------ palette
NIGHT, TREE, TREE2 = "#0d1524", "#070c0a", "#0f1813"
SKY_TOP, SKY_LOW = "#4f8fd6", "#c4def2"
CLOUD, CLOUD_SH = "#f7f4ec", "#cfd8e4"
WALL, WALL_SH, ROOF = "#2b2a2c", "#1f1e21", "#171619"
LIT, GLOW = "#f3c65a", "#f8dc8c"
STONE, STONE_HI, STONE_SH = "#8e8a82", "#b5b1a7", "#5d5a55"
INK, CREAM, CREAM_DIM = "#16223a", "#f4ebd8", "#c9bfa8"
FLOW_E, FLOW_H = "#f3c65a", "#ee7a3c"
QUIET = "#3b4150"

CLASSES = {
    "sky": {"background_color": SKY_TOP, "gradient_to": SKY_LOW, "gradient_direction": "to_bottom"},
    "cloud": {"background_color": CLOUD, "border_radius": "20mm"},
    "cloud_sh": {"background_color": CLOUD_SH, "border_radius": "20mm"},
    "tree": {"background_color": TREE, "border_radius": "20mm"},
    "tree2": {"background_color": TREE2, "border_radius": "20mm"},
    "wall": {"background_color": WALL},
    "wall_sh": {"background_color": WALL_SH},
    "roof": {"fill_color": ROOF},
    "trim": {"background_color": "#3a383b"},
    "win": {"background_color": LIT, "border_radius": 1},
    "win_dim": {"background_color": "#5a4a2a", "border_radius": 1},
    "win_warm": {"background_color": "#f39a52", "border_radius": 1},
    "mullion": {"background_color": "#3b3020"},
    "street": {"background_color": "#14171d"},
    "kerb": {"background_color": "#262a33"},
    "post": {"background_color": "#202430"},
    "lamp": {"background_color": GLOW, "border_radius": "20mm"},
    "halo": {"background_color": GLOW, "border_radius": "30mm", "opacity": 22},
    "halo2": {"background_color": GLOW, "border_radius": "30mm", "opacity": 12},
    "lamp_cap": {"fill_color": "#202430"},
    "quiet": {"background_color": QUIET, "fill_color": QUIET},
    "pv": {"fill_color": "#1f3f86", "stroke_color": "#7fa6e0", "stroke_width": 1},
    "pv_q": {"fill_color": QUIET},
    "inv": {"background_color": "#d9d4c8", "border_radius": 2},
    "hat": {"fill_color": "#0a0a0c", "background_color": "#0a0a0c", "stroke_color": "#8a8e99", "stroke_width": 1},
    "hat_q": {"fill_color": "#2b303b", "background_color": "#2b303b"},
    "band": {"fill_color": "#7a2a2a"},
    "meter": {"background_color": "#d9d4c8", "border_radius": 1},
    "stone": {"fill_color": STONE},
    "stone_hi": {"fill_color": STONE_HI},
    "stone_sh": {"fill_color": STONE_SH},
    "slot": {"background_color": "#3e3b37", "border_radius": 3},
    "batfill": {"background_color": LIT, "border_radius": 3},
    "shadow": {"background_color": "#000000", "border_radius": "20mm", "opacity": 45},
    "garage": {"background_color": "#262529"},
    "garage_in": {"background_color": "#0b0d12"},
    "bulb": {"background_color": GLOW, "border_radius": "10mm"},
    "wbox": {"background_color": "#d9d4c8", "border_radius": 2},
    "wled": {"background_color": "#6bcb84", "border_radius": "5mm"},
    "car": {"fill_color": "#6e1f24", "background_color": "#6e1f24"},
    "carwin": {"fill_color": "#9fc3e6"},
    "wheel": {"background_color": "#0a0a0c", "border_radius": "10mm", "border_color": "#55575e", "border_width": 2},
    "headl": {"background_color": GLOW, "border_radius": "5mm"},
    "cable": {"stroke_color": "#9a9aa2", "stroke_width": 2},
    "bay": {"border_color": "#8a8fa0", "border_width": 2, "background_color": "#0b0d12"},
    "hp": {"background_color": "#d9d4c8", "border_radius": 2},
    "fan": {"background_color": "#33363d", "border_radius": "10mm", "border_color": "#7a7d85", "border_width": 2},
    "tank": {"background_color": "#c9c3b5", "border_radius": "3mm"},
    "tank_band": {"background_color": "#a33a2a"},
    "man": {"fill_color": "#121318", "background_color": "#121318"},
    "face": {"background_color": "#e2c3a4", "border_radius": "5mm"},
    "collar": {"fill_color": "#f4ebd8"},
    "plaque": {"background_color": "#efe6d2", "border_radius": 2, "border_color": "#8b6b3a", "border_width": 2},
    "fl_e": {"stroke_color": FLOW_E},
    "fl_h": {"stroke_color": FLOW_H},
    "hd_e": {"fill_color": FLOW_E},
    "hd_h": {"fill_color": FLOW_H},
    "leader": {"stroke_color": INK, "stroke_width": 1},
    # text
    "val_n": {"font": "label", "color": CREAM},
    "cap_n": {"font": "caption", "color": CREAM_DIM},
    "val_s": {"font": "label", "color": INK},
    "cap_s": {"font": "caption", "color": INK},
    "ceci": {"font": "caption", "color": INK},
    "ceci_n": {"font": "caption", "color": CREAM_DIM},
    "hnum": {"font": "numeral", "color": "on_accent"},
    "htit": {"font": "title", "color": "on_accent"},
    "hcap": {"font": "caption", "color": "on_accent"},
    "znum": {"font": "numeral", "color": INK},
    "zcap": {"font": "caption", "color": INK},
    "zval": {"font": "label", "color": INK},
    # header
    "tab": {"background_color": "#e9e1cf", "background_opacity": 70, "border_color": "#5b4325",
            "border_width": 2, "border_radius": 2,
            "while": [{"state": "pressed", "background_color": LIT, "background_opacity": 100}]},
    "tab_on": {"background_color": "#f7f1e3", "background_opacity": 100, "border_color": "#1a1410", "border_width": 4},
    "tabt": {"font": "label", "color": INK},
    "hero_ok": {"background_color": "ok", "border_radius": 2, "border_color": "#1a1410", "border_width": 3},
    "hero_bad": {"background_color": "danger", "border_radius": 2, "border_color": "#1a1410", "border_width": 3},
    "hero_h": {"background_color": "#f7f1e3", "border_radius": 2, "border_color": "#1a1410", "border_width": 3},
}


for _c in CLASSES.values():
    if "background_color" in _c and "fill_color" not in _c and "font" not in _c:
        _c["fill_color"] = _c["background_color"]

# ------------------------------------------------------------------ flows
def head(tip, d, cls, hidden=None, L=12, hw=7):
    """Arrowhead with its tip at `tip` (percent), pointing along vector d (px units)."""
    x, y = tip
    dx, dy = d
    n = (dx * dx + dy * dy) ** 0.5
    ux, uy = dx / n, dy / n
    bx, by = -ux * L, -uy * L            # back from the tip, px
    px_, py_ = -uy * hw, ux * hw         # perpendicular
    pts = [(x, y),
           (x + (bx + px_) / PXX, y + (by + py_) / PXY),
           (x + (bx - px_) / PXX, y + (by - py_) / PXY)]
    return poly(pts, cls, hidden)


def seg_dir(a, b):
    return ((b[0] - a[0]) * PXX, (b[1] - a[1]) * PXY)


def flow(fid, path, key, cls, gate, heads):
    """Three weights by power: thin < 2 kW, medium < 6 kW, thick from 6 kW."""
    ch = []
    for w, hid in (("0.45mm", f"{key} >= 2"), ("0.9mm", f"({key} < 2) + ({key} >= 6)"),
                   ("1.4mm", f"{key} < 6")):
        ch.append(line(path, "fl_" + cls, {"expr": hid}, {"stroke_width": w}))
    for end, hid in heads:
        if end == "end":
            ch.append(head(path[-1], seg_dir(path[-2], path[-1]), "hd_" + cls, hid))
        else:
            ch.append(head(path[0], seg_dir(path[1], path[0]), "hd_" + cls, hid))
    return shapes(fid, ch, {"expr": gate})


# ------------------------------------------------------------------ text helpers
def lab(text, cls, lid=None, hidden=None, **kw):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    n.update(kw)
    return n


def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}


def vu(vid, value, unit, tone, hidden=None):
    n = {"type": "row", "gap": "0.5mm", "align": "end", "children": [
        lab(value, "val_" + tone, vid), lab(unit, "cap_" + tone)]}
    if hidden is not None: n["hidden"] = hidden
    return n


def reading(at, rows, name, tone, align="center", hidden=None, rid=None):
    ch = list(rows)
    if name: ch.append(lab(name, "cap_" + tone))
    n = {"type": "col", "at": [r2(at[0]), r2(at[1])], "align": align, "gap": 0, "children": ch}
    if rid: n["id"] = rid
    if hidden is not None: n["hidden"] = hidden
    return n


# ------------------------------------------------------------------ scenery
def cloud(cx, cy, w, h):
    """A Magritte cumulus: a flat shaded base and three round puffs (aspect-correct on 480x320)."""
    def puff(x, y, d, cls):
        return rect(x - d / 2, y - d * 1.5 / 2, x + d / 2, y + d * 1.5 / 2, cls, box=True)
    return [
        rect(cx - w / 2, cy + h * 0.05, cx + w / 2, cy + h / 2, "cloud_sh", box=True),
        puff(cx - w * 0.22, cy, h * 0.55, "cloud"),
        puff(cx + w * 0.18, cy - h * 0.05, h * 0.62, "cloud"),
        puff(cx - w * 0.0, cy - h * 0.18, h * 0.62, "cloud"),
        rect(cx - w * 0.45, cy - h * 0.05, cx + w * 0.45, cy + h * 0.36, "cloud", box=True),
    ]


sky = {"type": "box", "id": "sky", "class": "sky", "at": [50, 29], "width": "100%", "height": "58%", "padding": 0}

clouds_a = (cloud(31, 27, 20, 16)        # solar cloud (reading sits on it)
            + cloud(8.5, 30, 14, 10)     # small left cloud
            + cloud(60, 26, 12, 9))      # small middle cloud
clouds_b = (cloud(93, 50, 10, 7) + cloud(47, 19.5, 8, 5))

# Golconda: bowler-hatted men floating in the day sky
def man(x, y, s=1.0):
    w, h = 1.7 * s, 8 * s
    return [
        disc(x, y - 1.4 * s, round(8 * s), round(10 * s), "face"),
        poly([(x - w * 0.55, y), (x + w * 0.55, y), (x + w, y + 1.2 * s), (x + w * 1.1, y + h),
              (x - w * 1.1, y + h), (x - w, y + 1.2 * s)], "man"),
        poly([(x - 0.25 * s, y), (x + 0.25 * s, y), (x, y + 2.2 * s)], "collar"),
        poly([(x - 1.0 * s, y - 2.6 * s), (x - 0.8 * s, y - 4.6 * s), (x, y - 5.2 * s),
              (x + 0.8 * s, y - 4.6 * s), (x + 1.0 * s, y - 2.6 * s)], "man"),
        rect(x - 1.6 * s, y - 3.0 * s, x + 1.6 * s, y - 2.3 * s, "man"),
    ]
men = man(54, 31, 1.0) + man(66, 36, 0.8) + man(64.5, 21.5, 0.7) + man(46.5, 31, 0.6)

trees = [
    rect(-4, 44, 12, 66, "tree", box=True), rect(7, 47, 21, 64, "tree2", box=True),
    rect(41, 47, 56, 64, "tree2", box=True), rect(50, 42, 66, 64, "tree", box=True),
    rect(84, 46, 100, 64, "tree", box=True), rect(92, 41, 108, 64, "tree2", box=True),
    rect(0, 56, 100, 64, "tree"),
]

street = [rect(0, 92, 100, 100, "street"), rect(0, 92, 100, 93, "kerb")]

# the street lamp of L'Empire des lumieres: always lit; the grid meter on its post is the device
lamp = [
    disc(3, 50, 54, 54, "halo2"), disc(3, 50, 32, 32, "halo"),
    rect(2.5, 51, 3.5, 92, "post"),
    poly([(1.2, 49.5), (4.8, 49.5), (4.2, 46.2), (1.8, 46.2)], "lamp_cap"),
    disc(3, 51, 11, 12, "lamp"),
]
grid_dev = [rect(1.4, 64, 4.6, 72, dev(0, "meter"))]

# house: mansard roof with solar, two floors, lit windows
house = [
    rect(18, 60, 45, 92, "wall"), rect(18, 60, 45, 62, "wall_sh"), rect(18, 75.5, 45, 76.5, "trim"),
    poly([(16.5, 60.5), (46.5, 60.5), (42.5, 40), (21, 40)], "roof"),
    rect(21, 38.5, 42.5, 40.5, "trim"),
    rect(37.5, 64, 42.5, 72, "win"), rect(39.7, 64, 40.3, 72, "mullion"),
    rect(37.5, 79, 42.5, 92, "win"), rect(39.7, 79, 40.3, 92, "mullion"),
    rect(25, 64, 30, 72, "win"), rect(27.2, 64, 27.8, 72, "mullion"),
]
pv = []
for a, b in ((23.2, 29.2), (29.8, 35.8), (36.4, 42.4)):
    pv.append(poly([(a - 0.6, 56), (b + 0.6, 56), (b - 0.6, 43.5), (a + 0.6, 43.5)], dev(0, "pv")))

# inverter in a bowler hat, hot-water tank under it
inverter = [
    rect(49, 61, 55, 70, dev(0, "inv")),
    rect(48.6, 59.6, 55.4, 60.6, dev(0, "hat")),
    poly([(49.8, 60), (50.1, 57), (52, 55.8), (53.9, 57), (54.2, 60)], dev(0, "hat")),
]
tank = [
    rect(49.5, 74, 54.5, 92, dev(1, "tank"), box=True),
    rect(49.5, 78, 54.5, 79.5, dev(1, "tank_band"), box=True),
]

# heat pump on the ground, left of the house
hp = [rect(7, 81, 15, 92, dev(1, "hp")), disc(11, 86.5, 22, 22, dev(1, "fan"))]

# garage with wallbox and a ceiling bulb
garage = [
    rect(67, 58, 99.5, 92, "garage"),
    rect(69, 63, 97.5, 92, "garage_in"),
    rect(66, 57.5, 100, 60, "trim"),
    rect(69.8, 72, 72.6, 83, dev(0, "wbox")),
    disc(71.2, 74.5, 5, 5, dev(0, "wled")),
]

# the battery: a stone floating over the garage, its charge a lit vein inside
stone = [
    disc(77.5, 58.5, 70, 6, "shadow"),
    poly([(69.5, 36), (71, 28), (74.5, 23.5), (79.5, 22), (84, 24), (86.5, 29), (86, 36),
          (82.5, 40.5), (75.5, 41.5), (71.5, 39.5)], dev(0, "stone")),
    poly([(71.5, 30), (74.5, 24.5), (79.5, 23), (82.5, 24.5), (77.5, 27), (73.5, 31)], dev(0, "stone_hi")),
    poly([(71.5, 39.5), (75.5, 41.5), (82.5, 40.5), (86, 36), (81.5, 38), (74.5, 38.5)], dev(0, "stone_sh")),
    rect(75.5, 26, 80.5, 38.5, dev(0, "slot"), box=True),
]
bat_fill = {"type": "box", "at": [78, {"expr": "38.5 - bat_pct * 0.0625"}], "width": "5%",
            "height": {"expr": "bat_pct * 0.125 * 1%"}, "class": dev(0, "batfill")}

# car: a maroon saloon with a bowler hat left on its roof
car = [
    poly([(74, 89.5), (74.5, 84), (78, 82.5), (81, 77.5), (90.5, 77.5), (94, 82.5), (97.5, 83.5),
          (97.5, 89.5)], dev(0, "car")),
    poly([(81.8, 78.6), (85.5, 78.6), (85.5, 82.5), (79.5, 82.5)], dev(0, "carwin")),
    poly([(86.3, 78.6), (90, 78.6), (92.6, 82.5), (86.3, 82.5)], dev(0, "carwin")),
    disc(78.5, 89.5, 15, 15, dev(0, "wheel")), disc(93, 89.5, 15, 15, dev(0, "wheel")),
    disc(96.8, 85.2, 4, 4, dev(0, "headl")),
    rect(84, 76.6, 88, 77.4, dev(0, "hat")),
    poly([(84.6, 76.9), (84.9, 75), (86, 74.3), (87.1, 75), (87.4, 76.9)], dev(0, "hat")),
]
cable = shapes("cable", [line([(72.6, 80), (73.4, 80), (73.4, 86.5), (74.4, 86.5)], "cable")],
               {"expr": "ev_present * ev_plugged < 1"})
nocar = [
    {"type": "box", "id": "bay", "class": "bay", "at": [86, 85.5], "width": "20%", "height": "12%",
     "hidden": {"$": "ev_present", "eq": 1}, "children": [
         lab("No car", "cap_n", "nocar", at=[50, 50])]},
]

# ------------------------------------------------------------------ energy view
GE = "view != 0"
f_pv = flow("f_pv", [(42, 50), (50.5, 50), (50.5, 55.3)], "pv_kw", "e",
            "pv_kw < 0.05", [("end", None)])
f_home = flow("f_home", [(48.8, 66), (45.3, 66)], "home_kw", "e", "home_kw < 0.05", [("end", None)])
f_bat = flow("f_bat", [(53.5, 55.8), (53.5, 46.5), (70.8, 46.5), (70.8, 39.6)], "bat_kw", "e", "bat_kw < 0.05",
             [("end", {"$": "bat_dir", "ne": 1}), ("start", {"$": "bat_dir", "eq": 1})])
f_grid = flow("f_grid", [(4.8, 68), (17.7, 68)], "grid_kw", "e", "grid_kw < 0.05",
              [("end", {"$": "grid_dir", "ne": 1}), ("start", {"$": "grid_dir", "eq": 1})])
f_ev = flow("f_ev", [(44, 92.3), (44, 96.2), (71.2, 96.2), (71.2, 83.6)], "ev_kw", "e",
            "ev_present * ev_plugged * ev_kw < 0.05", [("end", None)])
f_car = flow("f_car", [(72.6, 77.5), (73.9, 77.5), (73.9, 84.2), (74.9, 84.2)], "ev_kw", "e",
             "ev_present * ev_plugged * ev_kw < 0.05", [("end", None)])
# bat_dir: 1 = charging (arrow into the stone). f_bat path runs inverter -> stone.
f_bat["children"][-2]["hidden"] = {"$": "bat_dir", "ne": 1}   # end head (at stone) when charging
f_bat["children"][-1]["hidden"] = {"$": "bat_dir", "eq": 1}   # start head (at inverter) when discharging
# grid_dir: 1 = importing (arrow into the house); path runs meter -> house.
f_grid["children"][-2]["hidden"] = {"$": "grid_dir", "ne": 1}
f_grid["children"][-1]["hidden"] = {"$": "grid_dir", "eq": 1}

solar_leader = shapes("sol_lead", [line([(31, 37.6), (31, 43.2)], "leader")])

ev_on = "ev_present * ev_plugged * ev_kw < 0.05"
energy_labels = [
    reading((31, 30.5), [vu("pv", num("pv_kw", 0, 99.9), "kW", "s")], "Solar", "s"),
    reading((10.3, 55.5), [vu("grid_v", num("grid_kw", 0, 99.9), "kW", "n")], "Grid", "n"),
    reading((61, 65.5), [vu("inv", num("inv_kw", 0, 99.9), "kW", "n")], "Inverter", "n"),
    reading((91.5, 31.5), [vu("batp", num("bat_pct", 0, 100, 1), "%", "s"),
                           vu("batk", num("bat_kw", 0, 99.9), "kW", "s")], "Battery", "s"),
    {"type": "box", "id": "home_pl", "class": "plaque", "at": [29, 83.5], "width": "16%", "height": "13%",
     "padding": 0, "children": [
         {"type": "col", "at": [50, 50], "align": "center", "gap": 0, "children": [
             {"type": "row", "gap": "0.5mm", "align": "end", "children": [
                 lab(num("home_kw", 0, 99.9), "zval", "home"), lab("kW", "zcap")]},
             lab("Home", "zcap")]}]},
    {"type": "col", "id": "ev_rd", "at": [85, 69.5], "align": "center", "gap": 0,
     "hidden": {"$": "ev_present", "eq": 0}, "children": [
         {"type": "row", "gap": "2mm", "align": "end", "children": [
             vu("evkw", num("ev_kw", 0, 22), "kW", "n", {"expr": ev_on}),
             vu("evsoc", num("ev_soc", 0, 100, 1), "%", "n")]},
         lab("Charging", "cap_n", "ev_chg", {"expr": ev_on}),
         lab("Plugged in", "cap_n", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
         lab("Not plugged in", "cap_n", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})]},
    {"type": "col", "id": "ceci_car", "at": [83.5, 70.5], "align": "center", "gap": 0,
     "hidden": {"$": "ev_present", "eq": 1},
     "children": [lab("Ceci n'est pas", "ceci_n"), lab("une voiture.", "ceci_n")]},
]

hero_e = {"type": "box", "id": "hero_e", "at": [66.5, 8], "width": "65%", "height": "15%", "padding": 0,
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
          "children": [
              {"type": "col", "at": [24, 50], "align": "start", "gap": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "htit", "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hcap", "hero_sub")]},
              {"type": "row", "at": [72, 50], "gap": "0.8mm", "align": "end", "children": [
                  lab(num("grid_kw", 0, 99.9), "hnum", "grid"), lab("kW", "htit")]}]}

# ------------------------------------------------------------------ heat view
f_z1 = flow("f_z1", [(15.2, 88), (20.6, 88)], "hp_kw", "h", "hp_on * z1_on < 1", [("end", None)])
f_z2 = flow("f_z2", [(15.2, 82.5), (17.4, 82.5), (17.4, 68), (20.6, 68)], "hp_kw", "h", "hp_on * z2_on < 1", [("end", None)])
f_dhw = flow("f_dhw", [(11, 92.3), (11, 96.2), (52, 96.2), (52, 92.6)], "hp_kw", "h",
             "hp_on * dhw_on < 1", [("end", None)])
warm = shapes("warm", [
    rect(37.5, 64, 42.5, 72, "win_dim", {"$": "z2_on", "eq": 1}),
    rect(37.5, 64, 42.5, 72, "win_warm", {"$": "z2_on", "eq": 0}),
    rect(37.5, 79, 42.5, 92, "win_dim", {"$": "z1_on", "eq": 1}),
    rect(37.5, 79, 42.5, 92, "win_warm", {"$": "z1_on", "eq": 0}),
    rect(39.7, 64, 40.3, 72, "mullion"), rect(39.7, 79, 40.3, 92, "mullion"),
])


def zone_plaque(zid, n, y, on_key, sp_key):
    return {"type": "box", "id": zid + "_pl", "class": "plaque", "at": [29, y], "width": "16%",
            "height": "13%", "padding": 0, "children": [
                {"type": "col", "at": [50, 50], "align": "center", "gap": 0, "children": [
                    lab({"$": on_key, "eq": 1, "then": f"Zone {n} heats", "else": f"Zone {n} idle"},
                        "zcap", zid + "_st"),
                    {"type": "row", "gap": "0.5mm", "align": "end", "children": [
                        lab("set", "zcap"), lab(num(sp_key, 5, 35), "zval", zid + "_sp"), lab("°C", "zcap")]}]}]}


heat_labels = [
    zone_plaque("z2", 2, 68, "z2_on", "z2_sp"),
    zone_plaque("z1", 1, 84, "z1_on", "z1_sp"),
    dict(reading((9.9, 76.3), [vu("hpkw", num("hp_kw", 0, 99.9), "kW", "n")], "Heat pump", "n", align="start"), width="13%"),
    reading((60.7, 83), [vu("dhw", num("dhw_t", 0, 99, 1), "°C", "n")], "Hot water", "n"),
]


def zone_hero(zid, x0, x1, n, key):
    return {"type": "box", "class": "hero_h", "at": [r2((x0 + x1) / 2), 8], "width": f"{x1 - x0}%",
            "height": "15%", "padding": 0, "children": [
                {"type": "row", "at": [50, 50], "gap": "0.4mm", "align": "center", "children": [
                    {"type": "col", "align": "center", "gap": 0, "children": [
                        lab("Zone", "zcap"), lab(n, "zval")]},
                    lab(num(key, 0, 99.9), "znum", zid),
                    lab("°", "zval")]}]}


heat_head = [zone_hero("z1t", 34, 66, "1", "z1_t"), zone_hero("z2t", 67, 99, "2", "z2_t")]


# ------------------------------------------------------------------ header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 7.8], "width": f"{x1 - x0}%", "height": "14%",
            "padding": 0, "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, "tabt", at=[50, 50])]}


ceci = lab("Ceci n'est pas une maison.", "ceci", "ceci", at=[16, 18.5])

root_children = [
    sky,
    shapes("clouds_a", clouds_a),
    shapes("clouds_b", clouds_b + [line([(0, 0), (0, 0)], "leader")][:0]),
    shapes("men", men),
    shapes("trees", trees),
    shapes("street", street + lamp + grid_dev),
    shapes("house", house + pv),
    shapes("devs", inverter + tank + hp),
    shapes("garage", garage),
    shapes("stone", stone + [bat_fill]),
    shapes("car", car, {"$": "ev_present", "eq": 0}),
    cable,
    *nocar,
    ceci,
    tab("tab_e", 1, 15, "Energy", 0),
    tab("tab_h", 16, 33, "Heat pump", 1),
    group("energy", [f_pv, f_home, f_bat, f_grid, f_ev, f_car, solar_leader, hero_e, *energy_labels],
          {"$": "view", "ne": 0}),
    group("heat", [warm, f_z1, f_z2, f_dhw, *heat_head, *heat_labels], {"$": "view", "ne": 1}),
]

doc = {"lumilang": 1, "id": "magritte_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background_color": NIGHT}, "children": root_children}}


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
        if o.get("type") == "polygon":
            c = o.get("class"); cs = c if isinstance(c, list) else [c]
            for x in cs:
                if isinstance(x, str): used.add(x)
                elif isinstance(x, dict): used.update(v for k, v in x.items() if k in ("then", "else"))
        for v in o.values(): walk(v)
    elif isinstance(o, list):
        for v in o: walk(v)
walk(doc)
for k, c in CLASSES.items():
    if k not in used and "fill_color" in c and "background_color" in c: del c["fill_color"]

# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "13": "#73a6de",
    "16.8": "#f7f7ef",
    "16.11": "#94bee7",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
