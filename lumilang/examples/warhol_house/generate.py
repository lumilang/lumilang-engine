#!/usr/bin/env python3
"""Generate warhol_house.lumi.json - Warhol: a four-panel screen print in clashing colour."""
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


W, H = 480, 320
MX, MY = 3, 2                      # misregistration of the colour plate, px


def X(px): return min(100, max(0, round(px * 100 / W, 2)))
def Y(py): return min(100, max(0, round(py * 100 / H, 2)))
def P(x, y): return [X(x), Y(y)]
def pc(n): return f"{max(1, round(n))}%"


CLASSES = {}
def pcls(tok):
    CLASSES[f"p_{tok}"] = {"fill-color": tok}
    return f"p_{tok}"
def bcls(tok):
    CLASSES[f"b_{tok}"] = {"background-color": tok}
    return f"b_{tok}"


def dev(view, tok, kind="p"):
    """Colour in its own view, a quiet grey silhouette in the other."""
    f = pcls if kind == "p" else bcls
    return [{"$": "view", "eq": view, "then": f(tok), "else": f("outline")}]


def poly(pts, cls, hidden=None, dx=0, dy=0):
    n = {"type": "polygon", "points": [P(x + dx, y + dy) for x, y in pts], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n


def key(pts, w=2, closed=True, hidden=None, cls="key"):
    pts = list(pts) + ([pts[0]] if closed else [])
    n = {"type": "line", "points": [P(x, y) for x, y in pts], "class": cls}
    if w != 2: n["style"] = {"stroke-width": w}
    if hidden is not None: n["hidden"] = hidden
    return n


def plate(pts, cls, hidden=None, keyw=2):
    """A silkscreen plate: flat colour shifted by the misregistration, key line on top."""
    return [poly(pts, cls, hidden, MX, MY), key(pts, keyw, True, hidden)]


def rect(x0, y0, x1, y1): return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]


def disc(cx, cy, d, cls, hidden=None):
    """Round things are sized in px so they stay round on every board."""
    n = {"type": "box", "at": P(cx, cy), "width": d, "height": d, "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n


def shapes(sid, children, hidden=None):
    """Full-panel shapes groups of at most SHAPES_MAX children."""
    out = []
    for i in range(0, len(children), _art.SHAPES_MAX):
        g = {"type": "shapes", "id": f"{sid}{i // _art.SHAPES_MAX}" if len(children) > _art.SHAPES_MAX else sid,
             "width": "100%", "height": "100%", "at": [50, 50], "children": children[i:i + _art.SHAPES_MAX]}
        if hidden is not None: g["hidden"] = hidden
        out.append(g)
    return out


# ---------------------------------------------------------------- palette
CLASSES.update({
    "key": {"stroke-color": "bg", "stroke-width": 2},
    "keyw": {"stroke-color": "fg", "stroke-width": 2},
    "disc": {"border-radius": 99},
    "val": {"font": "label", "color": "on-accent"},
    "cap": {"font": "caption", "color": "on-accent"},
    "capw": {"font": "caption", "color": "fg"},
    "chip": {"background-color": "fg", "border-color": "bg", "border-width": 2},
    "band": {"font": "caption", "color": "on-accent", "background-color": "danger",
             "text-align": "center", "padding": 1},
    "hnum": {"font": "numeral", "color": "on-accent"},
    "htit": {"font": "title", "color": "on-accent"},
    "tabt": {"font": "body", "color": "on-accent"},
    "tab": {"background-color": "shade", "border-color": "bg", "border-width": 3,
            "while": [{"state": "pressed", "background-color": "fg"}]},
    "tab_on": {"background-color": "light"},
    "hero_ok": {"background-color": "ok", "border-color": "bg", "border-width": 3},
    "hero_bad": {"background-color": "danger", "border-color": "bg", "border-width": 3},
    "ztile1": {"background-color": "cool", "border-color": "bg", "border-width": 3},
    "ztile2": {"background-color": "heat", "border-color": "bg", "border-width": 3},
    "bay": {"border-color": "fg", "border-width": 2, "background-opacity": 0},
})
for t in ("bg", "fg", "danger", "light", "cool", "shade", "heat", "ok", "water",
          "muted", "outline"):
    pcls(t); bcls(t)
for t in ("bg", "fg", "light", "outline", "muted", "danger", "cool"):
    CLASSES[f"d_{t}"] = {"background-color": t, "border-radius": 99}

# ---------------------------------------------------------------- the print
GROUND = 298
sky = []
for (x0, x1), tok in zip(((0, 117), (120, 237), (240, 357), (360, 480)),
                         ("water", "shade", "light", "cool")):
    sky.append(poly(rect(x0, 54, x1, GROUND), pcls(tok)))

# grid connection: a pole with a cross-arm and two wires leaving the print
pole = [
    key([(22, 118), (22, GROUND)], 4, False),
    key([(6, 128), (38, 128)], 4, False),
    key([(0, 112), (8, 126)], 1, False), key([(0, 140), (36, 126)], 1, False),
]
pole_lamps = [disc(8, 124, 7, [{"$": "view", "eq": 0, "then": "d_danger", "else": "d_outline"}]),
              disc(36, 124, 7, [{"$": "view", "eq": 0, "then": "d_danger", "else": "d_outline"}])]

# heat pump: outdoor unit with a fan and grille
hp = (plate(rect(40, 252, 116, GROUND), dev(1, "cool"))
      + [disc(66, 275, 34, [{"$": "view", "eq": 1, "then": "d_bg", "else": "d_outline"}]),
         disc(66, 275, 10, [{"$": "view", "eq": 1, "then": "d_fg", "else": "d_muted"}])]
      + [key([(92, y), (110, y)], 2, False) for y in (262, 270, 278, 286)])

# the house: pink roof, two storeys, printed off-register
APEX, EL, ER = (219, 70), (134, 160), (304, 160)
house = (plate([APEX, ER, EL], pcls("danger"), keyw=3)
         + plate(rect(146, 160, 292, 228), pcls("ok"), keyw=3)
         + plate(rect(146, 228, 292, GROUND), pcls("heat"), keyw=3)
         + [key([(146, 228), (292, 228)], 3, False)])

# solar: three panels down the right slope, the same panel in three colours
def slope(t): return (APEX[0] + (ER[0] - APEX[0]) * t, APEX[1] + (ER[1] - APEX[1]) * t)
NX, NY = -0.727 * 15, 0.687 * 15          # 15 px into the roof, perpendicular to the slope
solar = []
for (t0, t1), tok in zip(((0.12, 0.36), (0.40, 0.64), (0.68, 0.92)), ("cool", "light", "shade")):
    a, b = slope(t0), slope(t1)
    a, b = (a[0] - 5.8, a[1] + 5.5), (b[0] - 5.8, b[1] + 5.5)
    q = [a, b, (b[0] + NX, b[1] + NY), (a[0] + NX, a[1] + NY)]
    solar += plate(q, dev(0, tok))
    m0, m1 = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2), None
    solar.append(key([m0, (m0[0] + NX, m0[1] + NY)], 1, False))
solar.append(key([APEX, ER], 3, False))

# Warhol flowers: the same four-petal flower printed in two panels in swapped colours
def flower(cx, cy, petal, centre):
    out = []
    for dx, dy in ((-7, -7), (7, -7), (-7, 7), (7, 7)):
        out.append(disc(cx + dx, cy + dy, 16, petal))
    out.append(disc(cx, cy, 10, centre))
    return out
flowers = flower(72, 88, "d_danger", "d_light") + flower(156, 92, "d_light", "d_danger")

# inverter: a box with a sine wave
inverter = plate(rect(316, 156, 364, 186), dev(0, "fg")) + [
    key([(324, 171), (330, 164), (336, 171), (342, 178), (348, 171), (354, 164)], 2, False)]

# soup cans: lid, red top band, white label, silver rim (battery and hot water)
def can(cx, w, top, bottom, view, rim="muted"):
    x0, x1 = cx - w / 2, cx + w / 2
    mid = top + (bottom - top) * 0.36
    low = bottom - 10
    parts = (plate(rect(x0, top, x1, mid), dev(view, "danger"))
             + plate(rect(x0, mid, x1, low), dev(view, "fg"))
             + plate(rect(x0, low, x1, bottom), dev(view, rim)))
    lid = [poly([(x0, top), (x0 + 6, top - 6), (x1 - 6, top - 6), (x1, top)], dev(view, rim)),
           key([(x0, top), (x0 + 6, top - 6), (x1 - 6, top - 6), (x1, top)], 2, False)]
    medal = [disc(x0 + 6, low, 9, [{"$": "view", "eq": view, "then": "d_light", "else": "d_outline"}])]
    return lid + parts + medal

BAT = dict(cx=340, w=56, top=214, bottom=GROUND)
DHW = dict(cx=263, w=58, top=238, bottom=GROUND)
battery = can(**BAT, view=0)
tank = can(**DHW, view=1)

# garage with wallbox and parking bay
garage = (plate(rect(376, 196, 478, 206), pcls("danger"), keyw=3)
          + plate(rect(380, 206, 476, GROUND), pcls("shade"), keyw=3)
          + [poly(rect(386, 212, 470, GROUND), pcls("bg"))])
wallbox = plate(rect(388, 236, 398, 266), dev(0, "light")) + [
    disc(393, 244, 5, [{"$": "view", "eq": 0, "then": "d_bg", "else": "d_outline"}])]

# car: pop coupe in hot pink, wheels in black and white
CAR_H = {"$": "ev_present", "eq": 0}
car = [poly([(410, 278), (418, 266), (448, 264), (466, 276), (470, 290), (410, 290)],
            dev(0, "danger"), CAR_H, MX, MY),
       key([(410, 278), (418, 266), (448, 264), (466, 276), (470, 290), (410, 290), (410, 278)], 2,
           False, CAR_H),
       poly([(422, 268), (444, 267), (452, 275), (422, 276)], dev(0, "cool"), CAR_H),
       disc(422, 291, 12, "d_bg", CAR_H), disc(422, 291, 5, "d_fg", CAR_H),
       disc(458, 291, 12, "d_bg", CAR_H), disc(458, 291, 5, "d_fg", CAR_H)]
PLUG = {"expr": "ev_present * ev_plugged < 1"}
cable = [key([(398, 258), (404, 258), (404, 282), (408, 282)], 2, False, PLUG, "keyw")]

# ---------------------------------------------------------------- flows
def head(tip, d, cls, hidden=None, L=12, hw=7):
    x, y = tip
    if d == "r": pts = [(x, y), (x - L, y - hw), (x - L, y + hw)]
    if d == "l": pts = [(x, y), (x + L, y - hw), (x + L, y + hw)]
    if d == "d": pts = [(x, y), (x - hw, y - L), (x + hw, y - L)]
    if d == "u": pts = [(x, y), (x - hw, y + L), (x + hw, y + L)]
    return [poly(pts, pcls("bg"), hidden, MX, MY), poly(pts, cls, hidden)]


def flow(fid, path, key_, heads, colour, gate):
    """A flow printed twice: a black plate off-register under a colour line;
    thin below 2 kW, medium to 6 kW, thick above."""
    pts = [P(x, y) for x, y in path]
    sh = [P(x + MX, y + MY) for x, y in path]
    ch = []
    for w, hid in (("0.4mm", f"{key_} >= 2"), ("0.75mm", f"({key_} < 2) + ({key_} >= 6)"),
                   ("1.25mm", f"{key_} < 6")):
        ch.append({"type": "line", "points": sh, "class": "fl_k", "style": {"stroke-width": w},
                   "hidden": {"expr": hid}})
        ch.append({"type": "line", "points": pts, "class": colour, "style": {"stroke-width": w},
                   "hidden": {"expr": hid}})
    for h in heads: ch += h
    return shapes(fid, ch, {"expr": gate})


CLASSES.update({"fl_k": {"stroke-color": "bg"}, "fl_e": {"stroke-color": "fg"},
                "fl_h": {"stroke-color": "heat"}})
HE, HH = pcls("fg"), pcls("heat")

f_pv = flow("f_pv", [(268, 122), (340, 122), (340, 142)], "pv_kw",
            [head((340, 154), "d", HE)], "fl_e", "pv_kw < 0.05")
f_home = flow("f_home", [(316, 178), (306, 178)], "inv_kw",
              [head((294, 178), "l", HE)], "fl_e", "inv_kw < 0.05")
f_bat = flow("f_bat", [(340, 190), (340, 204)], "bat_kw",
             [head((340, 207), "d", HE, {"$": "bat_dir", "ne": 1}),
              head((340, 187), "u", HE, {"$": "bat_dir", "eq": 1})], "fl_e", "bat_kw < 0.05")
f_grid = flow("f_grid", [(30, 200), (132, 200)], "grid_kw",
              [head((144, 200), "r", HE, {"$": "grid_dir", "ne": 1}),
               head((26, 200), "l", HE, {"$": "grid_dir", "eq": 1})], "fl_e", "grid_kw < 0.05")
f_car = flow("f_car", [(404, 270), (404, 282)], "ev_kw", [head((411, 282), "r", HE)], "fl_e",
             "ev_present * ev_plugged * ev_kw < 0.05")
f_ev = flow("f_ev", [(200, GROUND), (200, 310), (393, 310), (393, 280)], "ev_kw",
            [head((393, 268), "u", HE)], "fl_e", "ev_present * ev_plugged * ev_kw < 0.05")

f_z1 = flow("f_z1", [(116, 284), (132, 284)], "hp_kw", [head((144, 284), "r", HH)], "fl_h",
            "hp_on * z1_on < 1")
f_z2 = flow("f_z2", [(116, 262), (130, 262), (130, 194), (132, 194)], "hp_kw",
            [head((144, 194), "r", HH)], "fl_h", "hp_on * z2_on < 1")
f_dhw = flow("f_dhw", [(60, GROUND), (60, 310), (263, 310), (263, 312)], "hp_kw",
             [head((263, 300), "u", HH)], "fl_h", "hp_on * dhw_on < 1")

# ---------------------------------------------------------------- readings
def num(k, lo, hi, step=0.1): return {"$": k, "min": lo, "max": hi, "step": step}

def lab(text, cls, lid=None, hidden=None, **kw):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    n.update(kw)
    return n

def vrow(rid, value, unit, hidden=None, cls="val"):
    n = {"type": "row", "gap": "0.6mm", "align": "end", "padding": 0, "children": [
        lab(value, cls, rid), lab(unit, "cap")]}
    if hidden is not None: n["hidden"] = hidden
    return n

def chip(cid, at, rows, name, hidden=None, name_id=None, w=68):
    """A soup-can label: value first on white, the device's name on the red band."""
    body = {"type": "col", "align": "center", "gap": 0, "padding": "0.6mm", "children": rows}
    kids = [body]
    if name is not None:
        kids.append(lab(name, "band", name_id, width="fill"))
    n = {"type": "col", "id": cid, "class": "chip", "at": P(*at), "align": "center", "gap": 0,
         "width": w, "children": kids}
    if hidden is not None: n["hidden"] = hidden
    return n

def leader(pts, hidden=None): return key(pts, 2, False, hidden)

EV_CHG = {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}
energy_read = [
    chip("c_pv", (348, 86), [vrow("pv", num("pv_kw", 0, 99.9), "kW")], "Solar"),
    chip("c_inv", (438, 86), [vrow("inv", num("inv_kw", 0, 99.9), "kW")], "Inverter"),
    chip("c_home", (219, 194), [vrow("home", num("home_kw", 0, 99.9), "kW")], "Home"),
    lab("Grid", "band", "gridname", at=P(46, 176)),
    # battery: the can's own label carries the reading
    {"type": "col", "id": "c_bat", "at": P(BAT["cx"], 266), "align": "center", "gap": 0,
     "padding": 0, "children": [vrow("batp", num("bat_pct", 0, 100, 1), "%"),
                                vrow("batk", num("bat_kw", 0, 99.9), "kW", cls="cap")]},
    lab("Battery", "cap", "batname", at=P(BAT["cx"], 229)),
    # car: power while charging, charge level while present, status, or "No car"
    {**chip("c_car", (432, 160), w=74, rows=[
        vrow("evkw", num("ev_kw", 0, 22), "kW", EV_CHG),
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%")], name=None, hidden={"$": "ev_present", "eq": 0})},
    lab("No car", "capw", "nocar", at=P(440, 278), hidden={"$": "ev_present", "eq": 1}),
]
for c in energy_read:
    if c.get("id") == "c_car":
        c["children"] += [
            lab("Charging", "band", "ev_chg", EV_CHG, width="fill"),
            lab("Plugged in", "band", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}, width="fill"),
            lab("Unplugged", "band", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}, width="fill")]
energy_lines = [leader([(412, 106), (366, 156)])]

heat_read = [
    chip("c_hp", (72, 228), [vrow("hp", num("hp_kw", 0, 99.9), "kW")], "Heat pump", w=72),
    chip("c_z2", (219, 194), [vrow("z2sp", num("z2_sp", 5, 35), "°C set"),
        lab({"$": "z2_on", "eq": 1, "then": "heating", "else": "idle"}, "cap", "z2st")], "Zone 2", w=80),
    chip("c_z1", (189, 262), [vrow("z1sp", num("z1_sp", 5, 35), "°C set"),
        lab({"$": "z1_on", "eq": 1, "then": "heating", "else": "idle"}, "cap", "z1st")], "Zone 1", w=80),
    {"type": "col", "id": "c_dhw", "at": P(DHW["cx"], 274), "align": "center", "gap": 0,
     "padding": 0, "children": [vrow("dhw", num("dhw_t", 0, 99, 1), "°C")]},
    lab("Hot water", "cap", "dhwname", at=P(DHW["cx"], 249)),
]

# ---------------------------------------------------------------- header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": P((x0 + x1) / 2, 26), "width": pc((x1 - x0) / 4.8),
            "height": "15%", "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, "tabt", at=[50, 50])]}

hero_e = {"type": "box", "id": "hero_e", "at": P(327, 26), "width": "62%", "height": "15%",
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
          "children": [
              {"type": "col", "at": [26, 50], "align": "start", "gap": 0, "padding": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "htit", "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "cap", "hero_sub")]},
              {"type": "row", "at": [76, 50], "gap": "0.8mm", "align": "end", "padding": 0, "children": [
                  lab(num("grid_kw", 0, 99.9), "hnum", "grid"), lab("kW", "htit")]}]}

def zone_tile(zid, x0, x1, n, k, cls):
    return {"type": "box", "at": P((x0 + x1) / 2, 26), "width": pc((x1 - x0) / 4.8), "height": "15%",
            "class": cls, "children": [
                {"type": "row", "at": [50, 50], "gap": "0.6mm", "align": "center", "padding": 0, "children": [
                    {"type": "col", "align": "center", "gap": 0, "padding": 0, "children": [
                        lab("Zone", "cap"), lab(n, "val")]},
                    lab(num(k, 0, 99.9), "hnum", zid), lab("°C", "val")]}]}

heat_head = [zone_tile("z1t", 177, 326, "1", "z1_t", "ztile1"),
             zone_tile("z2t", 329, 478, "2", "z2_t", "ztile2")]

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "padding": 0, "hidden": hidden, "children": children}

art = sky + flowers + pole + hp + house + solar + inverter + battery + tank + garage + wallbox + pole_lamps
root_children = (
    shapes("art", art) + shapes("car", car)
    + [{"type": "box", "id": "bay", "class": "bay", "at": P(440, 278), "width": pc(68 / 4.8),
        "height": pc(34 / 3.2), "hidden": {"$": "ev_present", "eq": 1}}]
    + [tab("tab_e", 3, 75, "Energy", 0), tab("tab_h", 79, 172, "Heat pump", 1),
       group("energy", f_pv + f_home + f_bat + f_grid + f_ev + shapes("cable", cable) + f_car
             + shapes("leads", energy_lines) + [hero_e] + energy_read, {"$": "view", "ne": 0}),
       group("heat", f_z1 + f_z2 + f_dhw + heat_head + heat_read, {"$": "view", "ne": 1})])

doc = {"lumilang": 1, "id": "warhol_house", "classes": CLASSES,
       "root": {"type": "box", "id": "print", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": "bg"}, "children": root_children}}

def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o: o["padding"] = 0
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)

# the paint behind each reading's plate, sampled from the renders, by child path (_art.legible)
GROUND = {
    "5.13": "#f7efef",
    "5.14": "#f76d63",
    "6.8": "#f7efef",
    "6.9": "#f76d63",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
