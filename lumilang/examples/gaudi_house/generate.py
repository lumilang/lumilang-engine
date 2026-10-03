#!/usr/bin/env python3
"""Generate gaudi_house.lumi.json and gaudi_house-heatpump.lumi.json - one Gaudí house, two screens.

The energy screen and the heat pump screen draw the same house at dusk; each
lights the devices it is about and leaves the others as silhouettes. Every
shape is drawn on a 480 x 268 design canvas (the scene under the header on
480x320) and written in percent of a full-size `shapes` child, so the scene
keeps its proportions on 800x480 where it is 760 x 424.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402
from check_examples import _class_uses, _keys, _nodes, _refs  # noqa: E402

W, H = 480.0, 268.0

C = dict(
    sky0="#0f2a4a", sky1="#2a6a8c", hdr="#0b1c30",
    cream="#fff3d6", ink="#2a1a10",
    stone="#efdfbd", stone2="#dcc597", mortar="#8c6a42",
    turq="#2ec4b6", ochre="#e3a32e", cobalt="#2f5fc4", coral="#f0715c",
    sea="#3fa37a", white="#fbf6ea", rose="#e98fa6",
    ground="#8a3a22",
    cave="#2a1f33", win="#24384f", glow="#ffc76b",
    solar="#1c2b6e", solar2="#6f8fe0",
    sil_sky="#4b6680", sil_cave="#4a3f58", sil_roof="#5b6c7c", sil_stone="#cdbb98",
    exp="#7fe89c", imp="#ff6f61", imp_text="#ffc6bf",
    f_pv="#ffd23f", f_bat="#5ff0d8", f_home="#ffb36b", f_ev="#8fc4ff",
    f_heat="#ff8a3d", f_dhw="#ff5e8a", vine_dk="#132018", leaf="#7fcf5a",
)
TILES = ["t_turq", "t_ochre", "t_cob", "t_coral", "t_sea", "t_white"]


def cl(v):
    return min(100.0, max(0.0, round(v, 2)))


def P(x, y):
    """A canvas point in percent of the scene."""
    return [cl(x / W * 100), cl(y / H * 100)]


def shape(kind, seq, cls, **kw):
    n = {"type": kind, "at": [50, 50], "width": "100%", "height": "100%", "points": [P(x, y) for x, y in seq]}
    if cls:
        n["class"] = cls
    n.update(kw)
    return n


def poly(seq, cls=None, **kw):
    return shape("polygon", seq, cls, **kw)


def line(seq, cls, **kw):
    return shape("line", seq, cls, **kw)


def ell(cx, cy, rx, ry, n=12, a0=0.0, a1=360.0):
    """`n` points on an ellipse (or the arc a0..a1), y up."""
    k = n if abs(a1 - a0) >= 360 else n - 1
    return [(cx + rx * math.cos(math.radians(a0 + (a1 - a0) * i / k)),
             cy - ry * math.sin(math.radians(a0 + (a1 - a0) * i / k))) for i in range(n)]


def rrect(cx, cy, w, h, r):
    out = []
    for qx, qy, a0 in ((cx + w / 2 - r, cy - h / 2 + r, 0), (cx - w / 2 + r, cy - h / 2 + r, 90),
                       (cx - w / 2 + r, cy + h / 2 - r, 180), (cx + w / 2 - r, cy + h / 2 - r, 270)):
        out += ell(qx, qy, r, r, 4, a0, a0 + 90)
    return out


def group(gid, children):
    return {"type": "shapes", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "children": children}


def hid(expr):
    return {"expr": expr}


GY = 236  # the ground line
GX, GA_O, GB_O, GA_I, GB_I = 372, 106, 144, 94, 132  # the garage arch: centre, outer and inner semi-axes


def arch_pt(a, b, t):
    return (GX + a * math.cos(math.radians(t)), GY - b * math.sin(math.radians(t)))


def arch(a, b, n=15):
    return [arch_pt(a, b, 180 - 180 * i / (n - 1)) for i in range(n)]


def runs(base, spread):
    """(i, x, w) for tiles base + (i * spread) % 9 wide, laid edge to edge across the canvas."""
    x, i = 0.0, 0
    while x < W:
        w = base + (i * spread) % 9
        yield i, x, w
        x, i = x + w, i + 1


def ground_group():
    top = [(x, GY + (2.5 if i % 2 else -1.5)) for i, x in enumerate(range(0, 481, 40))]
    ch = [poly(top + [(480, 268), (0, 268)], "gnd")]
    for i, x, w in runs(17, 7):  # Park Güell's bench edge: broken tiles along the ground
        y0, sk = GY + 1 + 1.5 * math.sin(x / 26), (i % 3) - 1
        ch.append(poly([(x + 1, y0), (x + w - 1, y0 + sk), (x + w - 2, y0 + 6), (x + 2, y0 + 6 - sk)], TILES[i % 6]))
    return group("ground", ch)


def pylon_children(active):
    """The grid: a leaning bone column with a mushroom crown."""
    k = "bone" if active else "sil_sky"
    trunk = [(9, GY), (19, GY), (18, 214), (21, 204), (17, 194), (17, 160), (20, 150), (16, 140), (16, 106),
             (19, 98), (14, 88), (9, 98), (11, 106), (10, 140), (6, 150), (9, 160)]
    ch = [poly(trunk, k), poly(ell(14, 86, 15, 13, 9, 0, 180) + [(24, 91), (4, 91)], "t_coral" if active else "sil_sky")]
    if active:
        ch += [poly(ell(9, 78, 3, 2.4, 6), "t_white"), poly(ell(18, 75, 3, 2.4, 6), "t_turq"),
               poly(ell(21, 81, 2.5, 2, 6), "t_ochre")]
    ch.append(line([(0, 66), (6, 70), (14, 71)], "wire" if active else "wire_q"))
    return ch


def heatpump_children(active):
    """The heat pump: a gatehouse with a mushroom roof and a rosette fan."""
    body = [(34, GY), (66, GY), (68, 222), (65, 208), (35, 208), (32, 222)]
    roof = ell(50, 208, 21, 13, 9, 0, 180) + [(68, 210), (32, 210)]
    if not active:
        return [poly(body, "sil_sky"), poly(roof, "sil_sky")]
    ch = [poly(body, "stone"), poly(roof, "t_white")]
    ch += [poly(ell(x, y, r, r * 0.8, 6), c) for x, y, r, c in
           [(42, 201, 3.2, "t_coral"), (52, 198, 3.6, "t_cob"), (60, 203, 2.8, "t_turq"), (47, 205, 2.2, "t_ochre")]]
    ch.append(poly(ell(50, 223, 10, 10, 12), "fan"))
    ch.append(poly([(50, 215), (52, 221), (58, 223), (52, 225), (50, 231), (48, 225), (42, 223), (48, 221)], "t_turq"))
    return ch


WALL = [(72, GY), (254, GY), (256, 210), (251, 186), (255, 160), (251, 132), (254, 104),
        (72, 104), (75, 132), (70, 160), (74, 186), (70, 210)]
FRAGMENTS = [(84, 168, "t_ochre"), (92, 172, "t_turq"), (240, 170, "t_coral"), (232, 175, "t_sea"),
             (190, 112, "t_rose"), (134, 110, "t_cob"), (132, 150, "t_sea"), (196, 150, "t_ochre"),
             (80, 228, "t_coral"), (88, 226, "t_turq"), (128, 226, "t_ochre"), (136, 230, "t_rose")]


def bone(x):
    """A Casa Batlló ground-floor column."""
    return poly([(x - 3.5, GY), (x + 3.5, GY), (x + 2, 224), (x + 3.5, 214), (x + 1.8, 200), (x + 3.2, 178),
                 (x, 172), (x - 3.2, 178), (x - 1.8, 200), (x - 3.5, 214), (x - 2, 224)], "bone")


WINDOWS = (100, 226)  # the upper floor's two oval windows


def oval(cx, rx):
    return ell(cx, 126, rx, rx + 2, 12)


def house_group(heat):
    ch = [poly(WALL, "stone"),
          line([(74, 163), (100, 160), (126, 164), (152, 160), (178, 164), (204, 160), (230, 164), (252, 161)], "sill")]
    ch += [poly(oval(cx, 17), "frame") for cx in WINDOWS]
    if not heat:  # the plaque with no reading on it; the others are their readings' own ground
        ch += [poly(rrect(108, 198, 68, 32, 12), "t_cob"), poly(rrect(108, 198, 63, 27, 10), "plaque")]
    ch.append(poly([(150, GY), (150, 202)] + ell(162, 202, 12, 16, 8, 180, 0)[1:-1] + [(174, 202), (174, GY)], "frame"))
    ch.append(poly([(198, GY), (198, 196)] + ell(223, 192, 25, 18, 9, 180, 0)[1:-1] + [(248, 196), (248, GY)], "cave"))
    ch += [bone(x) for x in (144, 182, 198, 248)]
    for i, (x, y, c) in enumerate(FRAGMENTS):  # trencadís on the facade, clear of the plaques
        s = 3 + (i % 3)
        ch.append(poly([(x, y - s), (x + s, y - 1), (x + s * 0.6, y + s), (x - s * 0.8, y + s * 0.4)], c))
    return group("house", ch)


def lit(key):
    """A pane that glows while `key` heats."""
    return ["pane", {"$": key, "eq": 1, "then": "pane_on"}]


def flower():
    """A trencadís flower on the ground-floor plaque, where the heat screen puts zone 1's reading."""
    petals = [poly(ell(108 + 9 * math.cos(math.radians(i * 60)), 198 - 6 * math.sin(math.radians(i * 60)), 5, 3.6, 7), TILES[i])
              for i in range(6)]
    return petals + [poly(ell(108, 198, 4, 3, 7), "t_ochre")]


def window_children(heat):
    ch = []
    for cx in WINDOWS:  # oval windows with Casa Batlló's mask balconies
        ch.append(poly(oval(cx, 13), lit("z2_on") if heat else "pane"))
        ch.append(poly([(cx - 17, 137), (cx - 9, 134), (cx, 137), (cx + 9, 134), (cx + 17, 137), (cx + 14, 146),
                        (cx + 6, 150), (cx, 147), (cx - 6, 150), (cx - 14, 146)], "mask"))
        ch += [poly(ell(cx - 6, 141, 3, 2, 6), "cave"), poly(ell(cx + 6, 141, 3, 2, 6), "cave")]
    ch += [] if heat else flower()
    door = [(154, 232), (154, 204)] + ell(162, 204, 8, 11, 7, 180, 0)[1:-1] + [(170, 204), (170, 232)]
    ch.append(poly(door, lit("z1_on") if heat else "pane"))
    return ch


RIDGE = [(66, 106), (70, 88), (86, 74), (104, 66), (124, 62), (146, 64), (170, 60), (196, 64), (222, 62),
         (242, 70), (256, 84), (262, 106)]
VERTEBRAE = [(92, 72), (108, 64), (126, 60), (146, 62), (168, 58), (194, 62), (220, 60), (240, 68)]
CROSS = [(71, 44), (73, 44), (73, 40), (77, 40), (77, 38), (73, 38), (73, 34), (71, 34), (71, 38),
         (67, 38), (67, 40), (71, 40)]


def roof_group():
    """Casa Batlló's dragon back: scales on the left half, the spine, the turret and cross, Casa Milà's chimneys."""
    ch = [poly(RIDGE, "roof")]
    cols = ["t_sea", "t_turq", "t_cob", "t_rose", "t_sea", "t_turq"]
    for row, y in enumerate((96, 84, 74)):
        for j in range(4 if row < 2 else 3):
            x = 84 + j * 16 + (8 if row % 2 else 0) + (10 if row == 2 else 0)
            ch.append(poly(ell(x, y, 7.5, 6, 7, 180, 360), cols[(row + j) % 6]))
    ch += [poly(ell(x, y - 2, 4.5, 4, 8), "t_ochre" if i % 2 else "t_coral") for i, (x, y) in enumerate(VERTEBRAE)]
    ch += [poly([(66, 106), (64, 72), (66, 58), (72, 52), (78, 58), (80, 72), (78, 106)], "stone"),
           poly(ell(72, 50, 6, 6, 10), "t_turq"), poly(CROSS, "t_ochre")]
    for x, h, c in ((126, 40, "t_white"), (146, 46, "t_coral")):
        ch.append(poly([(x - 3.5, 66), (x + 3.5, 66), (x + 2.5, 58), (x + 4, h + 6), (x - 4, h + 6), (x - 2.5, 58)], "stone"))
        ch.append(poly(ell(x, h + 6, 9, 8, 9, 0, 180), c))
    return group("roof", ch)


SOLAR = [(170, 72), (192, 72), (214, 72), (236, 76), (160, 86), (182, 86), (204, 86), (226, 86), (246, 92),
         (172, 99), (194, 99), (216, 99), (238, 101)]


def solar_group(active):
    """The roof's right half: thirteen scale tiles that are the solar array."""
    ch = []
    for x, y in SOLAR:
        scale = [(x - 10, y + 4), (x - 10, y - 1)] + ell(x, y - 1, 10, 7, 7, 180, 0)[1:-1] + [(x + 10, y - 1), (x + 10, y + 4)]
        ch.append(poly(scale, "pv" if active else "sil_roof"))
        if active:
            ch.append(line([(x - 7, y), (x, y - 5), (x + 7, y)], "pv_ln"))
    return group("solar", ch)


def garage_group():
    """A catenary-style arch with a trencadís ring and a keystone rosette."""
    ch = [poly(arch(GA_O, GB_O), "t_white"), poly(arch(GA_I, GB_I), "cave")]
    for i in range(13):
        t0, t1 = 180 * i / 13 + 2, 180 * (i + 1) / 13 - 2
        ring = [arch_pt(GA_O - 2, GB_O - 2, t0), arch_pt(GA_O - 2, GB_O - 2, t1),
                arch_pt(GA_I + 2, GB_I + 2, t1), arch_pt(GA_I + 2, GB_I + 2, t0)]
        ch.append(poly(ring, TILES[(i * 2) % 5]))
    ch.append(poly(ell(GX, GY - GB_O + 6, 7, 6, 8), "t_ochre"))
    return group("garage", ch)


INV = (308, 166)  # inverter centre, 22 x 30, on the back wall
BAT = (308, 217)  # battery centre, 22 x 38, on the floor
WB = (452, 184)   # wallbox centre, 12 x 22, on the back wall
CAR_BODY = [(364, 230), (364, 220), (369, 214), (380, 211), (392, 202), (408, 198), (424, 200), (436, 210),
            (446, 214), (448, 224), (446, 230)]
WITHOUT_CAR, WITH_CAR = hid("ev_present < 1"), hid("ev_present > 0")  # as `hidden`: hidden without, hidden with


def plant_children(on):
    """Inverter, battery and wallbox: lit on the energy screen, silhouettes on the heat screen."""
    ix, iy = INV

    def k(c):
        return c if on else "sil_cave"
    ch = [poly(rrect(*INV, 22, 30, 5), k("inv")),
          poly([(ix - 4, iy + 11), (ix + 4, iy + 11), (ix + 2, iy + 15), (ix - 2, iy + 15)], k("inv")),
          poly(rrect(*BAT, 22, 38, 6), k("bat")), poly(rrect(BAT[0], BAT[1] - 21, 8, 4, 1.5), k("bat")),
          poly(rrect(*WB, 12, 22, 4), k("wb"))]
    if on:
        ch += [poly(ell(ix, iy - 4, 6, 5, 8), "t_white"),
               poly([(ix - 3, iy - 3), (ix, iy - 8), (ix + 1, iy - 4), (ix + 3, iy - 5), (ix, iy), (ix - 1, iy - 4)], "t_ochre"),
               poly(rrect(*BAT, 16, 32, 4), "cave"),
               # the level: a box whose height and centre follow bat_pct over the 30 px inside the capsule
               {"type": "box", "class": "batlvl", "width": "3%", "height": {"expr": "bat_pct * %s%%" % round(30 / H, 5)},
                "at": {"x": P(BAT[0], 0)[0], "y": {"expr": "%s - bat_pct * %s" % (round((BAT[1] + 15) / H * 100, 2), round(15 / H, 5))}}},
               poly(ell(WB[0], WB[1] - 4, 2.5, 2.5, 6), "t_turq")]
    return ch


def car_children(on):
    """The car's four states: no car (an empty bay), parked, plugged in, charging (the cable and the vine)."""
    if not on:
        wheels = [poly(ell(x, 231, 8, 8, 10), "sil_cave", hidden=WITHOUT_CAR) for x in (378, 430)]
        return [poly(CAR_BODY, "sil_cave", hidden=WITHOUT_CAR)] + wheels
    ch = [poly(CAR_BODY, "car", hidden=WITHOUT_CAR),
          poly([(392, 210), (402, 203), (414, 201), (424, 203), (430, 210)], "carwin", hidden=WITHOUT_CAR)]
    ch += [poly(ell(x, 231, 8, 8, 10), "tyre", hidden=WITHOUT_CAR) for x in (378, 430)]
    ch += [poly(ell(x, 231, 3, 3, 6), "t_white", hidden=WITHOUT_CAR) for x in (378, 430)]
    ch.append(line([(WB[0], WB[1] + 11), (WB[0] - 1, 204), (452, 212), (447, 216)], "cable",
                   hidden=hid("ev_present * ev_plugged < 1")))
    ch.append(line([(366, 234), (366, 222), (372, 214), (438, 214), (446, 222), (446, 234)], "bay", hidden=WITH_CAR))
    return ch


def tank_children(active):
    """The hot-water tank standing in the loggia."""
    if not active:
        return [poly(rrect(223, 214, 22, 40, 9), "sil_stone")]
    return [poly(rrect(223, 214, 22, 40, 9), "tank"),
            line([(213, 204), (233, 204)], "tank_band"), line([(213, 222), (233, 222)], "tank_band"),
            poly(ell(223, 213, 3, 3, 6), "t_turq")]


def thick(base, key):
    """A vine's classes: thin under 2 kW, medium to 6, thick above."""
    return [base, {"$": key, "ge": 2, "then": "fm"}, {"$": key, "gt": 6, "then": "ft"}]


def arrow(tip, frm, size):
    """A triangle with its tip at `tip`, pointing away from `frm`."""
    dx, dy = tip[0] - frm[0], tip[1] - frm[1]
    n = math.hypot(dx, dy) or 1
    ux, uy = dx / n, dy / n
    bx, by = tip[0] - ux * size * 1.3, tip[1] - uy * size * 1.3
    return [tip, (bx - uy * size * 0.75, by + ux * size * 0.75), (bx + uy * size * 0.75, by - ux * size * 0.75)]


# One arrowhead per vine thickness, each shown only in its band: expressions have no `||`, so hidden adds 0/1 terms.
SIZES = ((5.0, "{k} >= 2"), (7.0, "({k} < 2) + ({k} > 6)"), (10.0, "{k} <= 6"))


def heads(tip, frm, key, cls, hide):
    return [poly(arrow(tip, frm, sz), cls, hidden=hid(hide + " + " + band.format(k=key))) for sz, band in SIZES]


def trim(path, d=5.0):
    """The path shortened by `d` at its end, so the stroke stops under the arrowhead."""
    (x0, y0), (x1, y1) = path[-2], path[-1]
    n = math.hypot(x1 - x0, y1 - y0) or 1
    return path[:-1] + [(x1 - (x1 - x0) / n * d, y1 - (y1 - y0) / n * d)]


def flow(path, key, vine, hide, end=None, start=None, leaves=()):
    """A dark under-stroke, the coloured vine, leaves, and arrowheads; `end`/`start` are (extra hidden terms, head class)."""
    body = path
    if end:
        body = trim(body)
    if start:
        body = trim(body[::-1])[::-1]
    ch = [line(body, thick("vine_dk", key), hidden=hid(hide)), line(body, vine, hidden=hid(hide))]
    ch += [poly([(x, y), (x + 4 * s, y - 5), (x + 9 * s, y - 4), (x + 5 * s, y)], "leaf", hidden=hid(hide))
           for (x, y), s in leaves]
    if end:
        ch += heads(path[-1], path[-2], key, end[1], hide + end[0])
    if start:
        ch += heads(path[0], path[1], key, start[1], hide + start[0])
    return ch


def energy_flows():
    pv = [(248, 98), (258, 106), (266, 116), (276, 124), (284, 136), (292, 146), (296, 154)]
    home = [(296, 172), (288, 168), (280, 174), (272, 170), (264, 176), (258, 174)]
    ev = [(INV[0] + 2, INV[1] - 15)] + [arch_pt(GA_I - 7, GB_I - 7, t) for t in (124, 108, 92, 76, 60, 44, 32)]
    ev.append((WB[0] - 3, WB[1] - 12))
    grid = [(16, GY + 1), (18, 252), (40, 256), (100, 252), (160, 256), (220, 252), (276, 256), (288, 246), (290, 210),
            (292, 190), (297, 180)]
    grid_vine = ["g_imp", {"$": "grid_dir", "lt": 0, "then": "g_exp"}] + thick("g_imp", "grid_kw")[1:]
    return (flow(pv, "pv_kw", thick("f_pv", "pv_kw"), "(pv_kw < 0.05)", end=("", "h_f_pv"), leaves=[((266, 116), 1)])
            + flow(home, "home_kw", thick("f_home", "home_kw"), "(home_kw < 0.05)", end=("", "h_f_home"))
            + flow([(308, 182), (306, 188), (308, 197)], "bat_kw", thick("f_bat", "bat_kw"), "(bat_kw < 0.05)",
                   end=(" + (bat_dir < 0)", "h_f_bat"), start=(" + (bat_dir > 0)", "h_f_bat"))
            + flow(ev, "ev_kw", thick("f_ev", "ev_kw"), "(ev_kw < 0.05) + (ev_present * ev_plugged < 1)", end=("", "h_f_ev"),
                   leaves=[(arch_pt(GA_I - 7, GB_I - 7, 100), 1), (arch_pt(GA_I - 7, GB_I - 7, 68), -1)])
            + flow(grid, "grid_kw", grid_vine, "(grid_kw < 0.05)",
                   end=(" + (grid_dir < 0)", "h_g_imp"), start=(" + (grid_dir > 0)", "h_g_exp")))


def heat_flows():
    off = "(hp_on * hp_kw < 0.05)"
    z2 = [(66, 210), (70, 196), (68, 180), (71, 166), (80, 156), (96, 158), (112, 155), (128, 158), (140, 156)]
    z1 = [(68, 226), (76, 228), (88, 225), (100, 228), (112, 225), (124, 228), (136, 226)]
    dhw = [(56, GY + 1), (64, 246), (90, 244), (140, 247), (190, 244), (214, 246), (223, 240), (223, GY - 1)]
    heat = thick("f_heat", "hp_kw")
    return (flow(z2, "hp_kw", heat, off + " + (z2_on < 1)", end=("", "h_f_heat"), leaves=[((69, 186), -1)])
            + flow(z1, "hp_kw", heat, off + " + (z1_on < 1)", end=("", "h_f_heat"))
            + flow(dhw, "hp_kw", thick("f_dhw", "hp_kw"), off + " + (dhw_on < 1)", end=("", "h_f_dhw")))


def txt(text, cls, **kw):
    return {"type": "label", "text": text, "class": cls, **kw}


def num(key, hi, step, cls, lo=0, **kw):
    return txt({"$": key, "min": lo, "max": hi, "step": step}, cls, **kw)


def pair(*children):
    return {"type": "row", "gap": 2, "align": "end", "justify": "center", "children": [*children]}


def reading(nid, x, y, rows, **kw):
    """A value-first reading centred at canvas (x, y)."""
    return {"type": "col", "id": nid, "at": P(x, y), "align": "center", "gap": 0, "children": rows, **kw}


CAVE = "on the garage's dark interior (#2a1f33) the garage group paints under it, not the sky behind the widget: Lc 78 and over"


def over(ground, node):
    """`node` with each label in it noting the painted ground it is read on, which no widget background shows."""
    for n in _nodes(node):
        if n["type"] == "label":
            n["note"] = ground
    return node


def on_plaque(rim, node):
    """A reading whose own box is a facade plaque, so its text is read on what the widget paints."""
    for row in (n for n in node["children"] if n["type"] == "row"):
        row["style"] = {"color": C["ink"]}  # a row's own text colour is the theme's light fg unless it is given one
    return {**node, "justify": "center", "class": ["plaque_box", rim]}


def tab(nid, text, verb, on):
    return {"type": "button", "id": nid, "text": text, "height": "7mm", "class": "tab_on" if on else "tab", "on": {"tap": verb}}


def hero_side(ink, word, sub, hide):
    words = {"type": "col", "align": "end", "justify": "center", "gap": 0, "height": 44,
             "children": [txt(word, ["h_word", ink]), txt(sub, ["h_sub", ink])]}
    return {"type": "row", "gap": "1.5mm", "align": "center", "hidden": hid(hide),
            "children": [words, num("grid_kw", 99.9, 0.1, ["h_num", ink], height=44), txt("kW", ["h_unit", ink])]}


def energy_hero():
    """Grid power, one row per direction, so each label names its colour as a plain class."""
    return [hero_side("c_imp", "Importing", "from the grid", "grid_dir <= 0"),
            hero_side("c_exp", "Exporting", "to the grid", "grid_dir > 0")]


def heat_hero():
    """The two zones' temperatures."""
    return [{"type": "row", "gap": "0.5mm", "align": "center", "children": [
        num("z%d_t" % n, 49.9, 0.1, "h_num_t", id="hero_z%d" % n, height=44),
        {"type": "col", "align": "start", "justify": "center", "gap": 0, "height": 44,
         "children": [txt("°C", "h_unit_t"), txt("zone %d" % n, "h_sub")]}]} for n in (1, 2)]


def header(heat):
    tabs = {"type": "row", "gap": "2mm", "align": "center", "children": [
        tab("tab_energy", "Energy", "screen.energy", not heat), tab("tab_heat", "Heat pump", "screen.heatpump", heat)]}
    hero = {"type": "row", "id": "hero", "gap": "2mm" if heat else "1.5mm", "align": "center",
            "children": heat_hero() if heat else energy_hero()}
    edge = {"type": "box", "width": "1mm", "height": 1}
    return {"type": "row", "id": "header", "width": "fill", "height": 52, "padding": 0, "gap": 0, "align": "center",
            "class": "hdr", "when": {"wide": {"height": 56}},
            "children": [edge, tabs, {"type": "spacer", "width": "fill"}, hero, dict(edge)]}


def tile_strip():
    """The trencadís band under the header."""
    ch = [{"type": "polygon", "at": [50, 50], "width": "100%", "height": "100%", "class": TILES[(i * 4) % 6],
           "points": [[cl(x / 4.8 + 0.2), 10 + (i % 2) * 10], [cl((x + w) / 4.8 - 0.3), 0],
                      [cl((x + w) / 4.8 - 0.1), 90 - (i % 2) * 10], [cl(x / 4.8 + 0.3), 100]]} for i, x, w in runs(13, 5)]
    return {"type": "shapes", "id": "strip", "width": "100%", "height": 5, "children": ch}


def car_reading():
    """The car's charge and what it is doing; expressions have no `||`, so each hidden adds 0/1 terms."""
    charging = hid("(ev_kw < 0.05) + (ev_plugged < 1)")
    return over(CAVE, reading("r_ev", 409, 172, [
        pair(num("ev_soc", 100, 1, "v_num", id="soc_v"), txt("%", "v_unit")),
        pair(num("ev_kw", 99.9, 0.1, "v_num", id="evkw_v", hidden=charging), txt("kW", "v_unit", id="evkw_u", hidden=charging)),
        txt("charging", "v_name", id="ev_s1", hidden=charging),
        txt("plugged in", "v_name", id="ev_s2", hidden=hid("(ev_kw > 0.05) + (ev_plugged < 1)")),
        txt("not plugged", "v_name", id="ev_s3", hidden=hid("ev_plugged > 0"))],
        hidden=WITHOUT_CAR, height=48, justify="start"))


def energy_labels():
    return [
        reading("r_pv", 204, 30, [pair(num("pv_kw", 99.9, 0.1, "v_num", id="pv_v"), txt("kW", "v_unit")), txt("solar", "v_name")]),
        on_plaque("rim_turq", reading("r_home", 163, 128, [pair(num("home_kw", 99.9, 0.1, "p_num", id="home_v"), txt("kW", "p_unit")),
                                                         txt("home", "p_name")])),
        over(CAVE, reading("r_inv", 349, 172, [pair(num("inv_kw", 99.9, 0.1, "v_num", id="inv_v"), txt("kW", "v_unit")),
                                               txt("inverter", "v_name")])),
        reading("r_bat", 364, 254, [pair(num("bat_pct", 100, 1, "g_num", id="bat_v"), txt("%", "g_unit"), txt(" ", "g_unit"),
                                         num("bat_kw", 99.9, 0.1, "g_num", id="batkw_v"), txt("kW battery", "g_unit"))]),
        car_reading(),
        over(CAVE, txt("No car", "v_name", id="nocar", at=P(404, 224), hidden=WITH_CAR)),
    ]


def heat_labels():
    return [
        reading("r_hp", 60, 257, [pair(num("hp_kw", 99.9, 0.1, "g_num", id="hp_v"),
                                       txt({"$": "hp_on", "eq": 1, "then": "kW heat pump", "else": "kW pump off"}, "g_unit", id="hp_s"))]),
        on_plaque("rim_turq", reading("r_z2", 163, 128, [pair(num("z2_sp", 30, 0.5, "p_num", lo=5, id="z2sp_v"), txt("°C", "p_unit")),
                                                       txt("zone 2 set", "p_name")])),
        on_plaque("rim_cob", reading("r_z1", 108, 198, [pair(num("z1_sp", 30, 0.5, "p_num", lo=5, id="z1sp_v"), txt("°C", "p_unit")),
                                                      txt("zone 1 set", "p_name")])),
        reading("r_dhw", 223, 258, [pair(num("dhw_t", 99, 1, "g_num", id="dhw_v"), txt("°C hot water", "g_unit"))]),
    ]


def vine(col):
    return {"stroke_color": C[col], "stroke_width": 2, "when": {"wide": {"stroke_width": 3}}}


def tab_look(bg, fg, pressed):
    return {"background_color": bg, "color": fg, "font": "label", "border_radius": "3.5mm", "padding": "0.5mm",
            "when": {"wide": {"padding": "1.5mm"}}, "while": [{"state": "pressed", "background_color": pressed}]}


def fill(col):
    return {"fill_color": C.get(col, col)}


def stroke(col, w):
    return {"stroke_color": C.get(col, col), "stroke_width": w}


def font(f, col, end=False):
    return {"font": f, "color": C.get(col, col), **({"text_align": "end"} if end else {})}


def classes():
    """Every look either screen may name; _settle_classes keeps the ones a screen uses."""
    c = {
        "hdr": {"background_color": C["hdr"]},
        "sky": {"background_color": C["sky0"], "gradient_to": C["sky1"], "gradient_direction": "to_bottom"},
        "gnd_box": {"background_color": C["ground"]},
        "tab": tab_look("#1d3a58", C["cream"], "#24425f"), "tab_on": tab_look("#7fe3d8", C["hdr"], "#9aebe2"),
        "h_word": {"font": "label"}, "h_sub": font("caption", "cream"),
        "h_num": {"font": "numeral", "text_align": "end"}, "h_unit": {"font": "title"},
        "h_num_t": font("numeral", "cream", True), "h_unit_t": font("label", "cream"),
        "c_exp": {"color": C["exp"]}, "c_imp": {"color": C["imp_text"]},
        # readings on the dark sky and garage (v_), on the cream plaques (p_), on the terracotta ground (g_)
        "v_num": font("label", "cream", True), "v_unit": font("caption", "cream"), "v_name": font("caption", "#e3ebf3"),
        "p_num": font("label", "ink", True), "p_unit": font("caption", "ink"), "p_name": font("caption", "#5a4330"),
        "g_num": font("label", "cream", True), "g_unit": font("caption", "cream"),
        "gnd": fill("ground"), "stone": fill("stone"), "roof": fill("#2b6f6a"), "frame": fill("stone2"),
        "plaque": fill("#fff8e8"), "rim_turq": {"border_color": C["turq"]}, "rim_cob": {"border_color": C["cobalt"]},
        # 74 x 32 with a 2.5 px rim, rounded 12 px, as on the 480 x 268 canvas; 760 / 480 times that on a wide panel
        "plaque_box": {"background_color": "#fff8e8", "color": C["ink"], "border_width": 3, "border_radius": 12, "width": 74, "height": 32,
                       "when": {"wide": {"border_width": 4, "border_radius": 19, "width": 117, "height": 51}}},
        "pane": fill("win"), "pane_on": fill("glow"), "cave": fill("cave"), "fan": fill("#203a52"),
        "bone": {**fill("#f4ead6"), **stroke("mortar", 1)}, "mask": {**fill("#f7f0e2"), **stroke("mortar", 1)},
        "sill": stroke("cobalt", 3), "pv": {**fill("solar"), **stroke("solar2", 1)}, "pv_ln": stroke("solar2", 1),
        "inv": fill("cobalt"), "bat": fill("sea"), "batlvl": {"background_color": C["f_bat"]}, "wb": fill("ochre"),
        "car": fill("coral"), "carwin": fill("#bfe6f2"), "tyre": fill("#1a1420"), "cable": stroke("#11151c", 3),
        "bay": stroke("#bba9c9", 1), "tank": fill("#c8743a"), "tank_band": stroke("#8a4a22", 2),
        "wire": stroke("#e9dcc0", 1), "wire_q": stroke("sil_sky", 1), "leader": stroke("#e9dcc0", 1), "leaf": fill("leaf"),
        "vine_dk": {**stroke("vine_dk", 4), "when": {"wide": {"stroke_width": 6}}},
        "fm": {"stroke_width": 5, "when": {"wide": {"stroke_width": 8}}},
        "ft": {"stroke_width": 9, "when": {"wide": {"stroke_width": 14}}},
        "g_exp": vine("exp"), "g_imp": vine("imp"), "h_g_exp": fill("exp"), "h_g_imp": fill("imp"),
    }
    c.update({k: fill(k) for k in ("sil_sky", "sil_cave", "sil_roof", "sil_stone")})
    for k in ("f_pv", "f_bat", "f_home", "f_ev", "f_heat", "f_dhw"):
        c[k], c["h_" + k] = vine(k), fill(k)
    for t, col in zip(TILES + ["t_rose"], ["turq", "ochre", "cobalt", "coral", "sea", "white", "rose"]):
        c[t] = fill(col)
    return c


def _inline(node, name, look):
    """`look`, which only `node` names, moved out of its `class` into its `style`."""
    cls = node.pop("class")
    rest = [c for c in cls if c != name] if isinstance(cls, list) else []
    if rest:
        node["class"] = rest
    node["style"] = {**node.get("style", {}), **look}  # in class order, so a later look's keys win as they did


def _settle_classes(doc):
    """Keep the classes the screen names; a look one node alone names becomes its `style`, as UI-52 asks."""
    looks = classes()
    uses, named = _class_uses([doc["root"]])
    kept = {k for k in looks if k in named or len(uses.get(k, [])) > 1}
    for name, (node,) in ((k, v) for k, v in uses.items() if k not in kept):
        refs = [r for r, _ in _refs(node["class"])]
        later = set().union(*(_keys(looks[r]) for r in refs[refs.index(name) + 1:]))
        if _keys(looks[name]) & later:
            kept.add(name)  # a later class overrides it, so it stays a class
        else:
            _inline(node, name, looks[name])
    doc["classes"] = {k: v for k, v in looks.items() if k in kept}
    return doc


def scene(heat):
    flows = heat_flows() if heat else energy_flows()
    leader = [] if heat else [line([(204, 42), (204, 50), (200, 60)], "leader")]  # from the solar reading down to the tiles
    kids = [ground_group(), group("land", pylon_children(not heat) + heatpump_children(heat)),
            roof_group(), solar_group(not heat), house_group(heat),
            group("windows", window_children(heat) + tank_children(heat) + leader),
            garage_group(), group("devices", plant_children(not heat) + car_children(not heat)), group("flows", flows)]
    return kids + (heat_labels() if heat else energy_labels())


def screen(heat):
    stage = {"type": "box", "id": "stage", "width": "fill", "height": "fill", "children": [
        {"type": "box", "at": [50, 94], "width": "100%", "height": "12%", "class": "gnd_box"},
        # 760 x 424 on a wide panel: the 480 x 268 canvas's aspect, so the ellipses stay round
        {"type": "box", "id": "scene", "at": [50, 50], "width": "fill", "height": "fill", "when": {"wide": {"width": 760}},
         "children": scene(heat)}]}
    return _settle_classes({"lumilang": 1, "id": "gaudi_heatpump" if heat else "gaudi_energy",
                            "root": {"type": "col", "width": "fill", "height": "fill", "gap": 0, "class": "sky",
                                     "children": [header(heat), tile_strip(), stage]}})


ENERGY = {"pv_kw": 4.2, "inv_kw": 3.9, "bat_pct": 64, "bat_kw": 1.2, "bat_dir": 1, "grid_kw": 0.3, "grid_dir": -1,
          "home_kw": 2.4, "ev_present": 1, "ev_plugged": 1, "ev_kw": 3.7, "ev_soc": 58}
HEAT = {"hp_on": 1, "hp_kw": 2.3, "z1_t": 20.8, "z1_sp": 21.0, "z2_t": 19.5, "z2_sp": 20.0, "dhw_t": 48,
        "z1_on": 1, "z2_on": 0, "dhw_on": 0}
STATE = {**ENERGY, **HEAT}
# Every reading at once: the thickest vines, the widest numbers, the battery feeding a car on a winter night.
WORST = {"pv_kw": 0.0, "inv_kw": 19.8, "bat_pct": 100, "bat_kw": 10.0, "bat_dir": -1, "grid_kw": 22.4, "grid_dir": 1,
         "home_kw": 32.4, "ev_present": 1, "ev_plugged": 1, "ev_kw": 11.0, "ev_soc": 87,
         "hp_on": 1, "hp_kw": 18.8, "z1_t": 38.8, "z1_sp": 22.5, "z2_t": 8.8, "z2_sp": 22.5, "dhw_t": 78,
         "z1_on": 1, "z2_on": 1, "dhw_on": 1}
EXTRA = {
    "gaudi_house-worst.state.json": WORST,
    "gaudi_house-nocar.state.json": {**STATE, "ev_present": 0, "ev_plugged": 0, "ev_kw": 0.0, "ev_soc": 0},
    "gaudi_house-parked.state.json": {**STATE, "ev_plugged": 0, "ev_kw": 0.0},
    "gaudi_house-plugged.state.json": {**STATE, "ev_kw": 0.0, "ev_soc": 100},
}


if __name__ == "__main__":
    sys.exit(main(__file__, lambda: screen(False), STATE, extra=EXTRA, docs={"heatpump": lambda: screen(True)}))
