#!/usr/bin/env python3
"""Generate turntable_house_3d.lumi.json - turntable_house as a 3D scene the panel projects itself (UI-104).

The world, light, palette, readings and drag are turntable_house's; the decals, flows and chips come from
turntable_house_v2's builders, which hand back world geometry. This file writes that world as solids, faces and
polylines in one `shapes` group with a `camera`: the panel turns, culls, shades and depth-sorts them, where
turntable_house ships a sin/cos expression per corner and v2 one group per quarter of the turn.
"""
import importlib.util
import sys
from os.path import dirname, realpath

HERE = dirname(realpath(__file__))
EXAMPLES = dirname(HERE)
sys.path.append(EXAMPLES)
import _art  # noqa: E402
from _common import main  # noqa: E402

_spec = importlib.util.spec_from_file_location("turntable_house_v2", f"{EXAMPLES}/turntable_house_v2/generate.py")
V2 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(V2)
V1 = V2.V1   # its builders now hand back geometry (V2's IR), not projected JSON
V2_DOC = V2.build()
CALLOUTS = []   # (id, world anchor, row, hidden) of every chip V1 builds: the scene draws its lead and dot
_v1_callout = V1.callout


def _note_callout(cid, anchor, row_y, line1, line2, hidden=None):
    CALLOUTS.append((cid, anchor, row_y, hidden))
    return _v1_callout(cid, anchor, row_y, line1, line2, hidden)


V1.callout = _note_callout
V1.energy_callouts()
V1.heat_callouts()
V1.callout = _v1_callout

SX, SY = V1.SHIFT   # the world point under the turntable's centre becomes the origin


def f(v):
    return float(V1.f(v, 2))


def W(p):
    x, y, z = p
    return [f(x - SX), f(y - SY), z if isinstance(z, dict) else f(z)]


# ---------------------------------------------------------------- V2's IR as 3D nodes
def hidden_of(h):
    """V2's hidden (a condition, or a Hide of conditions and back-face Culls) without the Culls: a decal's
    facing is its solid's face (`on-face`)."""
    parts = [p for p in (h if isinstance(h, list) else [h]) if p is not None and not isinstance(p, V2.Cull)]
    if any(p == 1 for p in parts):
        return True
    texts = list(dict.fromkeys(V2.text_of(p) for p in parts))
    if not texts:
        return None
    return V2.as_binding(texts[0]) if len(texts) == 1 else {"expr": " + ".join(f"({t})" for t in texts) + " > 0"}


def also_hidden(node, cond):
    """`node` hidden also while `cond` (a `$` comparison) holds."""
    h = node.get("hidden")
    if h is None:
        node["hidden"] = cond
    else:
        a = V2.text_of(h)
        node["hidden"] = {"expr": f"({a}) + ({V2.text_of(cond)}) > 0"}
    return node


def ramp_class(shade):
    """A shaded face's class: its ramp's name, the quiet ramp in the other tab, a lit look last."""
    n, ramp, quiet, emissive = shade
    cls = [ramp[0][:-1]]
    if quiet is not None:
        cls.append({"$": "view", "eq": quiet["eq"], "then": "qs"})
    if emissive:
        cls.append({"expr": emissive[0], "then": emissive[1]})
    return cls if len(cls) > 1 else cls[0]


def node3(ir, on=None):
    """One IR polygon or line as a face or polyline, a decal on face `on` of its solid when given."""
    n = {"type": "face" if ir["_ir"] == "polygon" else "polyline",
         "class": ramp_class(ir["shade"]) if ir.get("shade") else ir["cls"],
         "points": [W(p) for p in ir["pts"]]}
    if on is not None:
        n["on-face"] = on
    if ir.get("width"):
        n["style"] = {"stroke-width": ir["width"]}
    h = hidden_of(ir.get("hidden"))
    if h is not None:
        n["hidden"] = h
    return n


def decals(irs, on=None):
    out = []
    for x in irs:
        out += decals(x, on) if isinstance(x, list) else [node3(x, on)]
    return out


# ---------------------------------------------------------------- solids
F_S, F_N, F_W, F_E, F_TOP = 0, 1, 2, 3, 4   # a cuboid's faces: -y, +y, -x, +x, top
QUIET_E = {"$": "view", "eq": 1, "then": "qs"}
QUIET_H = {"$": "view", "eq": 0, "then": "qs"}


def box(x0, x1, y0, y1, z0, z1, cls, kids=(), top=None, **kw):
    n = {"type": "cuboid", "class": cls, "position": W(((x0 + x1) / 2, (y0 + y1) / 2, z0)),
         "size": [f(x1 - x0), f(y1 - y0), f(z1 - z0)] + ([f(top[0]), f(top[1])] if top else []), **kw}
    if kids:
        n["children"] = list(kids)
    return n


def caster(n, hidden=None):
    c = {k: v for k, v in n.items() if k not in ("children", "class", "hidden")}
    c.update({"class": "shadow", "cast": True})
    if hidden is not None:
        c["hidden"] = hidden
    return c


v = V1
HOUSE_PROFILE = [(v.HY0, 0), (v.HY1, 0), (v.HY1, v.HE), (0, v.HR), (v.HY0, v.HE)]   # its faces: 0 floor, 1 front,
H_N, H_S, H_W, H_E = 1, 4, 5, 6                                                     # 2-3 under the roof, 4 back, 5-6 gables


def house():
    xr, win_e, win_u = -2.75, "view*z1_on>0.5", "view*z2_on>0.5"

    def wins(axis, c, o, spans):
        return [v.poly(v.on_face(axis, c, a0, a1, z0, z1, o),
                       ["glass2", {"expr": win_e if z1 <= v.FL else win_u, "then": "glow"}]) for a0, a1, z0, z1 in spans]
    kids = decals([v.poly(v.on_face("y", v.HY1, -0.45, 0.45, 0, 1.3, 0.03), "door2")]
                  + wins("y", v.HY1, 0.03, [(-2.2, -1.3, 0.45, 1.15), (0.9, 1.9, 0.45, 1.15), (-2.2, -1.3, 1.95, 2.65),
                                            (-0.4, 0.5, 1.95, 2.65), (0.9, 1.9, 1.95, 2.65)])
                  + v.flow([(xr, v.HY1 + 0.05, v.HE - 0.05), (xr, v.HY1 + 0.05, 1.35)], "pv_kw", "f_pv", "a_pv", "y",
                           gate="(view>0)+(pv_kw<0.05)"), H_N)
    kids += decals(wins("y", v.HY0, -0.03, [(1.3, 2.2, 0.45, 1.15), (-1.6, -0.6, 0.45, 1.15), (1.3, 2.2, 1.95, 2.65),
                                            (-1.6, -0.6, 1.95, 2.65)]), H_S)
    kids += decals(wins("x", v.HX0, -0.03, [(-1.9, -1.0, 0.45, 1.15), (1.1, 1.9, 0.45, 1.15), (-1.9, -1.0, 1.95, 2.65),
                                            (1.1, 1.9, 1.95, 2.65), (-0.35, 0.35, 3.3, 3.9)])
                   + v.flow([(v.HX0 - 0.05, 0.6, 0.02), (v.HX0 - 0.05, 0.6, 1.0)], "hp_kw", "f_heat", "a_heat", "x",
                            gate="(view<1)+(z1_on<1)+(hp_on<1)")
                   + v.flow([(v.HX0 - 0.05, 0.05, 0.02), (v.HX0 - 0.05, 0.05, 2.5)], "hp_kw", "f_heat", "a_heat", "x",
                            gate="(view<1)+(z2_on<1)+(hp_on<1)"), H_W)
    kids += decals(wins("x", v.HX1, 0.03, [(-1.4, -0.5, 2.75, 3.05), (-0.35, 0.35, 3.3, 3.9)]), H_E)
    walls = {"type": "extrusion", "class": "wall", "position": W(((v.HX0 + v.HX1) / 2, 0, 0)),
             "size": [f(v.HX1 - v.HX0)], "points": [[f(y), f(z)] for y, z in HOUSE_PROFILE],
             "open": [0, 2, 3], "children": kids}
    nf = v.outward(v.roof_planes()[0], v.normal(v.roof_planes()[0]))
    solar = []
    for i in range(4):
        for j in range(2):
            u0, v0 = v.HX0 + 0.35 + i * 1.18, 0.12 + j * 0.42
            solar.append({"type": "face", "class": ramp_class((nf, v.RAMPS["solar"], {"eq": 1}, None)),
                          "points": [W(point) for point in v.on_roof(u0, u0 + 1.08, v0, v0 + 0.38)], "on-face": 1})
    roof = {"type": "prism", "class": "roof", "position": W(((v.HX0 + v.HX1) / 2, 0, 0)),
            "size": [f(v.HX1 - v.HX0), f(v.HY1 - v.HY0), f(v.HE), f(v.HR), f(v.OV)], "children": solar}
    return [walls, roof]


def garage():
    wb = (5.2, 5.7, 0.75, 1.55)
    dec = [v.poly(v.on_face("y", v.GY1, 2.85, 5.0, 0, 2.05, 0.03), "gdoor2")]
    dec += [v.line3([(2.9, v.GY1 + 0.05, 0.4 + k * 0.45), (4.95, v.GY1 + 0.05, 0.4 + k * 0.45)], "wire") for k in range(4)]
    dec += v.flow([(5.45, v.GY1 + 0.06, 0.02), (5.45, v.GY1 + 0.06, wb[2])], "ev_kw", "f_ev", "a_ev", "y",
                  gate="(view>0)+(ev_kw<0.05)+(ev_present<1)+(ev_plugged<1)")
    g = box(v.GX0, v.GX1, v.GY0, v.GY1, 0, v.GH, "garage", decals(dec, F_N), open=[F_W])
    lamp = v.poly(v.on_face("y", v.GY1 + 0.22, 5.33, 5.57, 1.25, 1.42, 0.02),
                  ["lamp_off", {"expr": "(view<1)*(ev_kw>0.05)*ev_plugged>0.5", "then": "lamp_ok"}])
    wbox = box(wb[0], wb[1], v.GY1, v.GY1 + 0.22, wb[2], wb[3], ["cab", QUIET_E], decals([lamp], F_N))
    return [g, wbox]


def car():
    x0, x1, y0, y1 = v.CAR
    gone = {"$": "ev_present", "eq": 0}
    zb0, zb1 = 0.22, 0.92
    qh = lambda c: [c, {"$": "view", "eq": 1, "then": "quiet2"}]
    kids = decals([v.poly(v.octagon("x", x0, y, 0.36, 0.36, -0.04), "wheel") for y in (y0 + 0.85, y1 - 0.85)], F_W)
    kids += decals([v.poly(v.octagon("x", x1, y, 0.36, 0.36, 0.04), "wheel") for y in (y0 + 0.85, y1 - 0.85)], F_E)
    kids += decals([v.poly(v.on_face("y", y1, x0 + 0.15, x0 + 0.55, 0.6, 0.8, 0.03), qh("head")),
                    v.poly(v.on_face("y", y1, x1 - 0.55, x1 - 0.15, 0.6, 0.8, 0.03), qh("head"))], F_N)
    kids += decals([v.poly(v.on_face("y", y0, x0 + 0.15, x1 - 0.15, 0.62, 0.74, -0.03), qh("tail"))], F_S)
    cab = [(5.45, v.GY1 + 0.25, 1.0), (5.5, 1.9, 0.35), (5.25, 2.35, 0.3), (x1 + 0.02, y0 + 0.35, 0.7)]
    kids += decals([v.line3(cab, "cable", {"expr": "(ev_plugged<1)+(view>0)>0"}, "0.45mm")])
    body = box(x0, x1, y0, y1, zb0, zb1, ["car", QUIET_E], kids, hidden=gone)
    b = (x0 + 0.12, x1 - 0.12, y0 + 0.9, y1 - 1.25)
    t = (x0 + 0.32, x1 - 0.32, y0 + 1.35, y1 - 1.7)
    top = {"type": "face", "class": ["car", QUIET_E],
           "points": [W((t[0], t[2], 1.5)), W((t[1], t[2], 1.5)), W((t[1], t[3], 1.5)), W((t[0], t[3], 1.5))]}
    cabin = box(b[0], b[1], b[2], b[3], zb1, 1.5, ["carg", QUIET_E], [top], top=(t[1] - t[0], t[3] - t[2]),
                open=[F_TOP], hidden=gone)
    return [body, cabin]


def inverter():
    x0, x1, y0, y1, h = v.INV
    dec = [v.poly(v.on_face("y", y1, x0 + 0.15, x1 - 0.15, 0.75, 1.05, 0.02), "screen"),
           v.poly(v.on_face("y", y1, x0 + 0.3, x1 - 0.3, 0.45, 0.55, 0.02),
                  ["lamp_off", {"expr": "(view<1)*(inv_kw>0.05)>0.5", "then": "lamp_ok"}])]
    return box(x0, x1, y0, y1, 0, h, ["inv", QUIET_E], decals(dec, F_N))


def battery():
    x0, x1, y0, y1, h = v.BAT
    a0, a1, zb, zt = x0 + 0.25, x1 - 0.25, 0.2, h - 0.2
    yy = y1 + 0.03
    ztop = {"expr": f"{f(zb)} + {V1.f((zt - zb) / 100, 4)} * bat_pct"}
    socket = {"type": "face", "class": "soc", "hidden": {"expr": "(view>0)+(bat_pct<1)>0"}, "on-face": F_N,
           "points": [W((a0, yy, zb)), W((a1, yy, zb)), W((a1, yy, ztop)), W((a0, yy, ztop))]}
    return box(x0, x1, y0, y1, 0, h, ["cab", QUIET_E],
               decals([v.poly(v.on_face("y", y1, a0, a1, zb, zt, 0.02), "soc_track")], F_N) + [socket])


def heatpump():
    x0, x1, y0, y1, h = v.HPU
    dec = [v.poly(v.octagon("x", x0, (y0 + y1) / 2 - 0.25, h / 2, 0.42, -0.03), "fan0"),
           v.poly(v.octagon("x", x0, (y0 + y1) / 2 - 0.25, h / 2, 0.1, -0.05), "hub")]
    dec += [v.line3([(x0 - 0.03, y1 - 0.45, z), (x0 - 0.03, y1 - 0.15, z)], "wire") for z in (0.3, 0.5, 0.7, 0.9)]
    dec += [v.poly(v.on_face("x", x0, y1 - 0.4, y1 - 0.2, 0.98, 1.06, -0.03),
                   ["lamp_off", {"expr": "view*hp_on>0.5", "then": "lamp_ok"}])]
    return box(x0, x1, y0, y1, 0, h, ["hp", QUIET_H], decals(dec, F_W))


def tank():
    """turntable_house's four boxes, each at a world point the panel projects: a cylinder looks the same from
    every side, so it stays a drawing and is not a solid."""
    cx, cy, r, h = v.TANK
    nodes = v.tank_nodes()
    out = []
    for n, z in zip(nodes, (0, h / 2, h * 0.62, h)):
        b = {k: x for k, x in n.items() if k != "at"}
        b["position"] = W((cx, cy, z))
        out.append(b)
    out[0]["children"] = out[1:]
    return out[0]


def pole():
    px, py = v.POLE
    s = 0.13
    wire = v.line3([(px + 0.55, py, 4.45), (px + 1.0, py - 0.9, 3.95), (v.HX0 + 0.05, v.HY1 - 0.05, v.HE - 0.2)], "wire")
    return [box(px - s, px + s, py - s, py + s, 0, 4.3, ["pole", QUIET_E]),
            box(px - 0.65, px + 0.65, py - 0.08, py + 0.08, 4.3, 4.45, ["pole", QUIET_E], decals([wire]))]


def shadows():
    """Each solid's shadow, drawn by the panel as the hull of its corners moved along the light."""
    cx, cy, r, h = v.TANK
    px, py = v.POLE
    gone = {"$": "ev_present", "eq": 0}
    house = {"type": "extrusion", "position": W(((v.HX0 + v.HX1) / 2, 0, 0)), "size": [f(v.HX1 - v.HX0)],
             "points": [[f(y), f(z)] for y, z in [(v.HY0 - v.OV, 0), (v.HY1 + v.OV, 0), (v.HY1 + v.OV, v.HE),
                                                           (0, v.HR), (v.HY0 - v.OV, v.HE)]]}
    out = [caster(house), caster(box(v.GX0, v.GX1, v.GY0, v.GY1, 0, v.GH, "")),
           caster(box(*v.CAR, 0, 1.2, ""), gone)]
    for x0, x1, y0, y1, hh in (v.INV, v.BAT, v.HPU):
        out.append(caster(box(x0, x1, y0, y1, 0, hh, "")))
    out.append(caster(box(cx - r * 0.85, cx + r * 0.85, cy - r * 0.85, cy + r * 0.85, 0, h, "")))
    out.append(caster(box(px - 0.13, px + 0.13, py - 0.13, py + 0.13, 0, 4.3, "")))
    ao = [v.ao(v.HX0, v.HX1, v.HY0, v.HY1), v.ao(v.GX0, v.GX1, v.GY0, v.GY1),
          v.ao(*v.CAR[:4], e=0.05, hidden=gone), v.ao(*v.INV[:4]), v.ao(*v.BAT[:4]), v.ao(*v.HPU[:4]),
          v.ao(cx - r, cx + r, cy - r, cy + r, e=0.1)]
    return out + decals(ao)


def scene():
    flows_e = [also_hidden(n, {"$": "view", "eq": 1}) for n in decals(v.energy_ground_flows())]
    flows_h = [also_hidden(n, {"$": "view", "eq": 0}) for n in decals(v.heat_ground_flows())]
    model = house() + garage() + car() + [inverter(), battery(), heatpump(), tank()] + pole()
    camera = {"angle": {"expr": f"yaw + {f(v.Y0)}"}, "pitch": f(v.PHI),
              "scale": [round(v.KX, 4), round(v.S / v.H0 * 100, 4)], "at": [f(v.CX), f(v.CY)],
              "light": [round(v.LU, 4), round(v.LD, 4), round(v.LZ, 4)], "levels": v.LEVELS,
              "ramps": {"qs": [0.3]}, "shadow": v.SH_K}
    return {"type": "shapes", "id": "scene", "width": "100%", "height": "100%", "at": [50, 50], "camera": camera,
            "children": decals(v.ticks()) + shadows() + decals(v.ground()) + flows_e + flows_h + model}


# ---------------------------------------------------------------- chips on projected anchors
def side_key(cid):
    return "side_" + cid[2:]


def leads():
    """Each chip's lead and dot as scene items at its world anchor: the panel projects them, and publishes which side of
    the camera's axis the anchor turned to as `side_<chip>` (1 left), which the chip reads instead of a sine."""
    out = []
    for cid, anc, row, hid in CALLOUTS:
        view = {"$": "view", "eq": 1 if cid in ENERGY_CHIPS else 0}
        hidden = view if hid is None else hid
        at = W(anc)
        out.append({"type": "polyline", "class": "lead", "points": [at], "side": {"set": side_key(cid)}, "hidden": hidden,
                    "lead": [[f(V1.CHIP_W + 0.5), row], [f(100 - V1.CHIP_W - 0.5), row]]})
        out.append({"type": "box", "class": "dot", "width": 5, "height": 5, "position": at, "hidden": hidden})
    return out


def on_side(n, key):
    """A chip with its side read from `key`: V1's `cos(...)<0` picks become reads of the key."""
    if isinstance(n, list):
        return [on_side(x, key) for x in n]
    if not isinstance(n, dict):
        return n
    if isinstance(n.get("expr"), str) and "cos(" in n["expr"]:
        e = n["expr"]
        if "then" in n:
            return {"$": key, "eq": 1, "then": n["then"]}
        return {"expr": f"{key} ? {e.split('?')[1].strip()}"}   # a place takes no condition: an expression, no sine
    return {k: on_side(v, key) for k, v in n.items()}


ENERGY_CHIPS = set()
FLOW_MAX_KW = 10   # dots at their fastest and densest from here; the stroke's own steps are at 2 and 6 kW


def dist2(p, q):
    return (p[0] - q[0]) ** 2 + (p[1] - q[1]) ** 2


def flowing(kids):
    """Every energy and heat path a flow (LumiLang's `motion: {kind: flow}`, dots along the projected line): its speed from
    the kW its stroke steps on, its direction toward its arrowhead (V2 draws some paths tip first: those turn round)."""
    def key_of(n):
        for c in n.get("class", []) if isinstance(n.get("class"), list) else []:
            e = c.get("expr", "") if isinstance(c, dict) else ""
            if e.endswith(">= 2"):
                return e.split()[0]
        return None
    for i, n in enumerate(kids):
        key = n["type"] == "polyline" and key_of(n)
        if not key:
            continue
        tip = next((k["points"][0] for k in kids[i + 1:i + 3] if k["type"] == "face" and k.get("hidden") == n.get("hidden")), None)
        pts = n["points"]
        if tip and dist2(pts[0], tip) < dist2(pts[-1], tip):
            n["points"] = pts[::-1]
        n["motion"] = {"kind": "flow", "count": 3, "value": {"$": key, "min": 0, "max": FLOW_MAX_KW}}
    return kids


# ---------------------------------------------------------------- the document
RAMP_NAMES = [n for n in v.RAMPS]


def build():
    doc = {**V2_DOC, "id": "turntable_house_3d"}
    model = doc["root"]["children"][0]
    keep = [n for n in model["children"] if n.get("id", "").startswith(("chips_", "drag_hint"))]
    for grp in keep:
        if grp.get("id", "").startswith("chips_"):
            if grp["id"] == "chips_e":
                ENERGY_CHIPS.update(c["id"] for c in grp["children"])
            grp["children"] = [on_side(c, side_key(c["id"])) for c in grp["children"]]
    disc = {"type": "shapes", "id": "disc", "width": "100%", "height": "100%", "at": [50, 50], "children": v.disc()}
    sc = scene()
    sc["children"] = flowing(sc["children"]) + leads()   # last: over the model, as the leads' own groups were
    model["children"] = [disc, sc, *keep]
    q = V1.CLASSES
    doc["classes"] = {**doc["classes"], "qs0": q["quiet1"], "qs1": q["quiet3"]}
    return doc


def class_names(v):
    """Every class name `v` holds, conditions taken both ways."""
    if isinstance(v, str):
        return {v}
    if isinstance(v, list):
        return set().union(*map(class_names, v)) if v else set()
    if isinstance(v, dict):
        return class_names(v.get("then")) | class_names(v.get("else"))
    return set()


def named(node):
    """The class names a document's nodes state."""
    if isinstance(node, list):
        return set().union(*map(named, node)) if node else set()
    if not isinstance(node, dict):
        return set()
    return class_names(node.get("class")) | named(node.get("children", []))


def held(doc):
    """tidy() drops classes no node names; a ramp's steps are named by the panel, `wall` + its step, for each ramp a node
    names."""
    full = {**V2_DOC["classes"], "qs0": V1.CLASSES["quiet1"], "qs1": V1.CLASSES["quiet3"]}
    used = named(doc["root"])
    for r in [r for r in RAMP_NAMES + ["qs"] if r in used]:
        for k in range(5):
            if f"{r}{k}" in full:
                doc["classes"][f"{r}{k}"] = full[f"{r}{k}"]
    return doc


if __name__ == "__main__":
    name, docf = _art._named(__file__, build, None)
    typical = {**_art.HOUSE, "yaw": 0, **{side_key(cid): 0 for cid, *_ in CALLOUTS}}   # the panel writes each side
    E, H = _art.ENERGY, _art.HEAT
    extra = {f"{name}-worst.state.json": {**typical, **E["worst"]},
             f"{name}-absent.state.json": {**typical, **E["absent"]},
             f"{name}-heat.state.json": {**typical, "view": 1},
             f"{name}-heat-worst.state.json": {**typical, **H["worst"], "view": 1},
             **{f"{name}-{k}.state.json": {**typical, **x} for k, x in V1.YAW.items()}}
    sys.exit(main(__file__, lambda: held(docf()), typical, extra=extra))
