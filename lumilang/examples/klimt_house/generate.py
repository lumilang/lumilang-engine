#!/usr/bin/env python3
"""Generate klimt_house.lumi.json - Klimt: gold-leaf facade of ornaments, a tree of life for the grid."""
import math
import random
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


PXX, PXY = 4.8, 3.2

def r2(v): return round(v, 2)
def P(x, y): return [r2(x), r2(y)]

CLASSES = {}
def cls(name, **kw):
    CLASSES[name] = kw
    return name

def class_word(colour):
    """A colour token as part of a class name, which takes no hyphen."""
    return colour.replace("-", "_")


# ---------------------------------------------------------------- palette
# gold leaf: light (gold), warn (bright gold), accent (copper); ground: bg (black-brown);
# mosaic: fg (ivory), danger (vermilion), cool (lapis), shade (violet), grass (meadow), water.
for c in ("light", "warn", "accent", "bg", "fg", "danger", "cool", "shade", "grass", "water",
          "heat", "accent-container", "surface-3", "surface-2", "ok", "outline", "muted"):
    cls("f_" + class_word(c), **{"background-color": c})                    # square / rectangle tile
    cls("o_" + class_word(c), **{"background-color": c}, **{"border-radius": 60})  # round tile (circle)
    cls("p_" + class_word(c), **{"fill-color": c})                          # polygon
    cls("l_" + class_word(c), **{"stroke-color": c})                        # line
QUIET = "surface-3"

def view_cls(prefix, colour, v):
    """Device colour in its own view, a quiet silhouette in the other."""
    return {"$": "view", "eq": v, "then": prefix + class_word(colour), "else": prefix + class_word(QUIET)}

def box(x, y, w, h, c, hidden=None):
    """Rectangle tile; w/h in percent of the scene."""
    n = {"type": "box", "at": P(x, y), "width": f"{max(1, round(w))}%", "height": f"{max(1, round(h))}%", "class": c}
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, c, hidden=None):
    return box((x0 + x1) / 2, (y0 + y1) / 2, x1 - x0, y1 - y0, c, hidden)

def pxbox(x, y, wpx, hpx, c, hidden=None):
    n = {"type": "box", "at": P(x, y), "width": int(wpx), "height": int(hpx), "class": c}
    if hidden is not None: n["hidden"] = hidden
    return n

def dot(x, y, d, colour, hidden=None, view=None):
    class_name = "o_" + class_word(colour) if view is None else view_cls("o_", colour, view)
    return pxbox(x, y, d, d, class_name, hidden)

def sq(x, y, d, colour, hidden=None, view=None):
    class_name = "f_" + class_word(colour) if view is None else view_cls("f_", colour, view)
    return pxbox(x, y, d, d, class_name, hidden)

def poly(pts, c, hidden=None):
    n = {"type": "polygon", "points": [P(a, b) for a, b in pts], "class": c}
    if hidden is not None: n["hidden"] = hidden
    return n

def line(pts, c, w, hidden=None):
    line_node = {"type": "line", "points": [P(x, y) for x, y in pts], "class": c, "style": {"stroke-width": w}}
    if hidden is not None: line_node["hidden"] = hidden
    return line_node

def polyline(pts, c, w, hidden=None):
    """Split a long polyline into 16-point lines (the panel's limit)."""
    out = []
    for i in range(0, len(pts) - 1, 15):
        seg = pts[i:i + 16]
        if len(seg) >= 2: out.append(line(seg, c, w, hidden))
    return out

def spiral(cx, cy, rpx, turns, start=0.0, cw=True, n=None, tight=0.88):
    """Archimedean spiral from the outside in; radius in px, centre in percent."""
    n = n or max(16, int(turns * 18))
    pts = []
    for i in range(n):
        t = i / (n - 1)
        a = start + (1 if cw else -1) * t * turns * 2 * math.pi
        r = rpx * (1 - t * tight)
        pts.append((cx + r * math.cos(a) / PXX, cy + r * math.sin(a) / PXY))
    return pts

def shapes_groups(prefix, children, hidden=None, size=_art.SHAPES_MAX):
    out = []
    for k in range(0, len(children), size):
        g = {"type": "shapes", "id": f"{prefix}{k // size}", "width": "100%", "height": "100%",
             "at": [50, 50], "children": children[k:k + size]}
        if hidden is not None: g["hidden"] = hidden
        out.append(g)
    return out

# ---------------------------------------------------------------- text
cls("val", font="label", color="fg")
cls("unit", font="caption", color="light")
cls("cap", font="caption", color="light")
cls("plate", **{"background-color": "bg"}, **{"border-color": "light"}, **{"border-width": 1}, padding=3)
cls("hnum_e_ok", font="numeral", color="ok")
cls("hnum_e_bad", font="numeral", color="danger")
cls("htit_ok", font="title", color="ok")
cls("htit_bad", font="title", color="danger")
cls("hcap", font="caption", color="light")
cls("hunit_ok", font="title", color="ok")
cls("hunit_bad", font="title", color="danger")
cls("hnum_h", font="numeral", color="warn")
cls("hunit_h", font="caption", color="warn")
cls("tabt", font="body", color="light")
cls("tabt_on", font="body", color="bg")
cls("tab", **{"background-color": "bg"}, **{"border-color": "light"}, **{"border-width": 2},
    while_=None)
CLASSES["tab"] = {"background-color": "bg", "border-color": "light", "border-width": 2,
                  "while": [{"state": "pressed", "background-color": "accent"}]}
cls("tab_on", **{"background-color": "light"}, **{"border-color": "warn"})
cls("hero", **{"background-color": "bg"}, **{"border-color": "light"}, **{"border-width": 2})
cls("bay", **{"border-color": "muted"}, **{"border-width": 1}, **{"border-radius": 4})
cls("nocar", font="caption", color="muted")

def num(key, lo, hi, step=0.1):
    return {"$": key, "min": lo, "max": hi, "step": step}

def lab(text, c, lid=None, hidden=None, at=None, **kw):
    n = {"type": "label", "class": c, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    if at is not None: n["at"] = P(*at)
    n.update(kw)
    return n

def vrow(vid, value, unit, hidden=None):
    n = {"type": "row", "gap": "0.5mm", "align": "end", "padding": 0, "children": [
        lab(value, "val", vid), lab(unit, "unit")]}
    if hidden is not None: n["hidden"] = hidden
    return n

def plate(pid, at, rows, hidden=None, align="center"):
    n = {"type": "col", "id": pid, "at": P(*at), "class": "plate", "align": align, "gap": 0,
         "children": rows}
    if hidden is not None: n["hidden"] = hidden
    return n

# ---------------------------------------------------------------- geometry
HDR = 18.6                    # header bottom
GROUND = 92.5
H_X0, H_X1 = 19, 46           # house
H_MID = (H_X0 + H_X1) / 2
ROOF_Y = 40.5
APEX = (H_MID, 21.5)
FLOOR_Y = 66.5                # band between floors
G_X0, G_X1, G_Y0 = 67.5, 93, 55   # garage
PY_X = 96.5                   # pylon axis

# ---------------------------------------------------------------- scenery: sky, meadow
rng = random.Random(7)
sky = []
# gold flecks: small squares and dots, kept off the label zones
keep_out = [(0, 16, 16, 66), (H_X0 - 2, 17, H_X1 + 2, 93), (46, 17, 67, 93), (66, 50, 100, 100),
            (51, 18, 63, 31), (91, 17, 100, 93)]
while len(sky) < 40:
    x, y = rng.uniform(1, 99), rng.uniform(19, 90)
    if any(a <= x <= c and b <= y <= d for a, b, c, d in keep_out): continue
    if rng.random() < 0.55:
        sky.append(sq(x, y, rng.choice((3, 4, 5)), rng.choice(("light", "warn", "accent", "light"))))
    else:
        sky.append(dot(x, y, rng.choice((4, 5, 6)), rng.choice(("warn", "light", "fg"))))

meadow = [rect(0, GROUND, 100, 100, "f_grass"), rect(0, GROUND - 0.3, 100, GROUND + 0.6, "f_light")]
fl_cols = ("danger", "fg", "shade", "cool", "warn", "fg", "danger", "accent")
x = 1.2
i = 0
while x < 99:
    y = 95 + (2.2 if i % 2 else 0) + rng.uniform(-0.6, 0.6)
    meadow.append(dot(x, y, 6 if i % 3 else 7, fl_cols[i % len(fl_cols)]))
    if i % 3 == 0: meadow.append(dot(x, y, 2, "bg"))
    x += rng.uniform(2.6, 4.2); i += 1

# Tree of Life in the sky over the garage: trunk behind the garage, spiral branches.
tree = []
TX = 80
tree += [line([(TX, G_Y0), (TX, 33)], "l_light", 5), line([(TX, 33), (TX, 28.5)], "l_light", 3)]
branches = [  # (start on trunk, spiral centre, radius px, turns, start angle, clockwise)
    ((TX, 38), (72.5, 30.5), 15, 1.6, 0.6, True),
    ((TX, 38), (87.5, 30.5), 15, 1.6, 2.55, False),
    ((TX, 31), (75.0, 24.5), 10, 1.5, 0.9, True),
    ((TX, 31), (85.0, 24.5), 10, 1.5, 2.25, False),
    ((TX, 28.5), (80.0, 23.6), 6, 1.3, 1.57, True),
]
for (sx, sy), (cx, cy), r, t, a0, cw in branches:
    sp = spiral(cx, cy, r, t, a0, cw)
    tree += polyline([(sx, sy)] + sp, "l_light", 2)
# tree leaves: eye motifs and small gold triangles
for (cx, cy) in ((70, 26.5), (90, 26.5), (76.5, 42), (83.5, 42)):
    tree += [dot(cx, cy, 7, "warn"), dot(cx, cy, 3, "bg")]

# ---------------------------------------------------------------- house
house = []
house.append(rect(H_X0, ROOF_Y, H_X1, GROUND, "f_light"))             # gold leaf facade
house.append(rect(H_X0, FLOOR_Y - 1.2, H_X1, FLOOR_Y + 1.2, "f_bg"))  # floor band
# floor band: Klimt's black and white rectangles
xx = H_X0 + 0.6
k = 0
while xx < H_X1 - 1.2:
    w = (1.6, 2.4, 1.2)[k % 3]
    house.append(rect(xx, FLOOR_Y - 0.7, xx + w, FLOOR_Y + 0.7, ("f_fg", "f_warn", "f_fg", "f_surface_3")[k % 4]))
    xx += w + 0.8; k += 1
# facade edges
house += [rect(H_X0, ROOF_Y, H_X0 + 0.6, GROUND, "f_bg"), rect(H_X1 - 0.6, ROOF_Y, H_X1, GROUND, "f_bg")]
# roof: dark copper triangle with a gold eave
house.append(poly([(H_X0 - 1.8, ROOF_Y + 0.2), APEX, (H_X1 + 1.8, ROOF_Y + 0.2)], "p_accent_container"))
house.append(rect(H_X0 - 1.8, ROOF_Y - 0.4, H_X1 + 1.8, ROOF_Y + 0.8, "f_warn"))

# facade mosaic around the cartouches: rectangles (left/right columns), circles (top/bottom)
CART_W, CART_H = 18.5, 12.0
UP = (H_MID, 53.5)
GR = (H_MID, 79.5)
mosaic = []
for (cx, cy) in (UP, GR):
    y0, y1 = cy - CART_H / 2, cy + CART_H / 2
    x0, x1 = cx - CART_W / 2, cx + CART_W / 2
    # side columns of tall rectangles, alternating ivory / black / copper
    for side, xa, xb in (("l", H_X0 + 0.9, x0 - 0.6), ("r", x1 + 0.6, H_X1 - 0.9)):
        cxs = (xa + xb) / 2
        yy = y0 - 4.0
        j = 0 if side == "l" else 1
        while yy < y1 + 3.0:
            hgt = (3.2, 2.2, 4.0)[j % 3]
            colr = ("f_bg", "f_fg", "f_accent", "f_bg", "f_cool")[j % 5]
            mosaic.append(rect(cxs - 1.0, yy, cxs + 1.0, min(yy + hgt, y1 + 4.5), colr))
            yy += hgt + 1.0; j += 1
    # circles (spiral eyes) above and below each cartouche
    for ycirc in (y0 - 3.0, y1 + 3.0):
        for q, xc in enumerate((x0 + 2.5, cx - 3.2, cx + 3.2, x1 - 2.5)):
            mosaic += [dot(xc, ycirc, 9, ("bg", "danger", "bg", "cool")[q]), dot(xc, ycirc, 5, "warn"),
                       dot(xc, ycirc, 2, "bg")]

# solar panels: a mosaic of lapis squares on the roof (quiet in the heat view)
pv = []
APX, APY = APEX[0] * PXX, APEX[1] * PXY
BASE_Y = ROOF_Y * PXY
HALF = (H_X1 + 1.8 - APEX[0]) * PXX
for yt in (73, 85, 97, 109, 119):
    hw = (yt - APY) / (BASE_Y - APY) * HALF - 4
    nsq = int((2 * hw) // 12)
    if nsq < 1: continue
    x0px = APX - nsq * 12 / 2 + 6
    for s in range(nsq):
        pv.append(sq((x0px + s * 12) / PXX, (yt + 5) / PXY, 10, "cool", view=0))
PV_RIGHT = max(n["at"][0] for n in pv) + 6 / PXX
PV_ROW_Y = (119 + 5) / PXY

# ---------------------------------------------------------------- utility column: inverter, battery
INV = (56.75, 48.0, 16.0, 13.5)        # cx, cy, w, h (percent)
BAT = (56.75, 82.5, 16.0, 19.0)
util = []
ix, iy, iw, ih = INV
util.append(box(ix, iy, iw + 1.2, ih + 1.8, view_cls("f_", "light", 0)))       # gold frame
util.append(box(ix, iy, iw - 0.4, ih - 0.6, view_cls("f_", "bg", 0)))
bx, by, bw, bh = BAT
util.append(box(bx - 4, by - bh / 2 - 1.2, 3.5, 2.2, view_cls("f_", "light", 0)))   # terminals
util.append(box(bx + 4, by - bh / 2 - 1.2, 3.5, 2.2, view_cls("f_", "light", 0)))
util.append(box(bx, by, bw + 1.2, bh + 1.8, view_cls("f_", "light", 0)))
util.append(box(bx, by, bw - 0.4, bh - 0.6, view_cls("f_", "bg", 0)))
# battery level: ten mosaic tiles, 2 rows of 5, lit bottom row first, left to right
BAT_TILES = []
for k in range(10):
    row, col = divmod(k, 5)
    tx = bx - 2 * 2.9 + col * 2.9
    ty = by + 4.1 - row * 4.6
    util.append(box(tx, ty, 2, 3, view_cls("f_", "surface-2", 0)))
    BAT_TILES.append(box(tx, ty, 2, 3, "f_warn",
                        hidden={"expr": f"(bat_pct < {k * 10 + 5}) + (view > 0)"}))

# ---------------------------------------------------------------- left column: hot water, heat pump
TANK = (8.25, 47.0, 9.5, 25.0)
HP = (8.25, 82.5, 15.0, 19.0)
heatdev = []
tx_, ty_, tw_, th_ = TANK
heatdev.append({"type": "box", "at": P(tx_, ty_), "width": f"{round(tw_ + 1)}%", "height": f"{round(th_ + 1)}%",
                "class": view_cls("t_", "light", 1)})
heatdev.append({"type": "box", "at": P(tx_, ty_), "width": f"{round(tw_ - 1)}%", "height": f"{round(th_ - 1.5)}%",
                "class": view_cls("t_", "bg", 1)})
# tank ornament: column of circles (the robe of the lady), lit in the heat view
for k in range(4):
    cy = ty_ - th_ / 2 + 5.0 + k * 6.0
    heatdev.append(dot(tx_, cy, 14, ("warn", "accent", "warn", "danger")[k], view=1))
    heatdev.append(dot(tx_, cy, 7, "bg", hidden={"$": "view", "ne": 1}))
    heatdev.append(dot(tx_, cy, 3, ("fg", "warn", "fg", "warn")[k], hidden={"$": "view", "ne": 1}))
hx, hy, hw_, hh = HP
heatdev.append(box(hx, hy, hw_ + 1.0, hh + 1.6, view_cls("f_", "light", 1)))
heatdev.append(box(hx, hy, hw_ - 0.6, hh - 0.8, view_cls("f_", "bg", 1)))
FAN = (hx, hy - 4.2)
heatdev.append(dot(FAN[0], FAN[1], 24, "warn", view=1))
heatdev.append(dot(FAN[0], FAN[1], 18, "bg"))
heatdev += polyline(spiral(FAN[0], FAN[1], 8, 2.2, 0, True), view_cls("l_", "warn", 1), 2)
for k in range(4):   # foot rectangles
    heatdev.append(rect(hx - 6 + k * 3.4, hy + hh / 2 + 0.6, hx - 4.4 + k * 3.4, GROUND, "f_bg"))
for k in range(6):   # side vents as small rectangles
    heatdev.append(rect(hx - hw_ / 2 + 0.6 + k * 2.4, hy - hh / 2 + 0.2, hx - hw_ / 2 + 1.8 + k * 2.4, hy - hh / 2 + 1.2,
                        view_cls("f_", "accent", 1)))
for c in ("light", "bg", QUIET):
    cls("t_" + class_word(c), **{"background-color": c}, **{"border-radius": 10})

# ---------------------------------------------------------------- garage, car, wallbox
garage = []
garage.append(rect(G_X0, G_Y0, G_X1, GROUND, "f_bg"))
garage.append(rect(G_X0 - 0.8, G_Y0 - 2.6, G_X1 + 0.8, G_Y0 + 1.6, "f_light"))
xx = G_X0
k = 0
while xx < G_X1 - 1:   # fascia: black and white rectangles
    w = (2.2, 1.4, 2.8, 1.4)[k % 4]
    garage.append(rect(xx, G_Y0 - 1.8, min(xx + w, G_X1), G_Y0 + 0.8, ("f_bg", "f_fg", "f_bg", "f_surface_3")[k % 4]))
    xx += w + 0.8; k += 1
garage += [rect(G_X0, G_Y0, G_X0 + 1.2, GROUND, "f_light"), rect(G_X1 - 1.2, G_Y0, G_X1, GROUND, "f_light")]
for k in range(5):   # wall studs: small circles on the gold posts
    yy = G_Y0 + 5 + k * 7
    garage += [dot(G_X0 + 0.6, yy, 4, "bg"), dot(G_X1 - 0.6, yy, 4, "bg")]
WB = (70.5, 69.0, 3.4, 11.0)
garage.append(box(WB[0], WB[1], WB[2] + 0.8, WB[3] + 1.2, view_cls("f_", "light", 0)))
garage.append(box(WB[0], WB[1] - 2.0, 1.4, 2.4, view_cls("f_", "bg", 0)))
garage.append(dot(WB[0], WB[1] + 2.6, 6, "ok", view=0))

CAR_X0, CAR_X1, CAR_Y1 = 75.5, 91.0, 89.3
def car_pts():
    pts = [(0, 88), (0, 62), (6, 52), (22, 46), (32, 18), (40, 8), (64, 8), (76, 20), (84, 44),
           (97, 54), (100, 66), (100, 88)]
    out = []
    for px, py in pts:
        out.append((CAR_X0 + (CAR_X1 - CAR_X0) * px / 100, 72.0 + (CAR_Y1 - 72.0) * py / 100))
    return out
car = [poly(car_pts(), view_cls("p_", "light", 0))]
# windows
car.append(poly([(CAR_X0 + 6.0, 77.0), (CAR_X0 + 7.0, 74.0), (CAR_X0 + 9.4, 74.0), (CAR_X0 + 9.4, 77.0)], "p_bg"))
car.append(poly([(CAR_X0 + 10.3, 77.0), (CAR_X0 + 10.3, 74.0), (CAR_X0 + 11.7, 74.0), (CAR_X0 + 13.0, 77.0)], "p_bg"))
# robe ornament on the car body: rectangles and spiral eyes
for k, (ox, oy) in enumerate(((2.2, 82.0), (5.2, 83.5), (10.2, 83.5), (13.4, 82.0))):
    car += [dot(CAR_X0 + ox, oy, 7, ("bg", "danger", "cool", "bg")[k], hidden={"$": "view", "ne": 0}),
            dot(CAR_X0 + ox, oy, 3, "warn", hidden={"$": "view", "ne": 0})]
car.append(rect(CAR_X0 + 7.2, 80.0, CAR_X0 + 8.2, 86.0, "f_bg", hidden={"$": "view", "ne": 0}))
car.append(rect(CAR_X0 + 8.5, 80.0, CAR_X0 + 9.0, 86.0, "f_fg", hidden={"$": "view", "ne": 0}))
for wx in (CAR_X0 + 3.6, CAR_X1 - 3.6):   # wheels: concentric circles
    car += [dot(wx, CAR_Y1, 17, "bg"), dot(wx, CAR_Y1, 11, "warn", view=0), dot(wx, CAR_Y1, 5, "bg")]
car_groups = shapes_groups("car", car, hidden={"$": "ev_present", "eq": 0})
cable = shapes_groups("cable", [
    line([(WB[0] + 1.7, WB[1] + 1.5), (73.5, WB[1] + 1.5), (73.5, 80.5), (CAR_X0 + 0.2, 80.5)], view_cls("l_", "fg", 0), 2)],
    hidden={"expr": "ev_present * ev_plugged < 1"})
bay = [{"type": "box", "id": "bay", "class": "bay", "at": P((CAR_X0 + CAR_X1) / 2, 81.5),
        "width": f"{round(CAR_X1 - CAR_X0)}%", "height": "16%", "hidden": {"$": "ev_present", "eq": 1}}]

# pylon: a column of mosaic squares with a crossarm, the grid connection
pylon = []
pylon.append(poly([(PY_X - 1.2, 22), (PY_X + 1.2, 22), (PY_X + 2.6, GROUND), (PY_X - 2.6, GROUND)], view_cls("p_", "light", 0)))
for k in range(9):
    yy = 27.5 + k * 7.2
    pylon.append(sq(PY_X, yy, 6, "bg"))
    pylon.append(sq(PY_X, yy, 2, "warn", hidden={"$": "view", "ne": 0}))
pylon.append(rect(PY_X - 4.0, 44.6, PY_X + 3.2, 46.6, view_cls("f_", "light", 0)))
pylon.append(dot(PY_X - 3.2, 43.4, 6, "warn", view=0))
pylon.append(dot(PY_X - 3.2, 43.4, 2, "bg"))
pylon.append(dot(PY_X, 21.5, 8, "warn", view=0))

# ---------------------------------------------------------------- flows
cls("bead_a", **{"background-color": "fg"}, **{"border-radius": 40})
def head(tip, frm, c, L=13, W=7.5, hidden=None):
    """Arrowhead with its tip at `tip`, pointing away from `frm` (both percent)."""
    dx, dy = (tip[0] - frm[0]) * PXX, (tip[1] - frm[1]) * PXY
    d = math.hypot(dx, dy); ux, uy = dx / d, dy / d
    bxp, byp = tip[0] * PXX - ux * L, tip[1] * PXY - uy * L
    pts = [(tip[0], tip[1]), ((bxp - uy * W) / PXX, (byp + ux * W) / PXY), ((bxp + uy * W) / PXX, (byp - ux * W) / PXY)]
    return poly(pts, c, hidden)

def along(path, step):
    out, carry = [], step * 0.6
    for (x0, y0), (x1, y1) in zip(path, path[1:]):
        dx, dy = (x1 - x0) * PXX, (y1 - y0) * PXY
        seg = math.hypot(dx, dy)
        t = carry
        while t < seg - 3:
            out.append((x0 + (x1 - x0) * t / seg, y0 + (y1 - y0) * t / seg))
            t += step
        carry = t - seg
    return out

WEIGHTS = ((3, "{k} >= 2"), (5, "({k} < 2) + ({k} >= 6)"), (8, "{k} < 6"))
def flow(fid, path, key, heads, colour, beads, gate, step=24, trim_end=0, trim_start=0):
    """A gold flow: dark casing, line in three weights (<2, 2-6, >=6 kW), jewel beads, arrowheads."""
    ch = []
    for w, hid in WEIGHTS:
        ch.append(line(path, "l_bg", w + 3, {"expr": hid.format(k=key)}))
    for w, hid in WEIGHTS:
        ch.append(line(path, "l_" + class_word(colour), w, {"expr": hid.format(k=key)}))
    bp = along(path, step)
    if trim_end: bp = bp[:-trim_end]
    if trim_start: bp = bp[trim_start:]
    for i, (x, y) in enumerate(bp):
        ch.append(dot(x, y, 5, beads[i % len(beads)]))
    ch += heads
    groups = shapes_groups(fid, ch)
    return {"type": "box", "id": fid, "width": "100%", "height": "100%", "at": [50, 50],
            "hidden": {"expr": gate}, "children": groups}

E_BEADS = ("fg", "danger", "cool")
H_BEADS = ("warn", "fg", "warn", "bg")

# PV: roof panels -> inverter top
pv_path = [(PV_RIGHT + 0.6, PV_ROW_Y), (ix - 3.0, PV_ROW_Y), (ix - 3.0, iy - ih / 2 - 1.6)]
f_pv = flow("f_pv", pv_path, "pv_kw", [head((ix - 3.0, iy - ih / 2 - 0.9), (ix - 3.0, PV_ROW_Y), "p_warn")],
            "warn", E_BEADS, "pv_kw < 0.05", trim_end=1)
# inverter -> home (upper-floor cartouche)
home_tip = (UP[0] + CART_W / 2 + 0.3, UP[1])
inv_path = [(ix - iw / 2 - 0.6, UP[1]), (home_tip[0] + 2.0, UP[1])]
f_inv = flow("f_inv", inv_path, "inv_kw", [head(home_tip, (ix - iw / 2, UP[1]), "p_warn")], "warn", E_BEADS,
             "inv_kw < 0.05", trim_end=1)
# battery <-> inverter, at the left of the column
BL = H_X1 + 1.25
bat_path = [(ix - iw / 2 + 2.2, iy + ih / 2 + 0.9), (ix - iw / 2 + 2.2, by - bh / 2 - 1.0)]
f_bat = flow("f_bat", bat_path, "bat_kw",
             [head((ix - iw / 2 + 2.2, by - bh / 2 - 0.9), (ix - iw / 2 + 2.2, iy), "p_warn", hidden={"$": "bat_dir", "ne": 1}),
              head((ix - iw / 2 + 2.2, iy + ih / 2 + 0.9), (ix - iw / 2 + 2.2, by), "p_warn", hidden={"$": "bat_dir", "eq": 1})],
             "warn", E_BEADS, "bat_kw < 0.05", step=20, trim_end=1, trim_start=1)
# grid <-> inverter: the overhead wire to the pylon's crossarm
GW_Y = 45.6
grid_path = [(PY_X - 4.2, GW_Y), (ix + iw / 2 + 1.0, GW_Y)]
f_grid = flow("f_grid", grid_path, "grid_kw",
              [head((ix + iw / 2 + 0.9, GW_Y), (PY_X, GW_Y), "p_warn", hidden={"$": "grid_dir", "ne": 1}),
               head((PY_X - 4.3, GW_Y), (ix, GW_Y), "p_warn", hidden={"$": "grid_dir", "eq": 1})],
              "warn", E_BEADS, "grid_kw < 0.05", trim_end=1, trim_start=1)
# home -> car: from under the house, along the meadow, up into the wallbox
ev_path = [(H_MID + 6, GROUND + 0.6), (H_MID + 6, 96.6), (WB[0], 96.6), (WB[0], WB[1] + WB[3] / 2 + 1.6)]
f_ev = flow("f_ev", ev_path, "ev_kw", [head((WB[0], WB[1] + WB[3] / 2 + 0.7), (WB[0], 96), "p_warn")],
            "warn", E_BEADS, "ev_present * ev_plugged * (ev_kw >= 0.05) < 1", step=26, trim_end=1)

# heat: heat pump -> zone 1 (ground), zone 2 (upper), hot-water tank
z1_tip = (GR[0] - CART_W / 2 - 0.3, GR[1])
f_z1 = flow("f_z1", [(hx + hw_ / 2 + 0.6, GR[1]), (z1_tip[0] - 2.0, GR[1])], "hp_kw",
            [head(z1_tip, (hx, GR[1]), "p_heat")], "heat", H_BEADS, "hp_on * z1_on < 1", trim_end=1)
z2_tip = (UP[0] - CART_W / 2 - 0.3, UP[1])
ZX = H_X0 - 1.6
f_z2 = flow("f_z2", [(hx + hw_ / 2 + 0.6, hy - hh / 2 + 3.0), (ZX, hy - hh / 2 + 3.0), (ZX, UP[1]), (z2_tip[0] - 2.0, UP[1])],
            "hp_kw", [head(z2_tip, (ZX, UP[1]), "p_heat")], "heat", H_BEADS, "hp_on * z2_on < 1", trim_end=1)
DX = tx_ + 2.6
f_dhw = flow("f_dhw", [(DX, hy - hh / 2 - 1.0), (DX, ty_ + th_ / 2 + 2.2)], "hp_kw",
             [head((DX, ty_ + th_ / 2 + 1.0), (DX, hy), "p_heat")], "heat", H_BEADS, "hp_on * dhw_on < 1",
             step=30, trim_end=1)

# ---------------------------------------------------------------- readings
CHG = "ev_present * ev_plugged * (ev_kw >= 0.05) < 1"
energy_labels = [
    plate("pv_r", (57.0, 27.0), [vrow("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar", "cap")]),
    plate("inv_r", (ix, iy), [vrow("inv", num("inv_kw", 0, 99.9), "kW"), lab("Inverter", "cap")]),
    plate("bat_r", (bx + 2.6, 63.2), [
        vrow("batp", num("bat_pct", 0, 100, 1), "%"), vrow("batk", num("bat_kw", 0, 99.9), "kW"),
        lab("Battery", "cap", "bat_st")]),
    plate("home_r", UP, [vrow("home", num("home_kw", 0, 99.9), "kW"), lab("Home", "cap")]),
    plate("grid_r", (PY_X - 6.0, 38.6), [lab("Grid", "cap")]),
    plate("ev_r", (83.0, 65.5), [
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%"),
        vrow("evkw", num("ev_kw", 0, 22), "kW", hidden={"expr": CHG}),
        lab("Charging", "cap", "ev_chg", hidden={"expr": CHG}),
        lab({"$": "ev_plugged", "eq": 1, "then": "Plugged in", "else": "Not plugged"}, "cap", "ev_st",
            hidden={"expr": f"({CHG}) < 1"})], hidden={"$": "ev_present", "eq": 0}),
    lab("No car", "nocar", "nocar", hidden={"$": "ev_present", "eq": 1}, at=((CAR_X0 + CAR_X1) / 2, 81.5)),
]

def zone_plate(pid, at, n, sp, on):
    return plate(pid, at, [
        vrow(pid + "sp", num(sp, 5, 35), "°C set"),
        lab({"$": on, "eq": 1, "then": f"Zone {n} heating", "else": f"Zone {n} idle"}, "cap", pid + "st")])

heat_labels = [
    plate("dhw_r", (tx_, 26.4), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water", "cap")]),
    plate("hp_r", (hx, hy + 4.2), [vrow("hp", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump", "cap")]),
    zone_plate("z2", UP, 2, "z2_sp", "z2_on"),
    zone_plate("z1", GR, 1, "z1_sp", "z1_on"),
]

# ---------------------------------------------------------------- header
band = []
xx, k = 0.0, 0
while xx < 100:
    w = (3.2, 1.6, 2.4, 1.6, 4.0, 1.6)[k % 6]
    band.append(rect(xx, HDR - 0.9, min(xx + w, 100), HDR + 0.6,
                     ("f_light", "f_bg", "f_warn", "f_fg", "f_light", "f_danger")[k % 6]))
    xx += w; k += 1

def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": P((x0 + x1) / 2, 8.7), "width": f"{x1 - x0}%", "height": "7.5mm",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, {"$": "view", "eq": v, "then": "tabt_on", "else": "tabt"}, at=(50, 50))]}

IMP = {"$": "grid_dir", "eq": 1}
def gsel(a, b): return {"$": "grid_dir", "eq": 1, "then": b, "else": a}
hero_e = {"type": "box", "id": "hero_e", "class": "hero", "at": P(67.0, 8.7), "width": "65%", "height": "17%",
          "hidden": {"$": "view", "ne": 0}, "children": [
              {"type": "row", "at": P(50, 50), "gap": "3mm", "align": "center", "padding": 0, "children": [
                  {"type": "col", "gap": 0, "padding": 0, "children": [
                      lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, gsel("htit_ok", "htit_bad"), "hero_w"),
                      lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hcap", "hero_s")]},
                  {"type": "row", "gap": "1mm", "align": "end", "padding": 0, "children": [
                      lab(num("grid_kw", 0, 99.9), gsel("hnum_e_ok", "hnum_e_bad"), "grid"),
                      lab("kW", gsel("hunit_ok", "hunit_bad"))]}]}]}

def zone_hero(zid, key, n):
    return {"type": "row", "gap": "0.6mm", "align": "center", "padding": 0, "children": [
        lab(num(key, 0, 99.9), "hnum_h", zid),
        {"type": "col", "gap": 0, "padding": 0, "align": "start", "children": [
            lab("°C", "hunit_h"), lab("Zone " + n, "hcap")]}]}
hero_h = {"type": "box", "id": "hero_h", "class": "hero", "at": P(67.0, 8.7), "width": "65%", "height": "17%",
          "hidden": {"$": "view", "ne": 1}, "children": [
              {"type": "row", "at": P(50, 50), "gap": "2.5mm", "align": "center", "padding": 0, "children": [
                  zone_hero("z1t", "z1_t", "1"), zone_hero("z2t", "z2_t", "2")]}]}

# ---------------------------------------------------------------- assemble
def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%",
            "hidden": hidden, "children": children}

root_children = (
    shapes_groups("sky", sky) + shapes_groups("tree", tree) + shapes_groups("meadow", meadow)
    + shapes_groups("pylon", pylon) + shapes_groups("garage", garage) + bay + car_groups + cable
    + shapes_groups("house", house) + shapes_groups("mosaic", mosaic) + shapes_groups("pv", pv)
    + shapes_groups("util", util) + shapes_groups("battiles", BAT_TILES) + shapes_groups("heatdev", heatdev)
    + shapes_groups("band", band)
    + [tab("tab_e", 1, 14, "Energy", 0), tab("tab_h", 15, 34, "Heat pump", 1), hero_e, hero_h,
       group("energy", [f_pv, f_inv, f_bat, f_grid, f_ev] + energy_labels, {"$": "view", "ne": 0}),
       group("heat", [f_z1, f_z2, f_dhw] + heat_labels, {"$": "view", "ne": 1})]
)

doc = {"lumilang": 1, "id": "klimt_house", "classes": CLASSES,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": "bg"}, "children": root_children}}

# drop helper classes nobody uses
used = set()
def walk(o):
    if isinstance(o, dict):
        c = o.get("class")
        if c is not None:
            for x in (c if isinstance(c, list) else [c]):
                if isinstance(x, str): used.add(x)
                elif isinstance(x, dict):
                    for k in ("then", "else"):
                        if x.get(k): used.add(x[k])
        for v in o.values(): walk(v)
    elif isinstance(o, list):
        for v in o: walk(v)
walk(doc["root"])
doc["classes"] = {k: v for k, v in CLASSES.items() if k in used}

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
