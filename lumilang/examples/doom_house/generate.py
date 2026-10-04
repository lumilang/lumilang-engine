#!/usr/bin/env python3
"""Generate doom_house.lumi.json - doom metal: a setting sun, a hooded figure and dripping slime."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


PXX, PXY = 4.8, 3.2
WIDE = 1.5

def r2(v): return round(v, 2)
def P(pts): return [[r2(x), r2(y)] for x, y in pts]

def dev(on_view, cls):
    """A device's paint in its own view, a quiet silhouette in the other."""
    return [{"$": "view", "eq": on_view, "then": cls, "else": "quiet"}]

def rect(x0, y0, x1, y1, cls, hidden=None, **kw):
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)],
         "width": f"{round(x1 - x0)}%", "height": f"{round(y1 - y0)}%", "class": cls}
    if hidden is not None: n["hidden"] = hidden
    n.update(kw)
    return n

def rectpx(x0, y0, x1, y1, cls, hidden=None):
    """Box sized in whole px at the base board, patched for the wide board."""
    w, h = round((x1 - x0) * PXX), round((y1 - y0) * PXY)
    n = {"type": "box", "at": [r2((x0 + x1) / 2), r2((y0 + y1) / 2)], "width": w, "height": h,
         "class": cls, "when": {"wide": {"width": round(w * WIDE), "height": round(h * WIDE)}}}
    if hidden is not None: n["hidden"] = hidden
    return n

def poly(pts, cls, hidden=None):
    n = {"type": "polygon", "points": P(pts), "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def line(pts, cls, hidden=None, width=None):
    n = {"type": "line", "points": P(pts), "class": cls}
    if width: n["style"] = {"stroke_width": width}
    if hidden is not None: n["hidden"] = hidden
    return n

def circ(x, y, d, cls, hidden=None, nid=None):
    """A round box d px across on 480x320 (x1.5 on the wide board)."""
    n = {"type": "box", "at": [r2(x), r2(y)], "width": d, "height": d, "class": cls,
         "when": {"wide": {"width": round(d * WIDE), "height": round(d * WIDE)}}}
    if nid: n["id"] = nid
    if hidden is not None: n["hidden"] = hidden
    return n

def dot(x, y, d, cls):
    """A small dot inside a shapes group (percent size, tiny distortion is invisible)."""
    return {"type": "box", "at": [r2(x), r2(y)], "width": f"{max(1, round(d / PXX))}%",
            "height": f"{max(1, round(d / PXY))}%", "class": cls}

def shapes(sid, ch, hidden=None):
    assert len(ch) <= _art.SHAPES_MAX, (sid, len(ch))
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
    if hidden is not None: n["hidden"] = hidden
    return n

def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "hidden": hidden, "children": children}

def lab(text, cls, at=None, lid=None, hidden=None):
    n = {"type": "label", "class": cls, "text": text}
    if at is not None: n["at"] = [r2(at[0]), r2(at[1])]
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n

def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

def vrow(vid, value, unit, hidden=None):
    n = {"type": "row", "gap": "0.5mm", "align": "end", "children": [
        {"type": "label", "id": vid, "class": "val", "text": value}, lab(unit, "unit")]}
    if hidden is not None: n["hidden"] = hidden
    return n

def plaque(pid, at, rows, hidden=None, cls="plq"):
    """A reading: value rows first, the device's name last, on a carved black plaque."""
    n = {"type": "col", "id": pid, "at": [r2(at[0]), r2(at[1])], "class": cls, "align": "center",
         "gap": 0, "children": rows}
    if hidden is not None: n["hidden"] = hidden
    return n

# ------------------------------------------------------------------ flows
def arrow(tip, frm, cls, hidden=None, L=12, hw=7):
    """Arrowhead with its tip at `tip`, pointing away from `frm` (percent)."""
    dx, dy = (tip[0] - frm[0]) * PXX, (tip[1] - frm[1]) * PXY
    n = math.hypot(dx, dy); ux, uy = dx / n, dy / n
    bx, by = tip[0] * PXX - ux * L, tip[1] * PXY - uy * L
    pts = [(tip[0], tip[1]), ((bx - uy * hw) / PXX, (by + ux * hw) / PXY),
           ((bx + uy * hw) / PXX, (by - ux * hw) / PXY)]
    return poly(pts, cls, hidden)

def trim(path, px):
    """Shorten the last segment of a path by px (so the line stops inside the arrowhead)."""
    (x0, y0), (x1, y1) = path[-2], path[-1]
    dx, dy = (x1 - x0) * PXX, (y1 - y0) * PXY
    n = math.hypot(dx, dy); k = max(0.0, (n - px) / n)
    return path[:-1] + [(x0 + (x1 - x0) * k, y0 + (y1 - y0) * k)]

def trim_start(path, px):
    return list(reversed(trim(list(reversed(path)), px)))

def flow(fid, path, key, kind, gate, fwd=None, back=None, extra=()):
    """A carved flow: black outline line, coloured core in three weights by power
    (thin < 2 kW, medium to 6 kW, thick above), arrowheads. `fwd`/`back` are the
    hidden conditions of the head at the path's end / start (None = no such head)."""
    core = f"fl_{kind}"
    k = key
    weights = ((2, 4, f"{k} >= 2"), (4, 7, f"({k} < 2) + ({k} >= 6)"),
               (7, 11, f"{k} < 6"))
    p = path
    if fwd is not None: p = trim(p, 8)
    if back is not None: p = trim_start(p, 8)
    ch = []
    for _core_w, out_w, hid in weights:
        ch.append(line(p, "fl_out", {"expr": hid}, out_w))
    for core_w, _out_w, hid in weights:
        ch.append(line(p, core, {"expr": hid}, core_w))
    ch += list(extra)
    if fwd is not None:
        ch.append(arrow(path[-1], path[-2], f"hd_{kind}", fwd, L=15, hw=9))
        ch.append(arrow(path[-1], path[-2], f"hdc_{kind}", fwd, L=12, hw=6))
    if back is not None:
        ch.append(arrow(path[0], path[1], f"hd_{kind}", back, L=15, hw=9))
        ch.append(arrow(path[0], path[1], f"hdc_{kind}", back, L=12, hw=6))
    return shapes(fid, ch, {"expr": gate})

# ------------------------------------------------------------------ classes
C = {
    # sky, ground, sun
    "sky_hi": {"background_color": "bg", "gradient_to": "shade", "gradient_direction": "to_bottom"},
    "sky_lo": {"background_color": "shade", "gradient_to": "heat", "gradient_direction": "to_bottom"},
    "ground": {"background_color": "accent_container", "gradient_to": "bg", "gradient_direction": "to_bottom"},
    "sun_glow": {"background_color": "light", "border_radius": 200, "opacity": 30},
    "sun": {"background_color": "warn", "border_radius": 200},
    "sun_ring": {"background_color": "heat", "border_radius": 200},
    "sun_core": {"background_color": "light", "border_radius": 200},
    "sun_cut": {"background_color": "heat"},
    "ray": {"fill_color": "accent_container"},
    "mesa": {"fill_color": "surface_1"},
    "mesa_far": {"fill_color": "surface_3"},
    "ink": {"fill_color": "bg"},
    "ink_l": {"stroke_color": "bg"},
    "carve": {"stroke_color": "accent_container", "stroke_width": 1},
    "dune": {"stroke_color": "heat", "stroke_width": 1},
    "streak": {"stroke_color": "shade", "stroke_width": 1},
    "fuzz": {"background_color": "light", "border_radius": 4},
    "fuzz2": {"background_color": "shade", "border_radius": 4},
    "smoke": {"background_color": "muted", "border_radius": 200, "opacity": 50},
    "smoke2": {"background_color": "shade", "border_radius": 200, "opacity": 70},
    "orb": {"background_color": "grass", "border_radius": 200},
    # house
    "wall": {"background_color": "surface_2", "border_color": "bg", "border_width": 2},
    "roof": {"fill_color": "bg", "stroke_color": "heat", "stroke_width": 2},
    "plank": {"stroke_color": "surface_3", "stroke_width": 1},
    "win": {"background_color": "warn", "border_color": "bg", "border_width": 2},
    "win_dim": {"background_color": "accent_container", "border_color": "bg", "border_width": 2},
    "door": {"background_color": "bg", "border_radius": 3},
    "brick": {"background_color": "surface_1", "border_color": "bg", "border_width": 1},
    # devices
    "panel": {"fill_color": "grass", "stroke_color": "bg", "stroke_width": 2},
    "cell": {"stroke_color": "bg", "stroke_width": 1},
    "inv": {"background_color": "bg", "border_color": "shade", "border_width": 3, "border_radius": 4},
    "bat": {"background_color": "bg", "border_color": "grass", "border_width": 2, "border_radius": 3},
    "bat_fill": {"background_color": "grass", "opacity": 40},
    "quiet": {"background_color": "surface_3", "fill_color": "surface_3", "border_color": "bg"},
    "pole": {"stroke_color": "bg", "stroke_width": 4},
    "wire": {"stroke_color": "bg", "stroke_width": 1},
    "hp": {"background_color": "heat", "border_color": "bg", "border_width": 2, "border_radius": 3},
    "fan": {"background_color": "bg", "border_color": "warn", "border_width": 2, "border_radius": 200},
    "blade": {"fill_color": "warn"},
    "tank": {"background_color": "danger", "border_color": "bg", "border_width": 2, "border_radius": 8},
    "port": {"background_color": "grass", "border_color": "bg", "border_width": 2, "border_radius": 2},
    "carport": {"background_color": "surface_1", "border_color": "bg", "border_width": 2},
    "post": {"background_color": "bg"},
    "bay": {"border_color": "muted", "border_width": 2, "border_radius": 3, "background_opacity": 0},
    # the van
    "van_lo": {"fill_color": "heat", "stroke_color": "bg", "stroke_width": 2},
    "van_hi": {"fill_color": "warn", "stroke_color": "bg", "stroke_width": 2},
    "van_sw": {"fill_color": "shade"},
    "van_win": {"fill_color": "bg"},
    "tyre": {"background_color": "bg", "border_color": "surface_3", "border_width": 3, "border_radius": 200},
    "cable": {"stroke_color": "bg", "stroke_width": 2},
    # flows
    "fl_out": {"stroke_color": "bg"},
    "fl_e": {"stroke_color": "grass"},
    "fl_h": {"stroke_color": "heat"},
    "hd_e": {"fill_color": "bg"}, "hdc_e": {"fill_color": "grass"},
    "hd_h": {"fill_color": "bg"}, "hdc_h": {"fill_color": "heat"},
    # header and type
    "hdr": {"background_color": "shade"},
    "drip": {"background_color": "shade", "border_radius": 8},
    "tab": {"background_color": "bg", "border_color": "bg", "border_width": 2, "border_radius": 6,
            "while": [{"state": "pressed", "background_color": "warn"}]},
    "tab_on": {"background_color": "heat"},
    "tabt": {"font": "body", "color": "fg"},
    "tabt_on": {"color": "on_accent"},
    "hero_ok": {"background_color": "ok", "border_radius": 6},
    "hero_bad": {"background_color": "danger", "border_radius": 6},
    "hero_h": {"background_color": "bg", "border_radius": 6},
    "hnum": {"font": "numeral", "color": "on_accent"},
    "htit": {"font": "title", "color": "on_accent"},
    "hcap": {"font": "caption", "color": "on_accent"},
    "znum": {"font": "numeral", "color": "fg"},
    "zcap": {"font": "caption", "color": "muted"},
    "zunit": {"font": "label", "color": "fg"},
    "plq": {"background_color": "bg", "border_color": "shade", "border_width": 1, "border_radius": 4,
            "padding": "0.5mm"},
    "bare": {"padding": 0},
    "plq_h": {"background_color": "bg", "border_color": "heat", "border_width": 1, "border_radius": 4,
              "padding": "0.5mm"},
    "val": {"font": "label", "color": "fg"},
    "unit": {"font": "caption", "color": "muted"},
    "cap": {"font": "caption", "color": "muted"},
}

# ------------------------------------------------------------------ geometry
# columns: pole 5 | sun 20 | house 24-52 | utility 55-65 | carport 67-99
# rows: header 0-16 | sky 16-70 | horizon 70 | house floors 40-61 / 61-90 | ground 90-100
HX0, HX1, EAVE, MID, FLOOR = 24, 50, 40, 61, 90
PEAK = (37, 23)
SUN = (19, 58)

backdrop = [
    rect(0, 16, 100, 52, "sky_hi"),
    rect(0, 52, 100, 72, "sky_lo"),
    rect(0, 72, 100, 100, "ground"),
]
# sunburst wedges behind the sun: dark woodcut rays on the purple
rays = []
for i in range(8):
    a0 = math.radians(-168 + i * 20); a1 = a0 + math.radians(9)
    R = 105
    pts = [SUN, (SUN[0] + R * math.cos(a0) / PXX, SUN[1] + R * math.sin(a0) / PXY),
           (SUN[0] + R * math.cos(a1) / PXX, SUN[1] + R * math.sin(a1) / PXY)]
    pts = [(min(100, max(0, x)), min(100, max(16, y))) for x, y in pts]
    rays.append(poly(pts, "ray"))
# fuzz: a stipple ring around the sun
fuzz = []
for i in range(22):
    a = math.radians(-180 + i * 9.5 + (i % 3) * 2)
    R = 68 + (i * 37 % 11)
    fuzz.append(dot(SUN[0] + R * math.cos(a) / PXX, SUN[1] + R * math.sin(a) / PXY, 3,
                    "fuzz" if i % 2 else "fuzz2"))
sun = [
    circ(SUN[0], SUN[1], 128, "sun_glow"),
    circ(SUN[0], SUN[1], 116, "sun_ring"),
    circ(SUN[0], SUN[1], 104, "sun"),
    circ(SUN[0], SUN[1], 70, "sun_core"),
]
# horizontal cuts across the lower sun (70s striped sun)
cuts = [rect(SUN[0] - 12, y, SUN[0] + 12, y + 1, "sun_cut") for y in (62, 65.5, 68.5)]

mesas = [
    poly([(0, 72), (0, 64), (6, 63), (8, 60), (31, 60), (33, 63), (40, 64), (44, 72)], "mesa"),
    poly([(50, 72), (55, 67), (60, 66), (62, 62), (78, 62), (80, 65), (92, 66), (100, 64), (100, 72)], "mesa_far"),
]
carves = [line([(9, 62), (30, 62)], "carve"), line([(4, 65.5), (36, 65.5)], "carve"),
          line([(2, 69), (40, 69)], "carve"),
          line([(64, 64.5), (77, 64.5)], "carve"), line([(58, 68.5), (98, 68.5)], "carve")]
# wizard silhouetted on the mesa against the sun: crooked hat, robe, staff with an acid orb
WZ = (16, 60.5)
wizard = [
    poly([(WZ[0] - 3.2, WZ[1]), (WZ[0] - 1.6, WZ[1] - 9), (WZ[0] + 1.6, WZ[1] - 9), (WZ[0] + 3.4, WZ[1])], "ink"),
    poly([(WZ[0] - 2.6, WZ[1] - 8.6), (WZ[0] + 2.6, WZ[1] - 8.6), (WZ[0] + 1.3, WZ[1] - 12.5),
          (WZ[0] + 2.6, WZ[1] - 16), (WZ[0] - 0.2, WZ[1] - 13)], "ink"),
    poly([(WZ[0] - 3.4, WZ[1] - 8.4), (WZ[0] + 3.4, WZ[1] - 8.4), (WZ[0] + 3.4, WZ[1] - 7.4), (WZ[0] - 3.4, WZ[1] - 7.4)], "ink"),
    line([(WZ[0] + 4.6, WZ[1]), (WZ[0] + 4.6, WZ[1] - 14)], "ink_l", width=2),
]
orb = circ(WZ[0] + 4.6, WZ[1] - 15.2, 7, "orb")
# woodcut cuts in the dusk sky and a scatter of fuzz-stars
streaks = [line([(x0 + i * 2.5, y), (x0 + 6 + i * 2.5, y - 1.2), (x0 + 12 + i * 2.5, y), (x0 + 18 + i * 2.5, y - 1.2)], "streak")
           for i, (x0, y) in enumerate([(52, 31), (66, 25), (72, 34), (53, 40), (72, 46)])]
stars = [dot(x, y, 2, "fuzz" if i % 3 else "fuzz2") for i, (x, y) in enumerate(
    [(54, 22), (58, 34), (71, 21), (77, 30), (83, 23), (90, 29), (96, 22), (93, 36), (99, 43), (68, 37), (75, 44)])]
dunes = [
    line([(0, 95), (8, 93.5), (16, 95), (24, 93.8)], "dune"),
    line([(52, 97), (60, 95.5), (66, 97), (74, 95.6), (82, 97), (90, 95.5), (100, 96.8)], "dune"),
    line([(2, 99), (14, 97.6), (26, 99)], "dune"),
]

# power pole and the wire to the house
POLE_TOP = (5, 28)
WIRE_END = (HX0, 42.5)
def sag(a, b, s, n=7):
    return [(a[0] + (b[0] - a[0]) * t / n, a[1] + (b[1] - a[1]) * t / n + s * math.sin(math.pi * t / n))
            for t in range(n + 1)]
WIRE = sag((POLE_TOP[0] + 1.5, POLE_TOP[1] + 2), WIRE_END, 2)
pole = [
    line([(5, 28), (5, 92)], "pole"),
    line([(1.5, 30), (8.5, 30)], "pole", width=3),
    line([(2.5, 35), (7.5, 35)], "pole", width=2),
    line(WIRE, "wire"),
    line([(1.5, 30), (0.5, 50)], "wire"),
]

# the house: woodcut cabin
house = [
    rect(HX0, EAVE, HX1, MID, "wall"),
    rect(HX0, MID, HX1, FLOOR, "wall"),
    rect(30.5, 22, 33.5, 32, "brick"),               # chimney
]
planks = [line([(HX0 + 0.5, y), (HX1 - 0.5, y)], "plank") for y in (44, 48, 52, 56, 65, 69, 73, 77, 81, 85)]
roof = poly([(PEAK[0], PEAK[1]), (HX1 + 2.5, EAVE + 0.5), (HX0 - 2.5, EAVE + 0.5)], "roof")
# roof carving lines (shingle bands)
shingles = [line([(PEAK[0] - (EAVE - PEAK[1]) * f * 0.9, PEAK[1] + (EAVE - PEAK[1]) * f),
                  (PEAK[0] + (EAVE - PEAK[1]) * f * 0.9, PEAK[1] + (EAVE - PEAK[1]) * f)], "carve")
            for f in (0.45, 0.7, 0.92)]
windows = [
    rect(26.5, 42, 31.5, 48.5, ["win", {"$": "z2_on", "eq": 1, "then": "win", "else": "win_dim"}]),
    rect(42.5, 42, 47.5, 48.5, ["win", {"$": "z2_on", "eq": 1, "then": "win", "else": "win_dim"}]),
]
door = rect(26, 77, 31, FLOOR, "door")
mull = [line([(29, 42.5), (29, 48)], "ink_l", width=2), line([(27, 45.25), (31, 45.25)], "ink_l", width=2),
        line([(45, 42.5), (45, 48)], "ink_l", width=2), line([(43, 45.25), (47, 45.25)], "ink_l", width=2),
        rect(27, 79.5, 30, 82.5, ["win", {"$": "z1_on", "eq": 1, "then": "win", "else": "win_dim"}])]

# solar panels along the right roof slope
def slope_pt(t, inset):
    ax, ay = PEAK[0] * PXX, PEAK[1] * PXY
    bx, by = (HX1 + 2.5) * PXX, (EAVE + 0.5) * PXY
    dx, dy = bx - ax, by - ay; n = math.hypot(dx, dy); ux, uy = dx / n, dy / n
    nx, ny = -uy, ux  # normal pointing down-left, into the roof
    x, y = ax + dx * t - nx * -inset, ay + dy * t - ny * -inset
    return (x / PXX, y / PXY)
PV = [slope_pt(0.22, -3), slope_pt(0.92, -3), slope_pt(0.92, -13), slope_pt(0.22, -13)]
panels = [poly(PV, dev(0, "panel"))]
for t in (0.39, 0.57, 0.75):
    panels.append(line([slope_pt(t, -3), slope_pt(t, -13)], "cell"))
panels.append(line([slope_pt(0.22, -8), slope_pt(0.92, -8)], "cell"))

# utility column: inverter, battery
INV = (55, 41, 67, 55)
BAT = (55, 59, 67, FLOOR)
inverter = rect(*INV, dev(0, "inv"))
battery = rect(*BAT, dev(0, "bat"))
bat_h = BAT[3] - BAT[1] - 1
bat_fill = {"type": "box", "id": "bat_fill", "at": [61, {"expr": f"{BAT[3] - 0.5} - bat_pct * {bat_h / 200}"}],
            "width": "11%", "height": {"expr": f"bat_pct * {bat_h / 100} * 1%"}, "class": "bat_fill",
            "hidden": {"$": "view", "ne": 0}}

# heat pump on the ground left of the house, hot-water tank inside the ground floor
HP = (7, 77, 20, FLOOR + 1)
heatpump = [rect(*HP, dev(1, "hp"))]
fan = circ(11.5, 84, 30, dev(1, "fan"))
blades = [poly([(11.5, 84), (11.5 + 2.6 * math.cos(math.radians(a)), 84 + 3.9 * math.sin(math.radians(a))),
                (11.5 + 2.6 * math.cos(math.radians(a + 40)), 84 + 3.9 * math.sin(math.radians(a + 40)))],
               dev(1, "blade")) for a in (0, 120, 240)]
hp_grille = [line([(16, y), (19, y)], "ink_l", width=1) for y in (80, 82.5, 85, 87.5)]
TANK = (44.5, 64, 49, 88)
tank = rect(*TANK, dev(1, "tank"))

# carport and its van
CP = (68.5, 99.5)
carport = [
    rect(CP[0] - 1, 54, CP[1] + 0.5, 58, "carport"),
    rect(CP[0] + 1, 58, CP[0] + 2.5, FLOOR, "post"),
    rect(CP[1] - 2, 58, CP[1] - 0.5, FLOOR, "post"),
]
WB = (71.5, 63, 74.5, 74)
wallbox = rect(*WB, dev(0, "port"))
VX0, VX1, VY0, VY1 = 77, 97, 66, 86.5
van = [
    poly([(VX0, VY1), (VX0, VY0 + 9), (VX0 + 2, VY0 + 2), (VX0 + 5, VY0), (VX1 - 1, VY0), (VX1, VY0 + 2),
          (VX1, VY1)], dev(0, "van_hi")),
    poly([(VX0, VY1), (VX0, VY0 + 10.5), (VX1, VY0 + 10.5), (VX1, VY1)], dev(0, "van_lo")),
    # the swoosh: a purple wave along the flank
    poly([(VX0 + 3, VY0 + 12.5), (VX0 + 8, VY0 + 9.5), (VX0 + 13, VY0 + 12), (VX0 + 18, VY0 + 9),
          (VX1 - 0.5, VY0 + 9), (VX1 - 0.5, VY0 + 11), (VX0 + 18, VY0 + 11.5), (VX0 + 13, VY0 + 14.5),
          (VX0 + 8, VY0 + 12)], dev(0, "van_sw")),
    poly([(VX0 + 0.8, VY0 + 7.5), (VX0 + 2.5, VY0 + 3), (VX0 + 5.5, VY0 + 1.6), (VX0 + 5.5, VY0 + 7.5)], dev(0, "van_win")),
    poly([(VX0 + 7, VY0 + 2), (VX0 + 11.5, VY0 + 2), (VX0 + 11.5, VY0 + 7), (VX0 + 7, VY0 + 7)], dev(0, "van_win")),
    poly([(VX0 + 13, VY0 + 2), (VX0 + 19.5, VY0 + 2), (VX0 + 19.5, VY0 + 7), (VX0 + 13, VY0 + 7)], dev(0, "van_win")),
]
tyres = [circ(VX0 + 4.5, VY1, 18, "tyre", {"$": "ev_present", "eq": 0}),
         circ(VX1 - 4.5, VY1, 18, "tyre", {"$": "ev_present", "eq": 0})]
van_g = shapes("van", van, {"$": "ev_present", "eq": 0})
# charging cable: a coiled 70s cord from the wallbox to the van's nose
CORD = [(73, 74), (73.4, 77), (74.6, 77.6), (74.2, 76), (75.2, 75.6), (75.6, 77.4), (76.2, 76), (77.4, 75.5)]
cable = shapes("cord", [line(CORD, "cable")], {"expr": "ev_present * ev_plugged * (view < 1) < 1"})
bay = [{"type": "box", "id": "bay", "class": "bay", "at": [r2((VX0 + VX1) / 2), 77], "width": "19%",
        "height": "26%", "hidden": {"$": "ev_present", "eq": 1}},
       lab("No car", "cap", ((VX0 + VX1) / 2, 77), "nocar", {"$": "ev_present", "eq": 1})]

# chimney smoke: drifting puffs rising to the right
smoke = [circ(32 + i * 1.6, 19 - i * 0.0, d, "smoke" if i % 2 == 0 else "smoke2") for i, d in []]
puffs = [(32, 20.5, 15, "smoke"), (29.5, 19.5, 13, "smoke2"), (26.5, 21, 12, "smoke"),
         (23.5, 19.5, 11, "smoke2"), (20.5, 21, 9, "smoke"), (17.5, 20, 8, "smoke2"), (15, 21.5, 6, "smoke")]
smoke = [circ(x, y, d, c) for x, y, d, c in puffs]

# drips under the header: melting purple
drips = []
for i, (x, h) in enumerate([(2, 3), (6, 6), (9.5, 2.5), (14, 4.5), (21, 7), (25, 3), (29, 5), (40.5, 3.5),
                            (44, 6.5), (49, 2.5), (55, 5), (60, 3), (64.5, 7), (70, 4), (75, 2.5), (79, 5.5),
                            (84, 3), (88.5, 6), (93, 3.5), (97.5, 5)]):
    w = 1.6 + (i % 3) * 0.6
    drips.append({"type": "box", "at": [r2(x), r2(16 + h / 2 - 1)], "width": f"{max(1, round(w))}%",
                  "height": f"{max(1, round(h + 2))}%", "class": "drip"})

# ------------------------------------------------------------------ energy flows
G = lambda key: f"{key} < 0.05"
f_pv = flow("f_pv", [slope_pt(0.95, -8), (61, 36.5), (61, INV[1] - 0.5)], "pv_kw", "e", G("pv_kw"), fwd={"$": "view", "ne": 0})
f_home = flow("f_home", [(INV[0] - 0.3, 47.5), (HX1 + 0.3, 47.5)], "home_kw", "e", G("home_kw"), fwd={"$": "view", "ne": 0})
f_bat = flow("f_bat", [(61, INV[3] + 0.5), (61, BAT[1] - 0.5)], "bat_kw", "e", G("bat_kw"),
             fwd={"$": "bat_dir", "ne": 1}, back={"$": "bat_dir", "eq": 1})
f_grid = flow("f_grid", WIRE, "grid_kw", "e", G("grid_kw"),
              fwd={"$": "grid_dir", "ne": 1}, back={"$": "grid_dir", "eq": 1})
f_ev = flow("f_ev", [(INV[2] + 0.3, 47.5), (73, 47.5), (73, WB[1] - 0.3)], "ev_kw", "e",
            "ev_present * ev_plugged * ev_kw < 0.05", fwd={"$": "ev_present", "eq": 0})
f_cord = flow("f_cord", CORD[-3:] + [(VX0 - 0.3, 76)], "ev_kw", "e",
              "ev_present * ev_plugged * ev_kw < 0.05", fwd={"$": "ev_present", "eq": 0})

# ------------------------------------------------------------------ heat flows
f_z1 = flow("f_z1", [(HP[2] + 0.3, 80), (HX0 - 0.3, 80)], "hp_kw", "h", "hp_on * z1_on < 1", fwd={"$": "z1_on", "eq": 0})
f_z2 = flow("f_z2", [(19, HP[1] - 0.3), (19, 56), (HX0 - 0.3, 56)], "hp_kw", "h", "hp_on * z2_on < 1", fwd={"$": "z2_on", "eq": 0})
f_dhw = flow("f_dhw", [(9, HP[3] + 0.3), (9, 95), (46.75, 95), (46.75, TANK[3] + 0.3)], "hp_kw", "h",
             "hp_on * dhw_on < 1", fwd={"$": "dhw_on", "eq": 0})

# ------------------------------------------------------------------ readings
VIEW_E, VIEW_H = {"$": "view", "ne": 0}, {"$": "view", "ne": 1}
ev_chg = "ev_present * ev_plugged * ev_kw < 0.05"
energy_read = [
    plaque("r_pv", (64, 27), [vrow("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar", "cap")]),
    plaque("r_inv", (61, 48), [vrow("inv", num("inv_kw", 0, 99.9), "kW"), lab("Inverter", "cap")], cls="bare"),
    plaque("r_bat", (61, 74.5), [vrow("batp", num("bat_pct", 0, 100, 1), "%"),
                               vrow("batk", num("bat_kw", 0, 99.9), "kW"), lab("Battery", "cap")], cls="bare"),
    plaque("r_home", (37, 70), [vrow("home", num("home_kw", 0, 99.9), "kW"), lab("Home", "cap")]),
    lab("Grid", "cap", (9.5, 25), "gridname"),
    plaque("r_ev", (86, 39), [
        vrow("evkw", num("ev_kw", 0, 22), "kW", {"expr": ev_chg}),
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%", {"$": "ev_present", "eq": 0}),
        lab("Charging", "cap", None, "ev_chg", {"expr": ev_chg}),
        lab("Plugged in", "cap", None, "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Not plugged", "cap", None, "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"}),
        lab("Van", "cap", None, "ev_name")], {"$": "ev_present", "eq": 0}),
]
heat_read = [
    plaque("r_hp", (10, 69), [vrow("hp", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump", "cap")], cls="plq_h"),
    plaque("r_z2", (37, 55), [
        {"type": "row", "gap": "1mm", "children": [lab("Zone 2", "cap"),
            lab({"$": "z2_on", "eq": 1, "then": "heating", "else": "idle"}, "cap", None, "z2st")]},
        {"type": "row", "gap": "0.5mm", "align": "end", "children": [
            lab("set", "cap"), {"type": "label", "id": "z2sp", "class": "val", "text": num("z2_sp", 5, 35)},
            lab("°C", "unit")]}], cls="plq_h"),
    plaque("r_z1", (35, 67.5), [
        {"type": "row", "gap": "1mm", "children": [lab("Zone 1", "cap"),
            lab({"$": "z1_on", "eq": 1, "then": "heating", "else": "idle"}, "cap", None, "z1st")]},
        {"type": "row", "gap": "0.5mm", "align": "end", "children": [
            lab("set", "cap"), {"type": "label", "id": "z1sp", "class": "val", "text": num("z1_sp", 5, 35)},
            lab("°C", "unit")]}], cls="plq_h"),
    plaque("r_dhw", (37.5, 83), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water", "cap")], cls="plq_h"),
]

# ------------------------------------------------------------------ header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": [r2((x0 + x1) / 2), 8], "width": f"{round(x1 - x0)}%", "height": "15%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [{"type": "label", "at": [50, 50], "text": text,
                          "class": ["tabt", {"$": "view", "eq": v, "then": "tabt_on"}]}]}

hero_e = {"type": "box", "id": "hero_e", "at": [68.05, 8], "width": "63%", "height": "16%", "padding": 0,
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
          "children": [
              {"type": "col", "at": [27, 50], "gap": 0, "align": "center", "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "htit", None, "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hcap", None, "hero_sub")]},
              {"type": "row", "at": [75, 50], "gap": "0.8mm", "align": "end", "children": [
                  {"type": "label", "id": "grid", "class": "hnum", "text": num("grid_kw", 0, 99.9)},
                  lab("kW", "htit")]}]}

def zone_hero(zid, n, key):
    return {"type": "row", "gap": "0.3mm", "align": "center", "children": [
        {"type": "col", "align": "center", "gap": 0, "children": [lab("Zone", "zcap"), lab(n, "zunit")]},
        {"type": "label", "id": zid, "class": "znum", "text": num(key, 0, 99.9)},
        lab("°C", "zcap")]}
hero_h = {"type": "row", "id": "hero_h", "at": [68.05, 8], "width": "63%", "height": "16%", "padding": 0, "gap": "0.8mm",
          "align": "center", "justify": "center", "class": "hero_h",
          "children": [zone_hero("z1t", "1", "z1_t"), zone_hero("z2t", "2", "z2_t")]}

# ------------------------------------------------------------------ assemble
root_children = [
    shapes("sky", backdrop + rays),
    shapes("fuzz", fuzz),
    shapes("night", streaks + stars),
    *sun,
    shapes("land", cuts + mesas + carves + wizard + dunes),
    orb,
    shapes("pole", pole),
    *smoke,
    shapes("house", house + planks + [roof] + shingles + windows + [door] + mull),
    shapes("roofpv", panels),
    shapes("devices", [inverter, battery] + heatpump + blades[:0] + hp_grille + [tank] + carport + [wallbox]),
    bat_fill,
    fan,
    shapes("blades", blades),
    van_g, *tyres, cable, *bay,
    rect(0, 0, 100, 16, "hdr"),
    shapes("drips", drips),
    tab("tab_e", 0.5, 14.5, "Energy", 0),
    tab("tab_h", 15.3, 35.5, "Heat pump", 1),
    group("energy", [f_pv, f_home, f_bat, f_grid, f_ev, f_cord, hero_e, *energy_read], VIEW_E),
    group("heat", [f_z1, f_z2, f_dhw, hero_h, *heat_read], VIEW_H),
]

doc = {"lumilang": 1, "id": "doom_house", "classes": C,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background_color": "bg"}, "children": root_children}}

def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o and o.get("class") not in ("plq", "plq_h", "bare"):
            o["padding"] = 0
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
