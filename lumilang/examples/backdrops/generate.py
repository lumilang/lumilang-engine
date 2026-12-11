#!/usr/bin/env python3
"""Generate backdrops.lumi.json and one backdrops-<recipe>.lumi.json per recipe of _surfaces.py. @req UI-131

The glass wall is the main document; every other recipe is the same reading card over a different backdrop, so the
renders differ in the backdrop alone. `surfaces` is the one document with no wall recipe: the same materials and the
same band rule on a button's platter, a level bar's column and the box behind an arc. `ambient_dot` and
`ambient_sweep` add one `g.uptime`-driven sibling (`_surfaces.drift_dot()`/`radar_sweep()`) beside the card, over
the same `lift` ground as every other reading, so the renders differ in the accent alone. `--check` also holds each
recipe to the library's rules: theme tokens only, the static part under one `cache` box, no hue on a ground but a
state wash, and a row in lumilang/BACKDROPS.md and in NOTES.md.
"""
import json
import pathlib
import re
import sys

sys.path.append(str(pathlib.Path(__file__).absolute().parent.parent))
import _common  # noqa: E402
import _surfaces  # noqa: E402
from _values import pick, read  # noqa: E402

ROOT = pathlib.Path(__file__).absolute().parents[3]
STATE = {"living": "21.5°", "kitchen": "19.0°", "signal": 72, "signal_txt": "72%", "pump_on": 1, "heater_on": 0}
DANGER_STATE = {**STATE, "signal": 9, "signal_txt": "9%"}

# One severity ladder for every state-reactive surface: worst band first, the rest last. A health reading's usual
# shape (the comparisons are SPEC.md's own); the demo binds it to `signal`.
LADDER = (("danger", {"lt": 15}), ("warn", {"lt": 30}), ("ok", None))
DOME_BANDS = [("danger", 42, {"lt": 15}), ("warn", 28, {"lt": 30}), ("accent", 10, None)]

RECIPES = {
    "glass": _surfaces.glass_wall,
    "lift": _surfaces.lift_wall,
    "dial": _surfaces.dial_face,
    "sunray": lambda: _surfaces.dial_face("spokes", count=96, alpha=10, level=50),
    "brushed": _surfaces.brushed_plate,
    "grille": _surfaces.grille_bezel,
    "screen": _surfaces.screen_band,
    "hatch": _surfaces.hatch,
    "bezel": _surfaces.machined_bezel,
    "state_dome": lambda: _surfaces.state_dome("signal", DOME_BANDS, at=(50, 36)),
    "dotgrid": _surfaces.dot_grid_wall,
    "graticule": lambda: _surfaces.chart_graticule(data=TRACE),
    "spun": _surfaces.spun_dial,
    "ambient_dot": _surfaces.lift_wall,
    "ambient_sweep": _surfaces.lift_wall,
    "blank": _surfaces.blank,
}
INK = ("hatch",)
TRACE = [[0, 72], [14, 58], [28, 64], [42, 34], [57, 41], [71, 22], [85, 30], [100, 18]]   # a plot over the graticule
   # full-strength ink under the card: it needs a more opaque one to keep its text legible


def level_classes():
    """The trough, the three band classes of a level's liquid and the caption class every level document shares."""
    return {
        "trough": {"background-color": "surface-2", "border-width": 1, "border-color": "outline", "border-radius": "1.5mm"},
        "level_ok": _surfaces.wash("muted", 100, "to-bottom", to="outline", hold=70),
        "level_warn": _surfaces.wash("warn", 100, "to-bottom", to="outline", hold=70),
        "level_danger": _surfaces.wash("danger", 100, "to-bottom", to="outline", hold=70),
        "cap": {"font": "caption", "color": "muted"},
    }


def surfaces_doc():
    """The three non-wall surfaces under one band rule: a platter (button), a level (bar) and a ring face (arc)."""
    # the lit platter is flat accent with grain: a ramp to accent-container left on-accent unreadable at its far end
    looks = _surfaces.platter(_surfaces.lift("surface-2", "surface-1", "to-bottom"),
                              {"background-color": "accent", "fill-grain": 2, "fill-seed": 7})
    classes = {**looks, **level_classes()}
    ring = {"track-color": "surface-3", "arc-width": "2mm", "arc-knob": False, "from": 270, "to": 270, "color": "fg"}
    for name, tint, strength in (("ring_ok", "fg", 0), ("ring_warn", "warn", 30), ("ring_danger", "danger", 42)):
        face = _surfaces.wash(tint, strength, "radial", to="surface-1") if strength else {}
        classes[name] = _surfaces.ring_face(face, {**ring, "arc-color": tint})
    ring_bands = _surfaces.bands("signal", [("ring_danger", {"lt": 15}), ("ring_warn", {"lt": 30}), ("ring_ok", None)])
    level_bands = _surfaces.bands("signal", [("level_danger", {"lt": 15}), ("level_warn", {"lt": 30}), ("level_ok", None)])

    def switch(node_id, name, key):
        return {"type": "button", "id": node_id, "width": "fill", "height": "fill", "text": name,
                "class": pick(read(key), "platter_on", "platter_off"), "on": {"tap": f"{node_id}.toggle"}}

    foreground = {"type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2mm", "at": [50, 50], "children": [
        {"type": "row", "width": "fill", "height": "fill", "gap": "2mm", "align": "center", "children": [
            {"type": "arc", "id": "signal_ring", "class": ring_bands, "width": "18mm", "height": "18mm",
             "value": {"$": "signal", "min": 0, "max": 100}, "text": read("signal_txt")},
            {"type": "col", "width": "8mm", "height": "fill", "gap": "1mm", "align": "center", "children": [
                _surfaces.level("signal", "signal_level", level_bands),
                {"type": "label", "class": "cap", "text": "Signal"}]},
        ]},
        {"type": "row", "width": "fill", "height": "10mm", "gap": "2mm", "children": [
            switch("pump", "Pump", "pump_on"), switch("heater", "Heater", "heater_on")]},
    ]}
    wall = _surfaces.wall([], style=_surfaces.lift(grain=2))
    doc = {"lumilang": 1, "id": "backdrop_surfaces", "classes": classes,
           "root": {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0}, "children": [wall, foreground]}}
    return _common.tidy(doc)


def ring_doc(name, ring_classes, children, card):
    """An arc whose face carries a backdrop, over the lit face, with the reading card below it. The reading is a
    label child after the face, as the arc's own `text` would draw under it."""
    reading = {"type": "label", "text": read("signal_txt"), "style": {"color": "fg"}}
    ring = {"type": "arc", "id": "signal_ring", "at": [50, 42], "width": "26mm", "height": "26mm",
            "class": _surfaces.bands("signal", [(f"ring_{band}", condition) for band, condition in LADDER]),
            "value": {"$": "signal", "min": 0, "max": 100}, "children": [*children, reading]}
    wall = _surfaces.wall([], style=_surfaces.lift(grain=2))
    doc = {"lumilang": 1, "id": f"backdrop_{name}", "classes": ring_classes,
           "root": {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0}, "children": [wall, ring, card]}}
    return _common.tidy(doc)


def ring_classes(face_of):
    """`ring_ok`, `ring_warn`, `ring_danger`: the arc's stroke in the band's tint, its face from `face_of(band)`."""
    ring = {"track-color": "surface-3", "arc-width": "2mm", "arc-knob": False, "from": 270, "to": 270, "color": "fg"}
    classes = {}
    for band, tint in (("ok", "fg"), ("warn", "warn"), ("danger", "danger")):
        classes[f"ring_{band}"] = _surfaces.ring_face(face_of(band), {**ring, "arc-color": tint})
    return classes


def polar_doc():
    """The polar graticule on an arc's face: shapes inside the arc, so it draws on every chip and in ink."""
    return ring_doc("polar", ring_classes(lambda band: {}), _surfaces.polar_graticule(),
                    _surfaces.reading_card(50, 82, 50, 18, "Signal", "signal_txt", opacity=85))


def tincture_doc(ink=False):
    """The state ladder coded by mark as well as tint on a ring's face, a level and a dome: the two-ink panel's
    `surfaces`. `ink` is the variant a two-ink panel is sent: the marks at full strength, no wash."""
    alpha = 100 if ink else 22
    def face(band):
        tint, strength = {"ok": ("accent", 0), "warn": ("warn", 30), "danger": ("danger", 42)}[band]
        wash = _surfaces.wash(tint, strength, "radial", to="surface-1") if strength and not ink else {"background-color": "surface-1"}
        return _surfaces.tinctured(wash, band, alpha=alpha)
    classes = ring_classes(face)
    for band in ("ok", "warn", "danger"):
        column = _surfaces.wash("muted" if band == "ok" else band, 100, "to-bottom", to="outline", hold=70)
        classes[f"level_{band}"] = _surfaces.tinctured(column if not ink else {"background-color": "surface-3"}, band, alpha=alpha)
    classes.update(trough=level_classes()["trough"], cap=level_classes()["cap"])
    level_bands = _surfaces.bands("signal", [(f"level_{band}", condition) for band, condition in LADDER])
    ring = {"type": "arc", "id": "signal_ring", "width": "20mm", "height": "20mm",
            "class": _surfaces.bands("signal", [(f"ring_{band}", condition) for band, condition in LADDER]),
            "value": {"$": "signal", "min": 0, "max": 100}, "text": read("signal_txt")}
    foreground = {"type": "row", "at": [50, 50], "width": "34mm", "height": "22mm", "gap": "3mm", "align": "center", "justify": "center", "children": [
        ring,
        {"type": "col", "width": "8mm", "height": "fill", "gap": "1mm", "align": "center", "children": [
            _surfaces.level("signal", "signal_level", level_bands),
            {"type": "label", "class": "cap", "text": "Signal"}]}]}
    wall = _surfaces.wall([], style=_surfaces.lift(grain=2))
    doc = {"lumilang": 1, "id": "backdrop_tincture" + ("_ink" if ink else ""), "classes": classes,
           "root": {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0}, "children": [wall, foreground]}}
    return _common.tidy(doc)


def graduated_doc():
    """The level surface as a graduated tube under the band rule, with the reading card above it."""
    classes = level_classes()
    level_bands = _surfaces.bands("signal", [(f"level_{band}", condition) for band, condition in LADDER])
    tube = {"type": "col", "at": [50, 66], "width": "8mm", "height": "25mm", "gap": "1mm", "align": "center", "children": [
        _surfaces.graduated_level("signal", "signal_level", level_bands),
        {"type": "label", "class": "cap", "text": "Signal"}]}
    wall = _surfaces.wall([], style=_surfaces.lift(grain=2))
    card = _surfaces.reading_card(50, 26, 58, 20, "Signal", "signal_txt", opacity=85)
    doc = {"lumilang": 1, "id": "backdrop_graduated", "classes": classes,
           "root": {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0}, "children": [wall, card, tube]}}
    return _common.tidy(doc)


BUILT = {"surfaces": lambda: surfaces_doc(), "polar": polar_doc, "tincture": tincture_doc,
         "tincture_ink": lambda: tincture_doc(ink=True), "graduated": graduated_doc}


def build(name):
    if name in BUILT:
        return BUILT[name]()
    recipe = RECIPES[name]()
    if name == "glass":
        cards = [_surfaces.reading_card(50, 34, 62, 22, "Living room", "living", opacity=75, frosted=True),
                 _surfaces.reading_card(50, 66, 62, 22, "Kitchen", "kitchen", opacity=75, frosted=True)]
    elif name == "state_dome":
        cards = [_surfaces.reading_card(50, 72, 58, 22, "Signal", "signal_txt", opacity=85)]
    elif name in ("dial", "sunray"):
        cards = [_surfaces.reading_card(50, 50, 50, 22, "Living room", "living", opacity=85)]
    elif name == "graticule":
        cards = [_surfaces.reading_card(50, 22, 58, 20, "Living room", "living", opacity=85)]
    elif name == "spun":
        looks = _surfaces.platter(_surfaces.spun(), {"background-color": "accent", "fill-grain": 2, "fill-seed": 7}, radius=_surfaces.CIRCLE)
        knobs = [{"type": "button", "id": node_id, "at": [x, 88], "width": "9mm", "height": "9mm", "text": text,
                  "style": looks["platter_on" if lit else "platter_off"], "on": {"tap": f"{node_id}.toggle"}}
                 for node_id, text, x, lit in (("pump", "Pump", 34, True), ("heater", "Heat", 66, False))]
        cards = [_surfaces.reading_card(50, 42, 46, 20, "Living room", "living", opacity=85), *knobs]
    elif name == "ambient_dot":
        cards = [_surfaces.reading_card(50, 50, 62, 26, "Living room", "living", opacity=85),
                 _surfaces.drift_dot(at=(20, 20), box="30%")]
    elif name == "ambient_sweep":
        cards = [_surfaces.reading_card(50, 50, 62, 26, "Living room", "living", opacity=85),
                 _surfaces.radar_sweep(at=(20, 20), box="30%")]
    else:
        cards = [_surfaces.reading_card(50, 50, 62, 26, "Living room", "living", opacity=95 if name in INK else 85)]
    doc = _surfaces.document(name, recipe, *cards)
    return _common.tidy(doc) if doc.get("classes") else doc


HUE = ("accent", "accent-container", "ok", "warn", "danger", "heat", "cool", "water", "grass", "light", "shade")


def check_rules():
    """The library's rules, held on every document: tokens only, one cache box, hue only as a wash, a row in the guide
    and the notes."""
    guide = (ROOT / "lumilang" / "BACKDROPS.md").read_text()
    notes = (pathlib.Path(__file__).absolute().parent / "NOTES.md").read_text()
    for name in (*RECIPES, *BUILT):
        doc = build(name)
        text = json.dumps(doc)
        if re.search(r'"#[0-9a-fA-F]{3,8}"', text):
            sys.exit(f"{name}: a hex colour; name a theme token")
        if name != "blank" and text.count('"cache": true') != 1:
            sys.exit(f"{name}: the static part belongs under exactly one cache box")
        if name not in ("glass", "surfaces", "state_dome", "spun", "tincture", "tincture_ink", "graduated",
                        "ambient_dot", "ambient_sweep"):
            for node in _walk(doc["root"]):
                fill = node.get("style", {}).get("background-color")
                if fill in HUE:
                    sys.exit(f"{name}: a {fill} ground; hue is a state wash, not a ground")
        for page in (guide, notes):
            if f"| `{name.removesuffix('_ink')}` |" not in page:
                sys.exit(f"{name}: no `{name}` row in lumilang/BACKDROPS.md and NOTES.md")


def _walk(node):
    yield node
    for child in node.get("children", []):
        yield from _walk(child)


if __name__ == "__main__":
    if "--check" in sys.argv:
        check_rules()
    docs = {name: (lambda recipe=name: build(recipe)) for name in (*RECIPES, *BUILT) if name != "glass"}
    # backdrops-danger.state.json: the state-reactive documents' active look (signal in the worst band)
    sys.exit(_common.main(__file__, lambda: build("glass"), STATE, docs=docs,
                          extra={"backdrops-danger.state.json": DANGER_STATE}))
