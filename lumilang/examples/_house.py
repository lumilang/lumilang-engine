#!/usr/bin/env python3
"""What the house-schematic examples share: the house outline, line pictograms,
the link a flow runs along, readings, and the class tidy-up (energy_house/,
heatpump_house/).

Everything is placed by `at` in a stage `box`, in percent of it. A pictogram
is one `shapes` widget in a millimetre box, so it keeps its proportions on
any panel while the stage stretches, and what belongs to it sits in a
millimetre frame around it, so a reading stays beside its pictogram.

    document(id, *stages)            the document; stage(kids) one panel-filling box,
                                     for rectangular panels or (on_round) round ones
    house(pv=None)                   roof, walls, ground, and a PV bar on the roof
    station(at, picto, below, right) a pictogram in its frame, readings beside it
    tile(picto, at)                  the pictogram alone, on an opaque ground
    link(id, a, b, p, ink)           a straight track from a to b, dots while p != 0
    reading(value, unit, lo, hi)     a number and its unit; word(text) a caption
    tidy(doc)                        classes one node uses become its `style`
"""
import re

from check_examples import _class_uses, _refs

STROKE = {"stroke_width": "0.35mm", "when": {"wide": {"stroke_width": "0.5mm"}}}


def _sq(mm, compact, wide):
    """A square's side per size class, as a class's layout keys."""
    side = lambda v: {"width": f"{v}mm", "height": f"{v}mm"}  # noqa: E731
    return {**side(mm), "when": {"compact": side(compact), "wide": side(wide)}}


# Marks: a class per ink, because a condition picks a class, never a colour.
CLASSES = {
    "h_ink": {"stroke_color": "fg", **STROKE},
    "h_dim": {"stroke_color": "outline", **STROKE},
    "h_num": {"font": "title", "color": "fg", "when": {"wide": {"font": "numeral"}}},
    "h_unit": {"font": "caption", "color": "muted", "when": {"wide": {"font": "body"}}},
    "h_tile": {"background_color": "bg", **_sq(9, 6, 16)},
    "h_sky": {"background_color": "bg", **_sq(6, 5, 10)},
    "h_key": {"background_color": "bg", **_sq(9, 7, 16)},   # a pictogram a finger taps: never under 7 mm
    "h_key_r": {"background_color": "bg", "width": "7mm", "height": "7mm", "padding": "0.8mm"},
    # The frame round a pictogram: a reading at a percent of it is millimetres away on every panel.
    "h_frame": _sq(19, 14, 35),
    "h_dot": {"border_radius": "2mm", **_sq(1.1, 1.1, 1.8)},
    "h_chev": _sq(1.8, 1.8, 2.8),
    "h_pv": {"stroke_width": "1.2mm", "when": {"wide": {"stroke_width": "2mm"}}},
}
# The wide frame holds readings beside the pictogram; its left half is empty.
CLASSES["h_frame_w"] = {**CLASSES["h_frame"], "width": "110mm",
                        "when": {"compact": {"width": "60mm", "height": "14mm"},
                                 "wide": {"width": "160mm", "height": "35mm"}}}
CLASSES["h_clear"] = {"width": "5.5mm", "when": {"compact": {"width": "4mm"}, "wide": {"width": "10mm"}}}
for _ink in ("warn", "ok", "cool", "heat", "accent", "fg", "muted", "danger", "water"):
    CLASSES[f"h_s_{_ink}"] = {"stroke_color": _ink}
    CLASSES[f"h_f_{_ink}"] = {"background_color": _ink}


def ln(points, cls="h_ink", **extra):
    return {"type": "line", **({"class": cls} if cls else {}), "points": points, **extra}


def rect(at, w, h, cls=None, **style):
    node = {"type": "box", "at": at, "width": w, "height": h}
    if cls:
        node["class"] = cls
    if style:
        node["style"] = style
    return node


def outline_box(at, w, h, radius="0.8mm"):
    return rect(at, w, h, border_color="fg", border_width="0.35mm", border_radius=radius)


# ---------------------------------------------------------------- house ---
# Stage positions, percent of the stage box: a gable on the left two thirds,
# the right third outside the wall.
APEX, EAVE_L, EAVE_R = (36, 8), (3, 44), (69, 44)
WALL_L, WALL_R, FLOOR = 8, 64, 96


def roof_y(x):
    """The roof line's height over stage x."""
    (ax, ay), (lx, ly), (rx, ry) = APEX, EAVE_L, EAVE_R
    return ly + (ay - ly) * (x - lx) / (ax - lx) if x <= ax else ay + (ry - ay) * (x - ax) / (rx - ax)


def house(pv=None):
    """Roof, walls and ground as one widget filling the stage. `pv` is a state
    expression: given, a PV bar lies on the left slope, lit while it is > 0."""
    # One stroke: up the left wall, out to the eave, over the ridge, back in and down the right wall.
    shell = [(WALL_L, FLOOR), (WALL_L, round(roof_y(WALL_L))), EAVE_L, APEX, EAVE_R,
             (WALL_R, round(roof_y(WALL_R))), (WALL_R, FLOOR)]
    parts = [ln([[0, FLOOR], [100, FLOOR]], "h_dim"), ln(shell)]
    if pv:
        lit = ["h_pv", {"expr": f"{pv} > 0", "then": "h_s_warn", "else": "h_s_muted"}]
        parts.append(ln([[8, round(roof_y(8)) - 3], [31, round(roof_y(31)) - 3]], lit))
        # Seams in the ground's colour cut the bar into modules.
        parts += [ln([[x, round(roof_y(x)) - 6], [x + 2, round(roof_y(x))]], None,
                     style={"stroke_color": "bg", "stroke_width": "0.3mm"}) for x in (15, 23)]
    return dict(type="shapes", at=[50, 50], width="100%", height="100%", children=parts)


def stage(kids, on_round=False, **style):
    """One panel-filling box of `at`-placed children: shown on a rectangular
    panel, or with `on_round` on a round one instead. A document holds both."""
    shown = dict(hidden=True, when={"round": {"hidden": False}}) if on_round else \
        dict(when={"round": {"hidden": True}})
    return dict(type="box", width="fill", height="fill", children=kids, **shown,
                **({"style": style} if style else {}))


def document(id_, *stages, classes=()):
    """The document holding `stages`, its classes CLASSES plus `classes`, tidied."""
    root = dict(type="box", width="fill", height="fill", children=list(stages))
    return tidy(dict(lumilang=1, id=id_, classes={**CLASSES, **dict(classes)}, root=root))


# ------------------------------------------------------------ pictograms ---
# Each returns the children of one `shapes` group, drawn in its 0-100 box.

def sun():
    # Four strokes through the middle are eight rays once the ground's disc covers their crossing.
    rays = ln([{"radius": 46, "angle": 0}, {"radius": 46, "angle": 180}], ["h_ink", "h_s_warn"],
              rotate={"expr": "i * 45"})
    return [{"type": "repeat", "count": 4, "children": [rays]},
            rect([50, 50], "66%", "66%", background_color="bg", border_radius="10mm"),
            rect([50, 50], "44%", "44%", background_color="warn", border_radius="10mm")]


def moon():
    # A crescent is a disc with the ground's own disc laid over it.
    return [rect([46, 50], "56%", "56%", background_color="muted", border_radius="10mm"),
            rect([60, 40], "50%", "50%", background_color="bg", border_radius="10mm")]


def inverter():
    wave = [[54, 74], [60, 65], [66, 74], [72, 83], [78, 74]]
    return [outline_box([50, 50], "84%", "84%"), ln([[16, 84], [84, 16]]),
            ln([[20, 24], [42, 24]]), ln([[20, 34], [42, 34]]), ln(wave)]


def battery(soc, low=20):
    """Upright cell whose fill stands on its floor: `soc` is a state key, 0-100."""
    ink = {"expr": f"{soc} > {low}", "then": "h_f_ok", "else": "h_f_warn"}
    fill = {"type": "box", "class": ink, "width": "40%", "style": {"border_radius": "0.3mm"},
            "height": {"expr": f"clamp({soc}, 0, 100) * 0.68%"},
            "at": {"x": 50, "y": {"expr": f"90 - clamp({soc}, 0, 100) * 0.34"}}}
    return [rect([50, 10], "26%", "8%", background_color="fg", border_radius="0.3mm"),
            outline_box([50, 56], "60%", "80%", "1mm"), fill]


def pylon():
    return [ln([[30, 96], [50, 8], [70, 96]]), ln([[18, 38], [18, 30], [82, 30], [82, 38]]),
            ln([[26, 50], [74, 50]]), ln([[39, 58], [64, 78], [36, 78], [61, 58]])]


def plug():
    body = [[50, 92], [50, 68], [40, 68], [26, 52], [26, 34], [74, 34], [74, 52], [60, 68], [50, 68]]
    return [ln([[38, 12], [38, 34]]), ln([[62, 12], [62, 34]]), ln(body)]


def tile(picto, at=(50, 50), id_=None, cls="h_tile", **extra):
    """A pictogram on the page's own ground, so a link listed before it ends under it.
    The group is the tile; one that takes a tap (`on` in `extra`) sits in a box, which can."""
    place = dict(**({"id": id_} if id_ else {}), at=list(at), **{"class": cls}, **extra)
    if "on" not in extra:
        return dict(type="shapes", children=picto, **place)
    return dict(type="box", children=[dict(type="shapes", width="100%", height="100%", children=picto)], **place)


def station(at, picto, below=None, right=(), id_=None, **extra):
    """A pictogram at stage position `at` in a frame that holds its readings:
    `below` one node under it, `right` nodes in a row beside it. `id_` and `extra`
    (`on`, `checked`, a `style`) are the pictogram's."""
    kids = [tile(picto, id_=id_, cls="h_key" if "on" in extra else "h_tile", **extra)]
    if below:
        kids.append({**below, "at": [50, 88]})
    if right:
        # The frame's right half as a row: readings start a fixed clearance past the pictogram.
        clear = {"type": "box", "class": "h_clear", "height": 1}
        kids.append(dict(type="row", at=[75, 50], width="50%", height="100%", align="center",
                         gap="2mm", children=[clear, *right]))
    return dict(type="box", at=list(at), children=kids, **{"class": "h_frame_w" if right else "h_frame"})


def beside(at, *kids):
    """`kids` in one row centred on `at`: a pictogram and its reading on a round panel's rim."""
    return dict(type="row", at=list(at), width="hug", height="hug", gap="0.8mm", align="center",
                children=[{k: v for k, v in kid.items() if k != "at"} for kid in kids])


# ------------------------------------------------------------------ links ---

def link(id_, a, b, p, ink, steps=(0, 1.5, 3.5), ms=1800, beat=150, thick="3mm"):
    """A straight track between stage positions `a` and `b`, horizontal or vertical.

    `p` is an expression over state, signed: positive runs a to b. The dots'
    count is the magnitude (one past each of `steps`), their direction its
    sign, and a chevron at the middle says the same on a panel that draws one
    frame. One `shapes` widget. The dots cross in `ms`, moved once per `beat`
    ms: the group's named `ph` is the only reader of `g.uptime`, so the dots are
    read again when it steps and not on every frame, and not at all at rest."""
    (ax, ay), (bx, by) = a, b
    across = ay == by
    span = abs(bx - ax) if across else abs(by - ay)
    fwd = (bx > ax) if across else (by > ay)
    # `run`: 0-100 along the track from its top-left end, whichever way the power goes.
    away = "p > 0" if fwd else "p < 0"
    n = len(steps)
    run = f"(ph * {beat * 100 / ms:.4g} + i * {100 // n}) % 100"
    pos = {"expr": f"{away} ? {run} : 100 - {run}"}
    gate = "abs(p) <= (" + " : ".join(f"i == {k} ? {s:g}" for k, s in list(enumerate(steps))[:-1]) \
        + f" : {steps[-1]:g})"
    dot = {"type": "box", "class": ["h_dot", f"h_f_{ink}"], "hidden": {"expr": gate},
           "at": {"x": pos, "y": 50} if across else {"x": 50, "y": pos}}
    ends = ((0, 50), (100, 50)) if across else ((50, 0), (50, 100))
    track = ln(ends, ["h_dim", {"expr": "p != 0", "then": f"h_s_{ink}"}])
    turn = (0, 180) if across else (90, 270)
    chevron = ln([[30, 15], [75, 50], [30, 85]], ["h_ink", "h_chev", f"h_s_{ink}"], at=[50, 50],
                 hidden={"expr": "p == 0"},
                 rotate={"expr": f"{away} ? {turn[0]} : {turn[1]}"})
    return {"type": "shapes", "id": id_, "at": [round((ax + bx) / 2), round((ay + by) / 2)],
            "width": f"{span}%" if across else thick, "height": thick if across else f"{span}%",
            "binding": {"p": {"expr": p}, "ph": {"expr": f"({p}) == 0 ? 0 : floor(g.uptime / {beat})"}},
            "children": [track, chevron, {"type": "repeat", "count": n, "children": [dot]}]}


# --------------------------------------------------------------- readings ---

def reading(value, unit, lo, hi, step=0.1, at=None, **extra):
    """A bound number and its unit on one baseline; `lo`..`hi` reserve its width."""
    number = word({"$": value, "min": lo, "max": hi, "step": step}, "h_num", text_align="end")
    return dict(type="row", width="hug", height="hug", gap="0.6mm", align="end",
                children=[number, word(unit)], **({"at": at} if at else {}), **extra)


def word(text, cls="h_unit", at=None, **extra):
    """A caption."""
    return dict(type="label", text=text, **({"at": at} if at else {}), **{"class": cls}, **extra)


# ------------------------------------------------------------------ tidy ---

def _inline(classes, name, node):
    """Writes class `name` into `node`'s own `style`; false when a later class
    of the node states one of its keys, which a `style` would then beat."""
    ref = node["class"]
    refs = ref if isinstance(ref, list) else [ref]
    after = [r for r, _ in _refs(refs[refs.index(name) + 1:])]
    if any(set(classes[name]) & set(classes.get(r, {})) for r in after):
        return False
    node["style"] = {**classes[name], **node.get("style", {})}
    keep = [r for r in refs if r != name]
    node.pop("class")
    if keep:
        node["class"] = keep[0] if len(keep) == 1 else keep
    return True


def tidy(doc):
    """Drops the classes nothing names and writes a class one node names plainly
    into that node's `style` (UI-52), so a helper may name classes freely."""
    classes = doc["classes"]
    uses, held = _class_uses([doc["root"]])
    for name in [n for n in classes if n not in held and len(uses.get(n, [])) < 2]:
        if all(_inline(classes, name, node) for node in uses.get(name, [])):
            del classes[name]
    return doc


# ---------------------------------------------------------------- heating ---
# heatpump_house/'s pictograms and its pipe, on the conventions above. Each
# fills its box to the bottom edge, so it stands on whatever its box stands on.

CLASSES.update({
    "h_faint": {"background_opacity": 45},
    "h_pipe": {"stroke_width": "0.5mm"},
    "h_track": {"stroke_color": "surface_3", "stroke_width": "0.5mm"},
})


def lit(cond, ink):
    """A pictogram stroke in `ink` while `cond` holds, the plain line otherwise."""
    return ["h_ink", {**cond, "then": f"h_s_{ink}"}]


def radiator(heating):
    """A panel radiator on two feet, for a box about 8:5; warm while `heating` (a condition) holds."""
    warm = lit(heating, "heat")
    fins = [ln([[x, 20], [x, 66]], warm) for x in (20, 35, 50, 65, 80)]
    feet = [ln([[x, 82], [x, 100]], warm) for x in (16, 84)]
    return [ln([[4, 4], [96, 4], [96, 82], [4, 82], [4, 4]], warm), *fins, *feet]


def cylinder(temp, lo, hi, charging):
    """A hot-water cylinder, for a box about 2:3: its warm layer stands as high as
    `temp` (a state key) lies between `lo` and `hi`, solid while `charging` (a condition) holds."""
    level = f"clamp(({temp} - {lo}) / {hi - lo}, 0.08, 1)"
    layer = {"type": "box", "class": ["h_f_heat", {**charging, "else": "h_faint"}],
             "style": {"border_radius": "0.8mm"}, "width": "60%",
             "height": {"expr": f"{level} * 78%"}, "at": {"x": 50, "y": {"expr": f"88 - {level} * 39"}}}
    return [layer, outline_box([50, 48], "90%", "92%", "1.6mm"), *[ln([[x, 94], [x, 100]]) for x in (28, 72)]]


def heat_pump(running, thawed):
    """An outdoor unit, for a 4:3 box: `running` (an expression, 0 or 1) turns the fan
    off `g.uptime` in steps, and frost lies over it unless `thawed` (a flag) holds."""
    fan = {"at": [36, 46], "width": "48%", "height": "64%"}
    # a twelfth of a turn at a time: the group repaints when the blades move, not every frame
    blade = ln([[50, 50], [50, 10]], rotate={"expr": f"i * 120 + ({running}) * floor(g.uptime / 150) * 30"}, **fan)
    ice = ln([[50, 0], [50, 100]], ["h_ink", "h_s_cool"], rotate={"expr": "i * 60"}, hidden=thawed, **fan)
    ring = rect(fan["at"], fan["width"], fan["height"],
                border_color="fg", border_width=STROKE["stroke_width"], border_radius="10mm")
    return [outline_box([50, 46], "98%", "88%"), ring,
            *[{"type": "repeat", "count": 3, "children": [part]} for part in (blade, ice)],
            *[ln([[72, y], [90, y]]) for y in (26, 39, 53, 66)], *[ln([[x, 90], [x, 100]]) for x in (14, 86)]]


def pipe(points, ink, rate, still, dots=3, steps=5):
    """Water moving through stage `points`, one widget: the pipe in `ink` (a class
    reference) and `dots` on it that hop a fifth of their spacing at a time, `rate`
    (a state expression) hops a second, so the group repaints a few times a second
    and not every frame. Gone while `still` holds: draw the resting track under it."""
    # by length on a 3:2 stage; another shape only spaces the dots a little unevenly
    run = [abs(b[0] - a[0]) * 1.5 + abs(b[1] - a[1]) for a, b in zip(points, points[1:])]
    ends = [sum(run[:k + 1]) / sum(run) for k in range(len(run))]
    along = "(i + hop) / total"

    def place(axis):
        """This dot's x or y: a chain of `? :`, one arm per segment of the path."""
        arms = str(points[-1][axis])
        for k in reversed(range(len(run))):
            a, b, start = points[k][axis], points[k + 1][axis], ([0] + ends)[k]
            arm = str(a) if a == b else f"{a} + ({along} - {start:.3g}) * {(b - a) / (ends[k] - start):.4g}"
            arms = arm if k == len(run) - 1 else f"{along} < {ends[k]:.3g} ? {arm} : {arms}"
        if re.fullmatch(r"-?\d+(\.\d{1,2})?", arms):   # a straight run's fixed axis is a number, as house.js writes it
            return int(float(arms)) if float(arms).is_integer() else float(arms)
        return {"expr": arms}
    # its own millimetre, not h_dot's: a pipe's dot stays one size while the link's grows on the wide panel
    dot = rect({"x": place(0), "y": place(1)}, "1mm", "1mm", background_color="fg", border_radius="2mm")
    return {"type": "shapes", "width": "100%", "height": "100%", "hidden": still,
            "binding": {"hop": {"expr": f"floor(g.uptime * ({rate}) / 1000) % {steps} / {steps}"}},
            "children": [ln(points, ["h_pipe", ink]), {"type": "repeat", "count": dots, "children": [dot]}]}
