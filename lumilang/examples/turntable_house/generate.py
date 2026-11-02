#!/usr/bin/env python3
"""Generate turntable_house.lumi.json - DOC."""
import math
import sys
from os.path import dirname, realpath

sys.path.append(dirname(dirname(realpath(__file__))))
import _art  # noqa: E402



# ---------------------------------------------------------------- camera and stage
W0, H0 = 480, 320            # base board; the model box keeps this aspect (90% wide on 800x480)
S = 17.0                     # px per world unit on the base board
PHI = 32.0                   # camera elevation, degrees
Y0 = 32.0                    # yaw 0 is a 3/4 view from the front-left
CX, CY = 50.0, 63.5          # turntable centre on the model box, percent
SHIFT = (0.45, 1.85)         # world point under the turntable centre
sinp, cosp = math.sin(math.radians(PHI)), math.cos(math.radians(PHI))
KX = S / W0 * 100
KD = S * sinp / H0 * 100
KZ = S * cosp / H0 * 100

# light, fixed to the camera (turntable: model turns, studio lights stay): toward-light in (u, d, z)
LU, LD, LZ = -0.70, 0.45, 0.60
_n = math.sqrt(LU * LU + LD * LD + LZ * LZ); LU, LD, LZ = LU / _n, LD / _n, LZ / _n
AL = math.hypot(LU, LD); BETA = math.degrees(math.atan2(LD, LU))
LEVELS = [-0.18, 0.18, 0.45, 0.72]           # Lambert thresholds between the five shade steps
SH_K = 0.38                                  # shadow length per unit of height (ground units)
SH_DU, SH_DD = -LU / LZ * SH_K, -LD / LZ * SH_K


def f(v, nd=2):
    s = f"{v:.{nd}f}".rstrip("0").rstrip(".")
    return "0" if s in ("-0", "") else s


def ang(a):
    a = (a + 180) % 360 - 180
    return a


def polar(x, y):
    xs, ys = x - SHIFT[0], y - SHIFT[1]
    r = math.hypot(xs, ys)
    g = ang(math.degrees(math.atan2(ys, xs)) - Y0)
    return r, g


def pX(x, y, du=0.0):
    r, g = polar(x, y)
    c = CX + du * KX
    if r < 1e-6: return round(c, 2)
    return {"expr": f"{f(c)}+{f(KX * r, 3)}*cos({f(g, 1)}-yaw)"}


def pY(x, y, z, dd=0.0):
    r, g = polar(x, y)
    c = CY - KZ * z + dd * KD
    if r < 1e-6: return round(c, 2)
    return {"expr": f"{f(c)}+{f(KD * r, 3)}*sin({f(g, 1)}-yaw)"}


def P(x, y, z, sh=None):
    """Projected point; sh=(du, dd) adds a constant screen offset in camera units (shadows)."""
    du, dd = sh if sh else (0.0, 0.0)
    return [pX(x, y, du), pY(x, y, z, dd)]


def anchor_x(x, y):
    return pX(x, y)["expr"]


def anchor_y(x, y, z):
    return pY(x, y, z)["expr"]


# ---------------------------------------------------------------- face maths
def normal(pts):
    (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = pts[0], pts[1], pts[2]
    ax, ay, az = x1 - x0, y1 - y0, z1 - z0
    bx, by, bz = x2 - x0, y2 - y0, z2 - z0
    nx, ny, nz = ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx
    n = math.sqrt(nx * nx + ny * ny + nz * nz)
    return nx / n, ny / n, nz / n


def vis_hidden(n):
    """`hidden` expression for a face with outward normal n: back faces hide."""
    nx, ny, nz = n
    nh = math.hypot(nx, ny)
    if nh < 1e-6:
        return None if nz > 0 else 1
    a = ang(math.degrees(math.atan2(ny, nx)) - Y0)
    t = -nz * sinp / (nh * cosp)
    if t <= -0.999: return None
    if t >= 0.999: return 1
    return {"expr": f"sin({f(a, 1)}-yaw)<{f(t, 3)}"}


def shade_picks(n, ramp, levels=None):
    """Class list: darkest step, then one expr pick per brighter step (the last true one wins)."""
    nx, ny, nz = n
    nh = math.hypot(nx, ny)
    if nh < 1e-6:
        L = nz * LZ
        lvl = sum(1 for t in (levels or LEVELS) if L > t)
        return [ramp[lvl]]
    a = ang(math.degrees(math.atan2(ny, nx)) - Y0 - BETA)
    out = [ramp[0]]
    for i, t in enumerate(levels or LEVELS):
        c = (t - nz * LZ) / (nh * AL)
        if c <= -1: out = [ramp[i + 1]]; continue
        if c >= 1: break
        out.append({"expr": f"cos({f(a, 1)}-yaw)>{f(c, 3)}", "then": ramp[i + 1]})
    return out


def poly(pts3, cls, hidden=None, sh=None):
    n = {"type": "polygon", "points": [P(*p, sh=sh) for p in pts3], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    return n


def and_hidden(*hs):
    """Combine hidden conditions (hidden if any is hidden)."""
    hs = [h for h in hs if h is not None]
    if not hs: return None
    if any(h == 1 for h in hs): return 1
    if len(hs) == 1: return hs[0]
    ex = []
    for h in hs:
        if isinstance(h, dict) and "expr" in h: ex.append(f"({h['expr']})")
        elif isinstance(h, dict) and "$" in h:
            op = [k for k in ("eq", "ne", "gt", "lt", "ge", "le") if k in h][0]
            sym = {"eq": "==", "ne": "!=", "gt": ">", "lt": "<", "ge": ">=", "le": "<="}[op]
            ex.append(f"({h['$']}{sym}{h[op]})")
    return {"expr": "+".join(ex) + ">0"}


QUIET_E = {"$": "view", "eq": 1}     # energy devices go quiet in the heat view
QUIET_H = {"$": "view", "eq": 0}


CENTRE = [None]


def outward(pts3, n):
    c = CENTRE[0]
    if c is None: return n
    m = [sum(p[i] for p in pts3) / len(pts3) for i in range(3)]
    if sum(n[i] * (m[i] - c[i]) for i in range(3)) < 0: return tuple(-v for v in n)
    return n


def face(pts3, ramp, quiet=None, extra_hidden=None, n=None, emissive=None):
    """One planar face: back-face hidden, shaded by a camera-fixed light.
    quiet: a `view` condition under which the face turns into the flat silhouette ramp.
    emissive: (expr, class) appended last: a lit look that ignores the light."""
    n = n or outward(pts3, normal(pts3))
    cls = shade_picks(n, ramp)
    if quiet is not None:
        q = shade_picks(n, [RAMPS["quiet"][1], RAMPS["quiet"][3]], [0.3])
        cond = f"view=={quiet['eq']}"
        for c in q:
            if isinstance(c, str): cls.append({"expr": cond, "then": c})
            else: cls.append({"expr": f"({cond})*({c['expr']})", "then": c["then"]})
    if emissive: cls.append({"expr": emissive[0], "then": emissive[1]})
    return poly(pts3, cls if len(cls) > 1 else cls[0], and_hidden(vis_hidden(n), extra_hidden))


def box_faces(x0, x1, y0, y1, z0, z1, ramp, top_ramp=None, quiet=None, decals=None, skip=()):
    """Convex box: the faces a camera above can see (no bottom). decals: {face: [nodes]}
    drawn right after their face with the same back-face test."""
    decals = decals or {}
    CENTRE[0] = ((x0 + x1) / 2, (y0 + y1) / 2, (z0 + z1) / 2)
    F = {
        "s": [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)],   # back  (-y)
        "n": [(x1, y1, z0), (x0, y1, z0), (x0, y1, z1), (x1, y1, z1)],   # front (+y)
        "w": [(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)],   # left  (-x)
        "e": [(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)],   # right (+x)
        "t": [(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)],
    }
    out = []
    for k in ("s", "n", "w", "e", "t"):
        if k in skip: continue
        pts = F[k]
        nrm = outward(pts, normal(pts))
        out.append(face(pts, top_ramp if (k == "t" and top_ramp) else ramp, quiet, n=nrm))
        for d in decals.get(k, []):
            d = dict(d)
            d["hidden"] = and_hidden(vis_hidden(nrm), d.get("hidden"))
            out.append(d)
    return out


def line3(pts3, cls, hidden=None, width=None, sh=None):
    n = {"type": "line", "points": [P(*p, sh=sh) for p in pts3], "class": cls}
    if hidden is not None: n["hidden"] = hidden
    if width: n["style"] = {"stroke-width": width}
    return n


# ---------------------------------------------------------------- palette (pre-mixed: polygons have no opacity)
RAMPS = {
    "wall":   ["#5b534d", "#7d7268", "#a2968a", "#c5b9ab", "#e4d9cb"],
    "garage": ["#4c5257", "#666d73", "#868e94", "#a7afb4", "#c6cdd1"],
    "roof":   ["#4a231b", "#6a3022", "#8d3f2b", "#b05136", "#cd6a46"],
    "solar":  ["#141c33", "#1b2647", "#22325e", "#2c4178", "#3a5596"],
    "glass":  ["#16222f", "#1c2c3c", "#24384c", "#2e475f", "#3a5874"],
    "door":   ["#2b1e17", "#3b2920", "#4f372a", "#634635", "#775642"],
    "gdoor":  ["#3a3f44", "#4d5358", "#62696f", "#7a8288", "#929aa0"],
    "cab":    ["#5a5f63", "#7a8085", "#9da3a8", "#bfc5c9", "#dde2e5"],
    "inv":    ["#3d4247", "#52585e", "#6a7177", "#858c92", "#a0a7ad"],
    "car":    ["#0f3f52", "#155a73", "#1d7493", "#2790b2", "#38aacb"],
    "carg":   ["#101820", "#16212b", "#1d2b38", "#253747", "#2f4556"],
    "hp":     ["#5c6166", "#7b8187", "#9ca2a7", "#bcc2c6", "#d9dee1"],
    "pole":   ["#3a2a1e", "#4f3a29", "#664b35", "#7d5d42", "#946f50"],
    "quiet":  ["#2c2a29", "#33302f", "#3a3735", "#423e3c", "#4a4644"],
    "fan":    ["#1b1d1f"] * 5,
}
CLASSES = {}
for name, ramp in RAMPS.items():
    names = []
    for i, c in enumerate(ramp):
        cn = f"{name}{i}"
        CLASSES[cn] = {"fill-color": c}
        names.append(cn)
    RAMPS[name] = names
CLASSES.update({
    "disc_top": {"fill-color": "#2a2f33"}, "disc_in": {"fill-color": "#30363a"},
    "rim0": {"fill-color": "#1a1d20"}, "rim1": {"fill-color": "#202427"}, "rim2": {"fill-color": "#272b2f"},
    "rim3": {"fill-color": "#2f3438"}, "rim4": {"fill-color": "#383e43"},
    "under": {"fill-color": "#0f0b07"},
    "shadow": {"fill-color": "#191c1f"},
    "ao": {"fill-color": "#0e1012"},
    "drive": {"fill-color": "#363b3f"},
    "tick": {"stroke-color": "#454c52", "stroke-width": 2},
    "tick_front": {"fill-color": "accent"},
    "glow": {"fill-color": "light"},
    "frame": {"stroke-color": "#5a6f9a", "stroke-width": 1},
    "lamp_ok": {"fill-color": "ok"}, "lamp_off": {"fill-color": "#2b2f33"},
    "soc": {"fill-color": "ok"}, "soc_track": {"fill-color": "#2b3034"},
    "screen": {"fill-color": "#19303a"},
    "head": {"fill-color": "#f2e8c9"}, "tail": {"fill-color": "#b8322c"},
    "wheel": {"fill-color": "#121314"}, "hub": {"fill-color": "#6c7176"},
    "cable": {"stroke-color": "#202326", "stroke-width": 2},
    "park": {"stroke-color": "muted", "stroke-width": 1},
    "wire": {"stroke-color": "#15181a", "stroke-width": 1},
    # flows
    "f_pv": {"stroke-color": "light"}, "a_pv": {"fill-color": "light"},
    "f_imp": {"stroke-color": "danger"}, "a_imp": {"fill-color": "danger"},
    "f_exp": {"stroke-color": "ok"}, "a_exp": {"fill-color": "ok"},
    "f_bat": {"stroke-color": "ok"}, "a_bat": {"fill-color": "ok"},
    "f_home": {"stroke-color": "accent"}, "a_home": {"fill-color": "accent"},
    "f_ev": {"stroke-color": "cool"}, "a_ev": {"fill-color": "cool"},
    "f_heat": {"stroke-color": "heat"}, "a_heat": {"fill-color": "heat"},
    "f_dhw": {"stroke-color": "danger"}, "a_dhw": {"fill-color": "danger"},
    # tank (widget boxes: these do take gradients)
    "tank_body": {"background-color": "#e9e4de", "gradient-to": "#6d6862", "gradient-direction": "to-right"},
    "tank_top": {"background-color": "#d4cec7", "border-radius": 200},
    "tank_bot": {"background-color": "#e9e4de", "gradient-to": "#6d6862", "gradient-direction": "to-right", "border-radius": 200},
    "tank_q": {"background-color": "#3a3735", "gradient-to": "#2c2a29", "gradient-direction": "to-right"},
    "tank_qt": {"background-color": "#423e3c"},
    "tank_band": {"background-color": "heat"},
    # UI
    "lead": {"stroke-color": "muted", "stroke-width": 1},
    "dot": {"background-color": "fg", "border-radius": 100},
    "chip": {"background-color": "bg", "background-opacity": 70, "border-radius": "1.2mm", "padding": "0.8mm", "gap": 0},
    "val": {"font": "title", "color": "fg"},
    "unit": {"font": "caption", "color": "muted"},
    "cap": {"font": "caption", "color": "muted"},
    "end": {"text-align": "end"},
    "tab": {"background-color": "surface-1", "color": "muted", "font": "label", "border-radius": "1.5mm",
            "border-width": 1, "border-color": "outline",
            "while": [{"state": "pressed", "background-color": "surface-3"}]},
    "tab_on": {"background-color": "accent", "color": "on-accent", "border-color": "accent"},
    "hint": {"font": "caption", "color": "muted"},
})

# ---------------------------------------------------------------- the world (units ~ metres, +y = front)
HX0, HX1, HY0, HY1, HE, HR = -3.0, 2.5, -2.4, 2.4, 3.1, 5.0   # house box, eave and ridge height
OV = 0.35                                                      # eave overhang (front/back)
GX0, GX1, GY0, GY1, GH = 2.5, 6.0, -2.4, 1.3, 2.5               # garage
CAR = (3.15, 4.95, 2.5, 6.4)                                   # car footprint x0 x1 y0 y1
INV = (-3.0, -2.2, 3.6, 4.05, 1.25)                            # inverter cabinet x0 x1 y0 y1 h
BAT = (-1.3, 0.0, 3.6, 4.2, 1.45)                              # battery cabinet
HPU = (-5.2, -4.3, -0.5, 1.4, 1.15)                            # heat pump outdoor unit
TANK = (-4.75, -1.75, 0.5, 2.0)                                # cx cy r h
POLE = (-4.7, 4.5)
FL = 1.55                                                      # floor line between zone 1 and zone 2
RD = 8.0                                                       # turntable radius
RIM = 0.45                                                     # turntable thickness


def gable_pts(x):
    return [(x, HY0, 0), (x, HY1, 0), (x, HY1, HE), (x, 0, HR), (x, HY0, HE)]


def roof_planes():
    front = [(HX0, HY1 + OV, HE - OV * (HR - HE) / HY1), (HX1, HY1 + OV, HE - OV * (HR - HE) / HY1),
             (HX1, 0, HR), (HX0, 0, HR)]
    back = [(HX1, HY0 - OV, HE - OV * (HR - HE) / HY1), (HX0, HY0 - OV, HE - OV * (HR - HE) / HY1),
            (HX0, 0, HR), (HX1, 0, HR)]
    return front, back


def on_roof(u0, u1, v0, v1, lift=0.04):
    """Quad on the front roof plane: u along x, v from eave (0) to ridge (1)."""
    ez = HE - OV * (HR - HE) / HY1
    def pt(u, v):
        y = (HY1 + OV) * (1 - v); z = ez + (HR - ez) * v
        return (u, y + lift * 0.6, z + lift)
    return [pt(u0, v0), pt(u1, v0), pt(u1, v1), pt(u0, v1)]


def on_face(axis, c, a0, a1, z0, z1, out=0.03):
    """Quad on a vertical wall. axis 'y': wall y=c (a along x); 'x': wall x=c (a along y).
    out: offset along the outward normal sign of c relative to the box centre (given by sign of out)."""
    if axis == "y":
        y = c + out
        return [(a0, y, z0), (a1, y, z0), (a1, y, z1), (a0, y, z1)]
    x = c + out
    return [(x, a0, z0), (x, a1, z0), (x, a1, z1), (x, a0, z1)]


def octagon(axis, c, a, z, r, out):
    pts = []
    for k in range(10):
        t = math.radians(k * 36 + 18)
        if axis == "x": pts.append((c + out, a + r * math.cos(t), z + r * math.sin(t)))
        else: pts.append((a + r * math.cos(t), c + out, z + r * math.sin(t)))
    return pts


# ---------------------------------------------------------------- flows
def tiers(key):
    """thin < 2 kW, medium to 6 kW, thick above"""
    return [("0.4mm", f"{key}>=2"), ("0.8mm", f"({key}<2)+({key}>=6)"), ("1.3mm", f"{key}<6")]


def arrow3(tip, frm, plane, cls, size=0.55, half=0.32, hidden=None):
    """Flat arrowhead lying in a plane ('g' ground z const, 'x' wall x const, 'y' wall y const)."""
    tx, ty, tz = tip; fx, fy, fz = frm
    if plane == "g":
        dx, dy = tx - fx, ty - fy; L = math.hypot(dx, dy); dx, dy = dx / L, dy / L
        bx, by = tx - dx * size, ty - dy * size
        pts = [(tx, ty, tz), (bx - dy * half, by + dx * half, tz), (bx + dy * half, by - dx * half, tz)]
    elif plane == "x":
        dy, dz = ty - fy, tz - fz; L = math.hypot(dy, dz); dy, dz = dy / L, dz / L
        by, bz = ty - dy * size, tz - dz * size
        pts = [(tx, ty, tz), (tx, by - dz * half, bz + dy * half), (tx, by + dz * half, bz - dy * half)]
    else:
        dx, dz = tx - fx, tz - fz; L = math.hypot(dx, dz); dx, dz = dx / L, dz / L
        bx, bz = tx - dx * size, tz - dz * size
        pts = [(tx, ty, tz), (bx - dz * half, ty, bz + dx * half), (bx + dz * half, ty, bz - dx * half)]
    return poly(pts, cls, hidden)


def flow(path, key, lcls, acls, plane, gate=None, rev=None, rev_acls=None, rev_lcls=None):
    """Three stroke tiers along a 3D path and an arrowhead at its end. gate: extra hidden expr.
    rev: (expr when the flow runs backwards) -> second arrowhead at the start, line class swap."""
    out = []
    shorten = 0.45
    def trimmed(pts, at_end):
        pts = list(pts)
        a, b = (pts[-1], pts[-2]) if at_end else (pts[0], pts[1])
        d = [a[i] - b[i] for i in range(3)]; L = math.sqrt(sum(v * v for v in d))
        new = tuple(a[i] - d[i] / L * shorten for i in range(3))
        if at_end: pts[-1] = new
        else: pts[0] = new
        return pts
    fwd_h = f"({rev})" if rev else None
    for w, h in tiers(key):
        hid = f"({h})" + (f"+({gate})" if gate else "")
        if rev:
            out.append(line3(trimmed(path, True), lcls, {"expr": f"{hid}+{fwd_h}>0"}, w))
            out.append(line3(trimmed(path, False), rev_lcls or lcls, {"expr": f"{hid}+({rev}<1)>0"}, w))
        else:
            out.append(line3(trimmed(path, True), lcls, {"expr": f"{hid}>0"}, w))
    g = f"({gate})" if gate else None
    out.append(arrow3(path[-1], path[-2], plane, acls,
                      hidden=({"expr": "+".join(x for x in (g, fwd_h) if x) + ">0"} if (g or fwd_h) else None)))
    if rev:
        out.append(arrow3(path[0], path[1], plane, rev_acls or acls,
                          hidden={"expr": "+".join(x for x in (g, f"({rev}<1)") if x) + ">0"}))
    return out


# ---------------------------------------------------------------- objects
def house():
    out = []
    win_e = "view*z1_on>0.5"; win_u = "view*z2_on>0.5"
    def wins(axis, c, o, spans):
        res = []
        for a0, a1, z0, z1 in spans:
            zone = 1 if z1 <= FL else 2
            res.append(poly(on_face(axis, c, a0, a1, z0, z1, o),
                            [RAMPS["glass"][2], {"expr": win_e if zone == 1 else win_u, "then": "glow"}]))
        return res
    walls = {
        "s": [(HX1, HY0, 0), (HX0, HY0, 0), (HX0, HY0, HE), (HX1, HY0, HE)],
        "n": [(HX0, HY1, 0), (HX1, HY1, 0), (HX1, HY1, HE), (HX0, HY1, HE)],
        "w": list(reversed(gable_pts(HX0))),
        "e": gable_pts(HX1),
    }
    dec = {
        "n": [poly(on_face("y", HY1, -0.45, 0.45, 0, 1.3, 0.03), RAMPS["door"][2])]
             + wins("y", HY1, 0.03, [(-2.2, -1.3, 0.45, 1.15), (0.9, 1.9, 0.45, 1.15),
                                     (-2.2, -1.3, 1.95, 2.65), (-0.4, 0.5, 1.95, 2.65), (0.9, 1.9, 1.95, 2.65)]),
        "s": wins("y", HY0, -0.03, [(1.3, 2.2, 0.45, 1.15), (-1.6, -0.6, 0.45, 1.15),
                                    (1.3, 2.2, 1.95, 2.65), (-1.6, -0.6, 1.95, 2.65)]),
        "w": wins("x", HX0, -0.03, [(-1.9, -1.0, 0.45, 1.15), (1.1, 1.9, 0.45, 1.15),
                                    (-1.9, -1.0, 1.95, 2.65), (1.1, 1.9, 1.95, 2.65), (-0.35, 0.35, 3.3, 3.9)]),
        "e": wins("x", HX1, 0.03, [(-1.4, -0.5, 2.75, 3.05), (-0.35, 0.35, 3.3, 3.9)]),
    }
    # PV riser on the front wall (energy), heat risers on the left wall (heat)
    xr = -2.75
    dec["n"] += flow([(xr, HY1 + 0.05, HE - 0.05), (xr, HY1 + 0.05, 1.35)], "pv_kw", "f_pv", "a_pv", "y",
                     gate="(view>0)+(pv_kw<0.05)")
    dec["w"] += flow([(HX0 - 0.05, 0.6, 0.02), (HX0 - 0.05, 0.6, 1.0)], "hp_kw", "f_heat", "a_heat", "x",
                     gate="(view<1)+(z1_on<1)+(hp_on<1)")
    dec["w"] += flow([(HX0 - 0.05, 0.05, 0.02), (HX0 - 0.05, 0.05, 2.5)], "hp_kw", "f_heat", "a_heat", "x",
                     gate="(view<1)+(z2_on<1)+(hp_on<1)")
    CENTRE[0] = ((HX0 + HX1) / 2, 0, HE / 2)
    for k in ("s", "w", "e", "n"):
        pts = walls[k]
        n = outward(pts, normal(pts))
        out.append(face(pts, RAMPS["wall"], n=n))
        # floor line (zone boundary) as a thin band
        for d in dec[k]:
            d = dict(d); d["hidden"] = and_hidden(vis_hidden(n), d.get("hidden")); out.append(d)
    # chimney? no. roof planes last (viewer is always above the eaves)
    front, back = roof_planes()
    nb = outward(back, normal(back)); out.append(face(back, RAMPS["roof"], n=nb))
    nf = outward(front, normal(front)); out.append(face(front, RAMPS["roof"], n=nf))
    hid = vis_hidden(nf)
    for i in range(4):
        for j in range(2):
            u0 = HX0 + 0.35 + i * 1.18; u1 = u0 + 1.08
            v0 = 0.12 + j * 0.42; v1 = v0 + 0.38
            out.append(face(on_roof(u0, u1, v0, v1), RAMPS["solar"], quiet=QUIET_E, extra_hidden=hid, n=nf))
    return out


def garage():
    wb = (5.2, 5.7, 0.75, 1.55)
    dec_n = [poly(on_face("y", GY1, 2.85, 5.0, 0, 2.05, 0.03), RAMPS["gdoor"][2])]
    for k in range(4):
        z = 0.4 + k * 0.45
        dec_n.append(line3([(2.9, GY1 + 0.05, z), (4.95, GY1 + 0.05, z)], "wire"))
    # wallbox riser (ground -> wallbox) on the garage front
    dec_n += flow([(5.45, GY1 + 0.06, 0.02), (5.45, GY1 + 0.06, wb[2])], "ev_kw", "f_ev", "a_ev", "y",
                  gate="(view>0)+(ev_kw<0.05)+(ev_present<1)+(ev_plugged<1)")
    out = box_faces(GX0, GX1, GY0, GY1, 0, GH, RAMPS["garage"], top_ramp=RAMPS["garage"], decals={"n": dec_n},
                    skip=("w",))
    # the wallbox: a small box proud of the front wall
    out += box_faces(wb[0], wb[1], GY1, GY1 + 0.22, wb[2], wb[3], RAMPS["cab"], quiet=QUIET_E,
                     decals={"n": [poly(on_face("y", GY1 + 0.22, 5.33, 5.57, 1.25, 1.42, 0.02),
                                        ["lamp_off", {"expr": "(view<1)*(ev_kw>0.05)*ev_plugged>0.5", "then": "lamp_ok"}])]})
    return out


def car():
    x0, x1, y0, y1 = CAR
    gate = {"$": "ev_present", "eq": 0}
    out = []
    zb0, zb1 = 0.22, 0.92
    wheels_w = [poly(octagon("x", x0, y, 0.36, 0.36, -0.04), "wheel") for y in (y0 + 0.85, y1 - 0.85)]
    wheels_e = [poly(octagon("x", x1, y, 0.36, 0.36, 0.04), "wheel") for y in (y0 + 0.85, y1 - 0.85)]
    qh = lambda c: [c, {"$": "view", "eq": 1, "then": "quiet2"}]
    lights_n = [poly(on_face("y", y1, x0 + 0.15, x0 + 0.55, 0.6, 0.8, 0.03), qh("head")),
                poly(on_face("y", y1, x1 - 0.55, x1 - 0.15, 0.6, 0.8, 0.03), qh("head"))]
    lights_s = [poly(on_face("y", y0, x0 + 0.15, x1 - 0.15, 0.62, 0.74, -0.03), qh("tail"))]
    out += box_faces(x0, x1, y0, y1, zb0, zb1, RAMPS["car"], quiet=QUIET_E,
                     decals={"w": wheels_w, "e": wheels_e, "n": lights_n, "s": lights_s})
    # cabin: a frustum on the body
    b = (x0 + 0.12, x1 - 0.12, y0 + 0.9, y1 - 1.25); t = (x0 + 0.32, x1 - 0.32, y0 + 1.35, y1 - 1.7); zt = 1.5
    B = [(b[0], b[2], zb1), (b[1], b[2], zb1), (b[1], b[3], zb1), (b[0], b[3], zb1)]
    T = [(t[0], t[2], zt), (t[1], t[2], zt), (t[1], t[3], zt), (t[0], t[3], zt)]
    CENTRE[0] = ((x0 + x1) / 2, (y0 + y1) / 2, zb1)
    sides = [[B[0], B[1], T[1], T[0]], [B[1], B[2], T[2], T[1]], [B[2], B[3], T[3], T[2]], [B[3], B[0], T[0], T[3]]]
    for s in sides:
        out.append(face(s, RAMPS["carg"], quiet=QUIET_E))
    out.append(face(T, RAMPS["car"], quiet=QUIET_E))
    # charging cable from the wallbox to the rear charge port
    cab = [(5.45, GY1 + 0.25, 1.0), (5.5, 1.9, 0.35), (5.25, 2.35, 0.3), (x1 + 0.02, y0 + 0.35, 0.7)]
    out.append(line3(cab, "cable", {"expr": "(ev_plugged<1)+(view>0)>0"}, "0.45mm"))
    return out, gate


def cabinet(c, ramp_key, decal_fn=None):
    x0, x1, y0, y1, h = c
    return box_faces(x0, x1, y0, y1, 0, h, RAMPS[ramp_key], quiet=QUIET_E, decals=decal_fn or {})


def inverter():
    x0, x1, y0, y1, h = INV
    dec = {"n": [poly(on_face("y", y1, x0 + 0.15, x1 - 0.15, 0.75, 1.05, 0.02), "screen"),
                 poly(on_face("y", y1, x0 + 0.3, x1 - 0.3, 0.45, 0.55, 0.02),
                      ["lamp_off", {"expr": "(view<1)*(inv_kw>0.05)>0.5", "then": "lamp_ok"}])]}
    return cabinet(INV, "inv", dec)


def battery():
    x0, x1, y0, y1, h = BAT
    a0, a1 = x0 + 0.25, x1 - 0.25
    zb, zt = 0.2, h - 0.2
    track = on_face("y", y1, a0, a1, zb, zt, 0.02)
    # state-of-charge column on the front face: its top follows bat_pct
    lvl = [(a0, y1 + 0.03, zb), (a1, y1 + 0.03, zb)]
    def ptop(x):
        r, g = polar(x, y1 + 0.03)
        return [pX(x, y1 + 0.03),
                {"expr": f"{f(CY - KZ * zb)}-{f(KZ * (zt - zb) / 100, 4)}*bat_pct+{f(KD * r, 3)}*sin({f(g, 1)}-yaw)"}]
    soc = {"type": "polygon", "class": "soc", "hidden": {"expr": "(view>0)+(bat_pct<1)>0"},
           "points": [P(*lvl[0]), P(*lvl[1]), ptop(a1), ptop(a0)]}
    dec = {"n": [poly(track, "soc_track"), soc]}
    return cabinet(BAT, "cab", dec)


def heatpump():
    x0, x1, y0, y1, h = HPU
    fan = poly(octagon("x", x0, (y0 + y1) / 2 - 0.25, h / 2, 0.42, -0.03), "fan0")
    hub = poly(octagon("x", x0, (y0 + y1) / 2 - 0.25, h / 2, 0.1, -0.05), "hub")
    grille = [line3([(x0 - 0.03, y1 - 0.45, z), (x0 - 0.03, y1 - 0.15, z)], "wire") for z in (0.3, 0.5, 0.7, 0.9)]
    lamp = poly(on_face("x", x0, y1 - 0.4, y1 - 0.2, 0.98, 1.06, -0.03),
                ["lamp_off", {"expr": "view*hp_on>0.5", "then": "lamp_ok"}])
    return box_faces(x0, x1, y0, y1, 0, h, RAMPS["hp"], quiet=QUIET_H, decals={"w": [fan, hub] + grille + [lamp]})


def tank_nodes():
    cx, cy, r, h = TANK
    rw = r * 2 * S / W0 * 100
    w = f"{round(rw)}%"
    eh = r * 2 * S * sinp / H0 * 100
    bh = h * KZ
    xs = anchor_x(cx, cy)
    ybase = lambda z: anchor_y(cx, cy, z)
    common_q = lambda cls, q: [cls, {"$": "view", "eq": 0, "then": q}]
    return [
        {"type": "box", "at": {"x": {"expr": xs}, "y": {"expr": ybase(0)}}, "width": w, "height": f"{max(1, round(eh))}%",
         "class": common_q("tank_bot", "tank_q"), "style": {"border-radius": 200}},
        {"type": "box", "at": {"x": {"expr": xs}, "y": {"expr": ybase(h / 2)}}, "width": w, "height": f"{round(bh)}%",
         "class": common_q("tank_body", "tank_q")},
        {"type": "box", "at": {"x": {"expr": xs}, "y": {"expr": ybase(h * 0.62)}}, "width": w, "height": 3,
         "class": "tank_band", "hidden": {"expr": "(view<1)+(dhw_on<1)>0"}},
        {"type": "box", "at": {"x": {"expr": xs}, "y": {"expr": ybase(h)}}, "width": w, "height": f"{max(1, round(eh))}%",
         "class": common_q("tank_top", "tank_qt"), "style": {"border-radius": 200}},
    ]


def pole():
    px, py = POLE
    s = 0.13
    out = box_faces(px - s, px + s, py - s, py + s, 0, 4.3, RAMPS["pole"], quiet=QUIET_E)
    out += box_faces(px - 0.65, px + 0.65, py - 0.08, py + 0.08, 4.3, 4.45, RAMPS["pole"], quiet=QUIET_E)
    # service wire to the house's front-left corner
    out.append(line3([(px + 0.55, py, 4.45), (px + 1.0, py - 0.9, 3.95), (HX0 + 0.05, HY1 - 0.05, HE - 0.2)], "wire"))
    return out


# ---------------------------------------------------------------- ground layer
def ellipse_poly(R, z, a0, a1, n, extra=None, cls="disc_top", sh=None):
    pts = []
    for k in range(n):
        t = math.radians(a0 + (a1 - a0) * k / (n - 1))
        pts.append([round(CX + KX * R * math.cos(t), 2), round(CY - KZ * z + KD * R * math.sin(t), 2)])
    if extra: pts += extra
    return {"type": "polygon", "points": pts, "class": cls}


def disc():
    out = []
    # contact shadow under the turntable
    for q in range(4):
        e = ellipse_poly(RD * 1.04, -RIM - 0.25, q * 90, q * 90 + 90, 13,
                         [[CX, round(CY + KZ * (RIM + 0.25), 2)]], "under")
        out.append(e)
    # rim: front half, strips shaded left (lit) to right
    rims = ["rim3", "rim4", "rim3", "rim2", "rim1", "rim0"]
    for k in range(6):
        a0, a1 = k * 30, k * 30 + 30
        top = []; bot = []
        for j in range(7):
            t = math.radians(a0 + (a1 - a0) * j / 6)
            x = round(CX + KX * RD * math.cos(t), 2)
            top.append([x, round(CY + KD * RD * math.sin(t), 2)])
            bot.append([x, round(CY + KZ * RIM + KD * RD * math.sin(t), 2)])
        out.append({"type": "polygon", "points": top + bot[::-1], "class": rims[5 - k]})
    for q in range(4):
        out.append(ellipse_poly(RD, 0, q * 90, q * 90 + 90, 15, [[CX, CY]]))
    for q in range(4):
        out.append(ellipse_poly(RD * 0.86, 0, q * 90, q * 90 + 90, 15, [[CX, CY]], "disc_in"))
    return out


def ticks():
    out = []
    for k in range(24):
        a = k * 15
        if a == 90: continue
        t = math.radians(a)
        p0 = (SHIFT[0] + (RD - 0.55) * math.cos(t), SHIFT[1] + (RD - 0.55) * math.sin(t), 0)
        p1 = (SHIFT[0] + (RD - 0.12) * math.cos(t), SHIFT[1] + (RD - 0.12) * math.sin(t), 0)
        out.append(line3([p0, p1], "tick"))
    # front marker: a small triangle on the rim at the house's front
    t = math.radians(90)
    tip = (SHIFT[0], SHIFT[1] + RD - 0.7, 0)
    out.append(poly([tip, (SHIFT[0] - 0.35, SHIFT[1] + RD - 0.12, 0), (SHIFT[0] + 0.35, SHIFT[1] + RD - 0.12, 0)], "tick_front"))
    return out


def shadow_box(x0, x1, y0, y1, h, hidden=None):
    du, dd = SH_DU * h, SH_DD * h
    Q = [(x0, y0, 0), (x1, y0, 0), (x1, y1, 0), (x0, y1, 0)]
    out = [poly(Q, "shadow", hidden, sh=(du, dd))]
    for i in range(4):
        a, b = Q[i], Q[(i + 1) % 4]
        out.append({"type": "polygon", "class": "shadow",
                    "points": [P(*a), P(*b), P(*b, sh=(du, dd)), P(*a, sh=(du, dd))],
                    **({"hidden": hidden} if hidden is not None else {})})
    return out


def ao(x0, x1, y0, y1, e=0.16, hidden=None):
    return poly([(x0 - e, y0 - e, 0), (x1 + e, y0 - e, 0), (x1 + e, y1 + e, 0), (x0 - e, y1 + e, 0)], "ao", hidden)


def shadows():
    out = []
    # house: eave footprint swept to eave height, plus the ridge
    du, dd = SH_DU * HE, SH_DD * HE
    out += shadow_box(HX0, HX1, HY0 - OV, HY1 + OV, HE)
    rdu, rdd = SH_DU * HR, SH_DD * HR
    for ye in (HY0 - OV, HY1 + OV):
        out.append({"type": "polygon", "class": "shadow", "points": [
            P(HX0, ye, 0, sh=(du, dd)), P(HX1, ye, 0, sh=(du, dd)), P(HX1, 0, 0, sh=(rdu, rdd)), P(HX0, 0, 0, sh=(rdu, rdd))]})
    out += shadow_box(GX0, GX1, GY0, GY1, GH)
    out += shadow_box(CAR[0], CAR[1], CAR[2], CAR[3], 1.2, hidden={"$": "ev_present", "eq": 0})
    out += shadow_box(INV[0], INV[1], INV[2], INV[3], INV[4])
    out += shadow_box(BAT[0], BAT[1], BAT[2], BAT[3], BAT[4])
    out += shadow_box(HPU[0], HPU[1], HPU[2], HPU[3], HPU[4])
    cx, cy, r, h = TANK
    out += shadow_box(cx - r * 0.85, cx + r * 0.85, cy - r * 0.85, cy + r * 0.85, h)
    px, py = POLE
    out += shadow_box(px - 0.13, px + 0.13, py - 0.13, py + 0.13, 4.3)
    out += [ao(HX0, HX1, HY0, HY1), ao(GX0, GX1, GY0, GY1), ao(*CAR[:4], e=0.05, hidden={"$": "ev_present", "eq": 0}),
            ao(*INV[:4]), ao(*BAT[:4]), ao(*HPU[:4]), ao(cx - r, cx + r, cy - r, cy + r, e=0.1)]
    return out


def ground():
    x0, x1, y0, y1 = CAR
    out = [poly([(GX0 + 0.25, GY1, 0), (GX1 - 0.25, GY1, 0), (GX1 - 0.25, 6.8, 0),
                 (GX0 + 0.25, 6.8, 0)], "drive")]
    out.append(line3([(x0, y0, 0), (x1, y0, 0), (x1, y1, 0), (x0, y1, 0), (x0, y0, 0)], "park",
                     {"$": "ev_present", "eq": 1}))
    return out


def energy_ground_flows():
    out = []
    px, py = POLE
    # grid: pole <-> inverter (import arrives at the inverter; export arrives at the pole)
    out += flow([(px + 0.2, py - 0.05, 0.02), (INV[0] - 0.05, 3.85, 0.02)], "grid_kw", "f_imp", "a_imp", "g",
                gate="grid_kw<0.05", rev="grid_dir<0", rev_acls="a_exp", rev_lcls="f_exp")
    # pv: riser foot -> inverter back
    out += flow([(-2.75, HY1 + 0.05, 0.02), (-2.75, INV[2] - 0.05, 0.02)], "pv_kw", "f_pv", "a_pv", "g",
                gate="pv_kw<0.05")
    # home: inverter -> house front wall
    out += flow([(-2.4, INV[2] - 0.05, 0.02), (-2.4, HY1 + 0.08, 0.02)], "home_kw", "f_home", "a_home", "g",
                gate="home_kw<0.05")
    # battery: inverter <-> battery (bat_dir 1 = charging)
    out += flow([(INV[1] + 0.05, 3.82, 0.02), (BAT[0] - 0.05, 3.82, 0.02)], "bat_kw", "f_bat", "a_bat", "g",
                gate="bat_kw<0.05", rev="bat_dir<0")
    # ev: house right wall -> along the garage front -> wallbox riser foot
    out += flow([(HX1 + 0.05, 1.95, 0.02), (5.45, 1.95, 0.02), (5.45, GY1 + 0.1, 0.02)], "ev_kw", "f_ev", "a_ev", "g",
                gate="(ev_kw<0.05)+(ev_present<1)+(ev_plugged<1)")
    # the arrowhead of the ground leg is redundant with the riser's: drop it
    out.pop()
    return out


def heat_ground_flows():
    out = []
    x0, x1, y0, y1, h = HPU
    out += flow([(x1 + 0.05, 0.6, 0.02), (HX0 - 0.08, 0.6, 0.02)], "hp_kw", "f_heat", "a_heat", "g",
                gate="(hp_on<1)+(z1_on<1)")
    out += flow([(x1 + 0.05, 0.05, 0.02), (HX0 - 0.08, 0.05, 0.02)], "hp_kw", "f_heat", "a_heat", "g",
                gate="(hp_on<1)+(z2_on<1)")
    cx, cy, r, th = TANK
    out += flow([(cx, y0 - 0.05, 0.02), (cx, cy + r + 0.05, 0.02)], "hp_kw", "f_dhw", "a_dhw", "g",
                gate="(hp_on<1)+(dhw_on<1)")
    return out


# ---------------------------------------------------------------- BSP ordering
def vis_side(alpha_deg):
    """expr true (1) when the viewer is on the side the world-normal angle alpha points to."""
    return f"sin({f(ang(alpha_deg - Y0), 1)}-yaw)>0"


def grp(gid, children, hidden=None):
    """shapes groups of at most SHAPES_MAX children, same hidden on each part"""
    out = []
    for k in range(0, max(1, len(children)), _art.SHAPES_MAX):
        g = {"type": "shapes", "id": gid if k == 0 else f"{gid}_{k // _art.SHAPES_MAX}", "width": "100%", "height": "100%",
             "at": [50, 50], "children": children[k:k + _art.SHAPES_MAX]}
        if hidden is not None: g["hidden"] = hidden
        out.append(g)
    return out


def seq_split(alpha, A, B):
    """Painter order across a separating plane whose normal (world angle alpha) points to A.
    A: list of (name, builder) is drawn twice (before B when the viewer is behind the plane,
    after B when in front); each copy's visibility condition is appended."""
    cond = vis_side(alpha)
    out = []
    for nm, nodes, conds in A: out.append((nm + "_b", nodes, conds + [f"({cond})"]))   # hidden when viewer on A side
    out += B
    for nm, nodes, conds in A: out.append((nm + "_f", nodes, conds + [f"({cond})<1"]))  # hidden when not
    return out


def leaf(nm, nodes, extra=None):
    return [(nm, nodes, [extra] if extra else [])]


def model_sequence():
    car_nodes, car_gate = car()
    cars = [(n) for n in car_nodes]
    # house side: {house} behind plane y=2.95; {inverter, battery} in front, split by x=-1.75
    ib = seq_split(0, leaf("bat", battery()), leaf("inv", inverter()))
    hs = seq_split(90, ib, leaf("house", house()))
    # garage side: {garage} behind plane y=1.95; {car} in front
    gs = seq_split(90, leaf("car", cars, "ev_present<1"), leaf("garage", garage()))
    right = seq_split(0, gs, hs)            # plane x=2.5, normal +x points to the garage side
    # left of the house (x < -3): pole (front, plane y=2.9), heat pump, tank (back, plane y=-1.0)
    lt = seq_split(270, leaf("tank", tank_nodes()), leaf("hp", heatpump()))
    left = seq_split(90, leaf("pole", pole()), lt)
    return seq_split(180, left, right)      # plane x=-3, normal -x points to the left set


def to_nodes(seq):
    nodes = []
    for nm, children, conds in seq:
        hid = None
        conds = [c for c in conds if c]
        if conds:
            hid = {"expr": "+".join(f"({c})" for c in conds) + ">0"}
            if len(hid["expr"]) > 200: raise SystemExit(f"hidden too long: {nm}")
        if nm.startswith("tank"):
            # widget boxes, not a shapes group: wrap in a box
            box = {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "children": children}
            if hid: box["hidden"] = hid
            nodes.append(box)
        else:
            nodes += grp("m_" + nm, children, hid)
    return nodes


# ---------------------------------------------------------------- callouts and header
CHIP_W = 25          # percent of the model box
ROWS_E = [26, 41.5, 57, 72.5, 88]
ROWS_H = [29, 46, 63, 80]


def callout(cid, anchor, row_y, line1, line2, hidden=None):
    """Value-first chip (value + unit, then a caption line) that sits left or right of the model
    depending on which side its anchor has turned to, with a leader from its inner edge to a dot."""
    ax, ay = anchor_x(anchor[0], anchor[1]), anchor_y(*anchor)
    r, g = polar(anchor[0], anchor[1])
    side = f"cos({f(g, 1)}-yaw)<0"
    xl, xr = CHIP_W / 2 + 0.5, 100 - CHIP_W / 2 - 0.5
    chip = {"type": "col", "id": cid, "class": ["chip", {"expr": side, "then": "chip_l"}], "width": f"{CHIP_W}%",
            "at": {"x": {"expr": f"{side} ? {f(xl)} : {f(xr)}"}, "y": row_y},
            "children": [{"type": "row", "class": ["ln1", {"expr": side, "then": "ln_l"}], "width": "fill", "children": line1},
                         {"type": "row", "class": ["ln2", {"expr": side, "then": "ln_l"}], "width": "fill", "children": line2}]}
    lead = {"type": "line", "class": "lead",
            "points": [[{"expr": f"{side} ? {f(CHIP_W + 0.5)} : {f(100 - CHIP_W - 0.5)}"}, row_y], [{"expr": ax}, {"expr": ay}]]}
    dot = {"type": "box", "class": "dot", "width": 5, "height": 5, "at": [{"expr": ax}, {"expr": ay}]}
    for n in (chip, lead, dot):
        if hidden is not None: n["hidden"] = hidden
    return chip, [lead, dot]


def vnum(lid, key, mn, mx, step, hidden=None):
    n = {"type": "label", "id": lid, "class": "val", "text": {"$": key, "min": mn, "max": mx, "step": step}}
    if hidden is not None: n["hidden"] = hidden
    return n


def cap(text, lid=None, hidden=None, cls="cap"):
    n = {"type": "label", "class": cls, "text": text}
    if lid: n["id"] = lid
    if hidden is not None: n["hidden"] = hidden
    return n


def energy_callouts():
    chips, leads = [], []
    no_ev = "(ev_present<1)"
    specs = [
        ("c_pv", (-0.6, HY1 * 0.5, (HE + HR) / 2), ROWS_E[0],
         [vnum("v_pv", "pv_kw", 0, 30, 0.1), cap("kW", cls="unit")], [cap("solar")]),
        ("c_inv", ((INV[0] + INV[1]) / 2, INV[3], 1.0), ROWS_E[1],
         [vnum("v_inv", "inv_kw", 0, 30, 0.1), cap("kW", cls="unit")], [cap("inverter")]),
        ("c_home", (0.0, HY1, 2.2), ROWS_E[2],
         [vnum("v_home", "home_kw", 0, 50, 0.1), cap("kW", cls="unit")], [cap("home")]),
        ("c_bat", ((BAT[0] + BAT[1]) / 2, BAT[3], 1.2), ROWS_E[3],
         [vnum("v_bat", "bat_pct", 0, 100, 1), cap("%", cls="unit"), cap("battery", cls="name")],
         [cap({"$": "bat_kw", "min": 0, "max": 20, "step": 0.1}, "v_batkw", cls="capv"),
          cap({"$": "bat_dir", "eq": 1, "then": "kW in", "else": "kW out"}, "v_batdir")]),
        ("c_car", ((CAR[0] + CAR[1]) / 2, (CAR[2] + CAR[3]) / 2, 1.3), ROWS_E[4],
         [vnum("v_soc", "ev_soc", 0, 100, 1, {"$": "ev_present", "eq": 0}),
          cap("%", cls="unit", hidden={"$": "ev_present", "eq": 0}),
          cap("car", cls="name", hidden={"$": "ev_present", "eq": 0}),
          cap("No car", "v_nocar", {"$": "ev_present", "eq": 1}, cls="val")],
         [          cap({"$": "ev_kw", "min": 0, "max": 22, "step": 0.1}, "v_evkw",
              {"expr": f"(ev_kw<0.05)+(ev_plugged<1)+{no_ev}>0"}, cls="capv"),
          cap("kW in", "v_evin", {"expr": f"(ev_kw<0.05)+(ev_plugged<1)+{no_ev}>0"}),
          cap("plugged in", "v_evidle", {"expr": f"(ev_kw>=0.05)+(ev_plugged<1)+{no_ev}>0"}),
          cap("not plugged", "v_evunpl", {"expr": f"(ev_plugged>0)+{no_ev}>0"}),
          cap("parking bay free", "v_evfree", {"$": "ev_present", "eq": 1})]),
    ]
    for cid, anc, ry, l1, l2 in specs:
        c, l = callout(cid, anc, ry, l1, l2); chips.append(c); leads += l
    return chips, leads


def heat_callouts():
    chips, leads = [], []
    specs = [
        ("c_z2", (HX0 + 0.6, 0.0, 2.3), ROWS_H[0],
         [vnum("v_z2sp", "z2_sp", 5, 30, 0.5), cap("°C set", cls="unit")],
         [cap("zone 2"), cap({"$": "z2_on", "eq": 1, "then": "heating", "else": "idle"}, "v_z2on", cls="capv")]),
        ("c_z1", (HX0 + 0.6, 0.0, 0.8), ROWS_H[1],
         [vnum("v_z1sp", "z1_sp", 5, 30, 0.5), cap("°C set", cls="unit")],
         [cap("zone 1"), cap({"$": "z1_on", "eq": 1, "then": "heating", "else": "idle"}, "v_z1on", cls="capv")]),
        ("c_hp", ((HPU[0] + HPU[1]) / 2, (HPU[2] + HPU[3]) / 2, HPU[4]), ROWS_H[2],
         [vnum("v_hp", "hp_kw", 0, 30, 0.1), cap("kW", cls="unit")],
         [cap("heat pump"), cap({"$": "hp_on", "eq": 1, "then": "on", "else": "off"}, "v_hpon", cls="capv")]),
        ("c_dhw", (TANK[0], TANK[1], TANK[3]), ROWS_H[3],
         [vnum("v_dhw", "dhw_t", 0, 99, 1), cap("°C", cls="unit")],
         [cap("hot water"), cap({"$": "dhw_on", "eq": 1, "then": "heating", "else": "idle"}, "v_dhwon", cls="capv")]),
    ]
    for cid, anc, ry, l1, l2 in specs:
        c, l = callout(cid, anc, ry, l1, l2); chips.append(c); leads += l
    return chips, leads


def tab(tid, text, v, width):
    return {"type": "row", "id": tid, "width": width, "height": "7mm", "align": "center", "justify": "center",
            "class": ["tab", {"$": "view", "eq": v, "then": "tab_on"}], "on": {"tap": {"set": {"view": v}}},
            "children": [{"type": "label", "class": ["tabt", {"$": "view", "eq": v, "then": "tabt_on"}], "text": text}]}


def header():
    gpick = {"$": "grid_dir", "eq": 1, "then": "imp", "else": "exp"}
    hero_e = {"type": "row", "id": "hero_e", "gap": "1.5mm", "align": "center", "hidden": {"$": "view", "eq": 1},
              "children": [
        {"type": "col", "gap": 0, "align": "end", "children": [
            {"type": "label", "id": "h_dir", "class": ["hdir", gpick],
             "text": {"$": "grid_dir", "eq": 1, "then": "Importing", "else": "Exporting"}},
            {"type": "label", "id": "h_dir2", "class": "cap",
             "text": {"$": "grid_dir", "eq": 1, "then": "from the grid", "else": "to the grid"}}]},
        {"type": "label", "id": "h_grid", "class": ["hnum", gpick], "text": {"$": "grid_kw", "min": 0, "max": 99, "step": 0.1}},
        {"type": "label", "class": ["hunit", gpick], "text": "kW"}]}
    def zone(lid, key, name):
        return {"type": "col", "gap": 0, "align": "end", "children": [
            {"type": "row", "gap": "0.5mm", "align": "start", "children": [
                {"type": "label", "id": lid, "class": "hnum2", "text": {"$": key, "min": 0, "max": 50, "step": 0.1}},
                {"type": "label", "class": "hunit2", "text": "°C"}]},
            {"type": "label", "class": "cap", "text": name}]}
    hero_h = {"type": "row", "id": "hero_h", "gap": "2mm", "align": "start", "hidden": {"$": "view", "eq": 0},
              "children": [zone("h_z1", "z1_t", "zone 1 · ground"), zone("h_z2", "z2_t", "zone 2 · upper")]}
    return {"type": "row", "id": "header", "width": "fill", "padding": "1.5mm", "gap": "1mm",
            "align": "start", "justify": "space-between", "children": [
        {"type": "row", "gap": "2mm", "children": [tab("tab_energy", "Energy", 0, "12mm"), tab("tab_heat", "Heat pump", 1, "16mm")]},
        hero_e, hero_h]}


CLASSES.update({
    "hdir": {"font": "title"},
    "hnum": {"font": "numeral", "text-align": "end"}, "hunit": {"font": "title"},
    "hnum2": {"font": "numeral", "color": "fg", "text-align": "end"}, "hunit2": {"font": "label", "color": "muted"},
    "imp": {"color": "danger"}, "exp": {"color": "ok"},
    "tab": {"background-color": "surface-1", "border-radius": "1.5mm", "border-width": 1, "border-color": "outline",
            "while": [{"state": "pressed", "background-color": "surface-3"}]},
    "tab_on": {"background-color": "accent", "border-color": "accent"},
    "tabt": {"font": "label", "color": "muted"}, "tabt_on": {"color": "on-accent"},
    "chip": {"padding": "0.6mm", "gap": 0, "align": "start"}, "chip_l": {"align": "end"},
    "ln1": {"gap": "0.8mm", "align": "end", "justify": "start"}, "ln2": {"gap": "0.6mm", "justify": "start"},
    "ln_l": {"justify": "end"}, "name": {"font": "caption", "color": "muted"},
    "unit": {"font": "label", "color": "muted"},
    "capv": {"font": "caption", "color": "fg"},
    "val": {"font": "title", "color": "fg", "text-align": "end"},
})


def build():
    m = model_sequence()
    ground_children = disc() + ticks() + shadows() + ground()
    e_chips, e_leads = energy_callouts()
    h_chips, h_leads = heat_callouts()
    model = {"type": "box", "id": "model", "width": "100%", "height": "100%", "at": [50, 50],
             "when": {"wide": {"width": "90%"}}, "children": [
        *grp("ground", ground_children),
        *grp("flows_e", energy_ground_flows(), {"$": "view", "eq": 1}),
        *grp("flows_h", heat_ground_flows(), {"$": "view", "eq": 0}),
        *to_nodes(m),
        *grp("leads_e", e_leads, {"$": "view", "eq": 1}),
        *grp("leads_h", h_leads, {"$": "view", "eq": 0}),
        {"type": "box", "id": "chips_e", "width": "100%", "height": "100%", "at": [50, 50],
         "hidden": {"$": "view", "eq": 1}, "children": e_chips},
        {"type": "box", "id": "chips_h", "width": "100%", "height": "100%", "at": [50, 50],
         "hidden": {"$": "view", "eq": 0}, "children": h_chips},
        {"type": "label", "id": "drag_hint", "class": "hint", "at": [50, 96], "text": "drag to turn"},
    ]}
    root = {"type": "box", "id": "stage", "width": "fill", "height": "fill", "style": {"background-color": "bg"},
            "drag": {"mode": "relative", "slop": "1mm",
                     "x": {"set": "yaw", "min": -3600, "max": 3600, "step": 1, "direction": "to-right", "travel": "1000mm"}},
            "children": [model, {"type": "col", "id": "top", "width": "100%", "height": "100%", "at": [50, 50],
                                 "justify": "start", "children": [header()]}]}
    return {"lumilang": 1, "id": "turntable_house", "classes": CLASSES, "root": root}


# the house turned by the local `yaw` (degrees) a drag on the stage writes
YAW = {"yaw30": {"yaw": 30}, "yaw60": {"yaw": 60}, "yaw90": {"yaw": 90}, "heat-yaw60": {"view": 1, "yaw": 60}}

__name__ == "__main__" and sys.exit(_art.house(__file__, build, more=YAW, local={"yaw": 0}))

