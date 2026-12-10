"""Shared geometry for the instrument_* examples: points in units of a box's shorter side.

A percentage box is not square on a rectangular panel, and `vh`/`vw` are units only inside `points`,
so a round instrument writes every point as `50 + n*min(vh,vw)`: n percent of the shorter side from
the centre, on either axis.
"""
import math
from _values import Pick, calc  # noqa: E402

M = "min(vh,vw)"   # one percent of the box's shorter side, on either axis


def r2(v):
    return round(v + 0.0, 2)


def polar(r, ang):
    """A static point r units from the centre at screen angle ang (0 = three o'clock, clockwise)."""
    a = math.radians(ang)
    return {"x": calc(f"50 + {r2(r * math.cos(a))}*{M}"), "y": calc(f"50 + {r2(r * math.sin(a))}*{M}")}


def ring(radius, name, sides=30):
    """A circle as one closed line of `sides` chords."""
    return {"type": "line", "class": name, "points": [polar(radius, side * 360 / sides) for side in range(sides + 1)]}


def inline_single_use(doc):
    """A class one node names becomes that node's `style` (the examples' rule); returns `doc`."""
    refs = {}

    def names(c):
        if isinstance(c, Pick):
            for arm in (c.then, c.other):
                if arm:
                    yield from names(arm)
        elif isinstance(c, str):
            yield c
        elif isinstance(c, list):
            for x in c:
                yield from names(x)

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
    return {"x": calc(f"50 + {dx}*{M}"), "y": calc(f"50 + ({dy})*{M}")}


def dial_mask(radius):
    """The box outside a dial, one polygon: round the box, then back round the 48-sided dial through a slit
    at three o'clock."""
    arc = [polar(radius, step * 7.5) for step in range(49)]
    edge = {"x": 100, "y": arc[0]["y"]}
    return {"type": "polygon", "class": "mask", "points": [edge, [100, 100], [0, 100], [0, 0], [100, 0], edge, *reversed(arc)]}


# An attitude dial's paint; `mask` is the page colour, so the corners outside the dial disappear.
ATTITUDE_CLASSES = {
    "sky": {"background-color": "#2f6fae"},
    "ground": {"fill-color": "#7a4a22"},
    "horizon": {"stroke-color": "#ffffff", "stroke-width": "0.4mm"},
    "rung": {"stroke-color": "#ffffff", "stroke-width": "0.25mm"},
    "mask": {"fill-color": "bg"},
    "bezel": {"stroke-color": "outline", "stroke-width": "0.6mm"},
    "mark": {"stroke-color": "fg", "stroke-width": "0.25mm"},
    "mark_major": {"stroke-color": "fg", "stroke-width": "0.5mm"},
    "pointer": {"fill-color": "warn"},
    "plane": {"stroke-color": "warn", "stroke-width": "0.8mm"},
    "dot": {"background-color": "warn", "border-radius": "1mm"},
}


def attitude_children(hide_far_rungs, r=45, p=1.5):
    """An attitude dial's shapes, back to front, read from `pitch` and `roll`: sky, ground and horizon,
    a ladder every 5 degrees, the roll pointer, the mask round the dial, the bezel, the roll scale and the
    aircraft symbol. Rolling right turns the horizon anticlockwise; r is the radius in units of the box's shorter
    side, p units per degree of pitch (1.5: the dial shows +-30 degrees).
    `hide_far_rungs` hides a rung 18 degrees off; a dial a finger pitches leaves them to the mask."""
    at, turn, horizon_y = dial_at, calc("-roll"), f"pitch*{p}"
    ground = {"type": "polygon", "class": "ground", "rotate": turn,
              "points": [at(-80, horizon_y), at(80, horizon_y), at(80, 90), at(-80, 90)]}
    line = {"type": "line", "class": "horizon", "rotate": turn, "points": [at(-80, horizon_y), at(80, horizon_y)]}
    ladder = [{"type": "line", "class": "rung", "rotate": turn,
               **({"hidden": calc(f"abs(pitch - {v}) > 18")} if hide_far_rungs else {}),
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
            dial_mask(r), ring(r, "bezel", 45), *roll_marks, *plane]
