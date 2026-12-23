"""Pixels of a 480 x 480 plate in, percent of a `shapes` group out; words and figures as outlines (Hanken Grotesk, OFL-1.1)."""
import json
import re
from pathlib import Path

MM = 25.4 / 170   # one pixel of the plate in millimetres: a 4 inch panel of 170 dpi
def num(v, d=2):
    t = f"{v:.{d}f}"
    t = t.rstrip("0").rstrip(".") if "." in t else t
    return "0" if t in ("-0", "") else t
def pct(v, side=480): return "{(%s)/%s}" % (v, num(side / 100, 3)) if isinstance(v, str) else round(v * 100 / side, 2)
def size(v, side=480): return "{(%s)*%s%%}" % (v, num(100 / side, 5)) if isinstance(v, str) else num(v * 100 / side) + "%"
def ease(e, ms, curve="ease-in-out"): return {"expr": e, "ease": {"timing-function": curve, "duration": ms}}

class Group:
    """One widget that draws many shapes. x, y, w, h: the widget's own place on the plate; its children speak plate pixels."""
    def __init__(s, ident, x=0, y=0, w=480, h=480, dx=0, dy=0, k=1): s.id, s.x, s.y, s.w, s.h, s.out, s.b, s.dx, s.dy, s.k = ident, x, y, w, h, [], {}, dx, dy, k
    def _x(s, v): return pct("%s+(%s)*%s" % (num(s.dx - s.x), v, num(s.k, 3)) if isinstance(v, str) else s.dx + v * s.k - s.x, s.w)
    def _y(s, v): return pct("%s+(%s)*%s" % (num(s.dy - s.y), v, num(s.k, 3)) if isinstance(v, str) else s.dy + v * s.k - s.y, s.h)
    def _w(s, v, side): return size("(%s)*%s" % (v, num(s.k, 3)) if isinstance(v, str) else v * s.k, side)
    def add(s, node, hide=None, **more):
        if hide: node["hidden"] = "{%s}" % hide
        node.update(more); s.out.append(node); return node
    def box(s, c, x, y, w, h, hide=None, a=(0, 0), **more):
        if a == (0, 0) and not any(isinstance(v, str) for v in (x, y, w, h)): w, h, x, y = min(x + w, 480) - max(x, 0), min(y + h, 480) - max(y, 0), max(x, 0), max(y, 0)   # cut at the glass
        return s.add({"type": "box", "class": c, "width": s._w(w, s.w), "height": s._w(h, s.h), "anchor": list(a), "at": [s._x(x), s._y(y)]}, hide, **more)
    def path(s, c, d, x, y, w, h, vw=None, vh=None, hide=None, a=(0, 0), view=None, **more):
        """d is drawn in a view of vw x vh (default w x h), shown at x, y, w, h; a: the point of the box that sits there, and the pivot of `rotate`."""
        return s.add({"type": "path", "class": c, "d": d, "view": view or [0, 0, vw or w, vh or h], "width": s._w(w, s.w), "height": s._w(h, s.h), "anchor": list(a), "at": [s._x(x), s._y(y)]}, hide, **more)
    def poly(s, c, pts, hide=None, **more): return s.add({"type": "polygon", "class": c, "points": [[s._x(x), s._y(y)] for x, y in pts]}, hide, **more)
    def line(s, c, pts, hide=None, **more): return s.add({"type": "line", "class": c, "points": [[s._x(x), s._y(y)] for x, y in pts]}, hide, **more)
    def disc(s, c, x, y, r, ry=None, hide=None, **more):
        ry = r if ry is None else ry; d = lambda q: "2*(%s)" % q if isinstance(q, str) else 2 * q
        return s.path(c, DISC, x, y, d(r), d(ry), 100, 100, hide, (50, 50), **more)
    def each(s, count, binding=None, name=None):
        """The children added next go into a repeat."""
        r = {"type": "repeat", "count": count, "children": []}
        if binding: r["binding"] = binding
        if name: r["as"] = name
        s.out.append(r); g = Group(s.id, s.x, s.y, s.w, s.h, s.dx, s.dy, s.k); g.out = r["children"]; return g
    def node(s, **more):
        n = {"type": "shapes", "id": s.id, "width": size(s.w), "height": size(s.h), "at": [pct(s.x + s.w / 2), pct(s.y + s.h / 2)]}
        if s.b: n["binding"] = s.b
        n["children"] = s.out; n.update(more); return n

DISC = "M0 50C0 22.4 22.4 0 50 0C77.6 0 100 22.4 100 50C100 77.6 77.6 100 50 100C22.4 100 0 77.6 0 50Z"
def round_(w, h, a, b=None, c=None, d=None):
    """A rectangle with its four corners' radii: top left, top right, bottom right, bottom left."""
    b, c, d = [a if q is None else q for q in (b, c, d)]; q = .4477
    f = lambda *v: " ".join(num(x, 1) for x in v)
    return (f"M{f(a,0)}L{f(w-b,0)}C{f(w-b*q,0,w,b*q,w,b)}L{f(w,h-c)}C{f(w,h-c*q,w-c*q,h,w-c,h)}L{f(d,h)}C{f(d*q,h,0,h-d*q,0,h-d)}L{f(0,a)}C{f(0,a*q,a*q,0,a,0)}Z")
def move_d(d, dx, dy, prec=1):
    out = ""
    for op, rest in re.findall(r"([MLCZ])([^MLCZ]*)", d):
        v = [float(x) for x in re.findall(r"-?[\d.]+", rest)]
        out += op + " ".join(num(x + (dy if i % 2 else dx), prec) for i, x in enumerate(v))
    return out


# ---- words and figures
FACE = json.loads((Path(__file__).parent / "letters.json").read_text())
def set_line(t, w):
    """[(letter, x)] and the line's length, in hundredths of the em."""
    x, out, prev = 0, [], ""
    for ch in t:
        x += FACE[w]["kern"].get(prev + ch, 0); out.append((ch, x)); x += FACE[w]["glyphs"][ch][0]; prev = ch
    return out, x
def width(t, em, w="Medium"): return set_line(t, w)[1] * em / 100
def text(g, c, t, x, y, em, align="start", w="Medium", hide=None):
    """One outline a word; y is the baseline, em in plate pixels. Returns the width."""
    line, long = set_line(t, w); e = em / 100; x0 = x if align == "start" else x - long * e * {"middle": .5, "end": 1}[align]; n = 0
    for word in t.split(" "):
        if word:
            left = line[n][1]; last = line[n + len(word) - 1]; wide = round(last[1] - left + FACE[w]["glyphs"][last[0]][0] + 12)
            d = "".join(move_d(FACE[w]["glyphs"][ch][1], gx - left, 0, 0 if em < 30 else 1) for ch, gx in line[n:n + len(word)])
            g.path(c, d, f"{x0}+{num((left - 6) * e)}" if isinstance(x, str) else x0 + (left - 6) * e, y - 80 * e, wide * e, 106 * e, view=[-6, -80, wide, 106], hide=hide)
        n += len(word) + 1
    return long * e
CELL = 100
def number_component(places, rolls, w="SemiBold"):
    """A number: one wheel a digit, cut by the widget. `v` slides, and a wheel turns only while the ones below it pass nine."""
    T = "(now / pow(10, i))"; at = f"(floor({T}) + max(0, ({T} % 1 - 1) * pow(10, i) + 1)) % 10"; share = num(100 / places)
    strip = "".join(move_d(FACE[w]["glyphs"][q][1], 0, n * CELL + 86) for n, q in enumerate("01234567890"))
    return {"params": {"v": None, "ink": None, "least": 0, "left": 0}, "root": {"type": "shapes",
        "binding": {"now": ease("max(0,round(v))", 200, "ease-out") if rolls else "{max(0,v)}", "strip": "{h * 11}"},
        "children": [{"type": "repeat", "count": places, "children": [{"type": "path", "class": {"param": "ink"}, "view": [0, 0, 56, CELL * 11], "d": strip, "width": share + "%", "height": "{strip}", "anchor": [0, 45.45],
            "hidden": "{i > least && now + 0.5 < pow(10, i)}", "at": ["{(%d - i - left * (now < 9.5)) * %s}" % (places - 1, share), f"{{100 * (5 - {at})}}"]}]}]}}
def number(ident, v, c, x, y, em, places=2, left=False, hide=None, least=0, rolls=False):
    """Right aligned at x; `left`: starts at x, and closes the gap of a missing ten."""
    wide = 56 * places * em / 100; x0 = x if left else x - wide
    n = {"type": "rolling" if rolls else "figure", "id": ident, "v": "{%s}" % v, "ink": c, "width": size(wide), "height": size(em), "at": [pct(x0 + wide / 2), pct(y - .36 * em)]}
    if least: n["least"] = least
    if left: n["left"] = 1
    if hide: n["hidden"] = "{%s}" % hide
    return n
