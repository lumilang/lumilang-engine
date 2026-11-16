#!/usr/bin/env python3
"""Generate parking_chart.lumi.json - a garage parking aid as a harbour pilot's
chart: the bay is a dock, the car a boat easing alongside its fender, and the
distance is sounded off in the margin.

One state key, `d`, the distance to the stop line in cm (above 0 still to go,
below 0 past it). All geometry is laid out on a 748 x 428 reference plate (the
printed area of the sheet on the 800x480 board) and written as percent of that
plate.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import tidy  # noqa: E402
from _parking import ellipse_arc, parking  # noqa: E402

# ---------------------------------------------------------------- palette (art, hex)
PAPER, PAPER_EDGE = "#f1e8d0", "#e3d6b4"
LAMP = "#fffaf0"
INK, GRAPHITE = "#1c2733", "#56616b"
SHOAL, BLUE = "#d2e2dd", "#4f89a3"
SOUNDING = "#45778e"            # the blue, darkened until a caption reads on the paper (contrast Lc 60)
LAND = "#e4d2a0"
MAGENTA, RED = "#a23b77", "#c5362a"
HEMP, DECK = "#5b4424", "#f7f1e0"
PORT, STARBOARD = "#c5362a", "#2f8a57"

PW, PH = 748.0, 428.0


def r2(v):
    v = round(v, 2)
    return int(v) if v == int(v) else v


def X(x):
    return r2(x / PW * 100)


def Y(y):
    return r2(y / PH * 100)


def P(x, y):
    return [X(x), Y(y)]


def pts(seq):
    return [P(x, y) for x, y in seq]


def W(w):
    return "%s%%" % r2(w / PW * 100)


def H(h):
    return "%s%%" % r2(h / PH * 100)


# ---------------------------------------------------------------- geography (plate px)
CL = 204.0                      # the leading line, the dock's centreline
BX0, BX1 = 350.0, 670.0         # dock entrance, dock head
BY0, BY1 = 129.0, 279.0         # dock sides
WALL = 12.0
SCALE = 1.1                     # px per cm
MARK = 652.0                    # the fender face: the bow is here at d = 0
VL, VB = 190.0, 70.0            # the launch: length, beam

COAST_UP = [(318, 0), (329, 34), (314, 70), (336, 98), (BX0, BY0 - WALL)]
COAST_LO = [(BX0, BY1 + WALL), (335, 322), (313, 352), (326, 390), (306, 428)]


def catmull(ctrl, n):
    """n points on a Catmull-Rom curve through ctrl."""
    c = [ctrl[0]] + list(ctrl) + [ctrl[-1]]
    segs = len(ctrl) - 1
    out = []
    for k in range(n):
        u = k / (n - 1) * segs
        s = min(int(u), segs - 1)
        t = u - s
        p0, p1, p2, p3 = c[s], c[s + 1], c[s + 2], c[s + 3]
        out.append(tuple(
            0.5 * (2 * p1[a] + (-p0[a] + p2[a]) * t + (2 * p0[a] - 5 * p1[a] + 4 * p2[a] - p3[a]) * t * t
                   + (-p0[a] + 3 * p1[a] - 3 * p2[a] + p3[a]) * t ** 3) for a in (0, 1)))
    return out


CONTOUR1 = catmull([(270, 0), (281, 38), (266, 76), (285, 108), (298, 150), (302, 204),
                    (296, 262), (283, 304), (265, 340), (275, 380), (258, 428)], 14)
CONTOUR2 = catmull([(206, 0), (219, 46), (201, 92), (221, 138), (232, 204),
                    (222, 272), (201, 320), (212, 374), (191, 428)], 16)

# hull outline in the launch's own box, x 0..1 stern to bow, half-breadth 0..1
HULL_HB = [(0.0, 0.70), (0.045, 0.86), (0.20, 0.96), (0.42, 1.0), (0.63, 0.94),
           (0.79, 0.76), (0.91, 0.48), (1.0, 0.13)]


def hull(scale_x=1.0, scale_y=1.0, x0=0.0):
    top = [(x0 + x * scale_x, 0.5 - hb * 0.49 * scale_y) for x, hb in HULL_HB]
    bot = [(x, 1 - y) for x, y in reversed(top)]
    return top + bot


def box_pts(seq):
    return [[r2(x * 100), r2(y * 100)] for x, y in seq]


def bow_off(px):
    """Bow x minus px, as a braced expression."""
    return "{%s - %s * max(d, 0) - %s * max(min(d, 0), -40)}" % (
        X(MARK - px), round(SCALE / PW * 100, 4), round(0.35 / PW * 100, 4))


GO, SLOW, STOP, BACK = "{d <= 100}", "{d > 100 || d <= 15}", "{d > 15 || d < -15}", "{d >= -15}"

# ---------------------------------------------------------------- classes
classes = {
    "paper": {"background-color": PAPER, "gradient-to": PAPER_EDGE, "gradient-shape": "radial",
              "fill-grain": 4, "fill-seed": 5, "fill-dither": True,
              "shadow-y": 3, "shadow-blur": "2mm", "shadow-opacity": 75},
    "hair": {"stroke-color": INK, "stroke-width": 1},
    "blue": {"stroke-color": BLUE, "stroke-width": 1},
    "pencil": {"stroke-color": "#5f7f9b", "stroke-width": 2},
    "mag": {"stroke-color": MAGENTA, "stroke-width": 1},
    "cap": {"font": "caption", "color": INK},
    "capg": {"font": "caption", "color": GRAPHITE},
    "snd": {"font": "caption", "color": SOUNDING},
    "wall": {"background-color": LAND, "fill-pattern": "lines", "fill-angle": 45, "fill-pitch": 5,
             "fill-level": 28, "fill-color": INK, "border-width": 1, "border-color": INK},
    "grad_h": {"background-color": PAPER, "fill-pattern": "lines", "fill-angle": 90, "fill-pitch": 22,
               "fill-level": 50, "fill-color": INK, "border-width": 1, "border-color": INK},
    "grad_v": {"background-color": PAPER, "fill-pattern": "lines", "fill-angle": 0, "fill-pitch": 22,
               "fill-level": 50, "fill-color": INK, "border-width": 1, "border-color": INK},
    "dot": {"background-color": INK, "border-radius": 4, "opacity": 55},
    "ink": {"background-color": INK, "border-radius": 60},
    "fender_hit": {"background-color": RED},
    "void": {"background-color": LAND, "border-radius": 2, "opacity": 80},
    "rope": {"stroke-color": HEMP, "stroke-width": "0.45mm"},
    "slack": {"stroke-color": HEMP, "stroke-width": "0.3mm"},
    "strain": {"stroke-color": RED, "stroke-width": 2},
    "mark": {"stroke-color": RED, "stroke-width": 1},
    "wake": {"stroke-color": "#3f7a96", "stroke-width": 1},
    "w_come": {"stroke-color": GRAPHITE, "stroke-width": 2,
               "when": {"wide": {"stroke-width": 3}}},
    "w_slow": {"stroke-color": INK, "stroke-width": 3,
               "when": {"regular": {"stroke-width": 4}, "wide": {"stroke-width": 7}}},
    "w_stamp": {"stroke-color": RED, "stroke-width": 6,
                "when": {"regular": {"stroke-width": 8}, "wide": {"stroke-width": 12}}},
    "w_frame": {"stroke-color": RED, "stroke-width": 2,
                "when": {"wide": {"stroke-width": 4}}},
    "w_frame2": {"stroke-color": RED, "stroke-width": 1},
    "word": {"width": "22mm", "height": "9.1mm",
             "when": {"regular": {"width": "32mm", "height": "13.2mm"},
                      "wide": {"width": "57mm", "height": "23.6mm"}}},
    "ttl": {"font": "body", "color": INK, "when": {"wide": {"font": "title"}}},
    "fig": {"font": "numeral", "color": INK, "text-align": "end",
            "when": {"wide": {"font": "display"}}},
}


# ---------------------------------------------------------------- the printed chart
def static_ground():
    kids = []
    # shoal water: everything landward of the first contour (the land is printed over it)
    kids.append({"type": "polygon", "points": pts(CONTOUR1 + [(PW, PH), (PW, 0)]), "fill-color": SHOAL})
    kids.append({"type": "line", "class": "blue", "points": pts(CONTOUR1)})
    kids.append({"type": "line", "class": "blue", "points": pts(CONTOUR2)})
    bank = [(118 + (54 + 5 * math.sin(3 * a)) * math.cos(a), 151 + (17 + 3 * math.cos(2 * a)) * math.sin(a))
            for a in (math.radians(k * 24) for k in range(15))]
    kids.append({"type": "polygon", "points": pts(bank), "fill-color": SHOAL,
                 "stroke-color": BLUE, "stroke-width": 1})
    land = COAST_UP + [(BX0, BY0), (BX1, BY0), (BX1, BY1), (BX0, BY1)] + COAST_LO + [(PW, PH), (PW, 0)]
    assert len(land) <= 16, len(land)
    kids.append({"type": "polygon", "points": pts(land), "fill-color": LAND,
                 "stroke-color": INK, "stroke-width": 1})
    # sand stipple: one repeat per shore segment, dense at the water and thinning inland
    seed = 3
    for shore in (COAST_UP, COAST_LO):
        for (xa, ya), (xb, yb) in zip(shore, shore[1:]):
            seed += 10
            kids.append({"type": "repeat", "count": 14, "children": [{
                "type": "box", "class": "dot", "width": 2, "height": 2,
                "at": {"x": "{%s + %s * rand(i * 7 + %d) + %s * rand(i * 13 + %d) * rand(i * 3 + %d)}" % (
                    X(xa + 5), X(xb - xa), seed, X(46), seed + 1, seed + 2),
                    "y": "{%s + %s * rand(i * 7 + %d)}" % (Y(ya), Y(yb - ya), seed)}}]})
    return {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%", "children": kids}


def walls():
    out = []
    for x0, y0, x1, y1 in ((BX0, BY0 - WALL, BX1 + WALL, BY0), (BX0, BY1, BX1 + WALL, BY1 + WALL),
                           (BX1, BY0 - WALL, BX1 + WALL, BY1 + WALL)):
        out.append({"type": "box", "class": "wall", "at": P((x0 + x1) / 2, (y0 + y1) / 2),
                    "width": W(x1 - x0), "height": H(y1 - y0)})
    # the dead-slow water inside the 1 m limit, hatched while the launch is in it
    x1m = MARK - 100 * SCALE
    out.append({"type": "box", "at": P((x1m + BX1) / 2, CL), "width": W(BX1 - x1m), "height": H(BY1 - BY0 - 2),
                "background-color": SHOAL, "fill-pattern": "lines", "fill-angle": 135, "fill-pitch": 9,
                "fill-level": 10, "fill-color": MAGENTA, "hidden": SLOW})
    # distance lines across the dock: 2 m in graphite, the 1 m limit in magenta
    for cm, col in ((200, GRAPHITE), (100, MAGENTA)):
        out.append({"type": "box", "at": P(MARK - cm * SCALE, CL), "width": 2, "height": H(BY1 - BY0 - 2),
                    "background-color": SHOAL, "fill-pattern": "lines", "fill-angle": 0, "fill-pitch": 8,
                    "fill-level": 55, "fill-color": col})
    # pierheads with their lights: red to port, green to starboard
    for y, col in ((BY0 - WALL / 2, PORT), (BY1 + WALL / 2, STARBOARD)):
        out.append({"type": "box", "at": P(BX0, y), "width": W(20), "height": H(20), "background-color": PAPER,
                    "border-width": 1, "border-color": INK, "border-radius": 60,
                    "children": [{"type": "box", "at": [50, 50], "width": "45%", "height": "45%",
                                  "background-color": col, "border-radius": 60}]})
    return out


def static_lines():
    kids = [{"type": "line", "class": "hair", "points": pts([(0, CL), (MARK, CL)])}]
    x3 = MARK - 300 * SCALE
    kids.append({"type": "line", "class": "hair", "points": pts([(x3, CL - 8), (x3, CL + 8)])})
    # the mark she stops at: a red line across the dock at the fender face, a triangle on each quay
    kids.append({"type": "line", "class": "mark", "points": pts([(MARK, BY0 + 9), (MARK, BY1 - 9)])})
    for y, t in ((BY0, 11), (BY1, -11)):
        kids.append({"type": "polygon", "fill-color": RED,
                     "points": pts([(MARK - 6, y), (MARK + 6, y), (MARK, y + t)])})
    return {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%", "children": kids}


def berth():
    """The berth: the launch's own outline at d = 0, dashed in blue pencil; gone while she lies in it."""
    kids = []
    out = [(MARK - VL + x * VL, CL - VB / 2 + y * VB) for x, y in hull()]
    out.append(out[0])
    for (xa, ya), (xb, yb) in zip(out, out[1:]):
        n = max(1, int(round(math.hypot(xb - xa, yb - ya) / 20.0)))
        for k in range(n):
            a, b = (k + 0.2) / n, (k + 0.8) / n
            kids.append({"type": "line", "class": "pencil",
                         "points": pts([(xa + (xb - xa) * a, ya + (yb - ya) * a),
                                        (xa + (xb - xa) * b, ya + (yb - ya) * b)])})
    return {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%",
            "hidden": "{d <= 15 && d >= -15}", "children": kids}


def rose():
    c = MAGENTA
    kids = [{"type": "box", "at": [50, 50], "width": "92%", "height": "92%", "border-width": 1,
             "border-color": c, "border-radius": 256},
            {"type": "box", "at": [50, 50], "width": "66%", "height": "66%", "border-width": 1,
             "border-color": c, "border-radius": 256}]
    for off in (0, 10, 20):
        kids.append({"type": "line", "class": "mag", "at": [50, 50], "width": "100%", "height": "100%",
                     "ticks": {"count": 12, "from": 270 + off, "to": 270 + off,
                               "inner": 42 if off else 39.5, "outer": 46}})
    star, halves = [], []
    for k in range(16):
        a = math.radians(k * 22.5 - 90)
        rad = 8 if k % 2 else (23 if k % 4 else (46 if k == 0 else 40))
        star.append((50 + rad * math.cos(a), 50 + rad * math.sin(a)))
    for k in range(0, 16, 2):
        halves.append({"type": "polygon", "fill-color": c,
                       "points": [[r2(star[k][0]), r2(star[k][1])], [50, 50],
                                  [r2(star[k + 1][0]), r2(star[k + 1][1])]]})
    shapes = {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%", "children": [
        {"type": "polygon", "fill-color": PAPER, "stroke-color": c, "stroke-width": 1,
         "points": [[r2(x), r2(y)] for x, y in star]}] + halves}
    return {"type": "box", "at": P(112, 322), "width": "14mm", "height": "14mm",
            "when": {"compact": {"hidden": True}, "wide": {"width": "28mm", "height": "28mm"}},
            "children": kids + [shapes]}


def print_labels():
    out = [{"type": "col", "at": P(136, 58), "width": W(230), "align": "start", "gap": 3,
            "when": {"compact": {"hidden": True}},
            "children": [{"type": "label", "class": "capg", "text": "P I L O T ' S   C H A R T"},
                         {"type": "label", "class": "ttl", "text": "Garage Harbour"},
                         {"type": "box", "width": "100%", "height": 1, "background-color": INK},
                         {"type": "label", "class": "capg", "text": "Berth No 1 · distances in cm",
                          "hidden": True, "when": {"wide": {"hidden": False}}}]}]
    wide = {"hidden": True, "when": {"wide": {"hidden": False}}}
    out.append(dict({"type": "label", "class": "capg", "at": P(92, CL - 11), "text": "Leading line 090°"}, **wide))
    for txt, x, y in (("16", 38, 122), ("7", 118, 151), ("13", 190, 122), ("12", 50, 258), ("9", 252, 126),
                      ("8", 244, 322), ("5", 304, 52), ("4", 300, 396)):
        out.append(dict({"type": "label", "class": "snd", "at": P(x, y), "text": txt}, **wide))
    for cm in (300, 200, 100):
        x = MARK - cm * SCALE
        at = P(x, CL + 18) if cm == 300 else P(x - 15, BY1 - 12)
        out.append({"type": "label", "class": "cap", "at": at, "text": "%d m" % (cm // 100),
                    "when": {"compact": {"hidden": True}}})
    return out


# ---------------------------------------------------------------- what moves
def dynamic():
    kids = []
    # bollards and the two outer fenders: fixed, drawn here so they stand on the quay walls
    for x in (640, 446):
        for y in (BY0, BY1):
            kids.append({"type": "box", "class": "ink", "at": P(x, y), "width": 8, "height": 8})
    for y in (CL - 38, CL + 38):
        kids.append({"type": "box", "class": "ink", "at": P(BX1 - 9, y), "width": W(18), "height": H(26)})
    # wake: two arms that leave the shoulders and open astern, only while she has way on (d > 100)
    bw = "%s - %s * max(d, 0)" % (X(MARK), round(SCALE / PW * 100, 4))
    lw = "min(%s + min(max(d - 100, 0), 200) * %s, %s - %s * max(d, 0))" % (
        X(46), round(0.5 / PW * 100, 4), X(MARK - 64), round(SCALE / PW * 100, 4))
    for s in (-1, 1):
        kids.append({"type": "line", "class": "wake", "hidden": GO,
                     "points": [["{%s - %s}" % (bw, X(60)), Y(CL + s * 22)],
                                ["{%s - %s - %s}" % (bw, X(60), lw),
                                 "{%s %s %s * %s}" % (Y(CL + s * 22), "+" if s > 0 else "-",
                                                      round(0.26 * PW / PH, 4), lw)]]})
        # and the screw's wash, a shorter pair that opens behind the transom
        kids.append({"type": "line", "class": "wake", "hidden": GO,
                     "points": [["{%s - %s}" % (bw, X(150)), Y(CL + s * 6)],
                                ["{max(%s - %s - 0.75 * %s, 0.4)}" % (bw, X(150), lw),
                                 "{%s %s %s * %s}" % (Y(CL + s * 6), "+" if s > 0 else "-",
                                                      round(0.2 * 0.75 * PW / PH, 4), lw)]]})
    # bow lines thrown and hanging slack (slow), then all four taut (stop)
    for s in (-1, 1):
        ax, ay = 42.0, CL + s * 20
        bx, by = 640.0, CL + s * 75
        sl = []
        for k in range(7):
            t = k / 6.0
            sag = math.sin(math.pi * t)
            xe = "{%s - %s * max(d, 0)}" % (r2((1 - t) * X(MARK - ax) + t * X(bx) - X(9) * sag),
                                             round((1 - t) * SCALE / PW * 100, 4))
            sl.append([xe if t < 1 else X(bx), Y(ay + (by - ay) * t + s * 6 * sag)])
        kids.append({"type": "line", "class": "slack", "hidden": SLOW, "points": sl})
        kids.append({"type": "line", "class": "rope", "hidden": STOP,
                     "points": [[bow_off(ax), Y(ay)], P(bx, by)]})
        kids.append({"type": "line", "class": "rope", "hidden": STOP,
                     "points": [[bow_off(178), Y(CL + s * 27)], P(446, by)]})
    # the launch
    at = {"x": bow_off(VL / 2), "y": Y(CL)}
    vb = {"at": at, "width": W(VL), "height": H(VB)}
    kids.append(dict({"type": "polygon", "points": box_pts(hull()), "fill-color": INK,
                      "shadow-x": 2, "shadow-y": 3, "shadow-blur": 5, "shadow-opacity": 40}, **vb))
    kids.append(dict({"type": "polygon", "points": box_pts(hull(0.905, 0.80, 0.04)), "fill-color": DECK}, **vb))
    house = [(0.27, 0.29), (0.30, 0.25), (0.53, 0.25), (0.565, 0.33), (0.565, 0.67), (0.53, 0.75),
             (0.30, 0.75), (0.27, 0.71)]
    kids.append(dict({"type": "polygon", "points": box_pts(house), "fill-color": INK}, **vb))
    roof = [(0.305, 0.33), (0.455, 0.33), (0.455, 0.67), (0.305, 0.67)]
    kids.append(dict({"type": "polygon", "points": box_pts(roof), "fill-color": "#30405a"}, **vb))
    light = [(0.49, 0.33), (0.535, 0.36), (0.535, 0.64), (0.49, 0.67)]
    kids.append(dict({"type": "polygon", "points": box_pts(light), "fill-color": DECK}, **vb))
    for y0, y1, col in ((17, 23, PORT), (77, 83, STARBOARD)):
        kids.append(dict({"type": "polygon", "fill-color": col,
                          "points": [[43, y0], [47, y0], [47, y1], [43, y1]]}, **vb))
    kids.append(dict({"type": "line", "class": "hair", "points": [[9, 50], [24, 50]]}, **vb))
    kids.append(dict({"type": "line", "class": "hair", "points": [[60, 50], [86, 50]]}, **vb))
    # the middle fender takes the bow: it flattens and reddens once she is past the mark
    fw = "(%s + %s * max(min(d, 0), -40))" % (X(18), round(0.35 / PW * 100, 4))
    kids.append({"type": "box", "class": ["ink", "{d < -15 ? 'fender_hit' : ''}"],
                 "at": {"x": "{%s - %s / 2}" % (X(BX1), fw), "y": Y(CL)},
                 "width": "{%s * 1%%}" % fw,
                 "height": "{(%s - %s * max(min(d, 0), -40)) * 1%%}" % (Y(26), round(0.3 / PH * 100, 4))})
    for s in (-1, 1):
        for x0, y0, x1, y1 in ((647, 18, 637, 29), (654, 23, 648, 37)):
            kids.append({"type": "line", "class": "strain", "hidden": BACK,
                         "points": pts([(x0, CL + s * y0), (x1, CL + s * y1)])})
    return {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%",
            "binding": {"d": {"$": "d", "ease": "follow"}}, "children": kids}


# ---------------------------------------------------------------- the pilot's lettering
GLYPH = {
    "C": (0.72, [ellipse_arc(0.37, 0.5, 0.37, 0.5, 50, 310, 16)]),
    "O": (0.76, [ellipse_arc(0.38, 0.5, 0.38, 0.5, 0, 180, 12), ellipse_arc(0.38, 0.5, 0.38, 0.5, 180, 360, 12)]),
    "M": (0.84, [[(0, 1), (0, 0), (0.42, 0.62), (0.84, 0), (0.84, 1)]]),
    "E": (0.54, [[(0.54, 0), (0, 0), (0, 1), (0.54, 1)], [(0, 0.5), (0.44, 0.5)]]),
    "S": (0.54, [ellipse_arc(0.27, 0.25, 0.27, 0.25, 325, 90, 12), ellipse_arc(0.27, 0.75, 0.27, 0.25, 270, 505, 12)]),
    "L": (0.50, [[(0, 0), (0, 1), (0.5, 1)]]),
    "W": (1.04, [[(0, 0), (0.26, 1), (0.52, 0.3), (0.78, 1), (1.04, 0)]]),
    "T": (0.66, [[(0, 0), (0.66, 0)], [(0.33, 0), (0.33, 1)]]),
    "P": (0.52, [[(0, 1), (0, 0)] + ellipse_arc(0.25, 0.27, 0.27, 0.27, 270, 450, 10) + [(0, 0.54)]]),
    "B": (0.54, [[(0, 0.48), (0, 0)] + ellipse_arc(0.24, 0.24, 0.25, 0.24, 270, 450, 9) + [(0, 0.48)],
                 [(0, 0.48), (0, 1)] + ellipse_arc(0.26, 0.74, 0.28, 0.26, 450, 270, 9) + [(0, 0.48)]]),
    "A": (0.84, [[(0, 1), (0.42, 0), (0.84, 1)], [(0.16, 0.66), (0.68, 0.66)]]),
    "K": (0.60, [[(0, 0), (0, 1)], [(0.58, 0), (0, 0.6)], [(0.2, 0.42), (0.6, 1)]]),
}

GW, GH = 300.0, 124.0           # the word's box in px on the 800x480 board (57 x 23.6 mm)


def word(text, cls, cap, gap, hidden, turn=0.0, frame=None, cx=GW / 2):
    """A word in the lettering-guide alphabet as lines in a shapes group of fixed aspect."""
    total = sum(GLYPH[ch][0] for ch in text) * cap + gap * cap * (len(text) - 1)
    x = cx - total / 2
    y = GH / 2 - cap / 2
    ca, sa = math.cos(math.radians(turn)), math.sin(math.radians(turn))

    def tr(px, py):
        dx, dy = px - GW / 2, py - GH / 2
        return [r2((GW / 2 + dx * ca - dy * sa) / GW * 100), r2((GH / 2 + dx * sa + dy * ca) / GH * 100)]

    kids = []
    for ch in text:
        wid, strokes = GLYPH[ch]
        for st in strokes:
            assert len(st) <= 16, (ch, len(st))
            kids.append({"type": "line", "class": cls, "points": [tr(x + px * cap, y + py * cap) for px, py in st]})
        x += (wid + gap) * cap
    for cls2, path in (frame or []):
        for k in range(0, len(path) - 1, 15):
            kids.append({"type": "line", "class": cls2, "points": [tr(px, py) for px, py in path[k:k + 16]]})
    if frame:
        # a rubber stamp never inks evenly: small voids where the land shows through
        for count, wid, seed in ((26, 2, 1), (12, 3, 51)):
            kids.append({"type": "repeat", "count": count, "children": [{
                "type": "box", "class": "void", "width": wid, "height": 2,
                "at": {"x": "{9 + 82 * rand(i * 7 + %d)}" % seed, "y": "{18 + 64 * rand(i * 11 + %d)}" % (seed + 1)}}]})
    return {"type": "shapes", "class": "word", "at": P(552, 360), "hidden": hidden, "children": kids}


def round_rect(x0, y0, x1, y1, rad):
    path = []
    for cx, cy, a in ((x1 - rad, y0 + rad, 270), (x1 - rad, y1 - rad, 0), (x0 + rad, y1 - rad, 90),
                      (x0 + rad, y0 + rad, 180)):
        path += ellipse_arc(cx, cy, rad, rad, a, a + 90, 4)
    return path + [path[0]]


def words():
    stop_frame = [("w_frame", round_rect(8, 14, GW - 8, GH - 14, 12)),
                  ("w_frame2", round_rect(13.5, 19.5, GW - 13.5, GH - 19.5, 8))]
    # BACK sits in a signpost that points astern
    y0, y1, tip, sh = 14, GH - 14, 8, 58
    post = [(GW - 20, y0)] + ellipse_arc(GW - 20, y0 + 12, 12, 12, 270, 360, 4)[1:] + \
        ellipse_arc(GW - 20, y1 - 12, 12, 12, 0, 90, 4) + [(sh, y1), (tip, GH / 2), (sh, y0), (GW - 20, y0)]
    return [word("COME", "w_come", 54, 0.50, GO),
            word("SLOW", "w_slow", 56, 0.44, SLOW),
            word("STOP", "w_stamp", 54, 0.42, STOP, turn=-4, frame=stop_frame),
            word("BACK", "w_stamp", 50, 0.42, BACK, turn=-4, frame=[("w_frame", post)], cx=GW / 2 + 20)]


def figure():
    caps = []
    for hid, txt in ((GO, "to the mark · way on"), (SLOW, "to the mark · lines ready"),
                     (STOP, "on the mark · made fast"), (BACK, "past the mark · fender pressed")):
        caps.append({"type": "label", "class": "capg", "text": txt, "hidden": hid})
    return {"type": "col", "at": P(564, 60), "width": W(344), "align": "end", "gap": 2, "children": [
        {"type": "row", "width": "fill", "align": "end", "justify": "end", "gap": "1mm", "children": [
            {"type": "label", "class": "fig", "text": "{fixed(abs(d), 0)}", "reserve": "400"},
            {"type": "label", "font": "body", "color": GRAPHITE, "text": "cm", "margin-bottom": 6}]},
        {"type": "col", "align": "end", "when": {"compact": {"hidden": True}}, "children": caps}]}


def build_doc():
    lamp = {"type": "box", "at": P(612, CL), "width": W(PH), "height": "100%",
            "background-color": LAMP, "background-opacity": 45, "fill-glow": 100}
    plate = {"type": "box", "at": [50, 50], "width": "96.14%", "height": "93.45%",
             "border-width": 1, "border-color": INK,
             "children": [static_ground(), lamp] + walls() + [static_lines(), berth(), rose()] + print_labels()
             + [dynamic()] + words() + [figure()]}
    bands = []
    for cls, at, w, h in (("grad_h", [50, 2.55], "96.14%", "1.3%"), ("grad_h", [50, 97.45], "96.14%", "1.3%"),
                          ("grad_v", [1.42, 50], "0.78%", "93.45%"), ("grad_v", [98.58, 50], "0.78%", "93.45%")):
        bands.append({"type": "box", "class": cls, "at": at, "width": w, "height": h})
    sheet = {"type": "box", "class": "paper", "width": "fill", "height": "fill",
             "children": [{"type": "box", "at": [50, 50], "width": "98.2%", "height": "96.9%",
                           "border-width": 2, "border-color": INK}] + bands + [plate]}
    return tidy({
        "lumilang": 1, "id": "parking_chart",
        "_doc": "d is the distance to the stop line in cm: above 0 still to go, below 0 past the line.",
        "classes": classes,
        "root": {"type": "col", "width": "fill", "height": "fill", "padding": "1mm",
                 "when": {"regular": {"padding": "2mm"}}, "background-color": "bg",
                 "while": [{"state": "{d < -15}", "repeat": -1, "duration": 450,
                            "background-color": "danger"}],
                 "children": [sheet]}})


if __name__ == "__main__":
    sys.exit(parking(__file__, build_doc))
