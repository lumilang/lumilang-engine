#!/usr/bin/env python3
"""Generate excavator_hokusai.lumi.json - an excavator's telemetry over a woodblock wave.

Boom, arm and bucket are posed by expressions of three angle keys, each a relative drag on a
handle at its joint; the readings and the example's name come from _art.py.
"""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402

# Design space: the static drawing was drawn in 480x247 px. The real scene box on
# 480x320 is 480x222 px (HR), and the machine is scaled by K about a ground anchor
# so the digging equipment has room to move. All kinematics run in real px (y down).
W, HD, HR = 480, 247, 222
K, AX, AY = 0.82, 137, 217


def real(x, y):
    y = y * HR / HD
    return (AX + (x - AX) * K, AY + (y - AY) * K)


def pct(x, y):
    return [round(x / W * 100, 2), round(y / HR * 100, 2)]


def px(x, y):
    return pct(*real(x, y))


def pxg(x, y):  # ground and dirt: unscaled, full width
    return pct(x, y * HR / HD)


def poly(cls, pts):
    return {"type": "polygon", "class": cls, "points": [px(x, y) for x, y in pts]}


def line(cls, pts):
    return {"type": "line", "class": cls, "points": [px(x, y) for x, y in pts]}


def rect(cls, cx, cy, w, h):
    return {"type": "box", "class": cls, "at": px(cx, cy),
            "width": f"{max(1, round(w * K / W * 100))}%", "height": f"{max(1, round(h * K / HD * 100))}%"}


# ---- kinematic chain --------------------------------------------------------
# State: boom_deg = boom (foot pin -> tip pin) above horizontal; arm_deg = angle at
# the boom tip between boom and arm (180 = straight on); bucket_deg = bucket curl
# relative to the arm (larger = more curled). Ranges below are what the drawing fits.
RANGES = {"boom_deg": (-10, 60), "arm_deg": (30, 150), "bucket_deg": (0, 130)}
BK_REF = 95  # bucket_deg of the reference drawing


def ang(p, q):
    return math.degrees(math.atan2(-(q[1] - p[1]), q[0] - p[0]))


def dist(p, q):
    return math.hypot(q[0] - p[0], q[1] - p[1])


F = real(284, 150)            # boom foot pin
T0 = real(396, 84)            # boom tip pin = arm pivot (reference pose)
K0 = real(436, 204)           # arm tip pin = bucket pivot (reference pose)
B0, LB = ang(F, T0), dist(F, T0)
A0, LA = ang(T0, K0), dist(T0, K0)
ARM_REF = (A0 - B0 - 180) % 360

# frame -> (angle bindings as written, function of state, offset added to a ref world angle)
FR = {
    "b": ("boom_deg", lambda s: s["boom_deg"], -B0),
    "a": ("boom_deg+arm_deg", lambda s: s["boom_deg"] + s["arm_deg"], 180 - A0),
    "k": ("boom_deg+arm_deg-bucket_deg", lambda s: s["boom_deg"] + s["arm_deg"] - s["bucket_deg"], 180 - A0 + BK_REF),
}


class P:
    """A point: constant (real px) + vectors r at ref world angle psi, one per moving frame."""
    def __init__(self, c, terms=None):
        self.c, self.t = c, dict(terms or {})

    def add(self, frame, r, psi):
        t = dict(self.t)
        if frame in t:  # same frame: add the vectors at their ref angles
            r0, p0 = t[frame]
            x = r0 * math.cos(math.radians(p0)) + r * math.cos(math.radians(psi))
            y = r0 * math.sin(math.radians(p0)) + r * math.sin(math.radians(psi))
            t[frame] = (math.hypot(x, y), math.degrees(math.atan2(y, x)))
            if t[frame][0] < 0.05:  # cancelled out (e.g. the same pivot on both ends)
                del t[frame]
        else:
            t[frame] = (r, psi)
        return P(self.c, t)

    def minus(self, o):
        q = P((self.c[0] - o.c[0], self.c[1] - o.c[1]), self.t)
        for f, (r, psi) in o.t.items():
            q = q.add(f, r, psi + 180)
        return q

    def theta(self, f, s):
        return FR[f][1](s) + FR[f][2] + self.t[f][1]

    def at(self, s):
        x, y = self.c
        for f, (r, _psi) in self.t.items():
            a = math.radians(self.theta(f, s))
            x += r * math.cos(a)
            y -= r * math.sin(a)
        return (x, y)

    def _terms(self, axis):
        out = []
        for f, (r, psi) in self.t.items():
            off = (FR[f][2] + psi + 180) % 360 - 180
            k = r * 100 / (W if axis == 0 else HR)
            fn = "cos" if axis == 0 else "sin"
            sign = "+" if axis == 0 else "-"
            out.append(f"{sign}{k:.1f}*{fn}({FR[f][0]}{off:+.0f})")
        return out

    def expr(self, axis):
        c = self.c[axis] * 100 / (W if axis == 0 else HR)
        e = f"{c:.1f}" + "".join(self._terms(axis))
        return e

    def xy(self):
        if not self.t:
            return pct(*self.c)
        return [{"expr": self.expr(0)}, {"expr": self.expr(1)}]


def boom_pt(x, y):
    p = real(x, y)
    return P(F).add("b", dist(F, p), ang(F, p))


T = boom_pt(396, 84)
Kp = T.add("a", LA, A0)


def arm_pt(x, y):
    p = real(x, y)
    return T.add("a", dist(T0, p), ang(T0, p))


def bkt_pt(x, y):
    p = real(x, y)
    return Kp.add("k", dist(K0, p), ang(K0, p))


def fixed_pt(x, y):
    return P(real(x, y))


def dpoly(cls, pts):
    return {"type": "polygon", "class": cls, "points": [p.xy() for p in pts]}


def dline(cls, pts):
    return {"type": "line", "class": cls, "points": [p.xy() for p in pts]}


ROT = {  # shapes `rotate` is clockwise on screen; frames turn counter-clockwise
    "b": lambda: f"{B0:.1f}-boom_deg",
    "a": lambda: f"{A0 - 180:.1f}-boom_deg-arm_deg",
    "k": lambda: f"{A0 - 180 - BK_REF:.1f}-boom_deg-arm_deg+bucket_deg",
}


def rigid(cls, frame, pts):
    """One polygon per rigid part: fixed points in its own box, the box centre
    follows the frame (`at`, 2 expressions) and `rotate` turns it (1 expression).
    Far cheaper than 2 expressions per corner."""
    rp = [real(*p) for p in pts]
    xs, ys = [p[0] for p in rp], [p[1] for p in rp]
    c = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2)
    wp = math.ceil((max(xs) - min(xs)) / W * 100) + 1   # whole percent, a little margin
    hp = math.ceil((max(ys) - min(ys)) / HR * 100) + 1
    bw, bh = wp * W / 100, hp * HR / 100
    local = [[round((x - c[0]) / bw * 100 + 50, 2), round((y - c[1]) / bh * 100 + 50, 2)] for x, y in rp]
    origin = {"b": P(F), "a": T, "k": Kp}[frame]
    piv = {"b": F, "a": T0, "k": K0}[frame]
    cp = origin.add(frame, dist(piv, c), ang(piv, c))
    xy = cp.xy()
    return {"type": "polygon", "class": cls, "points": local, "width": f"{wp}%", "height": f"{hp}%",
            "at": {"x": xy[0], "y": xy[1]}, "rotate": {"expr": ROT[frame]()}}


def dpin(cls, p, d):
    w = f"{max(1, round(d * K / W * 100))}%"
    h = f"{max(1, round(d * K / HD * 100))}%"
    xy = p.xy()
    return {"type": "box", "class": cls, "at": {"x": xy[0], "y": xy[1]}, "width": w, "height": h}


EXPRS = []


def cylinder(base, rod_end, barrel_cls, rod_cls):
    """Barrel anchored at base, fixed length; chrome rod from base to rod end."""
    d = rod_end.minus(base)  # two vectors in neighbouring frames (or ground + boom)
    gx, gy = d.c
    # |d|^2 depends on one joint only: fit P + Q*cos(key + e) numerically
    key = {"b": "boom_deg", "a": "arm_deg", "k": "bucket_deg"}[max(d.t, key="bak".index)]
    st = lambda v: dict({"boom_deg": 20, "arm_deg": 90, "bucket_deg": 90}, **{key: v})
    f = lambda v: sum(c * c for c in d.at(st(v)))
    vals = [f(v) for v in (0, 90, 180)]
    Pq = (vals[0] + vals[2]) / 2
    Qq = math.hypot(vals[0] - Pq, vals[1] - Pq)
    dd = math.degrees(math.atan2((Pq - vals[1]) / Qq, (vals[0] - Pq) / Qq))
    for v in (13, 77, 141):  # check the fit
        assert abs(f(v) - (Pq + Qq * math.cos(math.radians(v + dd)))) < 1, key
    lo, hi = RANGES[key]
    lens = [math.sqrt(f(v)) for v in range(lo, hi + 1)]
    L = 0.92 * min(lens)
    s = f"{L:.1f}/pow({Pq:.0f}{Qq:+.0f}*cos({key}{dd:+.0f}),0.5)"
    def eexpr(axis):
        terms = d._terms(axis)
        gc = d.c[axis] * 100 / (W if axis == 0 else HR)
        inner = (f"{gc:+.1f}" if (abs(gx) > 1e-6 or abs(gy) > 1e-6) else "") + "".join(terms)
        inner = inner.lstrip("+")
        return f"{base.expr(axis)}+({inner})*{s}"
    end = [{"expr": eexpr(0)}, {"expr": eexpr(1)}]
    for e in end:
        EXPRS.append(e["expr"])
        assert len(e["expr"]) <= 200, (len(e["expr"]), e["expr"])
    rod = {"type": "line", "class": rod_cls, "points": [base.xy(), rod_end.xy()]}
    barrel = {"type": "line", "class": barrel_cls, "points": [base.xy(), end]}
    info = (key, round(L, 1), round(min(lens), 1), round(max(lens), 1))
    return [rod, barrel], info


# ---- thresholds: (warn expr, alarm expr) per reading -----------------------
THR = {
    "coolant_c":   ("coolant_c > 102", "coolant_c > 105"),
    "eng_oil_bar": ("(eng_oil_bar < 2) * (eng_rpm > 1400)", "eng_oil_bar < 1"),
    "eng_rpm":     ("eng_rpm > 2150", None),
    "hyd_oil_c":   ("hyd_oil_c > 85", "hyd_oil_c > 95"),
    "p1_bar":      ("p1_bar > 340", "p1_bar > 360"),
    "p2_bar":      ("p2_bar > 340", "p2_bar > 360"),
    "pilot_bar":   ("(pilot_bar < 30) + (pilot_bar > 45)", "pilot_bar < 25"),
    "boom_bar":    ("boom_bar > 340", None),
    "arm_bar":     ("arm_bar > 340", None),
    "bucket_bar":  ("bucket_bar > 340", None),
    "fuel_pct":    ("fuel_pct < 15", "fuel_pct < 5"),
    "def_pct":     ("def_pct < 10", "def_pct < 3"),
    "batt_v":      ("(batt_v < 24) + (batt_v > 29.5)", "batt_v < 22"),
}


def conds(key, base, w, a):
    ww, aa = THR.get(key, (None, None))
    out = [base]
    if ww and w:
        out.append({"expr": f"{ww} > 0" if "+" in ww else ww, "then": w})
    if aa:
        out.append({"expr": aa, "then": a})
    return out


# ---- tags -----------------------------------------------------------------
# (id, key, name, unit, min, max, step, centre x, centre y [real scene px], leader end point)
STATIC_TAGS = [
    ("t_rpm", "eng_rpm", "Engine", "rpm", 0, 2500, 10, 42, 17, (118, 133)),
    ("t_eoil", "eng_oil_bar", "Engine oil", "bar", 0, 10, 0.1, 127, 17, (145, 131)),
    ("t_hoil", "hyd_oil_c", "Hyd oil", "°C", 0, 130, 1, 206, 17, (201, 101)),
    ("t_cool", "coolant_c", "Coolant", "°C", 0, 130, 1, 37, 75, (102, 138)),
    ("t_pil", "pilot_bar", "Pilot", "bar", 0, 60, 1, 37, 115, (112, 170)),
    ("t_p1", "p1_bar", "Pump P1", "bar", 0, 400, 1, 37, 155, (112, 178)),
    ("t_p2", "p2_bar", "Pump P2", "bar", 0, 400, 1, 37, 195, (112, 186)),
]
# cylinder tags: fixed boxes in the right column; leader ends follow the head-side
# port at the cylinder base (filled in below, once the chain exists)
CYL_TAGS = [
    ("t_arm", "arm_bar", "Arm cyl", "bar", 0, 400, 1, 440, 40),
    ("t_bkt", "bucket_bar", "Bucket cyl", "bar", 0, 400, 1, 440, 79),
    ("t_boom", "boom_bar", "Boom cyl", "bar", 0, 400, 1, 286, 17),
]


def tag(tid, key, name, unit, lo, hi, step):
    return {
        "type": "col", "id": tid, "class": conds(key, "tag", "tag_w", "tag_a"),
        "width": 80 if key == "eng_rpm" else 72, "height": 36, "gap": 0, "align": "start", "justify": "center",
        "children": [
            {"type": "row", "gap": "0.6mm", "align": "end", "children": [
                {"type": "label", "id": tid + "_v", "class": conds(key, "val", None, "val_a"),
                 "text": {"$": key, "min": lo, "max": hi, "step": step}},
                {"type": "label", "class": "unit", "text": unit}]},
            {"type": "label", "class": "name", "text": name}]}


# ---- the machine ----------------------------------------------------------
# ---- Hokusai scenery (real scene px, 480 x 222) ----------------------------
def rp(cls, pts):  # polygon in real scene px
    return {"type": "polygon", "class": cls, "points": [pct(x, y) for x, y in pts]}


def rbox(cls, x, y, w, h):  # box in real scene px (centre, size)
    return {"type": "box", "class": cls, "at": pct(x, y),
            "width": f"{max(1, round(w / W * 100))}%", "height": f"{max(1, round(h / HR * 100))}%"}


def wv(pts, sx=4.7, x0=480, y0=98, sy=1.2):  # the house print's Great Wave (scene %), mirrored to curl left
    return [(x0 - x * sx, y0 + y * sy) for x, y in pts]


def ln(cls, pts):
    return {"type": "line", "class": cls, "points": [pct(*p) for p in pts]}


WAVE = [(0, 100), (0, 30), (4, 19), (10, 12), (17, 8.5), (23, 9.5), (27.5, 13.5), (28.5, 19), (25.5, 16.5),
        (21.5, 16), (17, 19.5), (14, 27), (12, 40), (12.5, 55), (16, 66), (20, 100)]
BAND = [(12, 40), (14, 27), (17, 20.5), (21, 17.5), (18.5, 23), (16.5, 31), (15.5, 44), (16.5, 58), (14, 52)]
CREST = [(6, 15), (11, 10.5), (17, 7.5), (23, 8), (27.5, 11.5), (29.5, 17), (29, 21.5), (27, 17.5), (25.8, 19.8),
         (24.5, 15), (22.3, 17.8), (20.8, 13.3), (18.5, 16.5), (16.3, 12.3), (13, 15.5), (10, 14.5)]
small = dict(sx=2.2, x0=330, y0=168, sy=0.5)   # a far wave on the horizon, as in the print
scenery = [
    # bokashi: a Prussian band fading down the sky
    rbox("bokashi", 240, 6, 480, 12), rbox("bokashi2", 240, 15, 480, 6),
    # Fuji, small and pale beyond the machine, darker flank, snow cap in jagged teeth
    rp("fuji", [(40, 128), (112, 74), (124, 64), (140, 64), (152, 74), (228, 128)]),
    rp("fuji2", [(140, 64), (152, 74), (228, 128), (160, 128), (146, 90)]),
    rp("snow", [(112, 74), (124, 64), (140, 64), (152, 74), (146, 79), (139, 73), (133, 80), (126, 73), (119, 79)]),
    # banded clouds; the low band is the mist at Fuji's foot
    rbox("cloud", 92, 46, 96, 7), rbox("cloud2", 150, 54, 74, 6), rbox("cloud", 300, 40, 70, 6),
    rbox("cloud", 120, 118, 170, 9), rbox("cloud2", 200, 125, 120, 7),
    # sand shore under the tracks with the sea running in from the right
    rbox("sand", 170, 219, 350, 8),
    rp("sea", [(300, 222), (330, 212), (380, 208), (480, 206), (480, 222)]),
    # far wave on the horizon
    rp("wave", wv(WAVE, **small)), rp("foam", wv(CREST, **small)),
    # the Great Wave at the right edge: the bucket digs into its foot
    rp("wave", wv(WAVE)),
    rp("wave2", wv(BAND)),
    rp("foam", wv(CREST)),
    ln("foamln", wv([(2, 40), (5, 30), (10, 22), (15, 17)])),
    ln("foamln", wv([(3, 62), (6, 50), (10, 38)])),
    ln("foamln", wv([(5, 85), (8, 74), (12, 64)])),
    ln("foamln2", [(310, 215), (340, 211), (370, 213)]),
    rbox("spray", *wv([(30.5, 9)])[0], 5, 5), rbox("spray", *wv([(32.5, 14)])[0], 4, 4),
    rbox("spray", *wv([(29, 4)])[0], 4, 4), rbox("spray", *wv([(25, 3.5)])[0], 3, 3),
    rbox("spray", *wv([(34, 6)])[0], 3, 3),
]

machine_a = [  # undercarriage, body
    rect("track", 200, 222, 216, 34),
    rect("trackin", 200, 221, 168, 16),
    rect("wheel", 110, 222, 26, 26),
    rect("wheel", 290, 222, 24, 24),
    rect("roller", 152, 230, 9, 9), rect("roller", 184, 230, 9, 9),
    rect("roller", 216, 230, 9, 9), rect("roller", 248, 230, 9, 9),
    rect("swing", 200, 201, 124, 8),
    rect("cw", 88, 170, 46, 54),
    rect("body", 200, 175, 210, 44),
    poly("hood", [(100, 153), (100, 137), (110, 130), (186, 130), (186, 153)]),
    rect("dark", 160, 123, 6, 16),
    rect("tank", 201, 128, 28, 50),
    rect("hatch", 126, 178, 44, 28),
    # one polyline each instead of three separate strokes
    line("louvre", [(108, 170), (144, 170), (144, 178), (108, 178), (108, 186), (144, 186)]),
    rect("pin", 284, 150, 7, 7),
]
machine_b = [  # cab
    poly("cabc", [(217, 153), (217, 80), (256, 76), (283, 112), (283, 153)]),
    poly("glass", [(224, 146), (224, 87), (253, 83), (275, 114), (275, 146)]),
    line("frame", [(250, 84), (250, 146)]),
]

# moving equipment, in its own frames
boom_base, boom_rod = fixed_pt(290, 193), boom_pt(338, 104)
arm_base, arm_rod = boom_pt(322, 79), arm_pt(394, 60)
bkt_base, bkt_rod = arm_pt(414, 72), bkt_pt(449, 186)
cyl_boom, i_boom = cylinder(boom_base, boom_rod, "barrel", "rod")
cyl_arm, i_arm = cylinder(arm_base, arm_rod, "barrel", "rod")
cyl_bkt, i_bkt = cylinder(bkt_base, bkt_rod, "barrel_s", "rod_s")
CYL_INFO = [i_boom, i_arm, i_bkt]

equip = [
    rigid("steel", "b", [(276, 154), (292, 163), (352, 86), (398, 94), (401, 74), (346, 51), (270, 140)]),
    *cyl_boom,
    rigid("steel", "a", [(389, 60), (410, 55), (443, 197), (430, 207), (392, 98)]),
    *cyl_arm,
    rigid("bucket", "k", [(428, 198), (458, 190), (473, 210), (463, 233), (441, 240), (412, 242), (419, 236), (425, 220)]),
    *cyl_bkt,
]
for p in [T, Kp]:  # main joints only; cylinder ends are capped by the lines
    equip.append(dpin("pin", p, 7))

leaders = []
for *_, cx, cy, end in STATIC_TAGS:
    # from the tag centre: the opaque tag hides its own part of the line
    leaders.append({"type": "line", "class": "lead", "points": [pct(cx, cy), px(*end)]})
    leaders.append(rect("dot", end[0], end[1], 6, 6))
for (*_, cx, cy), port in zip(CYL_TAGS, [arm_base, bkt_base, boom_base]):
    leaders.append({"type": "line", "class": "lead", "points": [pct(cx, cy), port.xy()]})
    if not port.t:  # a fixed port gets a dot; on moving ones the barrel end marks it
        leaders.append(dpin("dot", port, 6))

scene_children = [
    {"type": "shapes", "id": "print", "width": "100%", "height": "100%", "at": [50, 50], "children": scenery},
    {"type": "shapes", "id": "mach_a", "width": "100%", "height": "100%", "at": [50, 50], "children": machine_a},
    {"type": "shapes", "id": "mach_b", "width": "100%", "height": "100%", "at": [50, 50], "children": machine_b},
    {"type": "shapes", "id": "equip", "width": "100%", "height": "100%", "at": [50, 50], "children": equip},
    {"type": "shapes", "id": "leads", "width": "100%", "height": "100%", "at": [50, 50], "children": leaders},
]
# ---- drag: each part turns about its own pivot -------------------------------
# A relative polar drag on a big square box centred on the part's pivot keeps the grabbed point under the finger;
# a 7 mm handle child takes the press, handles kept >= 9.5 mm apart in every reachable pose.
DRAG_W = 160                       # box width, % of the scene: 768 px on 480x320
DRAG_H = round(DRAG_W * W / HR, 2)  # the same px tall: square on 480x320
GRAB_MM, PXMM = 7, 165 / 25.4      # handle box (the 7 mm floor); 480x320 is 165 dpi
DRAGS = [  # id, key, frame, pivot, handle (mm from pivot, ref angle), direction, verb
    ("drag_boom", "boom_deg", "b", P(F), (13, B0 + 25), "counter_clockwise", "boom.set"),
    ("drag_arm", "arm_deg", "a", T, (6, A0 + 15), "counter_clockwise", "arm.set"),
    ("drag_bkt", "bucket_deg", "k", Kp, (3, -110), "clockwise", "bucket.set"),
]


# Where a grip's centre may go, in % of the scene: 3.5 mm in from each edge on 480x320 (466x219 px, 165 dpi),
# so a 7 mm grip is never cut off at the scene's edge (the bucket's, digging at the floor or at full reach).
GRIP_IN = {"x": (5, 95), "y": (11, 89)}


def local(frame, pivot, r_px, psi):
    """A point turning with `frame`, r_px from the box centre (the pivot), in % of the drag box,
    clamped so the grip stays inside the scene: the scene's bounds, moved into the box by the pivot's place."""
    off = (FR[frame][2] + psi + 180) % 360 - 180
    out = {}
    for axis, size, fn, sign in (("x", DRAG_W, "cos", "+"), ("y", DRAG_H, "sin", "-")):
        k = r_px / ((W if axis == "x" else HR) * size / 100) * 100
        here = pivot.expr(0 if axis == "x" else 1)
        lo, hi = (f"{50 + edge * 100 / size:.2f}-({here})*{100 / size:.4f}" for edge in GRIP_IN[axis])
        out[axis] = {"expr": f"clamp(50{sign}{k:.2f}*{fn}({FR[frame][0]}{off:+.1f}),{lo},{hi})"}
    return out


DRAG_NODES = []
for did, key, frame, pivot, (r_mm, psi), direction, verb in DRAGS:
    lo, hi = RANGES[key]
    xy = pivot.xy()
    DRAG_NODES.append({
        "type": "box", "id": did, "width": {"expr": f"{DRAG_W}%"}, "height": {"expr": f"{DRAG_H}%"},
        "at": {"x": xy[0], "y": xy[1]} if pivot.t else xy,
        "hit": {"shape": "poly", "points": [[0, 0], [15, 0], [0, 15]]},
        "drag": {"mode": "relative", "slop": 0, "min_radius": 1,
                 "angle": {"set": key, "min": lo, "max": hi, "step": 1, "direction": direction,
                           "min_angle": 0, "max_angle": hi - lo}},
        "on": {"drag_end": verb},
        "children": [{"type": "box", "id": did + "_h", "width": f"{GRAB_MM}mm", "height": f"{GRAB_MM}mm",
                      "at": local(frame, pivot, r_mm * PXMM, psi), "class": "grip", "on": {"tap": {"set": {"grab": key}}},
                      "note": "folded, the boom, arm and bucket sit closer than 9 mm, so their grips come within 2 mm; "
                              "each rides its own part, and a press drags only the part it lands on",
                      "children": [{"type": "box", "class": "handle", "width": "5mm", "height": "5mm"}]}]})


def handle_pt(i):
    did, key, frame, pivot, (r_mm, psi), *_ = DRAGS[i]
    return pivot.add(frame, r_mm * PXMM, psi)


for tid, key, name, unit, lo, hi, step, cx, cy, *_ in STATIC_TAGS + CYL_TAGS:
    t = tag(tid, key, name, unit, lo, hi, step)
    t["at"] = pct(cx, cy)
    scene_children.append(t)

scene_children += DRAG_NODES  # on top: a handle is never under a tag

def chunks(exprs, cls):
    out, cur = [], []
    for e in exprs:
        cand = cur + [f"({e})"]
        import re
        keys = set(re.findall(r"[a-z_][a-z0-9_]*", " ".join(cand)))
        if (len(" + ".join(cand) + " > 0") > 195 or len(keys) > 8) and cur:
            out.append(cur); cur = [f"({e})"]
        else:
            cur = cand
    out.append(cur)
    return [{"expr": " + ".join(c) + " > 0", "then": cls} for c in out]


WARNS = [w for w, _ in THR.values() if w]
ALARMS = [a for _, a in THR.values() if a]


def foot(fid, key, name, unit, lo, hi, step):
    return {"type": "row", "id": fid, "gap": "0.8mm", "align": "center", "children": [
        {"type": "label", "class": "fname", "text": name},
        {"type": "label", "id": fid + "_v", "class": conds(key, "fval", "fval_w", "fval_a"),
         "text": {"$": key, "min": lo, "max": hi, "step": step}},
        {"type": "label", "class": "unit", "text": unit}]}


# ---- palette: Hokusai woodblock (shared with the r5-hokusai house print) ------
PAPER = "#f1e4c6"; PAPER_HI = "#f8efd9"; PRUSSIAN = "#1f3f6e"; INDIGO = "#22304f"; MIDBLUE = "#4f77a3"
PALEBLUE = "#a9bfd3"; FOAM = "#fbf7ec"; VERMILION = "#b8352a"; ROOF = "#3a4660"; ROOF2 = "#2b344a"
STONE = "#9a9584"; SAND = "#d9c08e"; CLOUD = "#f6ead0"; CLOUD_EDGE = "#e3cfa6"; WOOD2 = "#6b4128"
Y = "#dba940"; Y2 = "#c08a35"; Y3 = "#a8732a"     # orpiment yellow, two shades darker for shadow planes
WARN = "#9a6512"                                    # dark ochre: warn band behind cream text
doc = {
    "lumilang": 1, "id": "excavator",
    "classes": {
        "page": {"background_color": PAPER},
        "hero": {"background_color": PRUSSIAN, "border_color": INDIGO, "border_width": 2, "padding": "1mm"},
        "hero_w": {"background_color": WARN},
        "hero_a": {"background_color": VERMILION, "border_color": "#7d1d16"},
        "htxt": {"font": "title", "color": FOAM},
        "print": {"background_color": PALEBLUE, "gradient_to": PAPER, "gradient_direction": "to_bottom",
                  "border_color": INDIGO, "border_width": 2},
        # reading cartouches: paper slip, Prussian rule; warn: ochre slip, thick ochre rule;
        # alarm: thick vermilion rule and the value stamped as a vermilion seal
        "tag": {"background_color": PAPER_HI, "border_color": PRUSSIAN, "border_width": 1, "padding": "0.5mm"},
        "tag_w": {"background_color": "#f3d58e", "border_color": WARN, "border_width": 2},
        "tag_a": {"background_color": PAPER_HI, "border_color": VERMILION, "border_width": 2},
        "val": {"font": "body", "color": INDIGO},
        "val_a": {"color": FOAM, "background_color": VERMILION, "background_opacity": 100},
        "unit": {"font": "caption", "color": PRUSSIAN},
        "name": {"font": "caption", "color": PRUSSIAN},
        "fname": {"font": "caption", "color": PRUSSIAN},
        "fval": {"font": "label", "color": INDIGO},
        "fval_w": {"color": WARN},
        "fval_a": {"color": VERMILION},
        "foot": {"background_color": PAPER_HI, "border_color": PRUSSIAN, "border_width": 1, "padding": "0.6mm"},
        # print scenery
        "fuji": {"fill_color": "#7f9cbd", "stroke_color": PRUSSIAN, "stroke_width": 1},
        "snow": {"fill_color": FOAM},
        "cloud": {"background_color": CLOUD, "border_radius": "3mm"},
        "cloud2": {"background_color": CLOUD_EDGE, "border_radius": "3mm"},
        "sand": {"background_color": SAND},
        "wave": {"fill_color": PRUSSIAN, "stroke_color": INDIGO, "stroke_width": 2},
        "wave2": {"fill_color": MIDBLUE},
        "foam": {"fill_color": FOAM, "stroke_color": PRUSSIAN, "stroke_width": 1},
        "foamln": {"stroke_color": PALEBLUE, "stroke_width": 2},
        "foamln2": {"stroke_color": FOAM, "stroke_width": 2},
        "fuji2": {"fill_color": "#5b7aa0"},
        "sea": {"fill_color": PRUSSIAN},
        "bokashi": {"background_color": PRUSSIAN, "opacity": 55},
        "bokashi2": {"background_color": PRUSSIAN, "opacity": 25},
        "spray": {"background_color": FOAM, "border_radius": "1mm"},
        # machine: flat orpiment planes, bold indigo outlines
        "track": {"background_color": INDIGO, "border_radius": "3mm"},
        "trackin": {"background_color": ROOF, "border_radius": "1mm"},
        "wheel": {"background_color": STONE, "border_radius": "3mm"},
        "roller": {"background_color": STONE, "border_radius": "1mm"},
        "swing": {"background_color": INDIGO},
        "cw": {"background_color": ROOF2, "border_radius": "2mm"},
        "body": {"background_color": Y, "border_radius": "0.5mm"},
        "hood": {"fill_color": Y2, "stroke_color": INDIGO, "stroke_width": 2},
        "tank": {"background_color": Y3, "border_radius": "0.5mm"},
        "dark": {"background_color": INDIGO},
        "hatch": {"background_color": Y2, "border_radius": "0.5mm"},
        "louvre": {"stroke_color": WOOD2, "stroke_width": 2},
        "cabc": {"fill_color": Y, "stroke_color": INDIGO, "stroke_width": 2},
        "glass": {"fill_color": PALEBLUE},
        "frame": {"stroke_color": Y, "stroke_width": 3},
        "steel": {"fill_color": Y, "stroke_color": INDIGO, "stroke_width": 2},
        "bucket": {"fill_color": Y2, "stroke_color": INDIGO, "stroke_width": 2},
        "barrel": {"stroke_color": INDIGO, "stroke_width": 8},
        "rod": {"stroke_color": MIDBLUE, "stroke_width": 4},
        "barrel_s": {"stroke_color": INDIGO, "stroke_width": 6},
        "rod_s": {"stroke_color": MIDBLUE, "stroke_width": 3},
        "pin": {"background_color": INDIGO, "border_radius": "1mm"},
        "lead": {"stroke_color": INDIGO, "stroke_width": 1},
        "handle": {"border_color": VERMILION, "border_width": 2, "border_radius": "2.5mm",
                   "background_color": VERMILION, "background_opacity": 0,
                   "while": [{"state": "dragging", "background_opacity": 35},
                             {"state": "pressed", "background_opacity": 35}]},
        "dot": {"background_color": INDIGO, "border_radius": "1mm"},
        "grip": {"background_color": VERMILION, "background_opacity": 0, "border_radius": "4mm",
                 "while": [{"state": "pressed", "background_opacity": 20}]},
    },
    "root": {
        "type": "col", "width": "fill", "height": "fill", "class": "page",
        "padding": "1mm", "gap": "1mm",
        "children": [
            {"type": "row", "id": "hero", "width": "fill", "height": "6.5mm", "align": "center", "gap": "1.5mm",
             "class": ["hero"] + chunks(WARNS, "hero_w") + chunks(ALARMS, "hero_a"),
             "children": [
                 {"type": "label", "id": "hero_txt", "width": "fill", "text_overflow": "ellipsis", "max_lines": 1,
                  "class": "htxt",
                  "text": {"$": "status_text"}},
             ]},
            {"type": "box", "id": "scene", "class": "print", "width": "fill", "height": "fill", "children": scene_children},
            {"type": "row", "id": "footer", "class": "foot", "width": "fill", "height": "4.6mm",
             "align": "center", "justify": "space_between", "children": [
                 foot("f_fuel", "fuel_pct", "Fuel", "%", 0, 100, 1),
                 foot("f_def", "def_pct", "DEF", "%", 0, 100, 1),
                 foot("f_batt", "batt_v", "Battery", "V", 0, 32, 0.1),
                 foot("f_hrs", "hours", "Hours", "h", 0, 99999, 1),
             ]},
        ],
    },
}

_used = set()
def _cls(o):
    if isinstance(o, dict):
        c = o.get("class")
        for x in (c if isinstance(c, list) else [c]):
            if x: _used.add(x if isinstance(x, str) else x["then"])
        for v in o.values(): _cls(v)
    elif isinstance(o, list):
        for v in o: _cls(v)
_cls(doc["root"])
assert _used <= set(doc["classes"]), _used - set(doc["classes"])
doc["classes"] = {k: v for k, v in doc["classes"].items() if k in _used}  # unused classes cost heap

__name__ == "__main__" and sys.exit(_art.excavator(__file__, lambda: doc))
