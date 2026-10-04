#!/usr/bin/env python3
"""Generate kandinsky_house.lumi.json, the energy house as kandinsky paints it.

Kandinsky: circles, triangles and dotted flow lines that thicken with power.

The painter's own builder; the readings and the example's name come from _art.py.
"""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


W, H = 480.0, 320.0
WIDE = 1.6                       # px scale for round things on 800x480

def r2(v): return round(v, 2)
def X(px): return r2(px / W * 100)
def Y(py): return r2(py / H * 100)
def P(x, y): return [X(x), Y(y)]
def pc(v, tot): return f"{max(1, round(v / tot * 100))}%"

# ------------------------------------------------------------------ classes
C = {
    # canvas, ink and Kandinsky colours (dark theme: fg is the cream)
    "ink_b": {"background_color": "bg"},
    "ink_p": {"fill_color": "bg"},
    "ink_l": {"stroke_color": "bg", "stroke_width": 1},
    "ink_l2": {"stroke_color": "bg", "stroke_width": 2},
    "red_b": {"background_color": "danger"}, "red_p": {"fill_color": "danger"},
    "blu_b": {"background_color": "cool"}, "blu_p": {"fill_color": "cool"},
    "yel_b": {"background_color": "light"}, "yel_p": {"fill_color": "light"},
    "vio_b": {"background_color": "shade"}, "vio_p": {"fill_color": "shade"},
    "ora_b": {"background_color": "heat"}, "ora_p": {"fill_color": "heat"},
    "tea_b": {"background_color": "water"},
    "grn_b": {"background_color": "grass"},
    "cre_b": {"background_color": "fg"},
    "red_l": {"stroke_color": "danger", "stroke_width": 2},
    "blu_l": {"stroke_color": "cool", "stroke_width": 2},
    "vio_l": {"stroke_color": "shade", "stroke_width": 3},
    # quiet silhouettes (the other view's devices)
    "q_b": {"background_color": "muted", "border_color": "muted"},
    "q_p": {"fill_color": "muted", "stroke_color": "muted"},
    "q_l": {"stroke_color": "muted"},
    "q_ring": {"background_color": "fg", "border_color": "muted"},
    # round things
    "disc": {"border_radius": 256},
    "ring": {"border_radius": 256, "border_width": 2, "border_color": "bg"},
    "ring3": {"border_radius": 256, "border_width": 3, "border_color": "bg"},
    # architecture
    "wall": {"background_color": "fg", "border_color": "bg", "border_width": 2},
    "z1_warm": {"background_color": "heat"},
    "z2_warm": {"background_color": "shade"},
    "room_idle": {"background_color": "fg"},
    "frame": {"border_color": "bg", "border_width": 2},
    "frame_q": {"border_color": "muted"},
    "outline_p": {"fill_color": "fg", "stroke_color": "bg", "stroke_width": 2},
    "bay": {"border_color": "muted", "border_width": 2, "border_radius": 3},
    # flows
    "fl_e": {"stroke_color": "bg"},
    "fl_h": {"stroke_color": "danger"},
    "hd_e": {"fill_color": "danger", "stroke_color": "bg", "stroke_width": 1},
    "hd_h": {"fill_color": "heat", "stroke_color": "danger", "stroke_width": 1},
    "cable": {"stroke_color": "bg", "stroke_width": 2},
    # text: ink on cream
    "val": {"font": "label", "color": "on_accent"},
    "cap": {"font": "caption", "color": "on_accent"},
    "hnum": {"font": "numeral", "color": "on_accent"},
    "htit": {"font": "title", "color": "on_accent"},
    "tabt": {"font": "body", "color": "on_accent"},
    # header
    "tab": {"background_color": "fg", "border_color": "bg", "border_width": 2,
            "while": [{"state": "pressed", "background_color": "light"}]},
    "tab_on": {"background_color": "cool"},
    "hero_ok": {"background_color": "ok", "border_color": "bg", "border_width": 2},
    "hero_bad": {"background_color": "danger", "border_color": "bg", "border_width": 2},
    "zhero1": {"background_color": "heat", "border_color": "bg", "border_width": 2},
    "zhero2": {"background_color": "shade", "border_color": "bg", "border_width": 2},
}

def dv(view, on):
    """Class pair: `on` in its own view, a quiet silhouette otherwise."""
    kind = on.split("_")[-1]
    q = {"b": "q_b", "p": "q_p", "l": "q_l"}[kind]
    return {"$": "view", "eq": view, "then": on, "else": q}

# ------------------------------------------------------------------ primitives
def box(x0, y0, x1, y1, cls, **kw):
    n = {"type": "box", "at": P((x0 + x1) / 2, (y0 + y1) / 2),
         "width": pc(x1 - x0, W), "height": pc(y1 - y0, H), "class": cls}
    n.update(kw); return n

def circ(cx, cy, d, cls, nid=None, **kw):
    """A round box, d px on 480x320, d*WIDE on 800x480. Not inside shapes."""
    n = {"type": "box", "at": P(cx, cy), "width": d, "height": d, "class": cls,
         "when": {"wide": {"width": round(d * WIDE), "height": round(d * WIDE)}}}
    if nid: n["id"] = nid
    n.update(kw); return n

def dot(cx, cy, d, cls):
    """Small round mark inside a shapes group (fixed px)."""
    return {"type": "box", "at": P(cx, cy), "width": d, "height": d,
            "class": [cls, "disc"] if isinstance(cls, str) else [*cls, "disc"]}

def poly(pts, cls, **kw):
    n = {"type": "polygon", "points": [P(x, y) for x, y in pts], "class": cls}
    n.update(kw); return n

def line(pts, cls, **kw):
    n = {"type": "line", "points": [P(x, y) for x, y in pts], "class": cls}
    n.update(kw); return n

def shapes(sid, ch, **kw):
    assert len(ch) <= _art.SHAPES_MAX, (sid, len(ch))
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50],
         "children": ch}
    n.update(kw); return n

def head(tip, frm, cls, hidden=None, L=12, hw=6.5):
    """Arrowhead with its tip at `tip`, pointing away from `frm` (px)."""
    dx, dy = tip[0] - frm[0], tip[1] - frm[1]
    n = math.hypot(dx, dy); ux, uy = dx / n, dy / n
    bx, by = tip[0] - ux * L, tip[1] - uy * L
    pts = [tip, (bx - uy * hw, by + ux * hw), (bx + uy * hw, by - ux * hw)]
    h = poly(pts, cls)
    if hidden is not None: h["hidden"] = hidden
    return h

def along(path, step):
    out, carry = [], step * 0.6
    for (x0, y0), (x1, y1) in zip(path, path[1:]):
        seg = math.hypot(x1 - x0, y1 - y0); t = carry
        while t < seg - 10:
            out.append((x0 + (x1 - x0) * t / seg, y0 + (y1 - y0) * t / seg)); t += step
        carry = max(4, t - seg)
    return out

NOTE = ["yel_b", "blu_b", "red_b"]
def flow(fid, path, key, gate, heads, lcls, notes=NOTE, step=22, nd=5):
    """A Kandinsky line: three weights (thin <2 kW, medium <6, thick >=6), coloured
    'notes' (dots) riding on it, and arrowheads."""
    ch = []
    for w, hid in ((2, f"{key} >= 2"), (4, f"({key} < 2) + ({key} >= 6)"), (6, f"{key} < 6")):
        ch.append(line(path, lcls, style={"stroke_width": w}, hidden={"expr": hid}))
    for i, (x, y) in enumerate(along(path[:-1] + [path[-1]], step)):
        ch.append(dot(x, y, nd, notes[i % len(notes)]))
    ch += heads
    return shapes(fid, ch, hidden={"expr": gate})

def lab(text, cls, lid=None, **kw):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    n.update(kw); return n

def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}

def vrow(vid, value, unit, **kw):
    return {"type": "row", "gap": "0.6mm", "align": "end", "padding": 0, **kw,
            "children": [lab(value, "val", vid), lab(unit, "cap")]}

def reading(at, rows, **kw):
    n = {"type": "col", "at": P(*at), "align": "center", "gap": 0, "padding": 0, "children": rows}
    n.update(kw); return n

# ------------------------------------------------------------------ geometry (px, 480x320)
HDR = 50
HOUSE = (116, 130, 284, 294)               # body x0,y0,x1,y1
APEX, EAVE_L, EAVE_R = (200, 64), (106, 130), (294, 130)
FLOOR = 212                                # z2 above, z1 below
HUB = (322, 150); HUB_D = 40
BAT = (310, 214, 334, 292)
GAR = (398, 186, 478, 294)
WB = (392, 228, 404, 250)                  # wallbox straddles the garage wall
HP = (4, 242, 104, 294)
FAN = (21, 268)
TANK = (238, 252, 262, 292)
PYL = (42, 150, 232)                       # centre x, top, bottom
SUN = (50, 102)

# ------------------------------------------------------------------ static art
staff = [line([(4, y), (476, y)], "ink_l") for y in (53, 56, 59)]
staff_notes = [dot(130, 56, 7, "ink_b"), dot(150, 53, 7, "red_b"), dot(360, 59, 7, "blu_b"),
               dot(376, 56, 7, "ink_b"), dot(250, 53, 6, "yel_b")]
sky_x = [line([(380, 98), (476, 68)], "ink_l"), line([(384, 66), (474, 98)], "ink_l"),
         line([(372, 82), (478, 84)], "red_l")]
checker = []
for i in range(4):
    for j in range(3):
        checker.append(box(392 + i * 6, 68 + j * 6, 398 + i * 6, 74 + j * 6,
                           "ink_b" if (i + j) % 2 == 0 else "cre_b"))
tri_deco = [poly([(352, 300), (364, 316), (340, 316)], "ink_p"),
            poly([(470, 166), (478, 182), (462, 182)], "red_p"),
            poly([(292, 300), (302, 316), (282, 316)], "vio_p")]
ground = [line([(0, 295), (478, 295)], "ink_l2")]
art_a = shapes("art_a", staff + staff_notes + sky_x + checker + tri_deco + ground)  # 3+5+3+12+3+1 = 27

sun = [circ(SUN[0], SUN[1], 84, ["vio_b", "disc"]),
       circ(SUN[0], SUN[1], 60, ["ink_b", "disc"]),
       circ(SUN[0] + 9, SUN[1] - 8, 24, ["yel_b", "disc"]),
       circ(SUN[0] - 14, SUN[1] + 14, 8, ["red_b", "disc"]),
       circ(392, 308, 12, ["ring", "yel_b"]),
       circ(318, 308, 8, ["red_b", "disc"]),
       circ(452, 80, 26, ["ring", "cre_b"]),
       circ(452, 80, 12, ["blu_b", "disc"])]

# roof: a yellow triangle overlapped by a red one (planes), panels on the right slope
def slope(t):
    return (APEX[0] + (EAVE_R[0] - APEX[0]) * t, APEX[1] + (EAVE_R[1] - APEX[1]) * t)
sd = (EAVE_R[0] - APEX[0], EAVE_R[1] - APEX[1]); sl = math.hypot(*sd)
nrm = (sd[1] / sl, -sd[0] / sl)            # outward (up-right) normal of the right slope
def off(p, h): return (p[0] + nrm[0] * h, p[1] + nrm[1] * h)
roof = [poly([APEX, EAVE_R, EAVE_L], ["outline_p", "yel_p"]),
        poly([(150, 92), (196, 130), (116, 130)], "red_p"),
        poly([(176, 104), (186, 112), (170, 112)], "ink_p")]
panels = []
T0, T1, NC, NR, CH = 0.22, 0.84, 5, 2, 8
for i in range(NC):
    for j in range(NR):
        a, b = T0 + (T1 - T0) * i / NC, T0 + (T1 - T0) * (i + 1) / NC
        p = [off(slope(a), CH * j + 2), off(slope(b), CH * j + 2),
             off(slope(b), CH * (j + 1) + 2), off(slope(a), CH * (j + 1) + 2)]
        panels.append(poly(p, dv(0, "ink_p" if (i + j) % 2 == 0 else "blu_p")))
art_roof = shapes("art_roof", roof + panels)

rooms = [
    box(HOUSE[0], HOUSE[1], HOUSE[2], FLOOR + 1, ["wall", {"$": "view", "eq": 1, "then": "z2_warm"},
                                                   {"$": "z2_on", "eq": 0, "then": "room_idle"}], id="z2room"),
    box(HOUSE[0], FLOOR - 1, HOUSE[2], HOUSE[3], ["wall", {"$": "view", "eq": 1, "then": "z1_warm"},
                                                  {"$": "z1_on", "eq": 0, "then": "room_idle"}], id="z1room"),
]

# grid pylon: a lattice triangle with a red circle on top
px_, pt, pb = PYL
pyl = [line([(px_, pt), (px_ - 18, pb)], dv(0, "ink_l")), line([(px_, pt), (px_ + 18, pb)], dv(0, "ink_l")),
       line([(px_ - 6, pt + 26), (px_ + 6, pt + 26)], dv(0, "ink_l")),
       line([(px_ - 11, pt + 50), (px_ + 11, pt + 50)], dv(0, "ink_l")),
       line([(px_ - 6, pt + 26), (px_ + 11, pt + 50)], dv(0, "ink_l")),
       line([(px_ + 6, pt + 26), (px_ - 11, pt + 50)], dv(0, "ink_l")),
       line([(px_ - 11, pt + 50), (px_ + 18, pb)], dv(0, "ink_l")),
       line([(px_ + 11, pt + 50), (px_ - 18, pb)], dv(0, "ink_l")),
       line([(px_ - 24, pt + 14), (px_ + 24, pt + 14)], dv(0, "ink_l")),
       poly([(px_, pt - 6), (px_ + 7, pt + 6), (px_ - 7, pt + 6)], dv(0, "red_p"))]
# garage: frame with a red half-disc roof; battery ladder; heat-pump grille; tank stripes
half = [(438 + 30 * math.cos(math.radians(a)), 186 - 22 * math.sin(math.radians(a))) for a in range(0, 181, 15)]
gar = [line([(GAR[0], GAR[3]), (GAR[0], GAR[1]), (GAR[2], GAR[1])], "ink_l2"),
       poly(half, "red_p"),
       line([(GAR[0] + 6, GAR[1] + 8), (GAR[2], GAR[1] + 8)], "ink_l")]
bat_ladder = [line([(BAT[0], y), (BAT[2], y)], dv(0, "ink_l")) for y in (233, 253, 273)]
hp_grille = [line([(x, HP[1] + 10), (x, HP[3] - 10)], dv(1, "ink_l")) for x in ()]
tank_stripes = [line([(TANK[0] + 3, y), (TANK[2] - 3, y)], dv(1, "ink_l")) for y in (264, 276)]
art_dev = shapes("art_dev", pyl + gar + bat_ladder + tank_stripes)

# devices as widgets (round or state-sized)
dev = [
    # inverter hub: Kandinsky's concentric circle
    circ(HUB[0], HUB[1], HUB_D, ["ring3", dv(0, "cre_b"), {"$": "view", "eq": 1, "then": "frame_q"}], "inv"),
    circ(HUB[0], HUB[1], 24, [dv(0, "yel_b"), "disc"]),
    circ(HUB[0] + 3, HUB[1] + 2, 9, [dv(0, "red_b"), "disc"]),
    # battery: tall cell, blue rising from the bottom
    box(*BAT, ["frame", {"$": "view", "eq": 0, "then": "cre_b", "else": "frame_q"}], id="bat"),
    {"type": "box", "id": "batlvl", "at": [X((BAT[0] + BAT[2]) / 2), {"expr": f"{Y(BAT[3] - 1)} - bat_pct * {r2((BAT[3] - BAT[1] - 2) / H * 100 / 200)}"}],
     "width": pc(BAT[2] - BAT[0] - 4, W),
     "height": {"expr": f"bat_pct * {r2((BAT[3] - BAT[1] - 2) / H)} * 1%"}, "class": dv(0, "blu_b")},
    # wallbox
    box(*WB, ["frame", dv(0, "red_b"), {"$": "view", "eq": 1, "then": "frame_q"}], id="wallbox"),
    # heat pump: box with a fan circle crossed by lines
    box(*HP, ["frame", {"$": "view", "eq": 1, "then": "cre_b", "else": "frame_q"}], id="hp"),
    circ(FAN[0], FAN[1], 28, ["ring", dv(1, "ora_b"), {"$": "view", "eq": 0, "then": "frame_q"}], "fan"),
    circ(FAN[0], FAN[1], 8, [dv(1, "blu_b"), "disc"]),
    # hot-water tank
    box(*TANK, ["frame", dv(1, "tea_b"), {"$": "view", "eq": 0, "then": "frame_q"}], id="tank", style={"border_radius": 8}),
]
fan_x = shapes("fan_x", [line([(FAN[0] - 15, FAN[1] - 9), (FAN[0] + 15, FAN[1] + 9)], dv(1, "ink_l")),
                         line([(FAN[0] - 15, FAN[1] + 9), (FAN[0] + 15, FAN[1] - 9)], dv(1, "ink_l"))])
bat_lines = shapes("bat_lines", bat_ladder)
# batlvl sits under the ladder lines, so the ladder is drawn after it
art_dev["children"] = pyl + gar + tank_stripes

# car: a red trapezoid with a blue triangle cabin on two ringed wheels
car_poly = shapes("car", [poly([(414, 284), (418, 268), (472, 268), (476, 284)], dv(0, "red_p")),
                          poly([(428, 268), (446, 252), (464, 268)], dv(0, "blu_p")),
                          line([(420, 276), (470, 276)], dv(0, "ink_l"))],
                  hidden={"$": "ev_present", "eq": 0})
wheels = [circ(426, 286, 14, ["ring", dv(0, "yel_b"), {"$": "view", "eq": 1, "then": "frame_q"}], "wh1", hidden={"$": "ev_present", "eq": 0}),
          circ(464, 286, 14, ["ring", dv(0, "yel_b"), {"$": "view", "eq": 1, "then": "frame_q"}], "wh2", hidden={"$": "ev_present", "eq": 0})]
nocar = [box(414, 254, 476, 292, "bay", id="bay", hidden={"$": "ev_present", "eq": 1}),
         {"type": "label", "id": "nocar", "class": "cap", "text": "No car", "at": P(445, 273),
          "hidden": {"$": "ev_present", "eq": 1}}]

# ------------------------------------------------------------------ energy view
def edge(c, d, toward):
    dx, dy = toward[0] - c[0], toward[1] - c[1]; n = math.hypot(dx, dy)
    return (c[0] + dx / n * d / 2, c[1] + dy / n * d / 2)

pv_start = off(slope(0.80), 2 * CH + 6)
pv_end = edge(HUB, HUB_D + 4, pv_start)
f_pv = flow("f_pv", [pv_start, pv_end], "pv_kw", "pv_kw < 0.05", [head(pv_end, pv_start, "hd_e")], "fl_e")

home_tip = (HOUSE[2] + 2, 236)
home_st = edge(HUB, HUB_D + 4, home_tip)
f_home = flow("f_home", [home_st, home_tip], "home_kw", "home_kw < 0.05",
              [head(home_tip, home_st, "hd_e")], "fl_e")

bs, be = (HUB[0], HUB[1] + HUB_D / 2 + 2), (HUB[0], BAT[1] - 2)
f_bat = flow("f_bat", [bs, be], "bat_kw", "bat_kw < 0.05",
             [head(be, bs, "hd_e", {"$": "bat_dir", "ne": 1}), head(bs, be, "hd_e", {"$": "bat_dir", "eq": 1})],
             "fl_e", step=14)

wb_top = ((WB[0] + WB[2]) / 2, WB[1] - 2)
ev_st = edge(HUB, HUB_D + 4, wb_top)
f_ev = flow("f_ev", [ev_st, wb_top], "ev_kw", "ev_present * ev_plugged * ev_kw < 0.05",
            [head(wb_top, ev_st, "hd_e")], "fl_e")
cable = shapes("cable", [line([(WB[2], 244), (409, 244), (409, 276), (417, 276)], ["cable", {"$": "view", "eq": 1, "then": "q_l"}])],
               hidden={"expr": "ev_present * ev_plugged < 1"})

g0, g1 = (px_ + 24, 186), (HOUSE[0] - 2, 186)
f_grid = flow("f_grid", [g0, g1], "grid_kw", "grid_kw < 0.05",
              [head(g1, g0, "hd_e", {"$": "grid_dir", "ne": 1}), head(g0, g1, "hd_e", {"$": "grid_dir", "eq": 1})],
              "fl_e", step=14)

sol_at = (222, 114)
energy_labels = [
    reading(sol_at, [vrow("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar", "cap")]),
    reading((338, 104), [vrow("invk", num("inv_kw", 0, 99.9), "kW"), lab("Inverter", "cap")]),
    reading((362, 252), [vrow("batp", num("bat_pct", 0, 100, 1), "%"),
                         vrow("batk", num("bat_kw", 0, 99.9), "kW"), lab("Battery", "cap")]),
    reading((200, 252), [vrow("home", num("home_kw", 0, 99.9), "kW"), lab("Home", "cap")]),
    reading((px_ + 50, 202), [lab("Grid", "cap")]),
    reading((438, 128), [
        vrow("evkw", num("ev_kw", 0, 22), "kW", hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%", hidden={"$": "ev_present", "eq": 0}),
        lab("Car charging", "cap", "ev_chg", hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Car idle", "cap", "ev_idle", hidden={"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Car unplugged", "cap", "ev_unpl", hidden={"expr": "ev_present * (ev_plugged < 1) < 1"}),
        ]),
]

hero_e = {"type": "box", "id": "hero_e", "at": P(331, HDR / 2), "width": pc(290, W), "height": pc(HDR - 2, H),
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
          "children": [
              circ(6.5 * 2.9, 50 * 0.42 + 0, 0, "disc") if False else
              {"type": "row", "at": [50, 50], "gap": "2mm", "align": "center", "padding": 0, "children": [
                  {"type": "col", "gap": 0, "padding": 0, "children": [
                      lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "htit", "hero_word"),
                      lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "cap", "hero_sub")]},
                  {"type": "row", "gap": "0.8mm", "align": "end", "padding": 0, "children": [
                      lab(num("grid_kw", 0, 99.9), "hnum", "grid"), lab("kW", "htit")]}]}]}

# ------------------------------------------------------------------ heat view
z2_pts = [(HP[2], 254), (110, 254), (110, 170), (138, 170)]
f_z2 = flow("f_z2", z2_pts, "hp_kw", "hp_on * z2_on < 1", [head(z2_pts[-1], z2_pts[-2], "hd_h")], "fl_h",
            notes=["yel_b", "vio_b"])
z1_pts = [(HP[2], 280), (138, 280)]
f_z1 = flow("f_z1", z1_pts, "hp_kw", "hp_on * z1_on < 1", [head(z1_pts[-1], z1_pts[-2], "hd_h")], "fl_h",
            notes=["yel_b", "blu_b"], step=14)
dhw_pts = [(60, HP[3]), (60, 308), (250, 308), (250, TANK[3] + 3)]
f_dhw = flow("f_dhw", dhw_pts, "hp_kw", "hp_on * dhw_on < 1", [head(dhw_pts[-1], dhw_pts[-2], "hd_h")], "fl_h",
             notes=["blu_b", "yel_b", "tea_b"])

def zone_reading(at, n, onkey, spkey, rid):
    return reading(at, [
        {"type": "row", "gap": "1.2mm", "padding": 0, "children": [
            lab(f"Zone {n}", "cap"),
            lab({"$": onkey, "eq": 1, "then": "heating", "else": "idle"}, "cap", rid + "st")]},
        {"type": "row", "gap": "0.6mm", "align": "end", "padding": 0, "children": [
            lab("set", "cap"), lab(num(spkey, 5, 35), "val", rid + "sp"), lab("°C", "cap")]}])

heat_labels = [
    reading((71, 268), [vrow("hpk", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump", "cap")]),
    zone_reading((200, 172), 2, "z2_on", "z2_sp", "z2"),
    zone_reading((170, 252), 1, "z1_on", "z1_sp", "z1"),
    reading((250, 232), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water", "cap")]),
]

def zone_hero(zid, x0, x1, n, key, cls):
    return {"type": "box", "at": P((x0 + x1) / 2, HDR / 2), "width": pc(x1 - x0, W), "height": pc(HDR - 2, H),
            "class": cls, "children": [
                {"type": "row", "at": [50, 50], "gap": "0.5mm", "align": "center", "padding": 0, "children": [
                    {"type": "col", "align": "center", "gap": 0, "padding": 0, "children": [
                        lab("Zone", "cap"), lab(n, "val")]},
                    lab(num(key, 0, 99.9), "hnum", zid), lab("°", "htit")]}]}
heat_head = [zone_hero("z1t", 186, 329, "1", "z1_t", "zhero1"), zone_hero("z2t", 333, 476, "2", "z2_t", "zhero2")]

# ------------------------------------------------------------------ header tabs
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": P((x0 + x1) / 2, HDR / 2), "width": pc(x1 - x0, W),
            "height": pc(HDR - 2, H), "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, "tabt", at=[50, 50])]}

def group(gid, ch, view):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "hidden": {"$": "view", "ne": view}, "children": ch}

root = [
    art_a, *sun, art_roof, *rooms, art_dev, *dev, bat_lines, fan_x, car_poly, *wheels, *nocar, cable,
    tab("tab_e", 2, 80, "Energy", 0), tab("tab_h", 84, 180, "Heat pump", 1),
    group("energy", [f_pv, f_home, f_bat, f_ev, f_grid, hero_e, *energy_labels], 0),
    group("heat", [f_z2, f_z1, f_dhw, *heat_head, *heat_labels], 1),
]
doc = {"lumilang": 1, "id": "kandinsky_house", "classes": C,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background_color": "fg"}, "children": root}}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
