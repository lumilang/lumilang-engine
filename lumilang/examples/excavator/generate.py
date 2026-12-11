#!/usr/bin/env python3
"""Generate excavator.lumi.json - a crawler excavator's diagnostic screen.

A side view of the machine in four `shapes` groups, each reading a
value-first tag at the point it is measured, joined to it by a leader. Every
tag, the status bar and the footer turn amber or red through conditional
classes over the reading itself; the status line's words come from the
sender.

The boom, arm and bucket stand where three joint angles in state put them,
and a drag handle on each writes its angle on the panel. A rigid part is one
polygon in its own box, its centre placed by `at` and turned by `rotate`,
both expressions of the chain; a pin or a cylinder end is a point written as
cos/sin terms. A cylinder's barrel keeps its length and its rod runs from
the barrel's base to the pin it pushes.

The drawing was made in a 480x247 box; the real scene box on 480x320 is
480x222 (HR), and the machine is scaled by K about a ground anchor so the
equipment has room to move. All kinematics run in real px, y down.
"""
import math
import re
import sys
from functools import partial
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc, pick, read  # noqa: E402

W, HD, HR = 480, 247, 222
K, AX, AY = 0.82, 137, 217


def real(x, y):
    y = y * HR / HD
    return (AX + (x - AX) * K, AY + (y - AY) * K)


def pct(x, y):
    return [round(x / W * 100, 2), round(y / HR * 100, 2)]


def px(x, y):
    return pct(*real(x, y))


def pxg(x, y):
    """Ground and dirt: unscaled, the full width."""
    return pct(x, y * HR / HD)


def look(look_, node):
    """`node` drawn by a class name, or by its own `style` when no other node shares the look."""
    return {**node, ("style" if isinstance(look_, dict) else "class"): look_}


def poly(look_, pts):
    return look(look_, {"type": "polygon", "points": [px(x, y) for x, y in pts]})


def line(look_, pts):
    return poly(look_, pts) | {"type": "line"}


def size(d, h=None):
    return {"width": f"{max(1, round(d * K / W * 100))}%", "height": f"{max(1, round((h or d) * K / HD * 100))}%"}


def rect(look_, cx, cy, w, h):
    return look(look_, {"type": "box", "at": px(cx, cy), **size(w, h)})


# ---- the kinematic chain ----------------------------------------------------
# boom_deg: foot pin to tip pin, above horizontal; arm_deg: the angle at the boom tip between boom and
# arm (180 straight on); bucket_deg: the bucket's curl against the arm. The ranges the drawing fits:
RANGES = {"boom_deg": (-10, 60), "arm_deg": (30, 150), "bucket_deg": (0, 130)}
BK_REF = 95   # bucket_deg of the reference drawing


def ang(p, q):
    return math.degrees(math.atan2(-(q[1] - p[1]), q[0] - p[0]))


def dist(p, q):
    return math.hypot(q[0] - p[0], q[1] - p[1])


F = real(284, 150)    # boom foot pin
T0 = real(396, 84)    # boom tip pin, the arm's pivot, in the reference pose
K0 = real(436, 204)   # arm tip pin, the bucket's pivot, in the reference pose
B0 = ang(F, T0)
A0, LA = ang(T0, K0), dist(T0, K0)

# frame: (its world angle as the document writes it, the same in Python, the offset onto a reference angle)
FR = {
    "b": ("boom_deg", lambda s: s["boom_deg"], -B0),
    "a": ("boom_deg+arm_deg", lambda s: s["boom_deg"] + s["arm_deg"], 180 - A0),
    "k": ("boom_deg+arm_deg-bucket_deg", lambda s: s["boom_deg"] + s["arm_deg"] - s["bucket_deg"],
          180 - A0 + BK_REF),
}


class P:
    """A point: a constant (real px) plus one vector per moving frame, at its reference world angle."""

    def __init__(self, c, terms=None):
        self.c, self.t = c, dict(terms or {})

    def add(self, frame, r, psi):
        t = dict(self.t)
        if frame in t:
            r0, p0 = t[frame]
            x = r0 * math.cos(math.radians(p0)) + r * math.cos(math.radians(psi))
            y = r0 * math.sin(math.radians(p0)) + r * math.sin(math.radians(psi))
            t[frame] = (math.hypot(x, y), math.degrees(math.atan2(y, x)))
            if t[frame][0] < 0.05:   # cancelled out: the same pivot on both ends
                del t[frame]
        else:
            t[frame] = (r, psi)
        return P(self.c, t)

    def minus(self, o):
        q = P((self.c[0] - o.c[0], self.c[1] - o.c[1]), self.t)
        for f, (r, psi) in o.t.items():
            q = q.add(f, r, psi + 180)
        return q

    def at(self, s):
        x, y = self.c
        for f, (r, psi) in self.t.items():
            a = math.radians(FR[f][1](s) + FR[f][2] + psi)
            x += r * math.cos(a)
            y -= r * math.sin(a)
        return (x, y)

    def terms(self, axis):
        out = []
        for f, (r, psi) in self.t.items():
            off = (FR[f][2] + psi + 180) % 360 - 180
            k = r * 100 / (W if axis == 0 else HR)
            out.append(f"{'+' if axis == 0 else '-'}{k:.1f}*{'cos' if axis == 0 else 'sin'}({FR[f][0]}{off:+.0f})")
        return out

    def expr(self, axis):
        return f"{self.c[axis] * 100 / (W if axis == 0 else HR):.1f}" + "".join(self.terms(axis))

    def xy(self):
        if not self.t:
            return pct(*self.c)
        return [calc(self.expr(0)), calc(self.expr(1))]


def ride(pivot, frame, ref, x, y):
    """The drawing's point (x, y), carried by `frame` about `pivot`, which sits at `ref` in the drawing."""
    p = real(x, y)
    return pivot.add(frame, dist(ref, p), ang(ref, p))


boom_pt = partial(ride, P(F), "b", F)
TIP = boom_pt(396, 84)
KNUCKLE = TIP.add("a", LA, A0)
arm_pt = partial(ride, TIP, "a", T0)
bkt_pt = partial(ride, KNUCKLE, "k", K0)


# `rotate` on a shape turns clockwise on screen; a frame turns counter-clockwise.
ROT = {"b": f"{B0:.1f}-boom_deg", "a": f"{A0 - 180:.1f}-boom_deg-arm_deg",
       "k": f"{A0 - 180 - BK_REF:.1f}-boom_deg-arm_deg+bucket_deg"}
FRAMES = {"b": (P(F), F), "a": (TIP, T0), "k": (KNUCKLE, K0)}


def rigid(look_, frame, pts):
    """One rigid part: its corners fixed in its own box, the box's centre carried by the frame (`at`) and
    turned by `rotate` - three expressions for the part, not two per corner."""
    rp = [real(*p) for p in pts]
    xs, ys = [p[0] for p in rp], [p[1] for p in rp]
    c = ((min(xs) + max(xs)) / 2, (min(ys) + max(ys)) / 2)
    wp = math.ceil((max(xs) - min(xs)) / W * 100) + 1   # whole percent, a little margin
    hp = math.ceil((max(ys) - min(ys)) / HR * 100) + 1
    bw, bh = wp * W / 100, hp * HR / 100
    origin, piv = FRAMES[frame]
    x, y = origin.add(frame, dist(piv, c), ang(piv, c)).xy()
    return look(look_, {"type": "polygon", "points": [[round((px_ - c[0]) / bw * 100 + 50, 2),
                                                      round((py - c[1]) / bh * 100 + 50, 2)] for px_, py in rp],
                        "width": f"{wp}%", "height": f"{hp}%", "at": {"x": x, "y": y},
                        "rotate": calc(ROT[frame])})


def dpin(cls, p, d):
    x, y = p.xy()
    return {"type": "box", "class": cls, "at": {"x": x, "y": y}, **size(d)}


def _length_fit(d, key):
    """|d|^2 against the one joint `key` it depends on, as P + Q*cos(key + e): (P, Q, e, |d|^2)."""
    def sq(v):
        return sum(c * c for c in d.at(dict({"boom_deg": 20, "arm_deg": 90, "bucket_deg": 90}, **{key: v})))
    v0, v90, v180 = sq(0), sq(90), sq(180)
    p = (v0 + v180) / 2
    q = math.hypot(v0 - p, v90 - p)
    e = math.degrees(math.atan2((p - v90) / q, (v0 - p) / q))
    assert all(abs(sq(v) - (p + q * math.cos(math.radians(v + e)))) < 1 for v in (13, 77, 141)), key
    return p, q, e, sq


def cylinder(base, rod_end, barrel, rod):
    """A barrel of fixed length anchored at `base`, and a chrome rod from `base` to `rod_end`."""
    d = rod_end.minus(base)
    key = {"b": "boom_deg", "a": "arm_deg", "k": "bucket_deg"}[max(d.t, key="bak".index)]
    p, q, e, sq = _length_fit(d, key)
    lo, hi = RANGES[key]
    length = 0.92 * min(math.sqrt(sq(v)) for v in range(lo, hi + 1))
    scale = f"{length:.1f}/pow({p:.0f}{q:+.0f}*cos({key}{e:+.0f}),0.5)"

    def end(axis):
        inner = (f"{d.c[axis] * 100 / (W if axis == 0 else HR):+.1f}" if any(d.c) else "") + "".join(d.terms(axis))
        return calc(f"{base.expr(axis)}+({inner.lstrip('+')})*{scale}")
    return [look(rod, {"type": "line", "points": [base.xy(), rod_end.xy()]}),
            look(barrel, {"type": "line", "points": [base.xy(), [end(0), end(1)]]})]


# ---- thresholds: (warn, alarm) per reading; a sum of comparisons is how an "or" is written here (`||` says the same)
THR = {
    "coolant_c": ("coolant_c > 102", "coolant_c > 105"),
    "eng_oil_bar": ("(eng_oil_bar < 2) * (eng_rpm > 1400)", "eng_oil_bar < 1"),
    "eng_rpm": ("eng_rpm > 2150", None),
    "hyd_oil_c": ("hyd_oil_c > 85", "hyd_oil_c > 95"),
    "p1_bar": ("p1_bar > 340", "p1_bar > 360"),
    "p2_bar": ("p2_bar > 340", "p2_bar > 360"),
    "pilot_bar": ("(pilot_bar < 30) + (pilot_bar > 45)", "pilot_bar < 25"),
    "boom_bar": ("boom_bar > 340", None),
    "arm_bar": ("arm_bar > 340", None),
    "bucket_bar": ("bucket_bar > 340", None),
    "fuel_pct": ("fuel_pct < 15", "fuel_pct < 5"),
    "def_pct": ("def_pct < 10", "def_pct < 3"),
    "batt_v": ("(batt_v < 24) + (batt_v > 29.5)", "batt_v < 22"),
}


def conds(key, base, warn, alarm):
    """`base`, then `warn` (if any) and `alarm` laid over it while the reading crosses each threshold."""
    ww, aa = THR.get(key, (None, None))
    out = [base]
    if ww and warn:
        out.append(pick(calc(f"{ww} > 0" if "+" in ww else ww), warn))
    if aa:
        out.append(pick(calc(aa), alarm))
    return out


def any_of(exprs, cls):
    """Conditions that apply `cls` while any of `exprs` holds, each under 200 characters and 8 keys."""
    out, cur = [], []
    for e in exprs:
        cand = cur + [f"({e})"]
        keys = set(re.findall(r"[a-z_][a-z0-9_]*", " ".join(cand)))
        if cur and (len(" + ".join(cand)) > 195 or len(keys) > 8):
            out.append(cur)
            cand = [f"({e})"]
        cur = cand
    out.append(cur)
    return [pick(calc(" + ".join(c) + " > 0"), cls) for c in out]


WARNS = [w for w, _ in THR.values() if w]
ALARMS = [a for _, a in THR.values() if a]

# ---- tags: (id, key, name, unit, min, max, step, centre x, y in real scene px) and where the leader ends
STATIC_TAGS = [
    ("t_rpm", "eng_rpm", "Engine", "rpm", 0, 2500, 10, 42, 17, (118, 133)),
    ("t_eoil", "eng_oil_bar", "Engine oil", "bar", 0, 10, 0.1, 127, 17, (145, 131)),
    ("t_hoil", "hyd_oil_c", "Hyd oil", "°C", 0, 130, 1, 206, 17, (201, 101)),
    ("t_cool", "coolant_c", "Coolant", "°C", 0, 130, 1, 37, 75, (102, 138)),
    ("t_pil", "pilot_bar", "Pilot", "bar", 0, 60, 1, 37, 115, (112, 170)),
    ("t_p1", "p1_bar", "Pump P1", "bar", 0, 400, 1, 37, 155, (112, 178)),
    ("t_p2", "p2_bar", "Pump P2", "bar", 0, 400, 1, 37, 195, (112, 186)),
]
# A cylinder's tag stays put; its leader follows the head-side port at the cylinder's base.
CYL_TAGS = [
    ("t_arm", "arm_bar", "Arm cyl", "bar", 0, 400, 1, 440, 40),
    ("t_bkt", "bucket_bar", "Bucket cyl", "bar", 0, 400, 1, 440, 79),
    ("t_boom", "boom_bar", "Boom cyl", "bar", 0, 400, 1, 286, 17),
]


def reading(lid, key, unit, lo, hi, step, looks):
    """The value label then its unit; `looks` is the value's class list and the unit's."""
    return [{"type": "label", "id": lid, "class": looks[0], "text": {"$": key, "min": lo, "max": hi, "step": step}},
            {"type": "label", "class": looks[1], "text": unit}]


def tag(tid, key, name, unit, lo, hi, step, cx, cy):
    return {
        "type": "col", "id": tid, "class": conds(key, "tag", "tag_w", "tag_a"), "at": pct(cx, cy),
        "width": 80 if key == "eng_rpm" else 72, "height": 34, "gap": 0, "align": "start", "justify": "center",
        "children": [
            {"type": "row", "gap": "0.6mm", "align": "end", "children": reading(
                tid + "_v", key, unit, lo, hi, step,
                (conds(key, "val", "val_w", "on_alarm"), conds(key, "unit", None, "on_alarm")))},
            {"type": "label", "class": conds(key, "name", None, "on_alarm"), "text": name}]}


YELLOW, DEEP, OCHRE, STEEL, CHROME = "#f2b705", "#d99d00", "#8a6500", "#3a4047", "#d4d9de"

# Undercarriage, ground and body; a `shapes` group holds 32 shapes.
MACHINE_A = [
    look({"fill-color": "#4a3a28"}, {"type": "polygon", "points": [
        pxg(*p) for p in [(352, 241), (386, 226), (428, 219), (470, 226), (480, 233), (480, 241)]]}),
    look({"stroke-color": "#5c4a34", "stroke-width": 2}, {"type": "line", "points": [pxg(0, 241), pxg(480, 241)]}),
    rect({"background-color": "#23272c", "border-radius": "3mm"}, 200, 222, 216, 34),
    rect({"background-color": "#3b4249", "border-radius": "1mm"}, 200, 221, 168, 16),
    rect("wheel", 110, 222, 26, 26),
    rect("wheel", 290, 222, 24, 24),
    *(rect("roller", x, 230, 9, 9) for x in (152, 184, 216, 248)),
    rect({"background-color": "#191c20"}, 200, 201, 124, 8),
    rect({"background-color": STEEL, "border-radius": "2mm"}, 88, 170, 46, 54),
    rect({"background-color": YELLOW, "border-radius": "0.5mm"}, 200, 175, 210, 44),
    poly({"fill-color": DEEP}, [(100, 153), (100, 137), (110, 130), (186, 130), (186, 153)]),
    rect({"background-color": "#2a2e33"}, 160, 123, 6, 16),
    rect({"background-color": "#c98f00", "border-radius": "0.5mm"}, 201, 128, 28, 50),
    rect({"background-color": DEEP, "border-radius": "0.5mm"}, 126, 178, 44, 28),
    # the hatch's three louvres as one polyline
    line({"stroke-color": OCHRE, "stroke-width": 2},
         [(108, 170), (144, 170), (144, 178), (108, 178), (108, 186), (144, 186)]),
    rect("pin", 284, 150, 7, 7),
]
CAB = [
    poly({"fill-color": YELLOW}, [(217, 153), (217, 80), (256, 76), (283, 112), (283, 153)]),
    poly({"fill-color": "#2f5566"}, [(224, 146), (224, 87), (253, 83), (275, 114), (275, 146)]),
    line({"stroke-color": YELLOW, "stroke-width": 3}, [(250, 84), (250, 146)]),
]

BOOM_BASE, BOOM_ROD = P(real(290, 193)), boom_pt(338, 104)
ARM_BASE, ARM_ROD = boom_pt(322, 79), arm_pt(394, 60)
BKT_BASE, BKT_ROD = arm_pt(414, 72), bkt_pt(449, 186)


def equipment():
    """Boom, arm, bucket and their cylinders, then the two main joints' pins; a cylinder's line caps its own ends."""
    return [
        rigid("steel", "b", [(276, 154), (292, 163), (352, 86), (398, 94), (401, 74), (346, 51), (270, 140)]),
        *cylinder(BOOM_BASE, BOOM_ROD, "barrel", "rod"),
        rigid("steel", "a", [(389, 60), (410, 55), (443, 197), (430, 207), (392, 98)]),
        *cylinder(ARM_BASE, ARM_ROD, "barrel", "rod"),
        rigid({"fill-color": DEEP, "stroke-color": OCHRE, "stroke-width": 1}, "k",
              [(428, 198), (458, 190), (473, 210), (463, 233), (441, 240), (412, 242), (419, 236), (425, 220)]),
        *cylinder(BKT_BASE, BKT_ROD, {"stroke-color": STEEL, "stroke-width": 6},
                  {"stroke-color": CHROME, "stroke-width": 3}),
        dpin("pin", TIP, 7), dpin("pin", KNUCKLE, 7),
    ]


def leaders():
    """A leader from each tag's centre (the opaque tag hides its own part) to a dot at the measured point."""
    out = []
    for *_, cx, cy, end in STATIC_TAGS:
        out += [look("lead", {"type": "line", "points": [pct(cx, cy), px(*end)]}), rect("dot", *end, 6, 6)]
    for (*_, cx, cy), port in zip(CYL_TAGS, [ARM_BASE, BKT_BASE, BOOM_BASE]):
        out.append(look("lead", {"type": "line", "points": [pct(cx, cy), port.xy()]}))
        if not port.t:   # a moving port is marked by its barrel's end
            out.append(dpin("dot", port, 6))
    return out


# Each part turns about its own pivot: its drag node is a large square box centred on the pivot (`at` bound to
# the chain), whose polar `angle` drag reads the finger's angle round that centre. A gesture range equal to the
# value range turns the part exactly as far as the finger turns, so the grabbed point stays under the finger.
DRAG_W = 160                        # % of the scene: 768 px on 480x320, so the finger never leaves the "knob"
DRAG_H = round(DRAG_W * W / HR, 2)  # the same px tall: square on 480x320
GRAB_MM, PXMM = 7, 165 / 25.4       # a grip at the 7 mm floor; 480x320 is 165 dpi
# id, key, frame, pivot, grip (mm from the pivot, reference angle), direction, verb; each grip on its part's
# steel, placed (searched over the four pose states) to keep the grips as far apart as the folded linkage allows.
DRAGS = [
    ("drag_boom", "boom_deg", "b", P(F), (13, B0 + 25), "counter-clockwise", "boom.set"),
    ("drag_arm", "arm_deg", "a", TIP, (6, A0 + 15), "counter-clockwise", "arm.set"),
    ("drag_bkt", "bucket_deg", "k", KNUCKLE, (3, -110), "clockwise", "bucket.set"),
]


# Where a grip's centre may go, in percent of the scene: 3.5 mm in from each edge on 480x320 (466x219 px, 165 dpi),
# the smallest scene it is drawn for, so a 7 mm grip is never cut off at the scene's edge.
GRIP_IN = {"x": (5, 95), "y": (11, 89)}


def turning(frame, pivot, r_px, psi):
    """A point turning with `frame`, r_px from the drag box's centre (the pivot), in percent of that box,
    clamped so the grip stays inside the scene: the scene's bounds, moved into the box by the pivot's own place."""
    off = (FR[frame][2] + psi + 180) % 360 - 180
    out = {}
    for axis, size, fn, sign in (("x", DRAG_W, "cos", "+"), ("y", DRAG_H, "sin", "-")):
        k = r_px / ((W if axis == "x" else HR) * size / 100) * 100
        here = pivot.expr(0 if axis == "x" else 1)
        lo, hi = (f"{50 + edge * 100 / size:.2f}-({here})*{100 / size:.4f}" for edge in GRIP_IN[axis])
        out[axis] = calc(f"clamp(50{sign}{k:.2f}*{fn}({FR[frame][0]}{off:+.1f}),{lo},{hi})")
    return out


def square(mm):
    return {"width": f"{mm}mm", "height": f"{mm}mm"}


def drag_node(did, key, frame, pivot, grip, direction, verb):
    """The box takes no press itself (its hit is a corner triangle always off screen); the grip riding the part
    does, and the press reaches the box's drag. Slop 0: a relative drag anchors where it claims the press."""
    x, y = pivot.xy()
    span = RANGES[key]
    ring = {"type": "box", "class": "handle", **square(5)}
    held = {"type": "box", "id": did + "_h", "class": "grip", **square(GRAB_MM), "children": [ring],
            "at": turning(frame, pivot, grip[0] * PXMM, grip[1]), "on": {"tap": {"set": {"grab": key}}},
            "note": "folded, the boom, arm and bucket sit closer than 9 mm, so their grips come within 2 mm; "
                    "each rides its own part, and a press drags only the part it lands on"}
    return {"type": "box", "id": did, "width": calc(f"{DRAG_W}%"), "height": calc(f"{DRAG_H}%"),
            "at": {"x": x, "y": y} if pivot.t else [x, y],
            "hit": {"shape": "poly", "points": [[0, 0], [15, 0], [0, 15]]},
            "drag": {"mode": "relative", "slop": 0, "min-radius": 1,
                     "angle": {"set": key, "min": span[0], "max": span[1], "step": 1, "direction": direction,
                               "min-angle": 0, "max-angle": span[1] - span[0]}},
            "on": {"drag-end": verb},
            "children": [held]}


FOOT = [("f_fuel", "fuel_pct", "Fuel", "%", 0, 100, 1), ("f_def", "def_pct", "DEF", "%", 0, 100, 1),
        ("f_batt", "batt_v", "Battery", "V", 0, 32, 0.1), ("f_hrs", "hours", "Hours", "h", 0, 99999, 1)]


def foot(fid, key, name, unit, lo, hi, step):
    return {"type": "row", "id": fid, "gap": "0.8mm", "align": "center", "children": [
        {"type": "label", "class": "fname", "text": name},
        *reading(fid + "_v", key, unit, lo, hi, step, (conds(key, "fval", "val_w", "fval_a"), "unit"))]}


UI_CLASSES = {
    "hero": {"background-color": "#1f5f33", "border-radius": "1.2mm", "padding": "1mm"},
    "hero_w": {"background-color": "#7a4e00"},
    "hero_a": {"background-color": "#9a1c1c"},
    "tag": {"background-color": "#1b2026", "border-color": "#4a535c", "border-width": 1,
            "border-radius": "0.8mm", "padding": "0.5mm"},
    "tag_w": {"background-color": "#241a00", "border-color": "#ffb300", "border-width": 2},
    "tag_a": {"background-color": "#9a1c1c", "border-color": "#ff8a80", "border-width": 2},
    "val": {"font": "body", "color": "#ffffff"},
    "val_w": {"color": "#ffd34d"},
    "on_alarm": {"color": "#ffffff"},
    "unit": {"font": "caption", "color": "#d8dee4"},
    "name": {"font": "caption", "color": "#d0d7de"},
    "fname": {"font": "caption", "color": "#d0d7de"},
    "fval": {"font": "label", "color": "#ffffff"},
    "fval_a": {"color": "#ffffff", "background-color": "#9a1c1c", "border-radius": "0.5mm"},
}
DRAWING_CLASSES = {
    "wheel": {"background-color": "#59616a", "border-radius": "3mm"},
    "roller": {"background-color": "#59616a", "border-radius": "1mm"},
    "steel": {"fill-color": YELLOW, "stroke-color": OCHRE, "stroke-width": 1},
    "barrel": {"stroke-color": STEEL, "stroke-width": 8},
    "rod": {"stroke-color": CHROME, "stroke-width": 4},
    "pin": {"background-color": "#1b1e22", "border-radius": "1mm"},
    "lead": {"stroke-color": "#c7d0d8", "stroke-width": 1},
    "dot": {"background-color": "#ffffff", "border-radius": "1mm"},
    "handle": {"border-color": "#c7d0d8", "border-width": 1, "border-radius": "2.5mm",
               "background-color": "#ffffff", "background-opacity": 0,
               "while": [{"state": "dragging", "border-color": "#ffffff", "background-opacity": 35},
                         {"state": "pressed", "border-color": "#ffffff", "background-opacity": 35}]},
    "grip": {"background-color": "#ffffff", "background-opacity": 0, "border-radius": "4mm",
             "while": [{"state": "pressed", "background-opacity": 20}]},
}


def stage(id_, children):
    return {"type": "shapes", "id": id_, "width": "100%", "height": "100%", "at": [50, 50], "children": children}


def status_bar():
    return {"type": "row", "id": "hero", "width": "fill", "height": "6.5mm", "align": "center", "gap": "1.5mm",
            "class": ["hero", *any_of(WARNS, "hero_w"), *any_of(ALARMS, "hero_a")],
            "children": [{"type": "label", "id": "hero_txt", "width": "fill", "text-overflow": "ellipsis",
                          "max-lines": 1, "text": read("status_text"),
                          "style": {"font": "title", "color": "#ffffff"}}]}


def footer():
    return {"type": "row", "id": "footer", "width": "fill", "height": "4.6mm", "justify": "space-between",
            "align": "center",
            "style": {"background-color": "#1b2026", "border-radius": "1mm", "padding": "0.6mm"},
            "children": [foot(*f) for f in FOOT]}


# Digging, every reading normal, the bucket curled into the pile.
STATE = {"status_text": "All systems normal", "eng_oil_bar": 4.1, "coolant_c": 88, "eng_rpm": 1850,
         "p1_bar": 286, "p2_bar": 254, "pilot_bar": 38, "hyd_oil_c": 64, "boom_bar": 212,
         "arm_bar": 178, "bucket_bar": 236, "fuel_pct": 64, "def_pct": 48, "batt_v": 27.8, "hours": 4812,
         "boom_deg": 28, "arm_deg": 82, "bucket_deg": 95}
POSES = {   # boom_deg, arm_deg, bucket_deg
    "high": (55, 40, 120),       # boom raised high, arm folded in
    "reach": (10, 148, 5),       # arm stretched out, bucket open
    "transport": (14, 30, 128),  # everything folded low
}
EXTRA = {
    # engine oil pressure in alarm, hydraulic oil over its warning
    "excavator-warn.state.json": dict(STATE, status_text="ALARM: engine oil pressure low · 1 warning",
                                      eng_oil_bar=0.8, hyd_oil_c=88),
    **{f"excavator-{name}.state.json": dict(STATE, boom_deg=b, arm_deg=a, bucket_deg=k)
       for name, (b, a, k) in POSES.items()},
}


def scene():
    return {"type": "box", "id": "scene", "width": "fill", "height": "fill", "children": [
        stage("mach_a", MACHINE_A), stage("mach_b", CAB), stage("equip", equipment()), stage("leads", leaders()),
        *(tag(*t[:9]) for t in STATIC_TAGS + CYL_TAGS), *(drag_node(*d) for d in DRAGS)]}


def build_doc():
    return {"lumilang": 1, "id": "excavator", "classes": {**UI_CLASSES, **DRAWING_CLASSES},
            "root": {"type": "col", "width": "fill", "height": "fill", "padding": "1mm", "gap": "1mm",
                     "style": {"background-color": "#121518"}, "children": [status_bar(), scene(), footer()]}}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, extra=EXTRA))
