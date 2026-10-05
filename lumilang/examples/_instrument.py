"""Shared geometry for the instrument_* examples: points in units of a box's shorter side.

A percentage box is not square on a rectangular panel, and `vh`/`vw` are units only inside `points`,
so a round instrument writes every point as `50 + n*min(vh,vw)`: n percent of the shorter side from
the centre, on either axis.
"""
import math

M = "min(vh,vw)"   # one percent of the box's shorter side, on either axis


def r2(v):
    return round(v + 0.0, 2)


def polar(r, ang):
    """A static point r units from the centre at screen angle ang (0 = three o'clock, clockwise)."""
    a = math.radians(ang)
    return {"x": {"expr": f"50 + {r2(r * math.cos(a))}*{M}"}, "y": {"expr": f"50 + {r2(r * math.sin(a))}*{M}"}}


def ring(r, cls, parts=2):
    """A circle as `parts` 16-point arcs (a line takes 16 points at most)."""
    step = 360 / parts / 15
    return [{"type": "line", "class": cls, "points": [polar(r, p * 360 / parts + k * step) for k in range(16)]}
            for p in range(parts)]


def inline_single_use(doc):
    """A class one node names becomes that node's `style` (the examples' rule); returns `doc`."""
    refs = {}

    def names(c):
        if isinstance(c, str):
            yield c
        elif isinstance(c, list):
            for x in c:
                yield from names(x)
        elif isinstance(c, dict):
            for k in ("then", "else"):
                if k in c:
                    yield from names(c[k])

    def walk(n, visit):
        if isinstance(n, dict):
            if "class" in n:
                visit(n)
            for v in n.values():
                walk(v, visit)
        elif isinstance(n, list):
            for v in n:
                walk(v, visit)

    walk(doc["root"], lambda n: [refs.setdefault(c, []).append(n) for c in names(n["class"])])
    for name, nodes in refs.items():
        if len(nodes) == 1 and nodes[0]["class"] == name:
            node = nodes[0]
            del node["class"]
            node["style"] = {**doc["classes"].pop(name), **node.get("style", {})}
    return doc
