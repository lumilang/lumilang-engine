#!/usr/bin/env python3
"""Generate parking_gauge.lumi.json - a garage parking aid as one machined
dashboard instrument: a needle climbing a scale toward a bay between two posts,
a ruby lamp that lights when the car is on the mark, an odometer window and a
word plate.

One state key, `d`, the distance to the stop line in cm (above 0 still to go,
below 0 past it). All geometry is in reference pixels of a square stage that is
680 px on the 800x480 board; children are placed in percent of its content, so the
instrument scales with the one box.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import tidy  # noqa: E402
from _parking import parking  # noqa: E402

G = 680.0

# nickel ladder, ruby, glass: art inside the picture, the same in both themes
N_HI, N_LT, N_MID, N_LO, N_DK, N_BLK = "#f6f1e7", "#d2ccc0", "#9a948a", "#5c5750", "#2b2926", "#141312"
WHITE = "#ffffff"

R_BEZEL = 298      # outer edge of the bezel
R_BAND = 288       # turned band; outside it the fluted grip ring
R_CHAM = 276       # inner chamfer
R_GAP = 272
R_DIAL = 270
R_LINE = 246       # the scale line
R_PAINT0, R_PAINT1 = 250, 266   # painted bands: stripes and the red arc
R_NUM = 181
R_TIP = 242
R_JEWEL = 280


def p(px):
    return round(px / G * 100, 2)


def xy(deg, r, t=0.0):
    """Point at radius r on the bearing deg (clockwise from straight up), t px along the tangent."""
    a = math.radians(deg)
    x = 50 + (r * math.sin(a) + t * math.cos(a)) / G * 100
    y = 50 - (r * math.cos(a) - t * math.sin(a)) / G * 100
    return [round(x, 2), round(y, 2)]


def angle(d):
    return (1.3 * min(max(-15 - d, 0), 36) - 0.5 * min(max(d, -15), 100)
            - 0.3 * min(max(d - 100, 0), 100) - 0.2 * min(max(d - 200, 0), 200))


ANGLE = ("{1.3 * clamp(-15 - dn, 0, 36) - 0.5 * clamp(dn, -15, 100)"
         " - 0.3 * clamp(dn - 100, 0, 100) - 0.2 * clamp(dn - 200, 0, 200)}")


def disc(r, at=(50, 50), **paint):
    n = {"type": "box", "at": list(at), "width": f"{p(2 * r)}%", "height": f"{p(2 * r)}%",
         "border-radius": "60mm"}
    n.update(paint)
    return n


def conic(a, b):
    return {"background-color": a, "gradient-via": b, "gradient-via-at": 50, "gradient-to": a,
            "gradient-shape": "conic", "fill-dither": True}


def spread(start, end, count=8):
    return [start + (end - start) * step / (count - 1) for step in range(count)]


def band(inner, outer, angles):
    return [xy(angle, outer) for angle in angles] + [xy(angle, inner) for angle in reversed(angles)]


def tick(deg, r0, r1, hw, cls="ink"):
    return {"type": "polygon", "class": cls,
            "points": [xy(deg, r1, -hw), xy(deg, r1, hw), xy(deg, r0, hw), xy(deg, r0, -hw)]}


def screw(x, y, turn):
    return {"type": "box", "at": [x, y], "width": "3.4mm", "height": "3.4mm", "border-radius": "60mm",
            "background-color": N_LT, "gradient-to": N_LO, "gradient-shape": "radial", "fill-dither": True,
            "border-width": 1, "border-color": N_BLK,
            "shadow-x": 1, "shadow-y": 2, "shadow-blur": 4, "shadow-opacity": 70,
            "children": [
                {"type": "box", "at": [36, 30], "width": "60%", "height": "60%",
                 "background-color": WHITE, "fill-glow": 100, "background-opacity": 60},
                {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": [
                    {"type": "line", "points": [[20, 59], [80, 59]], "rotate": turn,
                     "stroke-color": N_HI, "stroke-width": 1, "opacity": 55},
                    {"type": "line", "points": [[17, 50], [83, 50]], "rotate": turn,
                     "stroke-color": N_BLK, "stroke-width": 2, "opacity": 90}]}]}


classes = {
    "ink": {"fill-color": "fg"},
    "haz": {"fill-color": "warn", "opacity": 38},
    "haz_on": {"fill-color": "warn"},
    "red": {"fill-color": "danger", "opacity": 38},
    "red_on": {"fill-color": "danger"},
    "n_lit": {"fill-color": "fg"},
    "n_dark": {"fill-color": "muted"},
    "num": {"font": "title", "color": "fg", "when": {"wide": {"font": "numeral"}}},
    "dig": {"font": "title", "color": "fg",
            "when": {"regular": {"font": "numeral"}, "wide": {"font": "numeral"}}},
    "small": {"font": "caption", "color": "muted"},
    "well": {"background-color": "bg", "border-width": 1, "border-color": "#050505", "border-radius": 3,
             "shadow-x": 1, "shadow-y": 1, "shadow-blur": 1, "shadow-color": "muted", "shadow-opacity": 55},
    "odo": {"width": 68, "height": 40,
            "when": {"regular": {"width": 104, "height": 60}, "wide": {"width": 104, "height": 60}}},
    "drum": {"width": 19, "height": 32, "border-radius": 2,
             "background-color": "bg", "gradient-via": "surface-3", "gradient-via-at": 50,
             "gradient-to": "bg", "gradient-direction": "to-bottom", "fill-dither": True,
             "when": {"regular": {"width": 30, "height": 52}, "wide": {"width": 30, "height": 52}}},
    "flag": {"width": 126, "height": 30,
             "when": {"regular": {"width": 186, "height": 44}, "wide": {"width": 190, "height": 46}}},
    "fend": {"width": 18, "height": 22, "border-radius": 1,
             "when": {"regular": {"width": 28, "height": 36}, "wide": {"width": 30, "height": 38}}},
    "word": {"font": "label", "color": "fg",
             "when": {"regular": {"font": "title"}, "wide": {"font": "title"}}},
    "word_q": {"font": "label", "color": "muted",
               "when": {"regular": {"font": "title"}, "wide": {"font": "title"}}},
    "lens_lit": {"background-color": "#fff1d6", "gradient-via": "#ff4133", "gradient-via-at": 55,
                 "gradient-to": "#c0141a", "gradient-shape": "radial", "fill-dither": True,
                 "fill-pattern": "spokes", "fill-count": 12, "fill-color": WHITE, "fill-alpha": 16,
                 "border-radius": "60mm",
                 "shadow-color": "danger", "shadow-blur": 34, "shadow-spread": 10, "shadow-opacity": 100,
                 "when": {"regular": {"shadow-blur": 48, "shadow-spread": 14},
                          "wide": {"shadow-blur": 64, "shadow-spread": 22}}},
}

# ---- the scale: print and paint on the enamel ------------------------------------------------
scale = []
# the scale line, broken at the bay
for angles in (spread(-120, -45, 15) + spread(-45, -8.3)[1:], spread(8.3, 55)):
    scale.append({"type": "polygon", "class": "ink", "points": band(R_LINE - 1, R_LINE + 1, angles)})
# far scale: a tick every half metre, whole metres long
for d in range(400, 99, -25):
    if d % 100 == 0:
        scale.append(tick(angle(d), 219, R_LINE, 2.5))
    elif d % 50 == 0:
        scale.append(tick(angle(d), 229, R_LINE, 1.5))
    else:
        scale.append(tick(angle(d), 236, R_LINE, 1.0))
# the last metre: a tick every 10 cm, 50 cm longer
for d in range(90, 19, -10):
    scale.append(tick(angle(d), 226 if d == 50 else 234, R_LINE, 1.75 if d == 50 else 1.25))
# past the bay
for d in (-20, -30, -40, -50):
    scale.append(tick(angle(d), 234, R_LINE, 1.25))
# the bay: two posts and the mark between them
scale.append(tick(-7.5, 212, 268, 4))
scale.append(tick(7.5, 212, 268, 4))
# paint: sixteen hazard stripes over the last metre, one arc past the bay
y0, y1 = 50 - p(R_PAINT1), 50 - p(R_PAINT0)
scale.append({"type": "repeat", "count": 16, "children": [
    {"type": "polygon", "class": "haz",
     "points": [[round(50 - p(7), 2), round(y0, 2)], [round(50 - p(0.5), 2), round(y0, 2)],
                [round(50 + p(7), 2), round(y1, 2)], [round(50 + p(0.5), 2), round(y1, 2)]],
     "rotate": "{-48.6 + i * 2.6}"}]})
scale.append({"type": "polygon", "class": "{d < -15 ? 'red_on' : 'red'}",
              "points": band(R_PAINT0, R_PAINT1, spread(8.6, 55))})
# the lit stripes: the same sixteen at full strength, in a box of their own shown through the last metre
lit_pts = []
for i in range(16):
    a = -48.6 + i * 2.6
    lit_pts.append([xy(a, R_PAINT1, -7), xy(a, R_PAINT1, -0.5), xy(a, R_PAINT0, 7), xy(a, R_PAINT0, 0.5)])
xs = [q[0] for poly in lit_pts for q in poly]
ys = [q[1] for poly in lit_pts for q in poly]
bx0, bx1, by0, by1 = min(xs) - 0.2, max(xs) + 0.2, min(ys) - 0.2, max(ys) + 0.2
bw, bh = bx1 - bx0, by1 - by0
lit = {"type": "box", "at": [round((bx0 + bx1) / 2, 2), round((by0 + by1) / 2, 2)],
       "width": f"{round(bw, 2)}%", "height": f"{round(bh, 2)}%", "padding": 0,
       "hidden": "{d > 100 || d <= 15}",
       "children": [{"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%", "children": [
           {"type": "polygon", "class": "haz_on",
            "points": [[round((q[0] - bx0) / bw * 100, 2), round((q[1] - by0) / bh * 100, 2)] for q in poly]}
           for poly in lit_pts]}]}
# rest pins
for a in (-124.5, 59.5):
    scale.append({"type": "box", "at": xy(a, 244), "width": f"{p(9)}%", "height": f"{p(9)}%",
                  "border-radius": "60mm", "background-color": N_LT, "border-width": 1,
                  "border-color": N_BLK})
# numerals and the one line of small print
for d, txt in ((400, "4"), (300, "3"), (200, "2"), (100, "1")):
    scale.append({"type": "label", "class": "num", "text": txt, "at": xy(angle(d), R_NUM)})
scale.append({"type": "label", "class": "small", "text": "METRES", "at": xy(-62, 126)})

# ---- needle -----------------------------------------------------------------------------------
tip = 50 - p(R_TIP)
side = [(0.42, 50 - p(R_TIP - 11)), (1.6, 50.0), (1.25, 53.0), (2.0, 55.6), (2.0, 57.1), (1.2, 58.5)]
end = 58.8
left = [[50, round(tip, 2)]] + [[round(50 - w, 2), round(y, 2)] for w, y in side] + [[50, end]]
right = [[50, round(tip, 2)]] + [[round(50 + w, 2), round(y, 2)] for w, y in side] + [[50, end]]
rim = ([[50, round(tip - 0.35, 2)]]
       + [[round(50 + w + 0.2, 2), round(y, 2)] for w, y in side]
       + [[50, end + 0.25]]
       + [[round(50 - w - 0.2, 2), round(y, 2)] for w, y in reversed(side)])
needle = {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%",
          "binding": {"dn": {"$": "d", "ease": "follow"}},
          "children": [
              {"type": "polygon", "points": rim, "rotate": ANGLE, "fill-color": "bg",
               "shadow-x": 7, "shadow-y": 10, "shadow-blur": 8, "shadow-opacity": 75},
              {"type": "polygon", "points": left, "rotate": ANGLE,
               "class": "{d < 90 ? 'n_lit' : 'n_dark'}"},
              {"type": "polygon", "points": right, "rotate": ANGLE,
               "class": "{d < 90 ? 'n_dark' : 'n_lit'}"}]}

# ---- hub --------------------------------------------------------------------------------------
hub = [
    disc(32, **conic(N_HI, N_LO), **{"border-width": 1, "border-color": N_BLK,
                                      "shadow-x": 3, "shadow-y": 5, "shadow-blur": 9, "shadow-opacity": 65}),
    disc(25, **conic(N_LT, N_MID), **{"fill-pattern": "rings", "fill-color": WHITE, "fill-alpha": 10,
                                       "fill-pitch": 2, "fill-level": 50, "fill-jitter": 100}),
    disc(11, **{"background-color": N_DK, "gradient-to": N_LT, "gradient-direction": "to-bottom",
                "fill-dither": True, "border-width": 1, "border-color": N_LO}),
    disc(7, **{"background-color": N_LO, "gradient-to": N_MID, "gradient-direction": "to-bottom",
               "fill-dither": True}),
    {"type": "box", "at": [50, round(50 - p(19), 2)], "width": f"{p(18)}%", "height": f"{p(18)}%",
     "background-color": WHITE, "fill-glow": 100, "background-opacity": 60},
]

# ---- windows ----------------------------------------------------------------------------------
def digit(k):
    div = "" if k == 0 else f" / {10 ** k}"
    inner = f"abs(d){div}"
    return {"type": "box", "class": "drum", "children": [
        {"type": "label", "class": "dig", "at": [50, 50], "reserve": "0",
         "text": "{wrap(floor(" + inner + "), 10)}"}]}


odo = {"type": "col", "at": [round(50 + p(150), 2), 51.4], "gap": 4, "align": "center", "children": [
    {"type": "box", "class": ["well", "odo"], "children": [
        {"type": "row", "at": [50, 50], "gap": 2, "align": "center", "justify": "center",
         "children": [digit(2), digit(1), digit(0)]},
        {"type": "polygon", "at": [50, 50], "width": "100%", "height": "100%",
         "points": [[2, 4], [98, 4], [98, 40], [2, 50]], "fill-color": WHITE, "opacity": 5},
        {"type": "polygon", "at": [50, 50], "width": "100%", "height": "100%",
         "points": [[21, 3], [28, 3], [14, 97], [7, 97]], "fill-color": WHITE, "opacity": 5},
        {"type": "polygon", "at": [50, 50], "width": "100%", "height": "100%",
         "points": [[23, 3], [26, 3], [12, 97], [9, 97]], "fill-color": WHITE, "opacity": 6}]},
    {"type": "label", "class": "small", "reserve": "CM TO GO",
     "text": "{d < 0 ? 'CM OVER' : 'CM TO GO'}"}]}


def plate(hidden, end, word, cls="word"):
    return {"type": "row", "at": [50, 50], "width": "100%", "height": "100%", "padding": 3, "gap": 0,
            "align": "center", "justify": "space-between", "hidden": hidden, "border-radius": 2,
            "background-color": "surface-1" if cls == "word_q" else "surface-3",
            "children": [dict(end), {"type": "label", "class": cls, "text": word}, dict(end)]}


def tri(points, color):
    return {"type": "polygon", "class": "fend", "points": points, "fill-color": color}


HATCH = {"type": "box", "class": "fend", "background-color": "bg", "fill-pattern": "lines",
         "fill-angle": 45, "fill-color": "warn", "fill-pitch": 8, "fill-level": 50}
OCT = [[32.1, 15.8], [67.9, 15.8], [93.3, 35.8], [93.3, 64.2], [67.9, 84.2], [32.1, 84.2],
       [6.7, 64.2], [6.7, 35.8]]
flag = {"type": "box", "class": ["well", "flag"], "at": [50, round(50 + p(104), 2)], "children": [
    plate("{d <= 100}", tri([[50, 20], [90, 80], [10, 80]], "muted"), "FORWARD", "word_q"),
    plate("{d > 100 || d <= 15}", HATCH, "SLOW"),
    plate("{d > 15 || d < -15}", tri(OCT, "danger"), "STOP"),
    plate("{d >= -15}", tri([[10, 20], [90, 20], [50, 80]], "danger"), "BACK UP"),
    {"type": "polygon", "at": [50, 50], "width": "100%", "height": "100%",
     "points": [[1, 4], [99, 4], [99, 38], [1, 50]], "fill-color": WHITE, "opacity": 5}]}

# ---- jewel lamp -------------------------------------------------------------------------------
jy = round(50 - p(R_JEWEL), 2)
JS = 52.0  # lens box in reference px


def lens_xy(deg, r):
    a = math.radians(deg)
    return [round(50 + r * math.sin(a) / JS * 100, 2), round(50 - r * math.cos(a) / JS * 100, 2)]


catch = ([lens_xy(-80 + 62 * k / 6, 22) for k in range(7)]
         + [lens_xy(-18 - 62 * k / 6, 22 - 4.2 * math.sin(math.pi * k / 6)) for k in range(1, 6)])
jewel = [
    disc(34.5, at=(50, jy), **conic(N_HI, N_LO), **{"border-width": 1, "border-color": N_BLK,
                                                     "shadow-x": 2, "shadow-y": 4, "shadow-blur": 7,
                                                     "shadow-opacity": 70}),
    disc(29.5, at=(50, jy), **conic(N_DK, N_LT)),
    disc(26, at=(50, jy), **{"background-color": "#7a1218", "gradient-to": "#26050a",
                             "gradient-shape": "radial", "fill-dither": True,
                             "fill-pattern": "spokes", "fill-count": 12, "fill-color": "#ff5a4d",
                             "fill-alpha": 14, "border-width": 1, "border-color": "#120304"}),
    {"type": "box", "class": "lens_lit", "at": [50, jy], "width": f"{p(JS)}%", "height": f"{p(JS)}%",
     "hidden": "{d > 15}",
     "while": [{"state": "{d < -15}", "repeat": -1, "duration": 420, "opacity": 20}]},
    {"type": "shapes", "at": [50, jy], "width": f"{p(JS)}%", "height": f"{p(JS)}%", "children": [
        {"type": "polygon", "points": catch, "fill-color": WHITE, "opacity": 38}]},
    {"type": "box", "at": [round(50 - p(8), 2), round(jy - p(9), 2)], "width": f"{p(16)}%",
     "height": f"{p(16)}%", "background-color": WHITE, "fill-glow": 100, "background-opacity": 70},
]

# ---- the instrument ---------------------------------------------------------------------------
# px past the dial the stage's clip keeps for the lit lamp's glow, its edge pixel included (UI-189)
HALO = {"compact": 29, "regular": 41, "wide": 54}


def staged(dial, size):
    return {"width": dial + 2 * HALO[size], "height": dial + 2 * HALO[size], "padding": HALO[size]}


stage = {"type": "box", "at": [50, 68], **staged(324, "compact"),
         "when": {"regular": staged(454, "regular"), "wide": staged(680, "wide")},
         "children": [
             disc(R_BEZEL + 1, **{"background-color": "#0b0a09", "shadow-x": 5, "shadow-y": 9,
                                   "shadow-blur": 22, "shadow-opacity": 75}),
             disc(R_BEZEL, **conic(N_HI, N_DK), **{"border-width": 1, "border-color": N_BLK,
                                                    "fill-pattern": "spokes", "fill-count": 128,
                                                    "fill-color": N_BLK, "fill-alpha": 34,
                                                    "fill-level": 50, "fill-blur": 50}),
             disc(R_BAND + 1, **{"background-color": N_BLK}),
             disc(R_BAND, **conic(N_LT, N_LO), **{"fill-pattern": "rings", "fill-color": N_DK,
                                                    "fill-alpha": 22, "fill-pitch": 2, "fill-level": 50,
                                                    "fill-jitter": 100, "fill-grain": 3}),
             {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%", "children": [
                 {"type": "polygon", "points": band(R_CHAM, R_BAND, spread(a0, a1)), "fill-color": "#000000",
                  "opacity": op}
                 for a0, a1, op in [(sgn * (130 - 8 * k), sgn * (46 + 8 * k), 6)
                                    for sgn in (-1, 1) for k in range(5)]]},
             disc(R_CHAM, **conic(N_DK, N_HI)),
             disc(R_GAP, **{"background-color": "#0d0c0b"}),
             disc(R_DIAL, **{"background-color": "bg"}),
             disc(207, **conic("surface-3", "surface-1"),
                  **{"fill-pattern": "rings", "fill-color": "fg", "fill-alpha": 6,
                          "fill-pitch": 3, "fill-level": 40,
                          "border-width": 1, "border-color": "outline"}),
             {"type": "shapes", "at": [50, 50], "width": "100%", "height": "100%", "children": scale},
             disc(R_DIAL, **{"background-opacity": 0, "border-width": 9, "border-color": "#000000",
                             "opacity": 20}),
             disc(R_DIAL, **{"background-opacity": 0, "border-width": 3, "border-color": "#000000",
                             "opacity": 45}),
             lit, odo, flag, needle, *hub, *jewel]}

doc = {
    "lumilang": 1,
    "id": "parking_gauge",
    "classes": classes,
    "root": {"type": "box", "width": "fill", "height": "fill", "padding": 0, "children": [
        {"type": "box", "at": [50, 50], "width": "100%", "height": "100%", "padding": 0,
         "background-color": "surface-1", "gradient-via": "surface-3", "gradient-via-at": 22,
         "gradient-to": "bg", "gradient-direction": "to-right", "fill-dither": True,
         "fill-grain": 4, "fill-seed": 7, "fill-pattern": "streaks", "fill-color": "muted",
         "fill-pitch": 2, "fill-level": 6, "fill-angle": 0,
         "children": [screw(4.4, 7.4, 28), screw(95.6, 7.4, -18), screw(4.4, 92.6, 62),
                      screw(95.6, 92.6, 8)]},
        stage]},
}


def build_doc():
    return tidy(doc)


if __name__ == "__main__":
    sys.exit(parking(__file__, build_doc))
