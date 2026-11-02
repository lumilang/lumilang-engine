"""Outdoor scenery the scene examples share: flat sky bands, sun or moon, stars, clouds, hills and a two-green lawn.

Flat, two-tone, drawn as `shapes` children in percent of the group they sit in; a band is a flat fill,
never a ramp (a two-stop ramp bands past ~32 px). Anything that moves reads `g.uptime` through one stepped
name, `beat()`, so the group repaints once a beat and not on every frame. A group draws at most 64
shapes, repeats counted out (LUMILANG_SHAPES_MAX), and nothing reports the rest: keep each group under it.
"""


def num(v):
    """A coordinate: a plain number when it is one the schema takes (0 to 100, two decimals), else an expression."""
    return (int(v) if float(v).is_integer() else v) if 0 <= v <= 100 and round(v, 2) == v else {"expr": f"{v:g}"}


def pct(v):
    """A share of the group: a literal where whole, else an expression (a literal percent is whole)."""
    return f"{v:g}%" if float(v).is_integer() else {"expr": f"{v:g}%"}


def shape(kind, cls, kw, **geometry):
    return {"type": kind, **geometry, **({"class": cls} if cls else {}), **kw}


def rect(x0, y0, x1, y1, cls=None, **kw):
    """A shape box by its corners, in percent of its group."""
    return shape("box", cls, kw, at=[num((x0 + x1) / 2), num((y0 + y1) / 2)], width=pct(x1 - x0), height=pct(y1 - y0))


def poly(pts, cls=None, kind="polygon", **kw):
    """`pts` in percent of the shape's box; in a `points` expression `i` is the point's index, not the repeat's."""
    return shape(kind, cls, kw, points=[[c if isinstance(c, dict) else num(c) for c in p] for p in pts])


def line(pts, cls, **kw):
    return poly(pts, cls, "line", **kw)


def canvas(children, at=(50, 50), w="100%", h="100%", **kw):
    """A `shapes` widget; over the whole of its parent unless placed."""
    return {"type": "shapes", **({"width": w, "height": h} if w else {}), "at": list(at), "children": children, **kw}


def rep(count, *children):
    return {"type": "repeat", "count": count, "children": list(children)}


def beat(on, ms=150):
    """A group binding that steps with `g.uptime` every `ms` while `on` holds and is 0 otherwise."""
    return {"expr": f"({on}) ? floor(g.uptime / {ms}) : 0"}


def day(key, then, other):
    """A class that follows daylight: `then` by day, `other` by night."""
    return {"$": key, "eq": 1, "then": then, "else": other}


# Sky: four flat bands, lightest at the horizon; the classes a document adds (`CLASSES`).
BANDS = (0, 12, 24, 35, 50)
# A box over its parent that a round panel draws smaller and centred, so what sits in it stays on the disc.
ROUND_IN = {"type": "box", "width": "100%", "height": "100%", "at": [50, 50], "style": {"padding": 0},
            "when": {"round": {"width": "70%", "height": "70%"}}}
CLASSES = {
    **{f"sky_d{index}": {"background-color": "cool", "background-opacity": opacity} for index, opacity in enumerate((62, 74, 87, 100))},
    **{f"sky_n{index}": {"background-color": token} for index, token in enumerate(("bg", "surface-1", "surface-2", "surface-3"))},
    "sun": {"background-color": "light", "border-radius": 256},
    "ray": {"stroke-color": "light", "stroke-width": "0.5mm", "when": {"round": {"stroke-width": "0.3mm"}}},
    "moon": {"background-color": "muted", "border-radius": 256},
    "crater": {"background-color": "outline", "background-opacity": 45, "border-radius": 256},
    "star": {"background-color": "fg", "border-radius": 256, "width": "0.6mm", "height": "0.6mm",
             "when": {"round": {"width": "0.3mm", "height": "0.3mm"}}},
    "puff": {"background-color": "fg", "background-opacity": 92, "border-radius": 256},
    "puff_lo": {"background-color": "muted", "background-opacity": 80, "border-radius": 256},
    "dusk": {"background-color": "surface-3", "border-radius": 256},
    "dusk_lo": {"background-color": "surface-2", "border-radius": 256},
    "storm": {"background-color": "outline", "border-radius": 256},
    "storm_lo": {"background-color": "surface-3", "border-radius": 256},
    "drop": {"stroke-color": "fg", "stroke-width": "0.3mm", "opacity": 70},
    # opaque, and by night a darker step of the ladder: a translucent hill would show the sky's bands through it
    "hill_far": {"fill-color": "water"},
    "hill_near": {"fill-color": "ok"},
    # by night a silhouette, darker than the sky's horizon band
    "hill_far_n": {"fill-color": "surface-1"},
    "hill_near_n": {"fill-color": "bg"},
    "ground": {"background-color": "bg"},
    "lawn": {"fill-color": "grass", "background-color": "grass"},
    "lawn_dark": {"background-color": "grass", "background-opacity": 55},
    # night over the lawn and what stands on it: a translucent box, which blends cheaply (a polygon would not)
    "veil": {"background-color": "bg", "background-opacity": 55},
    # the sun's box: millimetres, so round on any glass, and smaller where the glass is
    "orb_box": {"width": "10mm", "height": "10mm", "when": {"compact": {"width": "6mm", "height": "6mm"},
                                                          "wide": {"width": "14mm", "height": "14mm"},
                                                          "round": {"width": "5mm", "height": "5mm"}}},
}


def sky(key):
    """Four bands, blue by day and the dark ladder by night; each runs on under the next, so no seam shows."""
    return [rect(0, a, 100, BANDS[-1], day(key, f"sky_d{k}", f"sky_n{k}")) for k, a in enumerate(BANDS[:-1])]


def stars(key, count=12, top=2, depth=30):
    """Stars scattered over the sky's top `depth` percent, by night only."""
    return rep(count, {"type": "box", "class": "star", "hidden": {"$": key, "eq": 1},
                       "at": [{"expr": "(i * 37 + 23) % 100"}, {"expr": f"(i * 53 + 5) % {depth} + {top}"}]})


def sun_moon(key, at, clear, hide_sun="0"):
    """The sun, its rays as long as `clear` (an expression, 0-100) says, or by night the moon: one group in a
    box a round panel draws smaller, so it stays inside the disc. `hide_sun` hides the sun by day too."""
    sun_off, moon_off = {"expr": f"{key} == 0 ? 1 : {hide_sun}"}, {"$": key, "eq": 1}
    ray = line([(50, 0), (50, 100)], "ray", rotate={"expr": "i * 45"}, height={"expr": f"({clear}) * 0.45% + 55%"},
               hidden=sun_off)
    group = canvas([rep(4, ray), rect(25, 25, 75, 75, "sun", hidden=sun_off),
                    rect(22, 22, 78, 78, "moon", hidden=moon_off), rect(34, 34, 48, 48, "crater", hidden=moon_off),
                    rect(52, 54, 62, 64, "crater", hidden=moon_off)], at=at, w=None, **{"class": "orb_box"})
    return {**ROUND_IN, "children": [group]}


def clouds(cover, rain, key, spots):
    """A cloud of three rounded boxes at each of `spots` (x, y), one more shown per quarter of `cover`;
    grey and heavy while `rain` holds, dim by night."""
    c, part = "floor(i / 3)", "i % 3"

    def pick(k):
        return " : ".join(f"{c} == {n} ? {s[k]}" for n, s in enumerate(spots[:-1])) + f" : {spots[-1][k]}"

    def tone(lo, hi):
        return {"expr": f"{part} == 0", "then": lo, "else": hi}

    cls = {"$": rain, "eq": 1, "then": tone("storm_lo", "storm"),
           "else": {"$": key, "eq": 1, "then": tone("puff_lo", "puff"), "else": tone("dusk_lo", "dusk")}}
    # the base is wide and low; the two puffs sit on it, the second taller
    puff = {"type": "box", "class": cls,
            "at": [{"expr": f"({pick(0)}) + ({part} == 1 ? -2.5 : {part} == 2 ? 2.5 : 0)"},
                   {"expr": f"({pick(1)}) + ({part} == 0 ? 2 : {part} == 1 ? -0.5 : -1.5)"}],
            "width": {"expr": f"{part} == 0 ? 14% : 8%"},
            "height": {"expr": f"{part} == 0 ? 5% : {part} == 1 ? 7% : 9%"},
            "hidden": {"expr": f"{cover} <= {c} * 25 + 5"}}
    return rep(3 * len(spots), puff)


def lawn(top, teeth=7, tooth=4):
    """Grass from `top` down: a dark strip and the light lawn, the light one's edge a sawtooth into the dark
    (one polygon: each polygon holds its points, so one of fifteen costs less than seven of three)."""
    edge = top + tooth + 2
    saw = [(round(k * 50 / teeth), edge - tooth * (k % 2)) for k in range(2 * teeth + 1)]
    return [rect(0, top, 100, edge, "ground"), rect(0, top, 100, edge, "lawn_dark"), rect(0, edge, 100, 100, "lawn"),
            poly(saw, "lawn")]


def hill(pts, base, key, cls):
    """A hill band: a polygon through `pts` (x, y) closed down to `base`, class `cls` by day, `cls`_n by night."""
    return poly([*pts, (100, base), (0, base)], day(key, cls, f"{cls}_n"))


def veil(key, top=0, bottom=100):
    """Night over everything drawn before it in its group, from `top` to `bottom`."""
    return rect(0, top, 100, bottom, "veil", hidden={"$": key, "eq": 1})
