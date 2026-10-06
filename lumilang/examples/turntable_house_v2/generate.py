#!/usr/bin/env python3
"""Generate turntable_house_v2.lumi.json - turntable_house, written down to cost less.

The world, camera, light, palette, readings and drag are turntable_house's own: its generate.py
is imported and its builders are made to hand back their geometry instead of JSON. This file
decides only how that geometry is written. Every plane turntable_house splits its painter order
on, and every wall's facing, is axis-aligned, so the turn falls into four quarters, and inside a
quarter only shading and a few slanted faces change. Each quarter is one shapes group holding the
faces that quarter can see, back to front, with every condition that cannot change inside it
decided here rather than on the panel.
"""
import ast
import copy
import functools
import importlib.util
import math
import sys
from os.path import dirname, realpath

HERE = dirname(realpath(__file__))
sys.path.append(dirname(HERE))
import _art  # noqa: E402

_spec = importlib.util.spec_from_file_location("turntable_house", f"{dirname(HERE)}/turntable_house/generate.py")
V1 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(V1)
V1_DOC = V1.build()   # before its builders are swapped below: the header, the chips, the drag are taken from it as they are

f, KX, KD, KZ = V1.f, V1.KX, V1.KD, V1.KZ


def dsin(a):
    return math.sin(math.radians(a))


def dcos(a):
    return math.cos(math.radians(a))


# ---------------------------------------------------------------- the four quarters of the turn
# The same two tests turntable_house's groups read (its other two planes are these, reversed), so
# the panel switches quarters at exactly the yaw it switched painter order.
QA, QB = "sin(-32 - yaw) > 0", "sin(58 - yaw) > 0"
QUARTERS = [(0, 1), (1, 1), (1, 0), (0, 0)]


def quarter_of(yaw):
    return int(dsin(-32 - yaw) > 0), int(dsin(58 - yaw) > 0)


# every eighth of a degree: a drag writes whole degrees, and all of them are among these
YAWS = {q: [y for y in (k / 8 for k in range(-1440, 1440)) if quarter_of(y) == q] for q in QUARTERS}


def quarter_hidden(q):
    a, b = f"({QA})", f"({QB})"
    return {"expr": {(1, 1): f"{a} + {b} < 2", (0, 0): f"{a} + {b} > 0",
                     (1, 0): f"{a} - {b} < 1", (0, 1): f"{b} - {a} < 1"}[q]}


# ---------------------------------------------------------------- conditions, decided here where they can be
@functools.lru_cache(maxsize=None)
def _code(expr):
    return compile(expr.replace("sin(", "_s(").replace("cos(", "_c("), "<expr>", "eval")


def ev(expr, env):
    return eval(_code(expr), {"_s": dsin, "_c": dcos}, env)


@functools.lru_cache(maxsize=None)
def over(expr, q):
    """'always', 'never' or 'mixed': a condition on yaw alone, over every yaw of quarter q."""
    seen = {bool(ev(expr, {"yaw": y})) for y in YAWS[q]}
    return "always" if seen == {True} else "never" if seen == {False} else "mixed"


OPS = {"eq": "==", "ne": "!=", "gt": ">", "lt": "<", "ge": ">=", "le": "<="}
REV = {ast.Eq: "eq", ast.NotEq: "ne", ast.Gt: "gt", ast.Lt: "lt", ast.GtE: "ge", ast.LtE: "le"}


def text_of(c):
    """A condition in any of turntable_house's forms, as expression text."""
    if isinstance(c, str):
        return c
    if "expr" in c:
        return c["expr"]
    op = next(k for k in OPS if k in c)
    return f"{c['$']} {OPS[op]} {c[op]}"


def _names(n):
    return {x.id for x in ast.walk(n) if isinstance(x, ast.Name)} - {"sin", "cos"}


def terms(c):
    """A hidden condition as the parts any one of which hides: `(a) + (b) > 0`, or a bare sum, is a or b."""
    t = ast.parse(text_of(c), mode="eval").body
    s = t
    if isinstance(t, ast.Compare) and isinstance(t.ops[0], ast.Gt) and len(t.ops) == 1 \
            and isinstance(t.comparators[0], ast.Constant) and t.comparators[0].value == 0:
        s = t.left
    if isinstance(s, ast.BinOp) and isinstance(s.op, ast.Add):
        out, stack = [], [s]
        while stack:
            x = stack.pop()
            if isinstance(x, ast.BinOp) and isinstance(x.op, ast.Add):
                stack += [x.right, x.left]
            else:
                out.append(x)
        if all(isinstance(x, ast.Compare) for x in out):
            return out
    return [t]


def decide(t, q):
    """True or False when a condition reads only yaw and holds, or fails, over all of quarter q; else its text."""
    s = ast.unparse(t)
    if q is not None and _names(t) == {"yaw"}:
        v = over(s, q)
        if v != "mixed":
            return v == "always"
    return s


def as_binding(s):
    """`key op number` as a `$` comparison, which the panel reads without an expression; else an expression."""
    t = ast.parse(s, mode="eval").body
    if isinstance(t, ast.Compare) and len(t.ops) == 1 and isinstance(t.left, ast.Name) \
            and isinstance(t.comparators[0], ast.Constant) and type(t.ops[0]) in REV:
        return {"$": t.left.id, REV[type(t.ops[0])]: t.comparators[0].value}
    return {"expr": s}


# ---------------------------------------------------------------- turntable_house's builders, handing back geometry
class Cull:
    """A face's back-face test, kept as the face's normal until a quarter decides it."""
    def __init__(self, n):
        self.n = n


class Hide(list):
    """Hidden if any part is: Culls and conditions."""


def and_hidden(*hs):
    out = Hide()
    for h in hs:
        if h is not None:
            out += h if isinstance(h, Hide) else [h]
    return out or None


def ir(kind, pts3, cls, hidden=None, sh=None, **kw):
    return {"_ir": kind, "pts": [tuple(p) for p in pts3], "cls": cls, "hidden": hidden, "sh": sh, **kw}


def poly(pts3, cls, hidden=None, sh=None):
    return ir("polygon", pts3, cls, hidden, sh)


def line3(pts3, cls, hidden=None, width=None, sh=None):
    return ir("line", pts3, cls, hidden, sh, width=width)


def face(pts3, ramp, quiet=None, extra_hidden=None, n=None, emissive=None):
    n = n or V1.outward(pts3, V1.normal(pts3))
    return ir("polygon", pts3, None, and_hidden(Cull(n), extra_hidden), shade=(n, ramp, quiet, emissive))


CLASSES = {"w0": {"stroke_width": "0.4mm"}, "w1": {"stroke_width": "0.8mm"}, "w2": {"stroke_width": "1.3mm"}}


def flow(path, key, lcls, acls, plane, gate=None, rev=None, rev_acls=None, rev_lcls=None):
    """One line per direction, its weight a class pick on the reading; turntable_house draws a line per weight."""
    def trimmed(pts, at_end, shorten=0.45):
        pts = list(pts)
        a, b = (pts[-1], pts[-2]) if at_end else (pts[0], pts[1])
        d = [a[i] - b[i] for i in range(3)]
        L = math.sqrt(sum(v * v for v in d))
        pts[-1 if at_end else 0] = tuple(a[i] - d[i] / L * shorten for i in range(3))
        return pts

    weight = lambda c: [c, "w0", {"expr": f"{key} >= 2", "then": "w1"}, {"expr": f"{key} >= 6", "then": "w2"}]
    g = f"({gate})" if gate else None
    fwd, back = (f"({rev})", f"({rev} < 1)") if rev else (None, None)
    either = lambda *xs: {"expr": " + ".join(x for x in xs if x) + " > 0"} if any(xs) else None
    out = [ir("line", trimmed(path, True), weight(lcls), either(g, fwd))]
    if rev:
        out.append(ir("line", trimmed(path, False), weight(rev_lcls or lcls), either(g, back)))
    out.append(V1.arrow3(path[-1], path[-2], plane, acls, hidden=either(g, fwd)))
    if rev:
        out.append(V1.arrow3(path[0], path[1], plane, rev_acls or acls, hidden=either(g, back)))
    return out


# ---------------------------------------------------------------- shadows: one hull per turn range
def hull(pts):
    """Indices of the convex hull of 2D points, counter-clockwise, from the lowest index."""
    idx = sorted(range(len(pts)), key=lambda i: pts[i])
    cross = lambda o, a, b: (pts[a][0] - pts[o][0]) * (pts[b][1] - pts[o][1]) - (pts[a][1] - pts[o][1]) * (pts[b][0] - pts[o][0])
    lo, hi = [], []
    for i in idx:
        while len(lo) >= 2 and cross(lo[-2], lo[-1], i) <= 1e-9:
            lo.pop()
        lo.append(i)
    for i in reversed(idx):
        while len(hi) >= 2 and cross(hi[-2], hi[-1], i) <= 1e-9:
            hi.pop()
        hi.append(i)
    h = lo[:-1] + hi[:-1]
    k = h.index(min(h))
    return tuple(h[k:] + h[:k])


def screen(p, sh, yaw):
    r, g = V1.polar(p[0], p[1])
    return sh[0] * KX + KX * r * dcos(g - yaw), -KZ * p[2] + sh[1] * KD + KD * r * dsin(g - yaw)


def edge(at, hv, y, step):
    """Where, to a hundredth of a degree from y, hull hv stops being the hull."""
    for k in range(200):
        t = y - step + step * k * 0.01
        if at(t) != hv:
            return t - step * 0.005
    return y + step


def shadow_hull(pts, hidden=None):
    """A shadow is the hull of its points on the ground and the same points moved away from the light; which
    of them make the hull changes a few times a turn, so it is one polygon per range of the turn."""
    at = lambda y: hull([screen(p, s, y) for p, s in pts])
    runs = []
    for y in range(-180, 180):
        hv = at(y + 0.5)
        if runs and runs[-1][1] == hv:
            runs[-1][2] = y + 1
        else:
            runs.append([y, hv, y + 1])
    if runs[0][1] == runs[-1][1]:
        runs[-1][2] = runs.pop(0)[2] + 360
    out = []
    for lo, hv, hi in runs:
        lo, hi = edge(at, hv, lo, -1), edge(at, hv, hi, +1)
        mid, half = (lo + hi) / 2, (hi - lo) / 2
        # a hair wider than its range, so where two ranges meet one of them always draws
        rng = f"cos({f(V1.ang(mid), 2)} - yaw) < {f(dcos(half + 0.05), 6)}"
        out.append(ir("polygon", [pts[i][0] for i in hv], "shadow", and_hidden(hidden, rng),
                      sh=[pts[i][1] for i in hv]))
    return out


def shadow_box(x0, x1, y0, y1, h, hidden=None):
    """A box's shadow, where turntable_house draws its foot, its moved foot and the four sides between."""
    d = (V1.SH_DU * h, V1.SH_DD * h)
    foot = [(x0, y0, 0), (x1, y0, 0), (x1, y1, 0), (x0, y1, 0)]
    return shadow_hull([(p, (0.0, 0.0)) for p in foot] + [(p, d) for p in foot], hidden)


def shadows():
    """turntable_house's shadows and contact shade, in its order; the house's eave box and ridge are one hull."""
    v = V1
    e, r = (v.SH_DU * v.HE, v.SH_DD * v.HE), (v.SH_DU * v.HR, v.SH_DD * v.HR)
    foot = [(v.HX0, v.HY0 - v.OV, 0), (v.HX1, v.HY0 - v.OV, 0), (v.HX1, v.HY1 + v.OV, 0), (v.HX0, v.HY1 + v.OV, 0)]
    out = shadow_hull([(p, (0.0, 0.0)) for p in foot] + [(p, e) for p in foot]
                      + [((v.HX0, 0, 0), r), ((v.HX1, 0, 0), r)])
    out += shadow_box(v.GX0, v.GX1, v.GY0, v.GY1, v.GH)
    out += shadow_box(*v.CAR, 1.2, hidden={"$": "ev_present", "eq": 0})
    for c in (v.INV, v.BAT, v.HPU):
        out += shadow_box(*c)
    cx, cy, rt, h = v.TANK
    out += shadow_box(cx - rt * 0.85, cx + rt * 0.85, cy - rt * 0.85, cy + rt * 0.85, h)
    px, py = v.POLE
    out += shadow_box(px - 0.13, px + 0.13, py - 0.13, py + 0.13, 4.3)
    return out + [v.ao(v.HX0, v.HX1, v.HY0, v.HY1), v.ao(v.GX0, v.GX1, v.GY0, v.GY1),
                  v.ao(*v.CAR[:4], e=0.05, hidden={"$": "ev_present", "eq": 0}), v.ao(*v.INV[:4]),
                  v.ao(*v.BAT[:4]), v.ao(*v.HPU[:4]), v.ao(cx - rt, cx + rt, cy - rt, cy + rt, e=0.1)]


V1_vis_hidden = V1.vis_hidden
for _name, _fn in {"poly": poly, "line3": line3, "face": face, "and_hidden": and_hidden,
                   "vis_hidden": Cull, "flow": flow}.items():
    setattr(V1, _name, _fn)


# ---------------------------------------------------------------- one node, written for one quarter
def hidden_in(h, q):
    """None (always shown), False (never shown in quarter q) or the condition left for the panel."""
    keep = []
    for p in h if isinstance(h, Hide) else [h] if h is not None else []:
        if isinstance(p, Cull):
            p = V1_vis_hidden(p.n)
            if p is None:
                continue
        if p == 1:
            return False
        for t in terms(p):
            v = decide(t, q)
            if v is True:
                return False
            if v is not False:
                keep.append(v)
    keep = list(dict.fromkeys(keep))
    if not keep:
        return None
    return as_binding(keep[0]) if len(keep) == 1 else {"expr": " + ".join(f"({k})" for k in keep) + " > 0"}


def shade_list(shade):
    """turntable_house's class list for a lit face: its shade steps, the quiet look, the lit windows."""
    n, ramp, quiet, emissive = shade
    cls = V1.shade_picks(n, ramp)
    if quiet is not None:
        cond = f"view == {quiet['eq']}"
        for c in V1.shade_picks(n, [V1.RAMPS["quiet"][1], V1.RAMPS["quiet"][3]], [0.3]):
            cls.append({"expr": cond, "then": c} if isinstance(c, str)
                       else {"expr": f"({cond}) * ({c['expr']})", "then": c["then"]})
    if emissive:
        cls.append({"expr": emissive[0], "then": emissive[1]})
    return cls


def paint_in(cls, q):
    """A class list with each pick quarter q decides resolved: a pick always taken replaces all before it."""
    if not isinstance(cls, list):
        return cls
    out = []
    for c in cls:
        if isinstance(c, str):
            out.append(c)
            continue
        v = decide(ast.parse(text_of(c), mode="eval").body, q)
        if v is True:
            out = [c["then"]]
        elif v is not False:
            out.append({**as_binding(v), "then": c["then"]})
    return out if len(out) > 1 else out[0]


def emit(node, q=None):
    """One node written for quarter q (None: for every quarter), or None when q never shows it."""
    h = hidden_in(node.get("hidden"), q)
    if h is False:
        return None
    if "_ir" not in node:
        n = {k: v for k, v in node.items() if k != "hidden"}
        if "class" in n:
            n["class"] = paint_in(n["class"], q)
    else:
        n = {"type": node["_ir"],
             "class": paint_in(shade_list(node["shade"]) if node.get("shade") else node["cls"], q)}
        shs = node["sh"] if isinstance(node["sh"], list) else [node["sh"]] * len(node["pts"])
        n["points"] = [V1.P(*p, sh=s) for p, s in zip(node["pts"], shs)]
        if node.get("width"):
            n["style"] = {"stroke_width": node["width"]}
    if h is not None:
        n["hidden"] = h
    return n


def emit_all(nodes, q=None):
    return [e for e in (emit(n, q) for n in nodes) if e is not None]


# ---------------------------------------------------------------- the quarters' painter order
def painter_sequence(seq, q):
    """turntable_house's split-plane sequence read in quarter q: of each object, the copy its planes show there."""
    mid = math.degrees(math.atan2(sum(dsin(y) for y in YAWS[q]), sum(dcos(y) for y in YAWS[q])))
    out = []
    for _, children, conds in seq:
        conds = [c for c in conds if c]
        if any(ev(c, {"yaw": mid}) for c in conds if "ev_present" not in c):
            continue
        gate = [c for c in conds if "ev_present" in c]
        out += [{**ch, "hidden": and_hidden(*gate, ch.get("hidden"))} if gate else ch for ch in children]
    return out


def tank_boxes():
    """The cylinder as four boxes its quarter's group draws (turntable_house builds four widgets for it)."""
    return [{**{k: v for k, v in b.items() if k != "at"}, "at": [b["at"]["x"], b["at"]["y"]]} for b in V1.tank_nodes()]


def hot_first(doc):
    """The class table in order of use, a group's shapes counting most: the panel finds a class by walking it."""
    uses = {}

    def walk(n, weight):
        cl = n.get("class")
        for c in [cl] if isinstance(cl, str) else cl or []:
            for name in [c] if isinstance(c, str) else [c.get("then"), c.get("else")]:
                if name:
                    uses[name] = uses.get(name, 0) + weight
        for k in n.get("children", []):
            walk(k, 3 if n.get("type") == "shapes" or weight == 3 else 1)
    walk(doc["root"], 1)
    doc["classes"] = dict(sorted(doc["classes"].items(), key=lambda kv: -uses.get(kv[0], 0)))
    return doc


def build():
    seq = [(nm, tank_boxes() if nm.startswith("tank") else ch, cs) for nm, ch, cs in V1.model_sequence()]
    ground = V1.disc() + emit_all(V1.ticks() + shadows() + V1.ground())
    _, e_leads = V1.energy_callouts()
    _, h_leads = V1.heat_callouts()
    doc = copy.deepcopy(V1_DOC)
    model = doc["root"]["children"][0]
    model["children"] = [
        *V1.grp("ground", ground),
        # a tab's flows in a group of their own: a hidden group is not built at all, a hidden shape is
        *V1.grp("flows_e", emit_all(V1.energy_ground_flows()), {"$": "view", "eq": 1}),
        *V1.grp("flows_h", emit_all(V1.heat_ground_flows()), {"$": "view", "eq": 0}),
        *[g for k, q in enumerate(QUARTERS) for g in V1.grp(f"q{k}", emit_all(painter_sequence(seq, q), q), quarter_hidden(q))],
        *V1.grp("leads_e", emit_all(e_leads), {"$": "view", "eq": 1}),
        *V1.grp("leads_h", emit_all(h_leads), {"$": "view", "eq": 0}),
        *[n for n in model["children"] if n.get("id") in ("chips_e", "chips_h", "drag_hint")],
    ]
    return hot_first({**doc, "id": "turntable_house_v2", "classes": {**doc["classes"], **CLASSES}})


__name__ == "__main__" and sys.exit(_art.house(__file__, build, more=V1.YAW, local={"yaw": 0}))
