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


def dial_at(dx, dy):
    """A point dx, dy units from the centre (dy may be an expression)."""
    return {"x": {"expr": f"50 + {dx}*{M}"}, "y": {"expr": f"50 + ({dy})*{M}"}}


def corner_mask(r, qx, qy):
    """The part of the box outside a dial of radius r in one quadrant: the box corner, the two edge
    midpoints and a 13-point quarter arc between them (16 points, a polygon's limit)."""
    a0 = {(1, 1): 0, (-1, 1): 90, (-1, -1): 180, (1, -1): 270}[(qx, qy)]
    corner = [50 + 50 * qx, 50 + 50 * qy]
    arc = [polar(r, a0 + k * 7.5) for k in range(13)]
    edge_a = {"x": 100 if qx > 0 else 0, "y": arc[0]["y"]} if a0 in (0, 180) else {"x": arc[0]["x"], "y": 100 if qy > 0 else 0}
    edge_b = {"x": arc[-1]["x"], "y": 100 if qy > 0 else 0} if a0 in (0, 180) else {"x": 100 if qx > 0 else 0, "y": arc[-1]["y"]}
    return {"type": "polygon", "class": "mask", "points": [corner, edge_a, *arc, edge_b]}


# An attitude dial's paint; `mask` is the page colour, so the corners outside the dial disappear.
ATTITUDE_CLASSES = {
    "sky": {"background_color": "#2f6fae"},
    "ground": {"fill_color": "#7a4a22"},
    "horizon": {"stroke_color": "#ffffff", "stroke_width": "0.4mm"},
    "rung": {"stroke_color": "#ffffff", "stroke_width": "0.25mm"},
    "mask": {"fill_color": "bg"},
    "bezel": {"stroke_color": "outline", "stroke_width": "0.6mm"},
    "mark": {"stroke_color": "fg", "stroke_width": "0.25mm"},
    "mark_major": {"stroke_color": "fg", "stroke_width": "0.5mm"},
    "pointer": {"fill_color": "warn"},
    "plane": {"stroke_color": "warn", "stroke_width": "0.8mm"},
    "dot": {"background_color": "warn", "border_radius": "1mm"},
}


def attitude_children(hide_far_rungs, r=45, p=1.5):
    """An attitude dial's shapes, back to front, read from `pitch` and `roll`: sky, ground and horizon,
    a ladder every 5 degrees, the roll pointer, four corner masks, the bezel, the roll scale and the
    aircraft symbol. Rolling right turns the horizon anticlockwise; r is the radius in units of the box's shorter
    side, p units per degree of pitch (1.5: the dial shows +-30 degrees).
    `hide_far_rungs` hides a rung 18 degrees off; a dial a finger pitches leaves them to the masks."""
    at, turn, horizon_y = dial_at, {"expr": "-roll"}, f"pitch*{p}"
    ground = {"type": "polygon", "class": "ground", "rotate": turn,
              "points": [at(-80, horizon_y), at(80, horizon_y), at(80, 90), at(-80, 90)]}
    line = {"type": "line", "class": "horizon", "rotate": turn, "points": [at(-80, horizon_y), at(80, horizon_y)]}
    # one line per rung: inside `points`, `i` is the point's own index, so a repeat cannot step them
    ladder = [{"type": "line", "class": "rung", "rotate": turn,
               **({"hidden": {"expr": f"abs(pitch - {v}) > 18"}} if hide_far_rungs else {}),
               "points": [at(-half, f"(pitch - {v})*{p}"), at(half, f"(pitch - {v})*{p}")]}
              for v in (-20, -15, -10, -5, 5, 10, 15, 20) for half in [11 if v % 10 == 0 else 6]]
    roll_marks = [{"type": "line", "class": "mark" if a % 30 else "mark_major", "rotate": a,
                   "points": [polar(r - (5 if a % 30 == 0 else 3), -90), polar(r, -90)]}
                  for a in (-60, -45, -30, -20, -10, 0, 10, 20, 30, 45, 60)]
    pointer = {"type": "polygon", "class": "pointer", "rotate": turn,
               "points": [polar(r - 5, -90), polar(r - 9, -93.5), polar(r - 9, -86.5)]}
    plane = [{"type": "line", "class": "plane", "points": [at(-22, 0), at(-8, 0), at(-5, 3)]},
             {"type": "line", "class": "plane", "points": [at(22, 0), at(8, 0), at(5, 3)]},
             {"type": "box", "class": "dot", "width": "1.6mm", "height": "1.6mm"}]
    return [{"type": "box", "class": "sky"}, ground, line, *ladder, pointer,
            *[corner_mask(r, qx, qy) for qx, qy in ((1, 1), (-1, 1), (-1, -1), (1, -1))],
            *ring(r, "bezel", 3), *roll_marks, *plane]
