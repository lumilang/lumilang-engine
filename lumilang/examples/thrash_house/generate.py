#!/usr/bin/env python3
"""Generate thrash_house.lumi.json - thrash metal: a sunset, a skull mascot and flames."""
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402


W, H = 480.0, 320.0
def X(x): return min(100, max(0, round(x * 100 / W, 2)))
def Y(y): return min(100, max(0, round(y * 100 / H, 2)))
def P(x, y): return [X(x), Y(y)]
WIDE = 1.5                       # px sizes on 800x480 (height ratio 480/320)

def poly(pts, cls, hidden=None):
    n = {"type": "polygon", "points": [P(x, y) for x, y in pts], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n

def rect(x0, y0, x1, y1, cls, hidden=None):
    return poly([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], cls, hidden)

def line(pts, cls, hidden=None, width=None):
    n = {"type": "line", "points": [P(x, y) for x, y in pts], "class": cls}
    if width is not None: n["style"] = {"stroke-width": width}
    if hidden is not None: n["hidden"] = hidden
    return n

def shapes(sid, ch, hidden=None):
    assert len(ch) <= _art.SHAPES_MAX, (sid, len(ch))
    n = {"type": "shapes", "id": sid, "width": "100%", "height": "100%", "at": [50, 50], "children": ch}
    if hidden is not None: n["hidden"] = hidden
    return n

def chunks(prefix, ch, hidden=None):
    return [shapes(f"{prefix}{i}", ch[k:k + _art.SHAPES_MAX], hidden) for i, k in enumerate(range(0, len(ch), _art.SHAPES_MAX))]

def gbox(x0, y0, x1, y1, cls, bid=None, hidden=None):
    """A box by px edges, sized in whole percents (gradients need a box)."""
    w = max(1, round((x1 - x0) * 100 / W)); h = max(1, round((y1 - y0) * 100 / H))
    n = {"type": "box", "at": P((x0 + x1) / 2, (y0 + y1) / 2), "width": f"{w}%", "height": f"{h}%", "class": cls}
    if bid: n["id"] = bid
    if hidden is not None: n["hidden"] = hidden
    return n

def disc(cx, cy, d, cls, hidden=None, did=None):
    n = {"type": "box", "at": P(cx, cy), "width": d, "height": d, "class": cls,
         "when": {"wide": {"width": round(d * WIDE), "height": round(d * WIDE)}}}
    if did: n["id"] = did
    if hidden is not None: n["hidden"] = hidden
    return n

def lab(text, cls, at=None, lid=None, hidden=None):
    n = {"type": "label", "class": cls, "text": text}
    if at is not None: n["at"] = P(*at)
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n

def num(key, lo, hi, step=0.1): return {"$": key, "min": lo, "max": hi, "step": step}
def dev(v, cls): return {"$": "view", "eq": v, "then": cls, "else": "quiet"}
def devf(v, cls): return {"$": "view", "eq": v, "then": cls, "else": "quiet_f"}
NOT_E = {"$": "view", "ne": 0}
NOT_H = {"$": "view", "ne": 1}

def vrow(rid, value, unit, vcls="val", ucls="unit"):
    return {"type": "row", "gap": 2, "align": "end", "children": [
        {"type": "label", "id": rid, "class": vcls, "text": value},
        {"type": "label", "class": ucls, "text": unit}]}

def reading(at, rows, name=None, cls=None, hidden=None, rid=None):
    ch = list(rows)
    if name: ch.append({"type": "label", "class": "name", "text": name})
    n = {"type": "col", "at": P(*at), "align": "center", "gap": 0, "children": ch}
    if cls: n["class"] = cls
    if rid: n["id"] = rid
    if hidden is not None: n["hidden"] = hidden
    return n

# ------------------------------------------------------------------ classes
C = {
    # scenery
    "sky_hi": {"background-color": "shade", "gradient-to": "danger", "gradient-direction": "to-bottom"},
    "sky_lo": {"background-color": "danger", "gradient-to": "warn", "gradient-direction": "to-bottom"},
    "earth": {"background-color": "bg", "gradient-to": "surface-1", "gradient-direction": "to-bottom"},
    "leather": {"background-color": "surface-2", "gradient-to": "bg", "gradient-direction": "to-bottom"},
    "sun": {"background-color": "light", "gradient-to": "heat", "gradient-direction": "to-bottom", "border-radius": 200},
    "f_bg": {"fill-color": "bg"}, "f_s1": {"fill-color": "surface-1"}, "f_s2": {"fill-color": "surface-2"},
    "f_s3": {"fill-color": "surface-3"}, "f_fg": {"fill-color": "fg"}, "f_mut": {"fill-color": "muted"},
    "f_red": {"fill-color": "danger"}, "f_heat": {"fill-color": "heat"}, "f_warn": {"fill-color": "warn"},
    "f_lite": {"fill-color": "light"}, "f_ok": {"fill-color": "ok"},
    "ink": {"fill-color": "bg", "stroke-color": "bg", "stroke-width": 2},
    "roof": {"fill-color": "bg", "stroke-color": "danger", "stroke-width": 2},
    "wall": {"fill-color": "surface-3", "stroke-color": "bg", "stroke-width": 2},
    "l_ink": {"stroke-color": "bg", "stroke-width": 2},
    "l_ink3": {"stroke-color": "bg", "stroke-width": 3},
    "l_fg": {"stroke-color": "fg", "stroke-width": 1},
    "l_mut": {"stroke-color": "muted", "stroke-width": 1},
    # devices (own view colour / quiet silhouette)
    "quiet": {"fill-color": "surface-2", "stroke-color": "bg", "stroke-width": 1},
    "quiet_f": {"fill-color": "surface-2"},
    "quiet_b": {"background-color": "surface-2", "border-color": "bg", "border-width": 1},
    "panel": {"fill-color": "cool", "stroke-color": "fg", "stroke-width": 1},
    "chrome": {"background-color": "fg", "gradient-to": "muted", "gradient-direction": "to-bottom",
               "border-color": "bg", "border-width": 2},
    "wbox": {"fill-color": "danger", "stroke-color": "bg", "stroke-width": 2},
    "brass": {"fill-color": "warn", "stroke-color": "bg", "stroke-width": 2},
    "hpump": {"fill-color": "danger", "stroke-color": "bg", "stroke-width": 2},
    "car": {"fill-color": "danger", "stroke-color": "bg", "stroke-width": 2},
    "batcase": {"background-color": "surface-1", "border-color": "fg", "border-width": 2},
    "batfill": {"background-color": "ok", "gradient-to": "grass", "gradient-direction": "to-bottom"},
    "tyre": {"background-color": "bg", "border-color": "muted", "border-width": 2, "border-radius": 100},
    "hub": {"background-color": "fg", "border-radius": 100},
    "bay": {"border-color": "muted", "border-width": 1, "background-opacity": 0},
    "room": {"background-color": "bg", "gradient-to": "accent-container", "gradient-direction": "to-bottom",
             "border-color": "fg", "border-width": 2},
    "room_hot": {"background-color": "bg", "gradient-to": "danger", "gradient-direction": "to-bottom",
                 "border-color": "heat", "border-width": 2},
    "room_idle": {"background-color": "bg", "gradient-to": "surface-3", "gradient-direction": "to-bottom",
                  "border-color": "muted", "border-width": 2},
    # flows
    "fe": {"stroke-color": "light"}, "fh": {"stroke-color": "heat"}, "fc": {"stroke-color": "bg"},
    "he": {"fill-color": "light", "stroke-color": "bg", "stroke-width": 1},
    "hh": {"fill-color": "heat", "stroke-color": "bg", "stroke-width": 1},
    "cable": {"stroke-color": "fg", "stroke-width": 2},
    # text
    "val": {"font": "label", "color": "fg"},
    "unit": {"font": "caption", "color": "fg"},
    "name": {"font": "caption", "color": "muted"},
    "plate": {"background-color": "bg", "border-color": "danger", "border-width": 1, "padding": 2},
    "tabt": {"font": "body", "color": "fg"},
    "tabt_on": {"font": "body", "color": "bg"},
    "tabs": {"font": "body", "color": "danger"},
    "tab": {"background-color": "surface-1", "border-color": "muted", "border-width": 1,
            "while": [{"state": "pressed", "background-color": "danger"}]},
    "tab_on": {"background-color": "fg", "gradient-to": "muted", "gradient-direction": "to-bottom",
               "border-color": "fg", "border-width": 1},
    "tip": {"fill-color": "surface-3"}, "tip_on": {"fill-color": "fg"},
    "hero": {"background-color": "bg", "border-width": 2, "border-color": "ok"},
    "hero_bad": {"border-color": "danger"},
    "hero_h": {"background-color": "bg", "border-width": 2, "border-color": "heat"},
    "hw_ok": {"font": "title", "color": "ok"}, "hw_bad": {"font": "title", "color": "danger"},
    "hn_ok": {"font": "numeral", "color": "ok", "when": {"wide": {"font": "display"}}},
    "hn_bad": {"font": "numeral", "color": "danger", "when": {"wide": {"font": "display"}}},
    "hu_ok": {"font": "body", "color": "ok"}, "hu_bad": {"font": "body", "color": "danger"},
    "hsub": {"font": "caption", "color": "fg"},
    "hnum": {"font": "numeral", "color": "fg", "when": {"wide": {"font": "display"}}},
    "zcap": {"font": "caption", "color": "heat"},
    "zno": {"font": "title", "color": "heat"},
    "deg": {"font": "body", "color": "fg"},
}

# ------------------------------------------------------------------ geometry (px, 480x320)
GROUND = 272
HOUSE = (96, 262)          # facade x
TOWER = (262, 318)

GAR = (318, 476)
ROOF_APEX = (179, 58)
def roof_x(y):            # left/right roof edge at height y
    d = (y - 58) * 91 / 56
    return 179 - d, 179 + d

# --- sky, sun, mountains, earth (boxes for gradients)
sky = [gbox(0, 51.2, 480, 169.6, "sky_hi"), gbox(0, 169.6, 480, 272, "sky_lo"),
       disc(428, 118, 100, "sun")]
# airbrush streaks across the sunset
streaks = [poly([(0, 150), (150, 142), (300, 146), (300, 148), (150, 146), (0, 154)], "f_warn"),
           poly([(150, 186), (330, 178), (480, 184), (480, 186), (330, 182), (150, 190)], "f_lite"),
           poly([(0, 206), (120, 200), (220, 204), (220, 206), (120, 203), (0, 209)], "f_lite"),
           poly([(340, 90), (480, 84), (480, 86), (340, 92)], "f_heat")]
mountains = [poly([(0, 272), (0, 214), (14, 200), (28, 222), (44, 196), (60, 226), (80, 208), (96, 230),
                   (262, 230), (330, 206), (348, 222), (370, 190), (392, 218), (430, 200), (480, 226), (480, 272)], "f_s1")]

# --- lightning strike onto the pylon (always: the style's signature)
bolt = [poly([(30, 58), (52, 58), (38, 74), (50, 73), (32, 88), (40, 87), (27, 98), (30, 90),
              (22, 91), (32, 80), (20, 81)], "ink"),
        poly([(33, 60), (48, 60), (34, 76), (46, 75), (31, 88), (38, 87), (28, 95), (29, 89), (24, 89), (34, 78), (24, 79)], "f_lite"),
        line([(42, 62), (34, 75), (42, 75), (32, 86)], "l_fg")]
# --- pylon: a black lattice silhouette
pyl = [line([(10, 272), (24, 100), (28, 100), (42, 272)], "l_ink3"),
       line([(4, 112), (48, 112)], "l_ink3"), line([(8, 132), (44, 132)], "l_ink3"),
       line([(13, 236), (39, 236), (15, 200), (37, 200), (18, 166), (34, 166), (21, 132)], "l_ink"),
       line([(39, 236), (15, 200)], "l_ink"), line([(37, 200), (18, 166)], "l_ink"),
       poly([(26, 92), (31, 100), (21, 100)], "ink"),
       rect(4, 112, 6, 120, "f_fg"), rect(46, 112, 48, 120, "f_fg")]

# --- house: pointed gothic roof, facade, floor beam, windows
roofL, roofR = roof_x(114)
house = [poly([(roofL - 2, 114), ROOF_APEX, (roofR + 2, 114)], "roof"),
         rect(HOUSE[0], 114, HOUSE[1], GROUND, "wall"),
         rect(HOUSE[0], 188, HOUSE[1], 194, "ink"),
         # spikes on the roof ridge
         poly([(179, 46), (183, 60), (175, 60)], "f_fg"),
         poly([(roofL - 6, 108), (roofL + 4, 112), (roofL - 2, 116)], "f_fg"),
         poly([(roofR + 6, 108), (roofR - 4, 112), (roofR + 2, 116)], "f_fg"),
         # gothic pointed arches over the windows
         poly([(108, 122), (180, 114), (252, 122)], "ink"),
         poly([(108, 198), (180, 194), (252, 198)], "ink")]
# solar panels laid on the roof face, two rows of chrome-blue cells
def panel_row(y0, y1, inset):
    l0, r0 = roof_x(y0); l1, r1 = roof_x(y1)
    return [(l0 + inset, y0), (r0 - inset, y0), (r1 - inset, y1), (l1 + inset, y1)]
pv_rows = [panel_row(80, 93, 8), panel_row(96, 110, 8)]
pv = [poly(r, dev(0, "panel")) for r in pv_rows]
for (y0, y1) in ((80, 93), (96, 110)):
    l0, r0 = roof_x(y0); l1, r1 = roof_x(y1)
    for t in (0.25, 0.5, 0.75):
        xa = l0 + 8 + (r0 - l0 - 16) * t; xb = l1 + 8 + (r1 - l1 - 16) * t
        pv.append(line([(xa, y0), (xb, y1)], "l_ink"))

# rooms (boxes so their light can be a gradient)
UP = (108, 124, 252, 184)
GF = (108, 200, 252, 268)
rooms = [gbox(*UP, "room"), gbox(*GF, "room")]
vee = shapes("vee", [poly([(122, 176), (150, 142), (156, 146), (136, 170), (166, 152), (164, 160), (128, 180)], "car"),
                     line([(153, 144), (176, 130)], "l_fg"), poly([(174, 126), (182, 128), (178, 134)], "f_mut")], NOT_E)
rooms_heat = [gbox(*UP, "room_hot", "rm2h", {"expr": "(view < 1) + (z2_on < 1)"}),
              gbox(*UP, "room_idle", "rm2i", {"expr": "(view < 1) + (z2_on > 0)"}),
              gbox(*GF, "room_hot", "rm1h", {"expr": "(view < 1) + (z1_on < 1)"}),
              gbox(*GF, "room_idle", "rm1i", {"expr": "(view < 1) + (z1_on > 0)"})]

# hot-water tank: a brass bullet standing in the ground floor
tank = [poly([(230, 264), (230, 224), (233, 214), (239, 206), (245, 214), (248, 224), (248, 264)], dev(1, "brass")),
        rect(229, 246, 249, 250, devf(1, "f_heat")), rect(233, 226, 235, 260, devf(1, "f_lite"))]

# tower: battlements, inverter, battery
T0, T1 = TOWER
tower = [poly([(T0, GROUND), (T0, 100), (T0 + 9, 100), (T0 + 9, 108), (T0 + 19, 108), (T0 + 19, 100),
               (T0 + 28, 100), (T0 + 28, 108), (T0 + 38, 108), (T0 + 38, 100), (T1, 100), (T1, GROUND)], "wall"),
         rect(T0 + 6, 114, T1 - 6, 268, "f_s2")]
inverter = [gbox(270, 118, 308, 144, dev(0, "chrome"), "inv_box")]
inv_bolt = [poly([(292, 120), (282, 133), (289, 133), (284, 142), (296, 128), (289, 128)], devf(0, "f_red"))]
battery = [gbox(276, 200, 304, 266, {"$": "view", "eq": 0, "then": "batcase", "else": "quiet_b"}, "bat_case")]
bat_fill = {"type": "box", "id": "bat_fill", "class": "batfill", "width": "5%", "hidden": NOT_E,
            "at": [X(290), {"expr": f"{Y(264)} - bat_pct * 0.095"}], "height": {"expr": "bat_pct * 0.19 * 1%"}}
bat_cap = [rect(285, 196, 295, 200, devf(0, "f_fg"))]

# garage with a spiked roof edge
G0, G1 = GAR
garage = [rect(G0, 168, G1, GROUND, "wall"), rect(G0 + 8, 182, G1 - 6, GROUND, "f_bg"),
          rect(G0, 164, G1, 170, "ink")]
spikes = []
for i in range(12):
    x = G0 + 7 + i * 13
    spikes.append(poly([(x - 5, 165), (x, 152), (x + 5, 165)], "f_mut"))
    spikes.append(poly([(x, 152), (x + 5, 165), (x + 1, 165)], "f_s3"))
# wallbox on the garage's left inner wall
wallbox = [rect(334, 196, 350, 232, dev(0, "wbox")),
           poly([(344, 200), (338, 213), (342, 213), (339, 228), (347, 210), (343, 210)], devf(0, "f_lite"))]

# car: a red hot rod with flame decals, parked at 386-474
car = [poly([(384, 266), (384, 250), (396, 246), (410, 232), (440, 230), (454, 244), (472, 248), (474, 266)], dev(0, "car")),
       poly([(414, 234), (426, 234), (426, 244), (404, 244)], "f_bg"),
       poly([(430, 234), (440, 233), (449, 244), (430, 244)], "f_bg"),
       poly([(386, 258), (396, 252), (404, 255), (414, 249), (420, 254), (432, 249), (426, 258), (434, 262), (386, 262)], devf(0, "f_warn")),
       poly([(388, 258), (398, 255), (404, 258), (414, 253), (418, 258), (386, 260)], devf(0, "f_lite"))]
car_wheels = [disc(400, 265, 15, "tyre", None, "tyre_r"), disc(458, 265, 15, "tyre", None, "tyre_f"),
              disc(400, 265, 5, "hub", None, "hub_r"), disc(458, 265, 5, "hub", None, "hub_f")]

# heat pump: a red furnace with a sawblade fan, left of the house
hp = [rect(50, 234, 90, GROUND, dev(1, "hpump")),
      poly([(70, 241), (73, 246), (79, 243), (76, 249), (82, 252), (76, 255), (79, 261), (73, 258),
            (70, 264), (67, 258), (61, 261), (64, 255), (58, 252), (64, 249), (61, 243), (67, 246)], devf(1, "f_fg")),
      line([(53, 238), (53, 268)], "l_ink"), line([(87, 238), (87, 268)], "l_ink")]

# skull mascot in front of the sun: angular, crowned with spikes, crossed bolts behind
SX, SY = 432, 112
def S(dx, dy): return (SX + dx, SY + dy)
mascot = [
    # crossed lightning bolts behind the skull
    poly([S(-46, -40), S(-30, -40), S(-6, -8), S(-12, -8), S(14, 30), S(-16, 0), S(-10, 0)], "ink"),
    poly([S(-42, -38), S(-32, -38), S(-8, -10), S(-14, -10), S(8, 22), S(-18, -2), S(-12, -2)], "f_lite"),
    poly([S(46, -40), S(30, -40), S(6, -8), S(12, -8), S(-14, 30), S(16, 0), S(10, 0)], "ink"),
    poly([S(42, -38), S(32, -38), S(8, -10), S(14, -10), S(-8, 22), S(18, -2), S(12, -2)], "f_lite"),
    # crown of spikes
    poly([S(-18, -20), S(-14, -40), S(-8, -24), S(-3, -46), S(3, -24), S(8, -40), S(14, -24), S(18, -20)], "ink"),
    poly([S(-16, -21), S(-14, -36), S(-9, -23), S(-3, -42), S(2, -23), S(8, -36), S(12, -23), S(16, -21)], "f_mut"),
    # cranium and cheekbones
    poly([S(-22, -6), S(-20, -18), S(-12, -26), S(0, -29), S(12, -26), S(20, -18), S(22, -6),
          S(18, 8), S(14, 12), S(-14, 12), S(-18, 8)], "ink"),
    poly([S(-20, -6), S(-18, -17), S(-11, -24), S(0, -27), S(11, -24), S(18, -17), S(20, -6),
          S(16, 7), S(12, 10), S(-12, 10), S(-16, 7)], "f_fg"),
    # jaw with teeth
    poly([S(-12, 9), S(12, 9), S(10, 22), S(4, 26), S(-4, 26), S(-10, 22)], "ink"),
    poly([S(-10, 10), S(10, 10), S(8, 20), S(3, 24), S(-3, 24), S(-8, 20)], "f_fg"),
    line([S(-9, 15), S(9, 15)], "l_ink"),
    line([S(-5, 11), S(-5, 20)], "l_ink"), line([S(0, 11), S(0, 22)], "l_ink"), line([S(5, 11), S(5, 20)], "l_ink"),
    # angry eye sockets and nose
    poly([S(-17, -9), S(-4, -5), S(-6, 2), S(-14, 2)], "f_bg"),
    poly([S(17, -9), S(4, -5), S(6, 2), S(14, 2)], "f_bg"),
    poly([S(0, 2), S(3, 8), S(-3, 8)], "f_bg"),
    # shading on the cranium (airbrush)
    poly([S(-18, -16), S(-11, -23), S(-6, -22), S(-14, -13)], "f_mut"),
]
# eyes glow with the grid: green when exporting, red when importing, orange in the heat view
def eyes(cls, hid):
    return [poly([S(-13, -5), S(-7, -3), S(-9, 0), S(-12, 0)], cls, hid),
            poly([S(13, -5), S(7, -3), S(9, 0), S(12, 0)], cls, hid)]
mascot += eyes("f_ok", {"expr": "view + (grid_dir > 0)"}) + eyes("f_red", {"expr": "view + (grid_dir < 1)"}) \
          + eyes("f_heat", {"expr": "view < 1"})

# flames licking up from the bottom edge, three layers
def flames(y_base, tips, cls, amp, phase=0):
    out = []
    for k in range(0, len(tips), 7):
        seg = tips[k:k + 7]
        pts = [(seg[0][0] - 10, H)]
        for i, (x, h) in enumerate(seg):
            pts += [(x - 6, y_base), (x + (3 if (i + phase) % 2 else -3), y_base - h * amp)]
        pts += [(seg[-1][0] + 8, y_base), (seg[-1][0] + 12, H)]
        out.append(poly(pts[:16], cls))
    return out
tipsA = [(x, h) for x, h in zip(range(8, 490, 20), [18, 26, 14, 30, 20, 24, 12, 28, 22, 16, 30, 18, 24, 14, 26, 20, 28, 16, 22, 30, 14, 24, 18, 26, 20])]
fl = flames(318, tipsA, "f_red", 1.0) + flames(318, [(x + 10, h) for x, h in tipsA], "f_heat", 0.6, 1) \
     + flames(318, [(x + 4, h) for x, h in tipsA], "f_warn", 0.3)

# stud belt under the header: bevelled pyramid studs on black leather
belt = [rect(0, 50, 480, 58, "f_bg")]
for i in range(30):
    x = 8 + i * 16
    belt += [poly([(x - 4, 54), (x, 50), (x + 4, 54)], "f_fg"), poly([(x - 4, 54), (x + 4, 54), (x, 58)], "f_mut")]

# ------------------------------------------------------------------ flows
def head(tip, d, cls, hidden=None, L=11, hw=6):
    x, y = tip
    pts = {"r": [(x, y), (x - L, y - hw), (x - L, y + hw)], "l": [(x, y), (x + L, y - hw), (x + L, y + hw)],
           "d": [(x, y), (x - hw, y - L), (x + hw, y - L)], "u": [(x, y), (x - hw, y + L), (x + hw, y + L)]}[d]
    return poly(pts, cls, hidden)

def flow(fid, path, key, heads, kind, gate):
    """A cable inked black underneath, thin <2 kW, medium to 6 kW, thick above."""
    ch = []
    core = "fe" if kind == "e" else "fh"
    for w, hid in ((2, f"{key} >= 2"), (4, f"({key} < 2) + ({key} >= 6)"), (7, f"{key} < 6")):
        ch.append(line(path, "fc", {"expr": hid}, w + 3))
        ch.append(line(path, core, {"expr": hid}, w))
    ch += heads
    return shapes(fid, ch, {"expr": gate})

HE, HH = "he", "hh"
f_pv = flow("f_pv", [(236, 104), (289, 104), (289, 110)], "pv_kw", [head((289, 118), "d", HE)], "e", "pv_kw < 0.05")
f_home = flow("f_home", [(270, 140), (257, 140), (257, 191), (196, 191), (196, 196)], "home_kw",
              [head((196, 204), "d", HE)], "e", "home_kw < 0.05")
f_bat = flow("f_bat", [(311, 144), (311, 230), (310, 230)], "bat_kw",
             [head((304, 230), "l", HE, {"$": "bat_dir", "ne": 1}),
              head((311, 144), "u", HE, {"$": "bat_dir", "eq": 1})], "e", "bat_kw < 0.05")
f_grid = flow("f_grid", [(46, 116), (96, 146)], "grid_kw",
              [head((104, 151), "r", HE, {"$": "grid_dir", "ne": 1}),
               head((40, 113), "l", HE, {"$": "grid_dir", "eq": 1})], "e", "grid_kw < 0.05")
f_grid["children"] = [c for c in f_grid["children"]]
f_ev = flow("f_ev", [(308, 124), (342, 124), (342, 186)], "ev_kw", [head((342, 194), "d", HE)], "e",
            "ev_present * ev_plugged * ev_kw < 0.05")
f_car = flow("f_car", [(342, 232), (342, 252), (378, 252)], "ev_kw", [head((386, 252), "r", HE)], "e",
             "ev_present * ev_plugged * ev_kw < 0.05")
cable = shapes("cable", [line([(342, 232), (342, 252), (386, 252)], "cable")],
               {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"})

f_z2 = flow("f_z2", [(70, 234), (70, 154), (104, 154)], "hp_kw", [head((112, 154), "r", HH)], "h", "hp_on * z2_on < 1")
f_z1 = flow("f_z1", [(90, 252), (104, 252)], "hp_kw", [head((112, 252), "r", HH)], "h", "hp_on * z1_on < 1")
f_dhw = flow("f_dhw", [(70, GROUND), (70, 280), (239, 280), (239, 274)], "hp_kw", [head((239, 266), "u", HH)], "h",
             "hp_on * dhw_on < 1")

# ------------------------------------------------------------------ readings
energy_r = [
    reading((254, 72), [vrow("pv", num("pv_kw", 0, 99.9), "kW")], "Solar", "plate"),
    reading((352, 104), [vrow("inv", num("inv_kw", 0, 99.9), "kW")], "Inverter", "plate"),
    reading((290, 172), [vrow("batp", num("bat_pct", 0, 100, 1), "%"), vrow("batk", num("bat_kw", 0, 99.9), "kW")], "Battery"),
    reading((158, 236), [vrow("home", num("home_kw", 0, 99.9), "kW")], "Home"),
    reading((26, 290), [], "Grid", "plate"),
    # car: a fixed panel above the car; lines follow the four states
    {"type": "col", "at": P(424, 204), "align": "center", "gap": 0, "children": [
        {"type": "row", "gap": 6, "align": "end", "children": [
            {"type": "row", "id": "ev_l1", "gap": 2, "align": "end", "hidden": {"expr": "ev_present * ev_plugged * ev_kw < 0.05"},
             "children": [{"type": "label", "id": "evkw", "class": "val", "text": num("ev_kw", 0, 22)},
                          {"type": "label", "class": "unit", "text": "kW"}]},
            {"type": "row", "id": "ev_l2", "gap": 2, "align": "end", "hidden": {"$": "ev_present", "eq": 0},
             "children": [{"type": "label", "id": "evsoc", "class": "val", "text": num("ev_soc", 0, 100, 1)},
                          {"type": "label", "class": "unit", "text": "%"}]}]},
        lab("Charging", "name", None, "ev_chg", {"expr": "ev_present * ev_plugged * ev_kw < 0.05"}),
        lab("Plugged in", "name", None, "ev_idle", {"expr": "ev_present * ev_plugged * (ev_kw < 0.05) < 1"}),
        lab("Not plugged", "name", None, "ev_unpl", {"expr": "ev_present * (ev_plugged < 1) < 1"})]},
]
nocar = [gbox(388, 230, 472, 268, "bay", "bay", {"$": "ev_present", "eq": 1}),
         lab("No car", "name", (430, 249), "nocar", {"$": "ev_present", "eq": 1})]

def zone(rid, n, on_key, sp_key, at):
    return {"type": "col", "at": P(*at), "align": "center", "gap": 0, "children": [
        {"type": "row", "gap": 4, "align": "end", "children": [
            lab(f"ZONE {n}", "zcap"), lab({"$": on_key, "eq": 1, "then": "heating", "else": "idle"}, "unit", None, f"{rid}st")]},
        {"type": "row", "gap": 2, "align": "end", "children": [
            lab("set", "name"), {"type": "label", "id": f"{rid}sp", "class": "val", "text": num(sp_key, 5, 35)},
            lab("°C", "unit")]}]}

heat_r = [
    reading((70, 298), [vrow("hp", num("hp_kw", 0, 99.9), "kW")], "Heat pump", "plate"),
    reading((206, 298), [vrow("dhw", num("dhw_t", 0, 99, 1), "°C")], "Hot water", "plate"),
    zone("z2", 2, "z2_on", "z2_sp", (180, 154)),
    zone("z1", 1, "z1_on", "z1_sp", (166, 232)),
]

# ------------------------------------------------------------------ header
def tab(tid, x0, x1, text, v):
    w = round((x1 - x0) * 100 / W)
    return {"type": "box", "id": tid, "at": P((x0 + x1) / 2, 25), "width": f"{w}%", "height": "15%",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}],
            "on": {"tap": {"set": {"view": v}}},
            "children": [
                lab(text, "tabs", None, f"{tid}_sh"),
                lab(text, {"$": "view", "eq": v, "then": "tabt_on", "else": "tabt"}, None, f"{tid}_t")]}
TABS = [(10, 72, "Energy", 0), (88, 178, "Heat pump", 1)]
tabs = []
tips = []
for x0, x1, t, v in TABS:
    tb = tab(f"tab_{'eh'[v]}", x0, x1, t, v)
    tb["children"][0]["at"] = [51, 53]
    tb["children"][1]["at"] = [50, 50]
    tabs.append(tb)
    cls = {"$": "view", "eq": v, "then": "tip_on", "else": "tip"}
    tips += [poly([(x0, 12), (x0 - 8, 25), (x0, 38)], cls), poly([(x1, 12), (x1 + 8, 25), (x1, 38)], cls)]

HX0, HX1 = 193, 477
hero_e = {"type": "box", "id": "hero_e", "at": P((HX0 + HX1) / 2, 25), "width": "59%", "height": "15%",
          "class": ["hero", {"$": "grid_dir", "eq": 1, "then": "hero_bad"}], "hidden": NOT_E,
          "children": [{"type": "row", "at": [50, 50], "width": "94%", "height": "fill", "padding": 0,
                        "justify": "space-between", "align": "center", "children": [
              {"type": "col", "align": "start", "gap": 0, "children": [
                  lab({"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"},
                      {"$": "grid_dir", "eq": 1, "then": "hw_bad", "else": "hw_ok"}, None, "hero_word"),
                  lab({"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}, "hsub", None, "hero_sub")]},
              {"type": "row", "gap": 3, "align": "end", "children": [
                  {"type": "label", "id": "grid", "class": {"$": "grid_dir", "eq": 1, "then": "hn_bad", "else": "hn_ok"},
                   "text": num("grid_kw", 0, 99.9)},
                  lab("kW", {"$": "grid_dir", "eq": 1, "then": "hu_bad", "else": "hu_ok"}, None, "hero_kw")]}]}]}
hero_tip = [poly([(HX0, 12), (HX0 - 8, 25), (HX0, 38)], {"$": "grid_dir", "eq": 1, "then": "f_red", "else": "f_ok"}, NOT_E),
            poly([(HX0, 12), (HX0 - 8, 25), (HX0, 38)], "f_heat", NOT_H)]

def zone_hero(zid, n, key):
    return {"type": "row", "gap": 1, "align": "center", "children": [
        {"type": "col", "align": "center", "gap": 0, "children": [lab("ZONE", "zcap"), lab(str(n), "zno")]},
        {"type": "label", "id": zid, "class": "hnum", "text": num(key, 0, 99.9)},
        lab("°", "deg")]}
hero_h = {"type": "box", "id": "hero_h", "at": P((HX0 + HX1) / 2, 25), "width": "59%", "height": "15%",
          "class": "hero_h", "hidden": NOT_H,
          "children": [{"type": "row", "at": [50, 50], "width": "98%", "height": "fill", "padding": 0,
                        "justify": "space-between", "align": "center",
                        "children": [zone_hero("z1t", 1, "z1_t"), {"type": "shapes", "id": "hsep", "width": 10, "height": 36, "children": [{"type": "polygon", "class": "f_heat",
                           "points": [[60, 0], [10, 55], [45, 55], [30, 100], [95, 40], [60, 40], [90, 0]]}]}, zone_hero("z2t", 2, "z2_t")]}]}
hero_bolt = []

# ------------------------------------------------------------------ assemble
def group(gid, ch, hidden):
    return {"type": "box", "id": gid, "at": [50, 50], "width": "100%", "height": "100%", "hidden": hidden, "children": ch}

back = streaks + mountains + bolt + pyl
build = house + pv + tower + inv_bolt + bat_cap
gar = garage + spikes + wallbox
root = [
    gbox(0, 0, 480, 51.2, "leather"),
    *sky,
    *chunks("back", back),
    *chunks("house", build),
    *rooms, *rooms_heat,
    shapes("tank", tank), vee,
    *inverter, *battery,
    *chunks("gar", gar),
    shapes("car", car, {"$": "ev_present", "eq": 0}),
    group("wheels", car_wheels, {"$": "ev_present", "eq": 0}),
    *chunks("mascot", mascot),
    *chunks("hp", hp),
    gbox(0, 272, 480, 320, "earth"),
    *chunks("fire", fl),
    *chunks("belt", belt),
    shapes("tips", tips + hero_tip + hero_bolt),
    *tabs,
    group("energy", [bat_fill, f_pv, f_home, f_bat, f_grid, f_ev, f_car, cable, *nocar, *energy_r, hero_e], NOT_E),
    group("heat", [f_z2, f_z1, f_dhw, *heat_r, hero_h], NOT_H),
]
# the tank and heat pump sit over the rooms/earth: re-add above them
doc = {"lumilang": 1, "id": "thrash_house", "classes": C,
       "root": {"type": "box", "id": "scene", "width": "fill", "height": "fill", "padding": 0,
                "style": {"background-color": "bg"}, "children": root}}

def pad0(o):
    if isinstance(o, dict):
        if o.get("type") in ("row", "col") and "padding" not in o and o.get("class") != "plate": o["padding"] = 0
        for v in o.values(): pad0(v)
    elif isinstance(o, list):
        for v in o: pad0(v)
pad0(doc)

__name__ == "__main__" and sys.exit(_art.house(__file__, lambda: doc))
