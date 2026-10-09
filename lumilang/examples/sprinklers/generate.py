#!/usr/bin/env python3
"""Generate sprinklers.lumi.json - a garden plan whose valves and sprinklers a finger turns on.

The plan is one box; everything in it is placed in percent of that box, so the picture, the pipes and the
targets stay registered at any aspect. Every interaction is a panel-local `set`: a valve and a sprinkler are
each one key, named as Home Assistant would name the entity (`valve.*`, `switch.*`). A head runs only while
its own switch and its zone's valve are both on.
"""
import math
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

ROUND = 512   # the largest radius a class takes: a disc on every board up to 1024 px
LAWN = (50, 47)   # the lawn's centre; beds and drip lines are arcs about it
# (zone key, label, y of its pipe where it enters the plan from the manifold)
ZONES = [("valve.rotors", "Rotors", 30), ("valve.sprays", "Sprays", 57), ("valve.drip", "Drip", 82)]
# (id, switch key, zone key, kind, x, y): placed so six 7.5 mm discs keep 2 mm apart and clear of the nav pill on
# every board, the 32 mm round face and a 2.4" panel under its 8 mm button bar included.
HEADS = [("rotor_w", "switch.rotor_w", "valve.rotors", "rotor", 24.0, 30.0),
         ("rotor_e", "switch.rotor_e", "valve.rotors", "rotor", 76.0, 30.0),
         ("popup_n", "switch.popup_n", "valve.sprays", "popup", 50.0, 14.0),
         ("popup_c", "switch.popup_c", "valve.sprays", "popup", 50.0, 50.0),
         ("drip_w", "switch.drip_w", "valve.drip", "drip", 20.0, 64.0),
         ("drip_e", "switch.drip_e", "valve.drip", "drip", 80.0, 64.0)]
BEDS = {"drip_w": (97, 163), "drip_e": (17, 83)}   # each drip line's bed: a crescent about the lawn, in degrees
BOW = [[0, 0], [100, 100], [100, 0], [0, 100]]       # a valve's schematic bowtie
PIPES = {"valve.rotors": [(100, 30), (24, 30)],
         "valve.sprays": [(100, 57), (56, 57), (50, 50), (50, 14)],
         "valve.drip": [(100, 82), (84, 82), (80, 64), (76, 82), (24, 82), (20, 64)]}


def r2(v):
    return round(v, 2)


def polar(r, deg, c=LAWN):
    return [r2(c[0] + r * math.cos(math.radians(deg))), r2(c[1] + r * math.sin(math.radians(deg)))]


def arc(r, a0, a1, n, c=LAWN):
    return [polar(r, a0 + (a1 - a0) * k / (n - 1), c) for k in range(n)]


def running(head):
    _, sw, zone, *_ = head
    return f"{zone} * {sw}"


def sibling(head):
    return next(h for h in HEADS if h[2] == head[2] and h != head)


def at(x, y):
    return {"x": r2(x), "y": r2(y)}


def shape_box(cls, x, y, w, h, **kw):
    return {"type": "box", "class": cls, "at": [r2(x), r2(y)], "width": f"{r2(w)}%", "height": f"{r2(h)}%", **kw}


def poly(cls, pts, **kw):
    return {"type": "polygon", "class": cls, "points": pts, **kw}


def line(cls, pts, **kw):
    return {"type": "line", "class": cls, "points": [list(p) for p in pts], **kw}


def placed(cls, pts, **kw):
    """A line widget in the plan, boxed to its own points: a flow dot's repaint then visits it and no other line."""
    xs, ys = [p[0] for p in pts], [p[1] for p in pts]
    x0, x1 = max(0, math.floor(min(xs)) - 1), min(100, math.ceil(max(xs)) + 1)
    y0, y1 = max(0, math.floor(min(ys)) - 1), min(100, math.ceil(max(ys)) + 1)
    w, h = x1 - x0, y1 - y0
    inner = [[r2((x - x0) * 100 / w), r2((y - y0) * 100 / h)] for x, y in pts]
    return line(cls, inner, at=at((x0 + x1) / 2, (y0 + y1) / 2), width=f"{w}%", height=f"{h}%", **kw)


# ---------------------------------------------------------------- the static garden, drawn once and cached
def bed(h):
    a0, a1 = BEDS[h[0]]
    return arc(43, a0, a1, 7) + arc(32, a1, a0, 7)


def drip_path(h):
    """From the head out to its bed's end, then back along the bed's outer edge."""
    a0, a1, a2 = (150, 160, 100) if h[0] == "drip_w" else (30, 20, 80)
    return [[h[4], h[5]]] + arc(36, a0, a1, 4) + arc(40.5, a1, a2, 9)


def bow(zone, **kw):
    return poly(["bow", {"$": zone, "eq": 1, "then": "bow_open"}], BOW, **kw)


def beds():
    """Two crescent beds below the lawn, a stepping-stone gap between them."""
    out = [poly("bed", bed(h)) for h in HEADS if h[3] == "drip"]
    out += [line("tube", drip_path(h)) for h in HEADS if h[3] == "drip"]   # a running line's dots ride this tube
    plants = [(39.5, a, "plant") for a in (104, 122, 140, 158, 22, 40, 58, 76)]
    plants += [(34.5, a, "flower_a") for a in (112, 150, 32, 68)] + [(40.5, a, "flower_b") for a in (131, 49)]
    out += [shape_box(c, *polar(r, a), 3, 3) for r, a, c in plants]
    return out


def ground():
    kids = [shape_box("soil", 50, 50, 100, 100),
            shape_box("house", 50, 3.5, 100, 7),
            shape_box("terrace", 50, 11, 64, 8)]
    kids += [line("joint", [[x, 7], [x, 15]]) for x in (26, 34, 42, 50, 58, 66, 74)]
    kids += [shape_box("tree", 9, 22, 16, 16), shape_box("tree_core", 9, 22, 6, 6),
             shape_box("tree", 91, 22, 16, 16), shape_box("tree_core", 91, 22, 6, 6),
             shape_box("shrub", 8, 90, 10, 10), shape_box("shrub", 92, 90, 10, 10)]
    kids += [shape_box("lawn", *LAWN, 58, 58), shape_box("mow", *LAWN, 40, 40)]
    kids += beds()
    kids += [shape_box("stone", 50, y, 5, 4) for y in (80, 87, 94)]
    kids += wet()
    # cache: drawn once into PSRAM, so a spray or a flow dot repaints from a copy, not the garden; a toggle's wet
    # patch redraws the copy once
    return {"type": "shapes", "id": "garden", "width": "100%", "height": "100%", "at": [50, 50], "cache": True,
            "children": kids}


# ---------------------------------------------------------------- what a toggle changes
# (radius in plan %, from, to): the throw each head waters, about the head; a rotor's faces across the lawn
THROW = {"rotor_w": (22, -45, 45), "rotor_e": (22, 135, 225), "popup_n": (15, 0, 180), "popup_c": (13, 0, 360)}


def throw_arc(h, n):
    r, a0, a1 = THROW[h[0]]
    return arc(r, a0, a1, n, (h[4], h[5]))


def wet():
    """What each running head waters, in the cached garden: still while it runs, so it costs no frame."""
    kids = []
    for h in HEADS:
        hide = {"expr": f"{running(h)} == 0"}
        if h[3] == "drip":
            kids.append(poly("damp", bed(h), hidden=hide))
        elif h[0] == "popup_c":
            r = THROW["popup_c"][0]
            kids.append(shape_box("wet", h[4], h[5], 2 * r, 2 * r, hidden=hide))
        else:
            kids.append(poly("wet_fan", [[h[4], h[5]]] + throw_arc(h, 13), hidden=hide))
    return kids


def pipes():
    """One pipe per zone from the manifold: its dots run while its valve is open, a still rail while shut."""
    # max 2, a 3.5 s loop: at max 1 the 1 s loop wraps in the resident run and its wrap frame differs from the cold frame
    return [placed("pipe", pts,
                   motion={"kind": "flow", "count": 3, "value": {"$": zone, "min": 0, "max": 2}})
            for zone, pts in PIPES.items()]


def drips():
    """A running drip line: dots along the tube in its bed."""
    out = []
    for h in (h for h in HEADS if h[3] == "drip"):
        out.append(placed("drip", drip_path(h), hidden={"expr": f"{running(h)} == 0"},
                          motion={"kind": "flow", "count": 4, "value": {"$": h[2], "min": 0, "max": 1}}))
    return out


def sprays():
    """A running head's droplets: dots along the edge of what it waters, a rotor's arc or a spray's circle."""
    return [placed("spray", throw_arc(h, 16), hidden={"expr": f"{running(h)} == 0"},
                   motion={"kind": "flow", "count": 3, "value": {"$": h[2], "min": 0, "max": 2}})
            for h in HEADS if h[3] != "drip"]


def glyph(h):
    """What kind of head, drawn, not lettered: a rotor's nozzle, a spray's dot, a drip line's emitters."""
    cls = ["gl", {"expr": f"{running(h)} > 0", "then": "gl_run"}]
    kind = h[3]
    if kind == "rotor":
        kids = [shape_box(cls, 50, 50, 26, 26),
                line(cls, [[50, 50], [78, 50]], style={"stroke_width": "0.6mm"}, rotate=0 if h[4] < 50 else 180)]
    elif kind == "popup":
        kids = [shape_box(cls, 50, 50, 34, 34)]
    else:
        kids = [shape_box(cls, x, 50, 16, 16) for x in (28, 50, 72)]
    return {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": kids}


def head(h):
    """A sprinkler: a 7.5 mm disc. On, it opens its zone's valve; off as its zone's last, it closes it."""
    hid, sw, zone, _, x, y = h
    other = sibling(h)[1]
    act = {"set": {zone: {"expr": f"{sw} ? ({other} ? {zone} : 0) : 1"}, sw: {"expr": f"1 - {sw}"}}, "emit": f"{hid}.set"}
    cls = ["head", {"expr": f"{sw} > 0", "then": "h_armed"}, {"expr": f"{running(h)} > 0", "then": "h_run"}]
    # a disc, not its square: rule 3's 2 mm is then measured between the discs a finger sees
    return {"type": "box", "id": hid, "class": cls, "at": at(x, y), "on": {"tap": act},
            "hit": {"shape": "circle", "at": [50, 50], "radius": 50},
            "children": [glyph(h)]}


MARK = {"valve.rotors": (90, 30), "valve.sprays": (88, 57), "valve.drip": (85, 82)}


def markers():
    """Where the manifold column does not fit (compact, round) its valves show on their pipes, and a head opens
    and shuts its own zone's."""
    bows = [bow(z, at=list(MARK[z]), width="5%", height="4%") for z, _, _ in ZONES]
    return {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "hidden": True,
            "when": {"compact": {"hidden": False}}, "children": bows}


def plan():
    return {"type": "box", "id": "plan", "width": "fill", "height": "fill", "class": "plan",
            "children": [ground()] + pipes() + [markers()] + drips() + sprays() + [head(h) for h in HEADS]}


# ---------------------------------------------------------------- the manifold
def valve(zone, label, y):
    """A zone valve, drawn as the schematic bowtie; it opens or shuts the zone without touching its heads."""
    return {"type": "row", "id": "v_" + zone.split(".")[1], "class": ["valve", {"$": zone, "eq": 1, "then": "v_open"}],
            "at": at(45, y), "on": {"tap": {"set": {zone: {"expr": f"1 - {zone}"}}, "emit": f"{zone}.set"}},
            "children": [bow(zone, width="3.5mm", height="2.6mm"), {"type": "label", "class": "vname", "text": label}]}


def manifold():
    trunk = [placed("pipe", [[94, 14], [94, y], [87, y]],
                    motion={"kind": "flow", "count": 2, "value": {"$": zone, "min": 0, "max": 2}})
             for zone, _, y in ZONES]
    tap = {"type": "box", "class": "tap", "at": at(94, 11), "width": "2.4mm", "height": "2.4mm"}
    mains = {"type": "label", "class": "mains", "text": "Mains", "at": at(42, 11)}
    return {"type": "box", "id": "manifold", "height": "fill", "class": "manifold",
            "when": {"compact": {"hidden": True}, "wide": {"width": "32%"}},
            "children": trunk + [tap, mains] + [valve(*z) for z in ZONES]}


def classes():
    return {
        "plan": {"background_color": "surface_1"},   # square and opaque: the garden copy needs one plain colour under it
        "manifold": {"width": "24mm"},
        "soil": {"background_color": "surface_1"},
        "house": {"background_color": "outline"},
        "terrace": {"background_color": "surface_2"},
        "joint": {"stroke_color": "surface_3", "stroke_width": 1},
        "tree": {"background_color": "grass", "opacity": 34, "border_radius": ROUND},
        "tree_core": {"background_color": "grass", "opacity": 30, "border_radius": ROUND},
        "shrub": {"background_color": "grass", "opacity": 30, "border_radius": ROUND},
        "lawn": {"background_color": "grass", "opacity": 42, "border_radius": ROUND},
        "mow": {"background_color": "grass", "opacity": 10, "border_radius": ROUND},
        "bed": {"fill_color": "surface_3", "stroke_color": "outline", "stroke_width": 1},
        "tube": {"stroke_color": "outline", "stroke_width": "0.35mm"},
        "plant": {"background_color": "grass", "border_radius": ROUND},
        "flower_a": {"background_color": "light", "border_radius": ROUND},
        "flower_b": {"background_color": "shade", "border_radius": ROUND},
        "stone": {"background_color": "outline", "border_radius": "0.8mm"},
        "wet": {"background_color": "water", "opacity": 24, "border_radius": ROUND},
        "wet_fan": {"fill_color": "water", "opacity": 24},
        "spray": {"stroke_color": "water", "stroke_width": "0.4mm"},
        "damp": {"fill_color": "water", "opacity": 30},
        "pipe": {"stroke_color": "water", "stroke_width": "0.5mm"},
        "drip": {"stroke_color": "water", "stroke_width": "0.45mm"},
        "head": {"width": "7.5mm", "height": "7.5mm", "border_radius": ROUND, "background_color": "surface_2",
                 "border_color": "outline", "border_width": "0.4mm",
                 "when": {"regular": {"width": "8mm", "height": "8mm"}, "wide": {"width": "9mm", "height": "9mm"}},
                 "while": [{"state": "pressed", "background_color": "surface_3"}]},
        "h_armed": {"border_color": "water", "border_width": "0.8mm"},   # a wider ring: armed reads on 1-bit glass too
        "h_run": {"background_color": "water"},
        "gl": {"background_color": "muted", "border_radius": ROUND, "stroke_color": "muted"},
        "gl_run": {"background_color": "bg", "stroke_color": "bg"},
        "valve": {"width": "84%", "height": "7mm", "gap": "1mm", "padding": "1mm", "align": "center",
                  "background_color": "surface_2", "border_radius": "1.5mm", "border_color": "outline",
                  "border_width": "0.3mm", "when": {"regular": {"height": "8mm"}},
                  "while": [{"state": "pressed", "background_color": "surface_3"}]},
        "v_open": {"border_color": "water"},
        "bow": {"fill_color": "surface_2", "stroke_color": "outline", "stroke_width": 1},   # hollow shut, filled open:
        "bow_open": {"fill_color": "water", "stroke_color": "water"},                      # a shape, so 1-bit glass shows it
        "vname": {"font": "label", "color": "fg", "when": {"wide": {"font": "body"}}},
        "tap": {"background_color": "surface_3", "border_color": "water", "border_width": "0.3mm",
                "border_radius": ROUND},
        "mains": {"font": "caption", "color": "fg"},
    }


def nodes(n):
    yield n
    for c in n.get("children", []):
        yield from nodes(c)


def inline_single(doc):
    """A class one node names is that node's `style`: written once there, it costs no class entry."""
    named = [n for n in nodes(doc["root"]) if isinstance(n.get("class"), str)]
    uses = {}
    for n in nodes(doc["root"]):
        for c in (n["class"] if isinstance(n.get("class"), list) else [n.get("class")]):
            for name in ([c.get("then"), c.get("else")] if isinstance(c, dict) else [c]):
                uses[name] = uses.get(name, 0) + 1
    for n in named:
        if uses[n["class"]] == 1:
            n["style"] = doc["classes"].pop(n.pop("class"))
    return doc


def build_doc():
    return inline_single({"lumilang": 1, "id": "sprinklers", "classes": classes(),
                          "root": {"type": "row", "width": "fill", "height": "fill", "children": [plan(), manifold()]}})


OFF = {**{z: 0 for z, _, _ in ZONES}, **{h[1]: 0 for h in HEADS}}
ONE_ZONE = {**OFF, "valve.sprays": 1, "switch.popup_n": 1, "switch.popup_c": 1}
ALL_ON = {k: 1 for k in OFF}
# three heads running, one armed behind a shut valve: the idle frame the cost is measured on
THREE = {**OFF, "valve.rotors": 1, "switch.rotor_w": 1, "switch.rotor_e": 1, "valve.sprays": 1,
         "switch.popup_c": 1, "switch.drip_w": 1}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, THREE, extra={"sprinklers-off.state.json": OFF,
                                                     "sprinklers-zone.state.json": ONE_ZONE,
                                                     "sprinklers-all.state.json": ALL_ON}))
