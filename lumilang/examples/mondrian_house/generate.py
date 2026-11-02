#!/usr/bin/env python3
"""Generate mondrian_house.lumi.json, the energy house as mondrian paints it.

A De Stijl grid: devices as flat colour cells between black bars, readings in white cells, dashed flows along the bars.

The painter's own builder; the readings and the example's name come from _art.py.
"""
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


PXX, PXY = 4.8, 3.2          # px per percent on the 480x320 base board

def r2(v): return round(v, 2)

def cell(x0, y0, x1, y1, cls, hidden=None):
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)],
         "width": f"{x1 - x0}%", "height": f"{y1 - y0}%", "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def sq(x, y, cls, size="1.3mm"):
    return {"type": "box", "at": [r2(x), r2(y)], "width": size, "height": size, "class": cls}

def head(tip, d, cls, hidden=None, L=13, hw=8):
    """Arrowhead polygon, tip at (x, y) in percent, pointing d in r/l/u/d."""
    x, y = tip
    Lx, Ly, hx, hy = L / PXX, L / PXY, hw / PXX, hw / PXY
    if d == "r": pts = [[x, y], [x - Lx, y - hy], [x - Lx, y + hy]]
    if d == "l": pts = [[x, y], [x + Lx, y - hy], [x + Lx, y + hy]]
    if d == "d": pts = [[x, y], [x - hx, y - Ly], [x + hx, y - Ly]]
    if d == "u": pts = [[x, y], [x - hx, y + Ly], [x + hx, y + Ly]]
    n = {"type": "polygon", "points": [[r2(a), r2(b)] for a, b in pts], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def along(path, step):
    """Points every `step` px along a polyline given in percent."""
    out, carry = [], step / 2
    for (x0, y0), (x1, y1) in zip(path, path[1:]):
        dx, dy = (x1 - x0) * PXX, (y1 - y0) * PXY
        seg = (dx * dx + dy * dy) ** 0.5
        t = carry
        while t < seg - 4:
            out.append((x0 + (x1 - x0) * t / seg, y0 + (y1 - y0) * t / seg))
            t += step
        carry = t - seg
    return out

def flow(fid, path, key, heads, line_cls, sq_cls, gate, step=26):
    """A Broadway-Boogie-Woogie flow: a line in three weights (thin <2, medium <6,
    thick >=6 kW), arrowheads, and small coloured squares along it."""
    pts = [[r2(x), r2(y)] for x, y in path]
    ch = []
    for w, hid in (("0.45mm", f"{key} >= 2"), ("0.8mm", f"({key} < 2) + ({key} >= 6)"),
                   ("1.25mm", f"{key} < 6")):
        ch.append({"type": "line", "points": pts, "class": line_cls,
                   "style": {"stroke-width": w}, "hidden": {"expr": hid}})
    for i, (x, y) in enumerate(along(path, step)):
        ch.append(sq(x, y, sq_cls[i % len(sq_cls)]))
    ch += heads
    return {"type": "shapes", "id": fid, "width": "100%", "height": "100%", "at": [50, 50],
            "hidden": {"expr": gate}, "children": ch}

def lab(text, cls, at, lid=None, hidden=None, **kw):
    n = {"type": "label", "class": cls, "text": text}
    if at is not None: n["at"] = list(at)
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    n.update(kw)
    return n

def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

def reading(rid, at, value, unit, name, hidden=None, extra=None):
    """Value first, unit after it, the device's name below in caption."""
    rows = [{"type": "row", "gap": "0.6mm", "align": "end", "children": [
                {"type": "label", "id": rid, "class": "val", "text": value},
                {"type": "label", "class": "cap", "text": unit}]}]
    if extra: rows += extra
    if name: rows.append({"type": "label", "class": "cap", "text": name})
    n = {"type": "col", "at": list(at), "align": "center", "gap": 0, "children": rows}
    if hidden is not None: n["hidden"] = hidden
    return n

E = {"$": "view", "eq": 0, "then": None}        # placeholder, see dev()
def dev(on_view, colour):
    """A device cell: its colour in its own view, a quiet silhouette in the other."""
    return [{"$": "view", "eq": on_view, "then": colour, "else": "quiet"}]

CLASSES = {
    "white": {"background-color": "fg"},
    "off": {"background-color": "fg", "opacity": 92},
    "red": {"background-color": "danger"},
    "blue": {"background-color": "cool"},
    "yellow": {"background-color": "light"},
    "black": {"background-color": "bg"},
    "quiet": {"background-color": "muted", "opacity": 55},
    "hero_ok": {"background-color": "ok"},
    "hero_bad": {"background-color": "danger"},
        "fl_e": {"stroke-color": "light"},
    "fl_h": {"stroke-color": "danger"},
    "cable": {"stroke-color": "fg", "stroke-width": 2},
    "hd_e": {"fill-color": "light"},
    "hd_h": {"fill-color": "danger"},
    "bay": {"border-color": "bg", "border-width": 2, "background-color": "fg"},
    "val": {"font": "label", "color": "on-accent"},
    "cap": {"font": "caption", "color": "on-accent"},
    "hnum": {"font": "numeral", "color": "on-accent"},
    "htit": {"font": "title", "color": "on-accent"},
    "tabt": {"font": "body", "color": "on-accent"},
    "tab": {"background-color": "fg",
            "while": [{"state": "pressed", "background-color": "light"}]},
    "tab_on": {"background-color": "light"},
}

# ---------------------------------------------------------------- composition
# columns: A 0-16 | rooms 18-43 | utility 45-55 | D 57-75 | garage 77-100
# rows: header 0-15 | r0 18-29 | r1 32-43 | r2 46-69 | r3 72-91 | ground 91-100
static = [
    # r0: sky with the solar panels on the upper roof tier
    cell(0, 18, 27, 29, "white"),                       # PV reading
    cell(29, 18, 39, 29, dev(0, "yellow")),             # PV panel 1
    cell(41, 18, 51, 29, dev(0, "yellow")),             # PV panel 2
    cell(53, 18, 75, 29, "white"),                      # inverter reading
    cell(77, 18, 91, 29, "off"),
    cell(93, 18, 100, 29, "blue"),
    # r1: the big red stepped roof, inverter, garage roof
    cell(0, 32, 5, 43, "yellow"),
    cell(7, 32, 16, 43, "off"),
    cell(18, 32, 55, 43, "red"),                        # roof, lower tier
    cell(57, 32, 66, 43, dev(0, "blue")),               # inverter
    cell(68, 32, 75, 43, "yellow"),
    cell(77, 32, 100, 43, "off"),
    # r2/r3: grid + heat pump column
    cell(0, 46, 16, 62, dev(0, "blue")),                # grid connection
    cell(0, 65, 16, 75, "white"),                       # heat pump reading
    cell(0, 78, 16, 91, dev(1, "red")),                 # heat pump
    # rooms
    cell(18, 46, 43, 69, "white"),                      # upper floor (zone 2)
    cell(18, 72, 43, 91, "white"),                      # ground floor (zone 1)
    cell(45, 46, 55, 91, dev(1, "blue")),               # hot-water tank
    # D column
    cell(57, 46, 75, 69, "white"),                      # battery / hot-water reading
    cell(57, 72, 75, 91, "white"),                      # battery body
    # garage
    cell(77, 46, 100, 62, "white"),                     # car reading
    cell(77, 65, 81, 80, dev(0, "yellow")),             # wallbox
    cell(77, 83, 81, 91, "off"),
    cell(83, 65, 100, 91, "white"),                     # parking bay
]
# battery level: blue rising from the bottom of the battery cell (19% of the scene tall)
bat_fill = {"type": "box", "at": [66, {"expr": "91 - bat_pct * 0.095"}], "width": "18%",
            "height": {"expr": "bat_pct * 0.19 * 1%"}, "class": dev(0, "blue")}
static.append(bat_fill)

car = [  # a stepped red block on two black square wheels, in the bay
    cell(84, 77, 99, 86, dev(0, "red")),
    cell(87, 71, 96, 77, dev(0, "red")),
    sq(87.5, 87, "black", "2mm"), sq(95.5, 87, "black", "2mm"),
]
car_g = {"type": "shapes", "id": "car", "width": "100%", "height": "100%", "at": [50, 50],
         "hidden": {"$": "ev_present", "eq": 0}, "children": car}
nocar = [
    {"type": "box", "id": "bay_outline", "class": "bay", "at": [91.5, 79.5], "width": "14%", "height": "18%",
     "hidden": {"$": "ev_present", "eq": 1}},
    lab("No car", "cap", (91.5, 79.5), "nocar", {"$": "ev_present", "eq": 1}),
]

# ---------------------------------------------------------------- flows
SQ_E = ["sq_r", "sq_b", "sq_w"]
SQ_H = ["sq_y", "sq_b", "sq_w"]
CLASSES.update({"sq_r": {"background-color": "danger"}, "sq_b": {"background-color": "cool"},
                "sq_w": {"background-color": "fg"}, "sq_y": {"background-color": "light"}})

f_pv = flow("f_pv", [(34, 30.5), (61.5, 30.5)], "pv_kw",
            [head((61.5, 33), "d", "hd_e")], "fl_e", SQ_E, "pv_kw < 0.05")
f_home = flow("f_home", [(59.5, 44.5), (44, 44.5), (44, 82)], "home_kw",
              [head((42.6, 82), "l", "hd_e")], "fl_e", SQ_E, "home_kw < 0.05")
f_bat = flow("f_bat", [(64, 44.5), (76, 44.5), (76, 70.5), (66, 70.5)], "bat_kw",
             [head((66, 73), "d", "hd_e", {"$": "bat_dir", "ne": 1}),
              head((64, 42), "u", "hd_e", {"$": "bat_dir", "eq": 1})],
             "fl_e", SQ_E, "bat_kw < 0.05")
f_grid = flow("f_grid", [(17, 54), (17, 85)], "grid_kw",
              [head((18.9, 85), "r", "hd_e", {"$": "grid_dir", "ne": 1}),
               head((15.1, 54), "l", "hd_e", {"$": "grid_dir", "eq": 1})],
              "fl_e", SQ_E, "grid_kw < 0.05")
f_ev = flow("f_ev", [(30, 93.5), (76, 93.5), (76, 75)], "ev_kw",
            [head((77.9, 75), "r", "hd_e")], "fl_e", SQ_E, "ev_present * ev_plugged * ev_kw < 0.05")
cable = {"type": "shapes", "id": "cable", "width": "100%", "height": "100%", "at": [50, 50],
         "hidden": {"expr": "ev_present * ev_plugged < 1"},
         "children": [{"type": "line", "points": [[81, 72.5], [82, 72.5], [82, 81.5], [83.5, 81.5]], "class": "cable"}]}
f_car = flow("f_car", [(82, 68), (82, 81.5)], "ev_kw",
             [head((84.2, 81.5), "r", "hd_e")], "fl_e", ["sq_r"], "ev_present * ev_plugged * ev_kw < 0.05", step=40)

f_z2 = flow("f_z2", [(17, 87), (17, 57)], "hp_kw",
            [head((18.9, 57), "r", "hd_h")], "fl_h", SQ_H, "hp_on * z2_on < 1")
f_z1 = flow("f_z1", [(8, 93.5), (30, 93.5)], "hp_kw",
            [head((30, 90.2), "u", "hd_h")], "fl_h", SQ_H, "hp_on * z1_on < 1")
f_dhw = flow("f_dhw", [(3.5, 92), (3.5, 97.5), (50, 97.5)], "hp_kw",
             [head((50, 90.2), "u", "hd_h")], "fl_h", SQ_H, "hp_on * dhw_on < 1")

# ---------------------------------------------------------------- readings
energy_labels = [
    reading("pv", (13.5, 23.5), num("pv_kw", 0, 99.9), "kW", "Solar"),
    reading("inv", (64, 23.5), num("inv_kw", 0, 99.9), "kW", "Inverter"),
    reading("batp", (66, 57.5), num("bat_pct", 0, 100, 1), "%", "Battery",
            extra=[{"type": "row", "gap": "0.6mm", "align": "end", "children": [
                {"type": "label", "id": "batk", "class": "val", "text": num("bat_kw", 0, 99.9)},
                {"type": "label", "class": "cap", "text": "kW"}]}]),
    reading("home", (30.5, 81.5), num("home_kw", 0, 99.9), "kW", "Home"),
    lab("Grid", "cap", (8, 54), "gridname"),
    # car states: line 1 the charge power (charging only), line 2 charge level and status
    {"type": "col", "at": [88.5, 54], "align": "center", "gap": 0, "children": [
        {"type": "row", "id": "ev_l1", "gap": "0.6mm", "align": "end",
         "hidden": {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}, "children": [
            {"type": "label", "id": "evkw", "class": "val", "text": num("ev_kw", 0, 22)},
            {"type": "label", "class": "cap", "text": "kW"}]},
        {"type": "row", "id": "ev_l2", "gap": "0.6mm", "align": "end",
         "hidden": {"$": "ev_present", "eq": 0}, "children": [
            {"type": "label", "id": "evsoc", "class": "val", "text": num("ev_soc", 0, 100, 1)},
            {"type": "label", "class": "cap", "text": "%"},
            ]},
        lab("Car charging", "cap", None, "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Car plugged in", "cap", None, "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Car not plugged", "cap", None, "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}),
        lab("Garage", "cap", None, "ev_name", {"$": "ev_present", "eq": 1})]},
]
heat_labels = [
    reading("hp", (8, 70), num("hp_kw", 0, 99.9), "kW", "Heat pump"),
    reading("dhw", (66, 57.5), num("dhw_t", 0, 99, 1), "°C", "Hot water"),
    {"type": "col", "at": [30.5, 57.5], "align": "center", "children": [
        {"type": "row", "gap": "1.5mm", "children": [lab("Zone 2", "cap", None), lab({"$": "z2_on", "eq": 1, "then": "heating", "else": "idle"}, "cap", None, "z2st")]},
        {"type": "row", "gap": "0.6mm", "align": "end", "children": [
            lab("set", "cap", None), {"type": "label", "id": "z2sp", "class": "val", "text": num("z2_sp", 5, 35)},
            lab("°C", "cap", None)]}]},
    {"type": "col", "at": [30.5, 81.5], "align": "center", "children": [
        {"type": "row", "gap": "1.5mm", "children": [lab("Zone 1", "cap", None), lab({"$": "z1_on", "eq": 1, "then": "heating", "else": "idle"}, "cap", None, "z1st")]},
        {"type": "row", "gap": "0.6mm", "align": "end", "children": [
            lab("set", "cap", None), {"type": "label", "id": "z1sp", "class": "val", "text": num("z1_sp", 5, 35)},
            lab("°C", "cap", None)]}]},
]
for col in heat_labels[2:]:
    for c in col["children"]:
        c.pop("at", None)
        for cc in c.get("children", []): cc.pop("at", None)

# ---------------------------------------------------------------- header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 7.5],
            "width": f"{x1 - x0}%", "height": "15%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [{"type": "label", "class": "tabt", "text": text, "at": [50, 50]}]}

hero_e = {"type": "box", "id": "hero_e", "at": [69.5, 7.5], "width": "61%", "height": "15%",
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
          "children": [
              {"type": "col", "at": [24, 50], "align": "start", "gap": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "htit", None, "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "cap", None, "hero_sub")]},
              {"type": "row", "at": [72, 50], "gap": "0.8mm", "align": "end", "children": [
                  {"type": "label", "id": "grid", "class": "hnum", "text": num("grid_kw", 0, 99.9)},
                  lab("kW", "htit", None)]}]}
for c in hero_e["children"]:
    for cc in c["children"]: cc.pop("at", None)

def zone_hero(zid, x0, x1, n, key):
    return {"type": "box", "at": [r2((x0 + x1) / 2), 7.5], "width": f"{x1 - x0}%", "height": "15%",
            "class": "white", "children": [
                {"type": "row", "at": [50, 50], "gap": "0.4mm", "align": "center", "children": [
                    {"type": "col", "align": "center", "gap": 0, "children": [
                        {"type": "label", "class": "cap", "text": "Zone"},
                        {"type": "label", "class": "val", "text": n}]},
                    {"type": "label", "id": zid, "class": "hnum", "text": num(key, 0, 99.9)},
                    {"type": "label", "class": "val", "text": "°"}]}]}

hero_h = {"type": "box", "id": "hero_h", "at": [71.5, 7.5], "width": "57%", "height": "15%",
          "children": [], "hidden": {"$": "view", "ne": 1}}
# the heat hero spans two cells: zone 1 and zone 2
heat_head = [zone_hero("z1t", 39, 69, "1", "z1_t"), zone_hero("z2t", 71, 100, "2", "z2_t")]

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "hidden": hidden, "children": children}

def shapes(sid, ch):
    return {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}

root_children = [
    shapes("art_a", static[:14]),
    shapes("art_b", static[14:]),
    car_g,
    *nocar,
    tab("tab_e", 0, 16, "Energy", 0),
    tab("tab_h", 18, 37, "Heat pump", 1),
    group("energy", [f_pv, f_home, f_bat, f_grid, f_ev, cable, f_car, hero_e, *energy_labels],
          {"$": "view", "ne": 0}),
    group("heat", [f_z2, f_z1, f_dhw, *heat_head, *heat_labels], {"$": "view", "ne": 1}),
]

doc = {"lumilang": 1, "id": "mondrian_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": "bg"}, "children": root_children}}

def strip_none(o):
    if isinstance(o, dict):
        return {k: strip_none(v) for k, v in o.items() if not (k == "at" and v is None)}
    if isinstance(o, list): return [strip_none(v) for v in o]
    return o
doc = strip_none(doc)
def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o: o["padding"] = 0
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)

# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "4": "#f7efef",
    "7.8": "#f7efef",
    "7.9": "#f7efef",
    "7.10": "#f7efef",
    "7.11": "#f7efef",
    "7.12": "#52baef",
    "7.13": "#f7efef",
    "8.5": "#f7efef",
    "8.6": "#f7efef",
    "8.7": "#f7efef",
    "8.8": "#f7efef",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
