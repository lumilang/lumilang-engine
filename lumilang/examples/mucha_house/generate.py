#!/usr/bin/env python3
"""Generate mucha_house.lumi.json - Mucha: Art Nouveau halo, tendrils and mosaic border."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


W, H = 480.0, 320.0
def r2(v): return round(v, 2)
def X(px): return r2(max(0, min(100, px * 100 / W)))
def Y(py): return r2(max(0, min(100, py * 100 / H)))
def P(x, y): return [X(x), Y(y)]
def pts(seq): return [P(x, y) for x, y in seq]

# ------------------------------------------------------------------ palette
C = dict(
    parch="#efdfbb", cream="#f8eed6", parch2="#e3cd9f",
    gold="#c79a3e", gold_l="#e7c878", gold_d="#956c25",
    brown="#4a2c1a", ink="#3a2312", ink2="#6b4930", auburn="#8c4a2b",
    rose="#d89a8c", rose_l="#efc9bb", rose_d="#a95d52",
    sage="#9cae80", sage_l="#cdd6b0", sage_d="#5c774a",
    lav="#b5a2c6", lav_l="#ddd0e3", sky="#c5d7cf",
    coral="#c4552f", coral_d="#7e2f17",
    quiet="#ddcca7", quiet_d="#c9b58c",
    exp="#4c7a3b", imp="#a5372a",
)
CL = {}
def fill(name, col, **kw):
    CL[name] = {"fill-color": col, **kw}; return name
def bgc(name, col, **kw):
    CL[name] = {"background-color": col, **kw}; return name
def stroke(name, col, **kw):
    CL[name] = {"stroke-color": col, **kw}; return name

# polygon fills
for k in ["parch", "cream", "parch2", "gold", "gold_l", "gold_d", "brown", "auburn", "rose", "rose_l",
          "rose_d", "sage", "sage_l", "sage_d", "lav", "lav_l", "sky", "coral", "quiet", "quiet_d", "ink2"]:
    fill("f_" + k, C[k])
CL["f_roof"] = {"fill-color": C["rose_d"], "stroke-color": C["brown"], "stroke-width": 2}
CL["f_wall"] = {"fill-color": C["cream"], "stroke-color": C["brown"], "stroke-width": 2}
CL["f_garage"] = {"fill-color": C["parch2"], "stroke-color": C["brown"], "stroke-width": 2}
CL["f_leaf"] = {"fill-color": C["sage"], "stroke-color": C["sage_d"], "stroke-width": 1}
CL["f_petal_r"] = {"fill-color": C["rose_l"], "stroke-color": C["rose_d"], "stroke-width": 1}
CL["f_petal_l"] = {"fill-color": C["lav_l"], "stroke-color": C["lav"], "stroke-width": 1}
CL["f_petal_g"] = {"fill-color": C["gold_l"], "stroke-color": C["gold_d"], "stroke-width": 1}
CL["f_pv"] = {"fill-color": "#5d6f86", "stroke-color": C["gold"], "stroke-width": 1}
CL["f_pvq"] = {"fill-color": C["quiet_d"], "stroke-color": C["quiet_d"], "stroke-width": 1}
CL["f_car"] = {"fill-color": C["lav"], "stroke-color": C["brown"], "stroke-width": 2}
CL["f_carq"] = {"fill-color": C["quiet"], "stroke-color": C["quiet_d"], "stroke-width": 2}
CL["f_hp"] = {"fill-color": C["sage_l"], "stroke-color": C["brown"], "stroke-width": 2}
CL["f_hpq"] = {"fill-color": C["quiet"], "stroke-color": C["quiet_d"], "stroke-width": 2}
CL["f_inv"] = {"fill-color": C["sage_l"], "stroke-color": C["brown"], "stroke-width": 2}
CL["f_invq"] = {"fill-color": C["quiet"], "stroke-color": C["quiet_d"], "stroke-width": 2}
CL["f_win"] = {"fill-color": C["sky"], "stroke-color": C["gold_d"], "stroke-width": 1}
CL["f_win_warm"] = {"fill-color": C["gold_l"], "stroke-color": C["gold_d"], "stroke-width": 1}
# box fills
for k in ["parch", "cream", "gold", "gold_l", "gold_d", "brown", "rose", "rose_l", "rose_d", "sage",
          "sage_l", "sage_d", "lav", "lav_l", "sky", "quiet", "quiet_d", "auburn", "coral", "ink2"]:
    bgc("b_" + k, C[k])
CL["round"] = {"border-radius": 512}
CL["ring_gold"] = {"background-color": C["gold_l"], "border-color": C["brown"], "border-width": 2, "border-radius": 512}
CL["ring_cream"] = {"background-color": C["cream"], "border-color": C["gold_d"], "border-width": 1, "border-radius": 512}
CL["ring_in"] = {"background-color": C["sky"], "border-color": C["gold"], "border-width": 2, "border-radius": 512}
CL["dot_g"] = {"background-color": C["gold_d"], "border-radius": 512}
CL["dot_r"] = {"background-color": C["rose_d"], "border-radius": 512}
CL["dot_s"] = {"background-color": C["sage_d"], "border-radius": 512}
CL["dot_c"] = {"background-color": C["cream"], "border-color": C["gold_d"], "border-width": 1, "border-radius": 512}
# lines
stroke("l_brown", C["brown"]); stroke("l_gold", C["gold"]); stroke("l_gold_d", C["gold_d"])
stroke("l_auburn", C["auburn"]); stroke("l_sage", C["sage_d"]); stroke("l_rose", C["rose_d"])
stroke("l_quiet", C["quiet_d"]); stroke("l_coral", C["coral"]); stroke("l_coral_d", C["coral_d"])
stroke("l_ink", C["ink"])
# text
CL["t_val"] = {"font": "label", "color": C["ink"]}
CL["t_cap"] = {"font": "caption", "color": C["ink2"]}
CL["t_tab"] = {"font": "body", "color": C["ink"]}
CL["t_hnum"] = {"font": "numeral", "color": C["cream"]}
CL["t_htit"] = {"font": "title", "color": C["cream"]}
CL["t_hcap"] = {"font": "caption", "color": C["cream"]}
CL["t_znum"] = {"font": "numeral", "color": C["ink"]}
CL["t_zcap"] = {"font": "caption", "color": C["ink2"]}
CL["t_zun"] = {"font": "title", "color": C["ink"]}
# cartouches (reading plates) and header pieces
CL["plate"] = {"background-color": C["cream"], "border-color": C["gold"], "border-width": 1,
               "border-radius": 6, "padding": "0.6mm"}
CL["tab"] = {"background-color": C["cream"], "border-color": C["gold"], "border-width": 2, "border-radius": 22,
             "while": [{"state": "pressed", "background-color": C["rose_l"]}]}
CL["tab_on"] = {"background-color": C["gold_l"], "border-color": C["brown"]}
CL["hero_ok"] = {"background-color": C["exp"], "border-color": C["gold_l"], "border-width": 2, "border-radius": 22}
CL["hero_bad"] = {"background-color": C["imp"], "border-color": C["gold_l"], "border-width": 2, "border-radius": 22}
CL["medal"] = {"background-color": C["cream"], "border-color": C["gold"], "border-width": 2, "border-radius": 22}
CL["bay"] = {"border-color": C["ink2"], "border-width": 1, "border-radius": 4}


def view_cls(v, on, off):
    """A device's own look in its view, a quiet silhouette in the other."""
    return [{"$": "view", "eq": v, "then": on, "else": off}]

def poly(p, cls, hidden=None):
    n = {"type": "polygon", "points": pts(p), "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def line(p, cls, w, hidden=None):
    line_node = {"type": "line", "points": pts(p), "class": cls, "style": {"stroke-width": w}}
    if hidden is not None: line_node["hidden"] = hidden
    return line_node

def rbox(x0, y0, x1, y1, cls, hidden=None):
    """Axis box in px on the base board, sized in whole percent (scales with the board)."""
    n = {"type": "box", "at": P((x0 + x1) / 2, (y0 + y1) / 2),
         "width": f"{max(1, round((x1 - x0) * 100 / W))}%", "height": f"{max(1, round((y1 - y0) * 100 / H))}%",
         "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def dot(x, y, size, cls, hidden=None):
    n = {"type": "box", "at": P(x, y), "width": size, "height": size, "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

_gid = [0]
def groups(prefix, children, hidden=None, wide=None):
    """Full-panel shapes groups of at most SHAPES_MAX children."""
    out = []
    for i in range(0, len(children), _art.SHAPES_MAX):
        _gid[0] += 1
        g = {"type": "shapes", "id": f"{prefix}{i // _art.SHAPES_MAX}", "width": "100%", "height": "100%",
             "at": [50, 50], "children": children[i:i + _art.SHAPES_MAX]}
        if hidden is not None: g["hidden"] = hidden
        out.append(g)
    return out

def sq_group(gid, cx, cy, size, children, hidden=None):
    """A square shapes group, size px on the base board, x1.5 on the wide board: round stays round.
    Children use percent of this square."""
    g = {"type": "shapes", "id": gid, "width": size, "height": size, "at": P(cx, cy),
         "when": {"wide": {"width": round(size * 1.5), "height": round(size * 1.5)}}, "children": children}
    if hidden is not None: g["hidden"] = hidden
    return g

def lp(x, y): return [r2(x), r2(y)]
def circ(cx, cy, d, cls, hidden=None):
    """Circle inside a square group: centre and diameter in percent of the group."""
    n = {"type": "box", "at": lp(cx, cy), "width": f"{max(1, round(d))}%", "height": f"{max(1, round(d))}%", "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def curve(p0, c1, c2, p1, n=10):
    """Cubic Bezier sampled to n+1 points (px)."""
    out = []
    for i in range(n + 1):
        t = i / n; u = 1 - t
        out.append((u**3 * p0[0] + 3 * u * u * t * c1[0] + 3 * u * t * t * c2[0] + t**3 * p1[0],
                    u**3 * p0[1] + 3 * u * u * t * c1[1] + 3 * u * t * t * c2[1] + t**3 * p1[1]))
    return out

# ------------------------------------------------------------------ text helpers
def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}
def lab(text, cls, lid=None, hidden=None, **kw):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    n.update(kw); return n
def vrow(lid, value, unit, hidden=None):
    n = {"type": "row", "gap": "0.5mm", "align": "end", "children": [
        lab(value, "t_val", lid), lab(unit, "t_cap")]}
    if hidden is not None: n["hidden"] = hidden
    return n
def plate(pid, at, rows, hidden=None):
    n = {"type": "col", "id": pid, "class": "plate", "at": P(*at), "align": "center", "gap": 0, "children": rows}
    if hidden is not None: n["hidden"] = hidden
    return n

# ================================================================== scenery
FRAME = []
# panel ground: parchment, soil strip and mosaic band at the foot
FRAME += [rbox(0, 0, 480, 320, "b_parch")]
SOIL_Y0, SOIL_Y1 = 292, 301
band = [poly([(0, SOIL_Y0), (480, SOIL_Y0), (480, SOIL_Y1), (0, SOIL_Y1)], "f_parch2"),
        line([(0, SOIL_Y0), (480, SOIL_Y0)], "l_brown", 2),
        poly([(0, 302), (480, 302), (480, 320), (0, 320)], "f_sage_d"),
        line([(0, 302), (480, 302)], "l_gold", 2),
        # poster frame: brown rule with a gold inner line down both sides
        line([(1, 57), (1, 302)], "l_brown", 2), line([(4, 57), (4, 292)], "l_gold", 1),
        line([(479, 57), (479, 302)], "l_brown", 2), line([(476, 57), (476, 226)], "l_gold", 1)]
# mosaic: alternating rosettes and gold lozenges on the sage band
for i in range(15):
    x = 16 + i * 32
    band.append(poly([(x - 7, 311), (x, 305), (x + 7, 311), (x, 317)], "f_gold_l"))
ros = []
for i in range(15):
    x = 32 + i * 32
    ros.append(dot(x, 311, "2.2mm", ["dot_c"]))
    ros.append(dot(x, 311, "0.9mm", ["dot_r", "dot_s", "dot_g"][i % 3]))
FRAME_GROUPS = groups("band", band) + groups("ros", ros)

# header banner: a cream strip with a gold and brown rule underneath
head = [poly([(0, 0), (480, 0), (480, 52), (0, 52)], "f_parch2"),
        line([(0, 53), (480, 53)], "l_brown", 2), line([(0, 56), (480, 56)], "l_gold", 1)]
HEAD_GROUPS = groups("hdr", head)

# ------------------------------------------------------------------ halo behind the house
HALO_C, HALO_D = (216, 150), 192
halo = [circ(50, 50, 100, "ring_gold"), circ(50, 50, 88, "ring_cream"), circ(50, 50, 66, "ring_in")]
for i in range(20):        # gold beads in the outer band
    a = math.radians(i * 18 - 90)
    halo.append(circ(50 + 47 * math.cos(a), 50 + 47 * math.sin(a), 3.2, "dot_g"))
halo2 = []
for i in range(24):        # spokes in the cream band, Mucha's segmented nimbus
    a = math.radians(i * 15)
    halo2.append({"type": "line", "class": "l_gold", "style": {"stroke-width": 1},
                  "points": [lp(50 + 34 * math.cos(a), 50 + 34 * math.sin(a)),
                             lp(50 + 43 * math.cos(a), 50 + 43 * math.sin(a))]})
halo3 = [circ(50, 50, 52, "ring_cream"), circ(50, 50, 40, "ring_in")]
for i in range(12):
    a = math.radians(i * 30 + 15)
    halo3.append(circ(50 + 23 * math.cos(a), 50 + 23 * math.sin(a), 2.4, "dot_r"))
HALO = [sq_group("halo_a", *HALO_C, HALO_D, halo), sq_group("halo_b", *HALO_C, HALO_D, halo2),
        sq_group("halo_c", *HALO_C, HALO_D, halo3)]

# ------------------------------------------------------------------ flowing hair: whiplash strands around the nimbus
HAIR_S = 280            # square group around the nimbus centre, px on the base board
CL["f_hair_a"] = {"fill-color": "#a3593a"}
CL["f_hair_b"] = {"fill-color": "#c4844c"}
CL["f_hair_c"] = {"fill-color": "#8a4630"}
def strand(a0, a1, r0, r1, waves, cls, w, curl=8, amp=5, n=8):
    """A strand of hair around the nimbus, a0 -> a1 degrees, radius r0 -> r1 with a whiplash wave,
    ending in a spiral curl of radius `curl` that turns outward."""
    p = []
    for i in range(n + 1):
        t = i / n
        p.append((r0 + (r1 - r0) * t + amp * math.sin(t * waves * math.pi) * (0.3 + 0.7 * t), a0 + (a1 - a0) * t))
    xy = [(r * math.cos(math.radians(a)), r * math.sin(math.radians(a))) for r, a in p]
    if curl:
        ex, ey = xy[-1]
        (px, py) = xy[-2]
        dx, dy = ex - px, ey - py; L = math.hypot(dx, dy); dx, dy = dx / L, dy / L
        sgn = 1 if a1 > a0 else -1              # curl away from the nimbus
        nx, ny = -dy * sgn, dx * sgn
        nx, ny = (nx, ny) if (nx * ex + ny * ey) > 0 else (-nx, -ny)
        cx_, cy_ = ex + nx * curl, ey + ny * curl
        start = math.atan2(ey - cy_, ex - cx_)
        turn = 1 if (dx * (-(ey - cy_)) + dy * (ex - cx_)) > 0 else -1
        for k in range(1, 8):
            ang = start + turn * k * math.pi / 3.8
            rr = curl * (1 - k / 10)
            xy.append((cx_ + rr * math.cos(ang), cy_ + rr * math.sin(ang)))
    pts_ = [lp(50 + x * 100 / HAIR_S, 50 + y * 100 / HAIR_S) for x, y in xy]
    return {"type": "line", "class": cls, "style": {"stroke-width": w}, "points": pts_}

# left: a long fall of hair from the crown down the left of the nimbus, strands of
# auburn, honey and brown flowing together and flicking out into curls at different heights
CL["l_hair_a"] = {"stroke-color": "#9a5235"}
CL["l_hair_b"] = {"stroke-color": "#c98d4f"}
hair = [
    strand(-80, -150, 99, 106, 3, "l_hair_a", 4, 7),
    strand(-82, -164, 103, 112, 3, "l_hair_b", 3, 7),
    strand(-86, -172, 107, 116, 3, "l_hair_a", 4, 8),
    strand(-88, -156, 112, 122, 3, "l_brown", 2, 6),
    strand(-92, -140, 116, 126, 2.5, "l_hair_b", 3, 6),
    strand(-96, -126, 120, 128, 2, "l_hair_a", 2, 5),
]
# right: a shorter fall
hair_r = [
    strand(-100, -40, 99, 108, 3, "l_hair_a", 4, 7),
    strand(-98, -30, 103, 112, 3, "l_hair_b", 3, 8),
    strand(-94, -52, 108, 120, 2.5, "l_brown", 2, 6),
    strand(-90, -60, 113, 124, 2, "l_hair_a", 3, 5),
]
hair_l = []
HAIR = [sq_group("hair", *HALO_C, HAIR_S, hair), sq_group("hair_r", *HALO_C, HAIR_S, hair_r + hair_l)]

# ------------------------------------------------------------------ flowers (top-left corner)
def flower(gid, cx, cy, size, petal_cls, n=8, centre="dot_g"):
    ch = []
    for i in range(n):
        a = 2 * math.pi * i / n
        tip = (50 + 48 * math.cos(a), 50 + 48 * math.sin(a))
        s1 = (50 + 24 * math.cos(a + 0.42), 50 + 24 * math.sin(a + 0.42))
        s2 = (50 + 24 * math.cos(a - 0.42), 50 + 24 * math.sin(a - 0.42))
        base = (50 + 8 * math.cos(a), 50 + 8 * math.sin(a))
        ch.append({"type": "polygon", "class": petal_cls,
                   "points": [lp(*base), lp(*s1), lp(*tip), lp(*s2)]})
    ch.append(circ(50, 50, 30, centre))
    ch.append(circ(50, 50, 14, "dot_c"))
    return sq_group(gid, cx, cy, size, ch)

stems = [line(curve((4, 62), (20, 70), (28, 84), (34, 96), 10), "l_sage", 2),
         line(curve((4, 62), (40, 62), (70, 62), (100, 66), 12), "l_sage", 2),
         poly([(28, 66), (18, 76), (26, 82), (36, 72)], "f_leaf"),
         poly([(88, 66), (100, 62), (104, 70), (92, 72)], "f_leaf")]
# right corner garland: a vine curling over the garage
stems += [line(curve((476, 64), (440, 66), (420, 92), (448, 104), 12), "l_sage", 2),
          poly([(440, 74), (428, 66), (420, 74), (432, 80)], "f_leaf"),
          poly([(458, 92), (470, 98), (474, 90), (462, 86)], "f_leaf")]
FLOWERS = groups("stem", stems) + [
    flower("fl_a", 70, 72, 34, "f_petal_r"),
    flower("fl_b", 34, 96, 20, "f_petal_l", 6, "dot_r"),
    flower("fl_c", 448, 104, 24, "f_petal_g", 8, "dot_r"),
]

# ------------------------------------------------------------------ the house
HX0, HX1, HCX = 132, 300, 216
EAVE, FLOOR, GROUND = 156, 224, SOIL_Y0
roof = [(120, 158), (138, 152), (156, 142), (172, 128), (186, 112), (198, 97), (208, 87), (216, 81),
        (224, 87), (234, 97), (246, 112), (260, 128), (276, 142), (294, 152), (312, 158)]
house = [
    poly([(HX0, EAVE), (HX1, EAVE), (HX1, GROUND), (HX0, GROUND)], "f_wall"),
    poly(roof, "f_roof"),
    line([(122, 158), (310, 158)], "l_gold", 2),
    poly([(HX0, FLOOR - 2), (HX1, FLOOR - 2), (HX1, FLOOR + 2), (HX0, FLOOR + 2)], "f_gold_l"),
    line([(HX0, FLOOR - 2), (HX1, FLOOR - 2)], "l_brown", 1), line([(HX0, FLOOR + 2), (HX1, FLOOR + 2)], "l_brown", 1),
    line([(250, EAVE + 2), (250, GROUND)], "l_brown", 1),            # utility bay wall
    # roof ornament: a gold whiplash finial and a round attic window
    line(curve((216, 81), (210, 70), (224, 66), (220, 60), 6), "l_gold_d", 2),
]
# solar: stained-glass panes on both slopes (energy device)
pv_cls = view_cls(0, "f_pv", "f_pvq")
def slope_panel(x0, x1, side):
    def ry(x):  # roof line y at x (piecewise linear on the outline), lowered by 6 px
        for (ax, ay), (bx, by) in zip(roof, roof[1:]):
            if ax <= x <= bx: return ay + (by - ay) * (x - ax) / (bx - ax) + 6
        return roof[-1][1] + 6
    t0, t1 = ry(x0), ry(x1)
    return poly([(x0, t0), (x1, t1), (x1, t1 + 13), (x0, t0 + 13)], pv_cls)
for x0 in (228, 248, 268):
    house.append(slope_panel(x0, x0 + 18, 1))
for x0 in (186, 166, 146):
    house.append(slope_panel(x0, x0 + 18, -1))

# windows: arched, they glow gold while their zone heats (heat view)
def arch(x0, x1, y0, y1):
    cx, r = (x0 + x1) / 2, (x1 - x0) / 2
    top = [(cx + r * math.cos(math.radians(a)), y0 + r - r * math.sin(math.radians(a))) for a in range(0, 181, 30)]
    return [(x1, y1)] + top + [(x0, y1)]
def win_cls(zone):
    return [{"$": f"z{zone}_on", "eq": 1, "then": "f_win_warm", "else": "f_win"}]
for x0 in (146, 180, 214):
    house.append(poly(arch(x0, x0 + 22, 162, 184), win_cls(2)))
    house.append(line([(x0 + 11, 166), (x0 + 11, 184)], "l_gold_d", 1))
for x0 in (142, 206):
    house.append(poly(arch(x0, x0 + 22, 230, 250), win_cls(1)))
HOUSE = groups("house", house)

# inverter: a sage medallion box with a sun inside, in the upper utility bay
INV = (256, 172, 294, 214)
inv = [poly([(256, 172), (294, 172), (294, 214), (256, 214)], view_cls(0, "f_inv", "f_invq"))]
INV_SUN = sq_group("inv_sun", 275, 190, 22, [circ(50, 50, 90, ["dot_c"]), circ(50, 50, 50, ["dot_g"])],
                   hidden={"$": "view", "ne": 0})
# battery (energy) and hot-water tank (heat): capsules in the lower utility bay
BAT = (255, 236, 273, 288)
TANK = (277, 236, 295, 288)
def capsule(gid, box, on, off, view):
    x0, y0, x1, y1 = box
    return {"type": "box", "id": gid, "at": P((x0 + x1) / 2, (y0 + y1) / 2),
            "width": f"{round((x1 - x0) * 100 / W)}%", "height": f"{round((y1 - y0) * 100 / H)}%",
            "class": ["cap_base", {"$": "view", "eq": view, "then": on, "else": off}], "padding": 0}
CL["cap_base"] = {"border-radius": 8, "border-width": 2}
CL["bat_on"] = {"background-color": C["cream"], "border-color": C["brown"]}
CL["tank_on"] = {"background-color": C["rose_l"], "border-color": C["brown"]}
CL["dev_off"] = {"background-color": C["quiet"], "border-color": C["quiet_d"]}
bat = capsule("battery", BAT, "bat_on", "dev_off", 0)
bat["children"] = [{"type": "box", "id": "bat_lvl", "class": "bat_fill", "width": "fill",
                    "height": {"expr": "bat_pct * 1%"}, "at": {"x": 50, "y": {"expr": "100 - bat_pct / 2"}},
                    "hidden": {"$": "view", "ne": 0}}]
CL["bat_fill"] = {"background-color": C["sage"], "border-radius": 6}
tank = capsule("tank", TANK, "tank_on", "dev_off", 1)
tank["children"] = [{"type": "box", "id": "tank_band", "class": "b_coral", "width": "fill", "height": "30%",
                     "at": [50, 80], "hidden": {"$": "view", "ne": 1}}]

# ------------------------------------------------------------------ grid pylon (left), an Art Nouveau lamp-post mast
PY = 24
pyl_c = view_cls(0, "l_brown", "l_quiet")
pylon = [line([(PY, GROUND), (PY, 114)], pyl_c, 3),
         line([(PY - 12, 124), (PY + 12, 124)], pyl_c, 2),
         line(curve((PY, 150), (PY - 14, 140), (PY - 16, 126), (PY - 10, 124), 6), pyl_c, 2),
         line(curve((PY, 150), (PY + 14, 140), (PY + 16, 126), (PY + 10, 124), 6), pyl_c, 2),
         line([(PY - 8, GROUND), (PY, 270), (PY + 8, GROUND)], pyl_c, 2)]
PYLON = groups("pylon", pylon)
PYLON_TOP = sq_group("pyl_top", PY, 114, 12, [circ(50, 50, 90, view_cls(0, "dot_g", "b_quiet") + ["round"])])

# ------------------------------------------------------------------ heat pump (left foot): a box with a rosette fan
HP = (34, 246, 104, 290)
hp = [poly([(34, 246), (104, 246), (104, 290), (34, 290)], view_cls(1, "f_hp", "f_hpq")),
      line([(84, 252), (84, 284)], view_cls(1, "l_brown", "l_quiet"), 1),
      line([(88, 256), (100, 256)], view_cls(1, "l_brown", "l_quiet"), 1),
      line([(88, 262), (100, 262)], view_cls(1, "l_brown", "l_quiet"), 1),
      line([(88, 268), (100, 268)], view_cls(1, "l_brown", "l_quiet"), 1)]
HPG = groups("hpbox", hp)
fan = []
for i in range(6):
    a = 2 * math.pi * i / 6
    tip = (50 + 46 * math.cos(a), 50 + 46 * math.sin(a))
    s1 = (50 + 26 * math.cos(a + 0.5), 50 + 26 * math.sin(a + 0.5))
    fan.append({"type": "polygon", "class": view_cls(1, "f_petal_g", "f_hpq"),
                "points": [lp(50, 50), lp(*s1), lp(*tip)]})
fan.append(circ(50, 50, 24, view_cls(1, "dot_r", "b_quiet") + ["round"]))
HPFAN = sq_group("hp_fan", 58, 268, 36, fan)

# ------------------------------------------------------------------ garage (right) with wallbox and car
GX0, GX1 = 382, 476
groof = [(374, 226), (388, 220), (402, 210), (416, 200), (428, 196), (440, 200), (454, 210), (468, 220), (482, 226)]
garage = [poly([(GX0, 224), (GX1, 224), (GX1, GROUND), (GX0, GROUND)], "f_garage"),
          poly(groof, "f_roof"),
          line([(374, 226), (480, 226)], "l_gold", 2),
          poly(arch(396, 472, 234, GROUND), "f_parch"),           # the arched bay
          line(arch(396, 472, 234, GROUND), "l_brown", 1)]
GARAGE = groups("garage", garage)
WB = (370, 240, 380, 266)
wallbox = {"type": "box", "id": "wallbox", "at": P(370, 263), "width": "3%", "height": "18%",
           "class": ["wb_base", {"$": "view", "eq": 0, "then": "wb_on", "else": "dev_off"}]}
CL["wb_base"] = {"border-radius": 7, "border-width": 2, "padding": 0}
wallbox["children"] = [{"type": "box", "id": "wb_face", "class": ["wb_face"], "width": "60%", "height": "16%", "at": [50, 22],
                        "hidden": {"$": "view", "ne": 0}}]
CL["wb_face"] = {"background-color": C["brown"], "border-radius": 2}
CL["wb_on"] = {"background-color": C["gold_l"], "border-color": C["brown"]}

car_on = {"$": "view", "eq": 0, "then": "f_car", "else": "f_carq"}
body = [(400 + (x - 392) * 70 / 74, y) for x, y in [(392, 284), (392, 274), (398, 268), (410, 266), (420, 256), (432, 252), (446, 252), (456, 258),
        (462, 266), (466, 270), (466, 284)]]
car = [poly(body, [car_on]),
       poly([(429, 264), (438, 256), (450, 256), (457, 264)], [{"$": "view", "eq": 0, "then": "f_win", "else": "f_carq"}]),
       line(curve((404, 272), (426, 262), (446, 276), (466, 268), 8), [{"$": "view", "eq": 0, "then": "l_gold_d", "else": "l_quiet"}], 2)]
CARG = groups("car", car, hidden={"$": "ev_present", "eq": 0})
def wheel(gid, x):
    ch = [circ(50, 50, 96, view_cls(0, "dot_c", "b_quiet") + ["round"])]
    for i in range(6):
        a = math.radians(i * 60)
        ch.append({"type": "line", "class": view_cls(0, "l_gold_d", "l_quiet"), "style": {"stroke-width": 1},
                   "points": [lp(50, 50), lp(50 + 40 * math.cos(a), 50 + 40 * math.sin(a))]})
    ch.append(circ(50, 50, 30, view_cls(0, "dot_r", "b_quiet") + ["round"]))
    return sq_group(gid, x, 284, 14, ch, hidden={"$": "ev_present", "eq": 0})
WHEELS = [wheel("wheel_a", 414), wheel("wheel_b", 456)]
NOCAR = [{"type": "box", "id": "bay_empty", "class": "bay", "at": P(434, 270), "width": "15%", "height": "11%",
          "hidden": {"$": "ev_present", "eq": 1}}]

# ================================================================== flows
def head(tip, ang, cls, hidden=None, L=9, hw=5):
    """Leaf-shaped arrowhead, tip in px, ang degrees (0 = right, 90 = down)."""
    a = math.radians(ang); ux, uy = math.cos(a), math.sin(a); nx, ny = -uy, ux
    tx, ty = tip
    p = [(tx, ty), (tx - L * 0.55 * ux + hw * nx, ty - L * 0.55 * uy + hw * ny),
         (tx - L * ux, ty - L * uy),
         (tx - L * 0.55 * ux - hw * nx, ty - L * 0.55 * uy - hw * ny)]
    return poly(p, cls, hidden)

WEIGHTS = ((2, 4, "{k} >= 2"), (3, 6, "({k} < 2) + ({k} >= 6)"), (5, 9, "{k} < 6"))
def flow(fid, path, key, heads, kind, gate):
    """A strand of hair: dark outline, coloured core, three weights by power, leaf arrowheads."""
    out_c, core_c = ("l_brown", "l_gold") if kind == "e" else ("l_coral_d", "l_coral")
    ch = []
    for core, outer, hid in WEIGHTS:
        ch.append(line(path, out_c, outer, {"expr": hid.format(k=key)}))
        ch.append(line(path, core_c, core, {"expr": hid.format(k=key)}))
    ch += heads
    return {"type": "shapes", "id": fid, "width": "100%", "height": "100%", "at": [50, 50],
            "hidden": {"expr": gate}, "children": ch}
CL["hd_e"] = {"fill-color": C["gold_l"], "stroke-color": C["brown"], "stroke-width": 1}
CL["hd_h"] = {"fill-color": C["coral"], "stroke-color": C["coral_d"], "stroke-width": 1}

f_pv = flow("f_pv", [(275, 144), (275, 170)], "pv_kw", [head((275, 171), 90, "hd_e")], "e", "pv_kw < 0.05")
home_path = [(256, 204), (240, 204)] + curve((240, 204), (240, 204), (240, 212), (240, 222), 4)[1:] + [(240, 262)]
f_home = flow("f_home", home_path, "home_kw", [head((240, 264), 90, "hd_e")], "e", "home_kw < 0.05")
f_bat = flow("f_bat", [(264, 216), (264, 234)], "bat_kw",
             [head((264, 235), 90, "hd_e", {"$": "bat_dir", "ne": 1}),
              head((264, 215), -90, "hd_e", {"$": "bat_dir", "eq": 1})], "e", "bat_kw < 0.05")
grid_path = curve((30, 124), (70, 170), (100, 190), (130, 190), 10)
f_grid = flow("f_grid", grid_path, "grid_kw",
              [head((131, 190), 0, "hd_e", {"$": "grid_dir", "ne": 1}),
               head((29, 123), -128, "hd_e", {"$": "grid_dir", "eq": 1})], "e", "grid_kw < 0.05")
ev_path = [(296, 196)] + curve((296, 196), (330, 196), (370, 200), (370, 222), 8)[1:] + [(370, 230)]
f_ev = flow("f_ev", ev_path, "ev_kw", [head((370, 233), 90, "hd_e")], "e", "ev_present * ev_plugged * ev_kw < 0.05")
# charging cable from the wallbox to the car's flank: brown at rest, gold while charging
cable_path = curve((376, 262), (386, 290), (398, 290), (404, 278), 8)
cable = {"type": "shapes", "id": "cable", "width": "100%", "height": "100%", "at": [50, 50],
         "hidden": {"expr": "ev_present * ev_plugged < 1"},
         "children": [line(cable_path, "l_brown", 3),
                      line(cable_path, "l_gold", 2, {"expr": "ev_kw < 0.05"})]}

f_z1 = flow("f_z1", [(106, 272), (130, 272)], "hp_kw", [head((131, 272), 0, "hd_h")], "h", "hp_on * z1_on < 1")
f_z2 = flow("f_z2", [(106, 252), (116, 252), (116, 204), (130, 204)], "hp_kw", [head((131, 204), 0, "hd_h")], "h", "hp_on * z2_on < 1")
f_dhw = flow("f_dhw", [(70, 292), (70, 297), (286, 297), (286, 291)], "hp_kw", [head((286, 290), -90, "hd_h")], "h", "hp_on * dhw_on < 1")

# ================================================================== readings
energy_read = [
    plate("pv_r", (342, 104), [vrow("pv", num("pv_kw", 0, 99.9), "kW"), lab("Solar", "t_cap")]),
    plate("inv_r", (342, 156), [vrow("inv", num("inv_kw", 0, 99.9), "kW"), lab("Inverter", "t_cap")]),
    plate("bat_r", (327, 266), [vrow("batp", num("bat_pct", 0, 100, 1), "%"),
                                vrow("batk", num("bat_kw", 0, 99.9), "kW"), lab("Battery", "t_cap")]),
    plate("home_r", (186, 271), [vrow("home", num("home_kw", 0, 99.9), "kW"), lab("Home", "t_cap")]),
    plate("grid_r", (52, 198), [lab("Grid", "t_cap")]),
    lab("No car", "t_cap", "ev_none", {"$": "ev_present", "eq": 1}, at=P(434, 270)),
    {"type": "col", "id": "ev_r", "class": "plate", "at": P(424, 160), "align": "center", "gap": 0,
     "hidden": {"$": "ev_present", "eq": 0}, "children": [
        vrow("evkw", num("ev_kw", 0, 22), "kW", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        vrow("evsoc", num("ev_soc", 0, 100, 1), "%", {"$": "ev_present", "eq": 0}),
        lab("Car charging", "t_cap", "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Car plugged in", "t_cap", "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Car unplugged", "t_cap", "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})]},
]
def zone_plate(pid, at, z):
    return plate(pid, at, [
        {"type": "row", "gap": "1mm", "children": [
            lab(f"Zone {z}", "t_cap"),
            lab({"$": f"z{z}_on", "eq": 1, "then": "heating", "else": "idle"}, "t_cap", f"z{z}st")]},
        {"type": "row", "gap": "0.5mm", "align": "end", "children": [
            lab("set", "t_cap"), lab(num(f"z{z}_sp", 5, 35), "t_val", f"z{z}sp"), lab("°C", "t_cap")]}])
heat_read = [
    plate("hp_r", (69, 224), [vrow("hp", num("hp_kw", 0, 99.9), "kW"), lab("Heat pump", "t_cap")]),
    plate("dhw_r", (327, 266), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C"), lab("Hot water", "t_cap")]),
    zone_plate("z2_r", (190, 206), 2),
    zone_plate("z1_r", (186, 271), 1),
]

# ================================================================== header
def tab(tid, x0, x1, text, v):
    return {"type": "box", "id": tid, "at": P((x0 + x1) / 2, 26),
            "width": f"{round((x1 - x0) * 100 / W)}%", "height": "15%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [lab(text, "t_tab", at=[50, 50])]}

hero_e = {"type": "box", "id": "hero_e", "at": P(322, 26), "width": "64%", "height": "15%", "padding": 0,
          "class": {"$": "grid_dir", "eq": 1, "then": "hero_bad", "else": "hero_ok"},
          "children": [
              {"type": "col", "at": [27, 50], "align": "start", "gap": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}, "t_htit", "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "t_hcap", "hero_sub")]},
              {"type": "row", "at": [75, 50], "gap": "0.8mm", "align": "end", "children": [
                  lab(num("grid_kw", 0, 99.9), "t_hnum", "grid"), lab("kW", "t_htit")]}]}

def zone_hero(zid, x0, x1, z):
    return {"type": "box", "id": f"zh{z}", "at": P((x0 + x1) / 2, 26), "width": f"{round((x1 - x0) * 100 / W)}%",
            "height": "15%", "class": "medal", "padding": 0, "children": [
                {"type": "row", "at": [50, 50], "gap": "0.4mm", "align": "center", "children": [
                    {"type": "col", "align": "center", "gap": 0, "children": [
                        lab("Zone", "t_zcap"), lab(str(z), "t_val")]},
                    lab(num(f"z{z}_t", 0, 99.9), "t_znum", zid),
                    lab("°", "t_zun")]}]}
heat_head = [zone_hero("z1t", 167, 320, 1), zone_hero("z2t", 324, 477, 2)]

# ================================================================== assemble
def group(gid, children, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
            "hidden": hidden, "children": children}

root_children = (
    [FRAME[0]] + FRAME_GROUPS + HALO + HAIR + HEAD_GROUPS + FLOWERS + HOUSE + PYLON + [PYLON_TOP]
    + [inv[0] if False else None] + groups("inv", inv) + [INV_SUN, bat, tank] + HPG + [HPFAN]
    + GARAGE + [wallbox] + CARG + WHEELS + NOCAR
    + [tab("tab_e", 4, 68, "Energy", 0), tab("tab_h", 72, 162, "Heat pump", 1)]
    + [group("energy", [f_pv, f_home, f_bat, f_grid, f_ev, cable, hero_e, *energy_read], {"$": "view", "ne": 0}),
       group("heat", [f_z1, f_z2, f_dhw, *heat_head, *heat_read], {"$": "view", "ne": 1})]
)
root_children = [c for c in root_children if c is not None]

doc = {"lumilang": 1, "id": "mucha_house", "classes": CL,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": C["parch"]}, "children": root_children}}

def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o and o.get("class") != "plate": o["padding"] = 0
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
