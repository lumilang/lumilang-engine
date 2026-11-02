#!/usr/bin/env python3
"""Generate haring_house.lumi.json - Haring: dancing outlined figures on flat colour."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


PXX, PXY = 4.8, 3.2
def r2(v): return v if isinstance(v, dict) else round(v, 2)
def P(pts): return [[r2(x), r2(y)] for x, y in pts]

CL = {}
def cls(name, **kw): CL[name] = kw; return name

# ---------------------------------------------------------------- palette
# polygons (fill + thick black stroke) and boxes (fill + black border)
for n, c in [("yel", "light"), ("red", "danger"), ("blu", "cool"), ("grn", "ok"), ("org", "heat"),
             ("pur", "shade"), ("wht", "fg"), ("q", "outline"), ("blk", "bg")]:
    cls("p_" + n, **{"fill-color": c}, **{"stroke-color": "bg"}, **{"stroke-width": 3})
    cls("b_" + n, **{"background-color": c}, **{"border-color": "bg"}, **{"border-width": 3})
cls("b_qround", **{"background-color": "outline"}, **{"border-color": "bg"}, **{"border-width": 3}, **{"border-radius": "6mm"})
cls("ln_blk", **{"stroke-color": "bg"})
cls("ln_wht", **{"stroke-color": "fg"})
cls("ln_red", **{"stroke-color": "danger"})
cls("ln_blu", **{"stroke-color": "cool"})
cls("chalk", **{"stroke-color": "fg"}, **{"stroke-width": 2})
cls("chalk_q", **{"stroke-color": "outline"}, **{"stroke-width": 2})
# text
WIDE_V, WIDE_U = {"wide": {"font": "title"}}, {"wide": {"font": "label"}}
cls("v", font="body", color="on-accent", when=WIDE_V)
cls("u", font="caption", color="on-accent", when=WIDE_U)
cls("vw", font="body", color="fg", when=WIDE_V)
cls("uw", font="caption", color="fg", when=WIDE_U)
cls("hnum", font="numeral", color="on-accent")
cls("htit", font="title", color="on-accent")
cls("tabt", font="body", color="fg", when=WIDE_V)
cls("tabt_on", font="body", color="on-accent", when=WIDE_V)
cls("tab", **{"background-color": "bg"}, **{"border-color": "fg"}, **{"border-width": 2},
    **{"while": [{"state": "pressed", "background-color": "surface-3"}]})
cls("tab_on", **{"background-color": "light"}, **{"border-color": "fg"}, **{"border-width": 3})
cls("hero_ok", **{"background-color": "ok"}, **{"border-color": "fg"}, **{"border-width": 3})
cls("hero_bad", **{"background-color": "danger"}, **{"border-color": "fg"}, **{"border-width": 3})
cls("hero_heat", **{"background-color": "heat"}, **{"border-color": "fg"}, **{"border-width": 3})

def dv(view, on):
    """Class that is `on` in its own view and a quiet silhouette in the other."""
    q = on.split("_")[0] + ("_qround" if on.endswith("round") else "_q")
    return {"$": "view", "eq": view, "then": on, "else": q}

# ---------------------------------------------------------------- shape helpers
def poly(pts, c, hidden=None):
    n = {"type": "polygon", "points": P(pts), "class": c}
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, c, hidden=None):
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], c, hidden)

def bx(cx, cy, w, h, c, hidden=None, style=None):
    n = {"type": "box", "at": [r2(cx), r2(cy)], "class": c}
    if w is not None: n["width"], n["height"] = w, h
    if hidden is not None: n["hidden"] = hidden
    if style: n["style"] = style
    return n

def wcls(w):
    """Stroke width class; the 7" board (wide) draws strokes 1.6x so marks keep their weight."""
    name = f"w{w}"
    if name not in CL:
        CL[name] = {"stroke-width": w, "when": {"wide": {"stroke-width": round(w * 1.6)}}}
    return name

def scls(px):
    """Round-thing size class in px, scaled on the wide board (round in px, not %)."""
    name = f"s{px}"
    if name not in CL:
        CL[name] = {"width": px, "height": px, "when": {"wide": {"width": round(px * 1.6), "height": round(px * 1.6)}}}
    return name

def line(pts, c, w, hidden=None):
    n = {"type": "line", "points": P(pts), "class": [c, wcls(w)]}
    if hidden is not None: n["hidden"] = hidden
    return n

def oline(pts, core, w, hidden=None, ol="ln_blk"):
    """Haring stroke: a black line under a coloured one."""
    return [line(pts, ol, w + 5, hidden), line(pts, core, w, hidden)]

def ray(cx, cy, ang, r0, r1):
    a = math.radians(ang)
    return [(cx + math.cos(a) * r0 / PXX, cy + math.sin(a) * r0 / PXY),
            (cx + math.cos(a) * r1 / PXX, cy + math.sin(a) * r1 / PXY)]

def head(tip, d, c, hidden=None, L=11, hw=8):
    x, y = tip
    Lx, Ly, hx, hy = L / PXX, L / PXY, hw / PXX, hw / PXY
    pts = {"r": [(x, y), (x - Lx, y - hy), (x - Lx, y + hy)],
           "l": [(x, y), (x + Lx, y - hy), (x + Lx, y + hy)],
           "d": [(x, y), (x - hx, y - Ly), (x + hx, y - Ly)],
           "u": [(x, y), (x - hx, y + Ly), (x + hx, y + Ly)]}[d]
    return poly(pts, c, hidden)

WEIGHTS = [(3, "{k} >= 2"), (5, "({k} < 2) + ({k} >= 6)"), (8, "{k} < 6")]
def flow(fid, path, key, heads, core, gate):
    """A flow line in three weights (thin < 2 kW, medium < 6, thick >= 6), black-edged."""
    ch = []
    for w, h in WEIGHTS:
        ch += oline(path, core, w, {"expr": h.format(k=key)})
    ch += heads
    return {"type": "shapes", "id": fid, "width": "100%", "height": "100%", "at": [50, 50],
            "hidden": {"expr": gate}, "children": ch}

def shapes(sid, ch, hidden=None):
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
    if hidden is not None: n["hidden"] = hidden
    return n

# ---------------------------------------------------------------- figures
POSES = {
    "up":   {"legs": [(22, 100), (30, 80), (50, 62), (68, 78), (84, 96)], "torso": [(50, 62), (46, 32)],
             "arms": [(12, 6), (20, 28), (46, 36), (72, 26), (86, 6)], "head": (46, 15)},
    "kick": {"legs": [(18, 100), (32, 80), (48, 60), (70, 64), (92, 50)], "torso": [(48, 60), (40, 32)],
             "arms": [(4, 42), (20, 30), (40, 36), (58, 22), (64, 2)], "head": (38, 14)},
    "lean": {"legs": [(14, 100), (26, 78), (44, 62), (60, 80), (78, 100)], "torso": [(44, 62), (56, 34)],
             "arms": [(96, 30), (80, 40), (56, 38), (36, 22), (30, 4)], "head": (62, 16)},
}
def figure(box, pose, col, hpx, w=5):
    x0, y0, x1, y1 = box
    m = lambda p: (x0 + (x1 - x0) * p[0] / 100, y0 + (y1 - y0) * p[1] / 100)
    ps = POSES[pose]
    out = []
    for part in ("legs", "torso", "arms"):
        out += oline([m(p) for p in ps[part]], col, w)
    hx, hy = m(ps["head"])
    out.append(bx(hx, hy, None, None, ["fhead_" + col.split("_")[1], scls(hpx)]))
    return out
for c, tok in [("wht", "fg"), ("red", "danger"), ("blu", "cool"), ("grn", "ok"), ("pur", "shade")]:
    cls("fhead_" + c, **{"background-color": tok}, **{"border-color": "bg"}, **{"border-width": 3}, **{"border-radius": "10mm"})

def marks(cx, cy, angs, r0, r1, c, w=2, hidden=None):
    """Haring motion / radiance marks: short strokes radiating from a centre (px radii)."""
    return [line(ray(cx, cy, a, r0, r1), c, w, hidden) for a in angs]

# ---------------------------------------------------------------- scenery (always drawn)
GROUND = 90
house = [(11, 41), (61, 41), (61, GROUND), (11, GROUND)]
roof = [(8.5, 41.5), (36, 18.5), (63.5, 41.5)]
art = []
# sky chalk: scribbles, crosses and dashes on the subway black
for (x, y) in [(26, 21.5), (46, 20)]:
    art += [line([(x - 1.2, y - 1.8), (x + 1.2, y + 1.8)], "chalk", 2),
            line([(x - 1.2, y + 1.8), (x + 1.2, y - 1.8)], "chalk", 2)]
# a chalk dancer in the sky between the pole and the roof
art += figure((12, 18, 19, 31.5), "lean", "ln_wht", 9, w=3)
art += marks(15.5, 24.5, [170, 185, 200, 340, 355, 10], 22, 28, "chalk", 2)
# subway band: ground line and sleepers
art.append(line([(0, GROUND + 0.6), (100, GROUND + 0.6)], "chalk", 3))
for x in range(77, 100, 4):
    art.append(line([(x, 95), (x + 2, 95)], "chalk", 2))
# house board, roof, floor slab
art.append(poly(house, "p_yel"))
art.append(poly(roof, "p_red"))
art.append(line([(11, 66), (61, 66)], "ln_blk", 4))
# garage: purple box, blue roof slab
art.append(rect(77.3, 52.5, 100, GROUND, "p_pur"))
art.append(rect(76.3, 49.5, 100, 53, "p_blu"))
# the figures that live in the house (style, always coloured)
art += figure((15.5, 70.5, 26, 89.5), "up", "ln_red", 15)
art += figure((15.5, 44, 25.5, 63.5), "kick", "ln_blu", 14)
# dog on the garage roof, facing left, barking at the grid
dog_pts = [(0, 20), (20, 20), (24, 0), (36, 26), (86, 26), (98, 6), (97, 34), (96, 100), (84, 100),
           (82, 66), (46, 66), (44, 100), (32, 100), (28, 50), (2, 46), (14, 34)]
DX0, DY0, DX1, DY1 = 81, 39.5, 96, 49.5
art.append(poly([(DX0 + (DX1 - DX0) * a / 100, DY0 + (DY1 - DY0) * b / 100) for a, b in dog_pts], "p_wht"))
art.append(bx(DX0 + 2.6, DY0 + 3.6, 3, 3, "b_blk"))
# sun with chalk rays, rays step up with solar power
SX, SY = 73, 27
art.append(bx(SX, SY, None, None, ["fhead_yel", scls(30)]))
cls("fhead_yel", **{"background-color": "light"}, **{"border-color": "bg"}, **{"border-width": 3}, **{"border-radius": "10mm"})
for i, (gate, r1) in enumerate([(None, 22), ("pv_kw < 2", 28), ("pv_kw < 6", 33)]):
    angs = [a + i * 15 for a in range(0, 360, 45)]
    art += marks(SX, SY, angs, 18 + i * 2, r1, "chalk", 2, {"expr": gate} if gate else None)

# ---------------------------------------------------------------- devices
dev = []
# grid: chalk pole, crossarm, insulators, wires running off to the left
pole_c = {"$": "view", "eq": 0, "then": "chalk", "else": "chalk_q"}
dev.append(line([(5, 24), (5, GROUND)], pole_c, 5))
dev.append(line([(1, 28.5), (9, 28.5)], pole_c, 4))
dev.append(line([(0, 32), (2, 28.5)], pole_c, 2))
for x in (2, 5, 8):
    dev.append(bx(x, 27, 5, 6, dv(0, "b_wht")))
# solar: three panels in the gable, each split by a black cross
for i in range(3):
    x0 = 23.8 + i * 8.4
    dev.append(rect(x0, 30.5, x0 + 7.6, 37.8, dv(0, "p_blu")))
    dev.append(line([(x0 + 3.8, 30.5), (x0 + 3.8, 37.8)], "ln_blk", 2))
    dev.append(line([(x0, 34.15), (x0 + 7.6, 34.15)], "ln_blk", 2))
# inverter: orange box with a black zigzag (alternating current)
dev.append(rect(53, 45, 60.2, 51.5, dv(0, "p_org")))
dev.append(line([(54.2, 48.2), (55.7, 46.6), (57.2, 49.8), (58.7, 48.2)], "ln_blk", 2))
# battery: white case lying on its side, green charge from the left, black nub
dev.append(rect(52, 57, 59.4, 64, dv(0, "p_wht")))
dev.append(rect(59.4, 59, 60.4, 62, dv(0, "p_blk")))
dev.append(bx({"expr": "52.5 + bat_pct * 0.032"}, 60.5, {"expr": "bat_pct * 0.064 * 1%"}, "4%",
              {"$": "view", "eq": 0, "then": "fill_g", "else": "fill_q"}))
cls("fill_g", **{"background-color": "ok"})
cls("fill_q", **{"background-color": "surface-3"})
# hot-water tank: rounded blue cylinder with two black bands
dev.append(bx(55.5, 80.2, "7%", "18%", dv(1, "b_blu"), style={"border-radius": "2mm"}))
dev.append(line([(52.6, 75), (58.4, 75)], "ln_blk", 2))
dev.append(line([(52.6, 84), (58.4, 84)], "ln_blk", 2))
# radiators: white panels with black fins
for (y0, y1) in [(50.5, 62.5), (76.5, 88)]:
    dev.append(rect(12.2, y0, 14.8, y1, dv(1, "p_wht")))
    dev.append(line([(13.5, y0 + 1.5), (13.5, y1 - 1.5)], "ln_blk", 2))
# heat pump: green unit with a round fan and X blades, outside between house and garage
dev.append(rect(63.5, 76.5, 73, GROUND, dv(1, "p_grn")))
dev.append(bx(68.25, 83.25, None, None, [dv(1, "b_wht"), scls(24)], style={"border-radius": "10mm"}))
dev.append(line([(66.6, 80.9), (69.9, 85.6)], "ln_blk", 2))
dev.append(line([(66.6, 85.6), (69.9, 80.9)], "ln_blk", 2))
# wallbox on the garage's left wall
dev.append(rect(79.2, 61.5, 82.2, 72, dv(0, "p_wht")))
dev.append(bx(80.7, 64.5, 4, 4, dv(0, "b_grn")))

# car: boxy red body, cabin, two wheels (only when present)
car = [poly([(82.8, 89), (82.8, 82), (85.8, 82), (88.3, 76.5), (95.3, 76.5), (97.3, 82), (99.6, 82), (99.6, 89)],
            dv(0, "p_red")),
       poly([(89.1, 78.3), (94.6, 78.3), (95.8, 82), (87.8, 82)], dv(0, "p_wht")),
       bx(86.4, 89, None, None, ["fhead_blk", scls(20)]), bx(96, 89, None, None, ["fhead_blk", scls(20)])]
cls("fhead_blk", **{"background-color": "bg"}, **{"border-color": "fg"}, **{"border-width": 2}, **{"border-radius": "10mm"})
car_g = shapes("car", car, {"$": "ev_present", "eq": 0})
nocar = shapes("nocar_bay", [line(pts, "chalk", 2) for pts in (
    [(82.8, 76), (84.8, 76)], [(86.8, 76), (88.8, 76)], [(90.8, 76), (92.8, 76)], [(94.8, 76), (96.8, 76)], [(98.4, 76), (99.4, 76)],
    [(82.8, 76), (82.8, 78)], [(82.8, 80), (82.8, 82)], [(82.8, 84), (82.8, 86)], [(82.8, 88), (82.8, 89)],
    [(99.4, 76), (99.4, 78)], [(99.4, 80), (99.4, 82)], [(99.4, 84), (99.4, 86)], [(99.4, 88), (99.4, 89)])],
    {"$": "ev_present", "eq": 1})

# ---------------------------------------------------------------- flows and energy marks
ENERGY_HEAD, HEAT_HEAD = cls("hd_e", **{"fill-color": "fg"}, **{"stroke-color": "bg"}, **{"stroke-width": 2}), cls("hd_h", **{"fill-color": "danger"}, **{"stroke-color": "bg"}, **{"stroke-width": 2})
f_pv = flow("f_pv", [(48, 34.2), (57.5, 34.2), (57.5, 44)], "pv_kw",
            [head((57.5, 44.6), "d", ENERGY_HEAD)], "ln_wht", "pv_kw < 0.05")
f_bat = flow("f_bat", [(56, 52.2), (56, 56.4)], "bat_kw",
             [head((56, 56.6), "d", ENERGY_HEAD, {"$": "bat_dir", "ne": 1}, L=9),
              head((56, 52), "u", ENERGY_HEAD, {"$": "bat_dir", "eq": 1}, L=9)], "ln_wht", "bat_kw < 0.05")
f_home = flow("f_home", [(54, 45.4), (54, 43.8), (28.2, 43.8), (28.2, 77), (26.8, 77)], "home_kw",
              [head((26, 77), "l", ENERGY_HEAD)], "ln_wht", "home_kw < 0.05")
f_grid = flow("f_grid", [(8.4, 29.5), (8.4, 47), (11, 47)], "grid_kw",
              [head((11.8, 47), "r", ENERGY_HEAD, {"$": "grid_dir", "ne": 1}),
               head((8.4, 29.8), "u", ENERGY_HEAD, {"$": "grid_dir", "eq": 1})], "ln_wht", "grid_kw < 0.05")
f_ev = flow("f_ev", [(60.2, 50), (62.6, 50), (62.6, 67), (78.2, 67)], "ev_kw",
            [head((79.2, 67), "r", ENERGY_HEAD)], "ln_wht", "ev_present * ev_plugged * ev_kw < 0.05")
cable_pts = [(80.7, 72.4), (80.7, 85.5), (82.4, 85.5)]
cable = shapes("cable", oline(cable_pts, "ln_wht", 2), {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"})
car_flow = flow("f_car", cable_pts[:-1] + [(81.8, 85.5)], "ev_kw", [head((82.8, 85.5), "r", ENERGY_HEAD, L=8, hw=6)],
             "ln_wht", "ev_present * ev_plugged * ev_kw < 0.05")
# radiance: home figure's motion marks step with house load, car glows while charging, dog barks
home_marks = shapes("home_marks",
    marks(20.5, 79, [200, 215, 230], 32, 40, "ln_blk", 2) +
    marks(20.5, 79, [320, 335, 350], 32, 40, "ln_blk", 2, {"expr": "home_kw < 2"}) +
    marks(20.5, 79, [140, 155, 30, 45], 30, 36, "ln_blk", 2, {"expr": "home_kw < 6"}))
car_rays = shapes("car_rays", marks(91.2, 82.5, [195, 215, 235, 255, 275, 295, 315, 335], 31, 37, "chalk", 2),
                  {"expr": "ev_present * ev_plugged * ev_kw < 0.05"})
bark_c = {"$": "grid_dir", "eq": 1, "then": "ln_red", "else": "ln_wht"}
bark = shapes("bark", [line(ray(DX0 - 0.3, DY0 + 3.5, a, 5, 13), bark_c, 3) for a in (160, 185, 210)])

# ---------------------------------------------------------------- heat flows and marks
f_z2 = flow("f_z2", [(63.5, 80), (61.5, 80), (61.5, 68.3), (13.5, 68.3), (13.5, 63.6)], "hp_kw",
            [head((13.5, 63), "u", HEAT_HEAD)], "ln_red", "hp_on * z2_on < 1")
f_z1 = flow("f_z1", [(70.5, 90.5), (70.5, 97.6), (13.5, 97.6), (13.5, 89.6)], "hp_kw",
            [head((13.5, 88.6), "u", HEAT_HEAD)], "ln_red", "hp_on * z1_on < 1")
f_dhw = flow("f_dhw", [(66, 90.5), (66, 93.4), (55.5, 93.4), (55.5, 90.6)], "hp_kw",
             [head((55.5, 89.6), "u", HEAT_HEAD, L=9)], "ln_red", "hp_on * dhw_on < 1")
def warm(fid, cx, cy, gate):
    """Wavy heat marks over a radiator and its dancer while the zone heats."""
    ch = []
    for dx in (-0.9, 0.9):
        x = cx + dx
        ch.append(line([(x, cy), (x - 0.6, cy - 2), (x + 0.6, cy - 4), (x, cy - 6)], "ln_red", 2))
    return shapes(fid, ch, {"expr": gate})
z2_warm = warm("z2_warm", 13.5, 49.5, "hp_on * z2_on < 1")
z1_warm = warm("z1_warm", 13.5, 75.5, "hp_on * z1_on < 1")
fig_heat = shapes("fig_heat",
    marks(20.5, 54, [200, 220, 320, 340], 30, 36, "ln_red", 2, {"expr": "z2_on < 1"}) +
    marks(20.5, 79.5, [320, 340], 32, 38, "ln_red", 2, {"expr": "z1_on < 1"}))
tank_rays = shapes("tank_rays", marks(55.5, 80.2, [-30, 0, 30], 20, 24, "ln_red", 2),
                   {"expr": "hp_on * dhw_on < 1"})
hp_rays = shapes("hp_rays", marks(68.25, 83.25, [-25, 0, 25], 27, 32, "chalk", 2),
                 {"$": "hp_on", "eq": 0})

# ---------------------------------------------------------------- readings
def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}
def lab(text, c, lid=None, hidden=None):
    n = {"type": "label", "class": c, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n
def vrow(rid, value, unit, dark=True, hidden=None, rest=()):
    ch = [lab(value, "v" if dark else "vw", rid), lab(unit, "u" if dark else "uw")] + list(rest)
    n = {"type": "row", "gap": "0.6mm", "align": "end", "children": ch}
    if rid and hidden is not None: n["id"] = rid + "_r"
    if hidden is not None: n["hidden"] = hidden
    return n
def reading(at, rows, name, dark=True, hidden=None, rid=None):
    ch = list(rows) + ([lab(name, "u" if dark else "uw")] if name else [])
    n = {"type": "col", "at": list(at), "align": "center", "gap": 0, "children": ch}
    if rid: n["id"] = rid
    if hidden is not None: n["hidden"] = hidden
    return n

energy_read = [
    reading((57.5, 25), [vrow("pv", num("pv_kw", 0, 99.9), "kW", False)], "Solar", False),
    reading((5, 19.8), [], "Grid", False),
    reading((68.6, 43), [vrow("inv", num("inv_kw", 0, 99.9), "kW", False)], "Inverter", False),
    reading((44.8, 55.6), [vrow("batp", num("bat_pct", 0, 100, 1), "%"), vrow("batk", num("bat_kw", 0, 99.9), "kW")],
            "Battery"),
    reading((36, 79), [vrow("home", num("home_kw", 0, 99.9), "kW")], "Home"),
    {"type": "col", "id": "evr", "at": [91.6, 63.5], "align": "center", "gap": 0, "children": [
        vrow("evkw", num("ev_kw", 0, 22), "kW", hidden={"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%", hidden={"$": "ev_present", "eq": 0}),
        lab("Charging", "u", "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Plugged in", "u", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Unplugged", "u", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})]},
    {"type": "label", "id": "nocar", "class": "uw", "text": "No car", "at": [91.1, 82.5],
     "hidden": {"$": "ev_present", "eq": 1}},
]
def zone(at, zid, n, sp, on):
    return {"type": "col", "id": zid + "r", "at": list(at), "align": "center", "gap": 0, "children": [
        vrow(zid + "sp", num(sp, 5, 35), "°C"), lab("Zone " + n + " set", "u"),
        lab({"$": on, "eq": 1, "then": "heating", "else": "idle"}, "u", zid + "st")]}
heat_read = [
    zone((34, 54), "z2", "2", "z2_sp", "z2_on"),
    zone((33.4, 79.5), "z1", "1", "z1_sp", "z1_on"),
    reading((46, 79.5), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C")], "Hot water"),
    reading((70, 70), [vrow("hp", num("hp_kw", 0, 99.9), "kW", False)], "Heat pump", False),
]

# ---------------------------------------------------------------- header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 7.6], "width": f"{x1 - x0}%", "height": "15%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}], "on": {"tap": {"set": {"view": v}}},
            "children": [{"type": "label", "at": [50, 50], "text": text,
                          "class": ["tabt", {"$": "view", "eq": v, "then": "tabt_on"}]}]}
hero_e = {"type": "box", "id": "hero_e", "at": [69.5, 7.6], "width": "60%", "height": "15%",
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"}, "children": [
    {"type": "col", "at": [26, 50], "align": "start", "gap": 0, "children": [
        lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "htit", "hero_word"),
        lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "u", "hero_sub")]},
    {"type": "row", "at": [74, 52], "gap": "0.8mm", "align": "end", "children": [
        lab(num("grid_kw", 0, 99.9), "hnum", "grid"), lab("kW", "htit")]}]}
def zone_hero(zid, x0, x1, n, key):
    return {"type": "box", "id": zid + "box", "at": [r2((x0 + x1) / 2), 7.6], "width": f"{x1 - x0}%", "height": "15%",
            "class": "hero_heat", "children": [
        {"type": "col", "at": [11, 50], "align": "center", "gap": 0, "children": [lab("Zone", "u"), lab(n, "v")]},
        {"type": "row", "at": [61, 51], "gap": "0.4mm", "align": "start", "children": [
            lab(num(key, 0, 99.9), "hnum", zid), lab("°", "htit")]}]}
heat_head = [zone_hero("z1t", 39, 69, "1", "z1_t"), zone_hero("z2t", 70, 99, "2", "z2_t")]

def group(gid, ch, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
            "hidden": hidden, "children": ch}

root_children = [
    *[shapes(f"art{i}", art[i * _art.SHAPES_MAX:(i + 1) * _art.SHAPES_MAX]) for i in range((len(art) + (_art.SHAPES_MAX - 1)) // _art.SHAPES_MAX)],
    *[shapes(f"dev{i}", dev[i * _art.SHAPES_MAX:(i + 1) * _art.SHAPES_MAX]) for i in range((len(dev) + (_art.SHAPES_MAX - 1)) // _art.SHAPES_MAX)],
    car_g, nocar,
    tab("tab_e", 1, 17, "Energy", 0),
    tab("tab_h", 18, 38, "Heat pump", 1),
    group("energy", [f_pv, f_bat, f_home, f_grid, f_ev, cable, car_flow, home_marks, car_rays, bark,
                     hero_e, *energy_read], {"$": "view", "ne": 0}),
    group("heat", [f_z2, f_z1, f_dhw, z2_warm, z1_warm, fig_heat, tank_rays, hp_rays,
                   *heat_head, *heat_read], {"$": "view", "ne": 1}),
]
doc = {"lumilang": 1, "id": "haring_house", "classes": CL,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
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
    "6.14": "#efb221",
    "6.15": "#efb221",
    "6.16": "#ad8ae7",
    "7.10": "#efb221",
    "7.11": "#efb221",
    "7.12": "#efb221",
}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc, GROUND))
