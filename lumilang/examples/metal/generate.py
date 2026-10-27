#!/usr/bin/env python3
"""Generate metal.lumi.json (the steel faceplate), metal-<finish>.lumi.json for the other five finishes of _metal.py,
each of them again for the light theme, and metal-gallery.lumi.json, all six on one page: each one control on the lit
face, the static metal under one `cache` box, what moves above it. `--check` also holds each finish, and its esp32c3
and 1-bit tiers, to the library's rules. @req UI-131"""
import json
import re
import sys
from pathlib import Path

sys.path.append(str(Path(__file__).resolve().parent.parent))
import _common  # noqa: E402
import _metal  # noqa: E402
import _surfaces  # noqa: E402
from _metal import length, placed  # noqa: E402

STATE = {"living": "21.5°", "vol": 62, "vol_txt": "62%", "signal_txt": "72%", "pump_on": 1, "heater_on": 0, "tank": 62,
         "tank_txt": "62%"}
FINISHES = ("steel", "spun", "chrome", "bevel", "brass", "level")
LEVEL_TWO = ("fill_pattern", '"conic"')   # what an esp32c3 does not draw


def caption(text, at, color="fg"):
    return {"type": "label", "text": text, "at": list(at), "style": {"font": "caption", "color": color}}


def reading(source, at, color="fg"):
    return {"type": "label", "text": {"$": source}, "at": list(at), "style": {"color": color}}


# ---------------------------------------------------------------- the finishes ----------------------------------
# Each returns (static, live, classes): the static metal for the wall's cache, what changes above it, the classes.

def steel_parts(tier, mode):
    width, height = 26, 14
    tones = _metal.ladder("steel", mode)
    plate = _metal.steel_plate(width, height, tones, window=(15, 9), tier=tier)
    labels = placed([50, 50], length(width), length(height), None,
                    children=[caption("Living room", [50, 30]), reading("living", [50, 66])])
    return [plate], [labels, *([_metal.shine(width, height, tones=tones)] if tier > 1 else [])], {}


def knob_parts(tier, mode):
    static, live = _metal.turned_knob("vol", 20, _metal.ladder("steel", mode), at=(50, 44), tier=tier)
    return [static], [live, reading("vol_txt", [50, 82])], {}


def chrome_parts(tier, mode):
    static, dial = _metal.chrome_bezel(28, 3.6, _metal.ladder("steel", mode),
                                       children=[caption("Signal", [50, 34]), reading("signal_txt", [50, 62])])
    return [static], [dial], {}


def keys_parts(tier, mode):
    tones = _metal.ladder("steel", mode)
    keys = {"type": "col", "at": [50, 50], "width": length(22), "height": length(21.5), "gap": length(2.5), "padding": 0,
            "children": [_metal.edged_key("key_pump", 22, 9.5, "Pump", tones),
                         _metal.edged_key("key_valve", 22, 9.5, "Valve", tones, invert=False)]}
    return [], [keys], {}


def brass_parts(tier, mode):
    plate_width, plate_height = 26, 13
    brass_tones, copper_tones = _metal.ladder("brass", mode), _metal.ladder("copper", mode)
    if tier == 0:
        brass_tones = copper_tones = _metal.ladder("steel", mode)
    backplate = _metal.plate_of(_metal.brushed_steel(brass_tones, band=30, depth=9, tier=tier), plate_width, plate_height,
                                brass_tones, at=(50, 44))
    pump, pump_classes = _metal.pushbutton("cap_pump", "pump_on", 10, brass_tones, prefix="brass", at=(27, 50), tier=tier)
    heat, heat_classes = _metal.pushbutton("cap_heater", "heater_on", 10, copper_tones, prefix="copper", at=(73, 50), tier=tier)
    buttons = placed([50, 44], length(plate_width), length(plate_height), None, children=[*pump, *heat])
    names = placed([50, 64], length(plate_width), length(5), None,
                   children=[caption("Pump", [27, 50]), caption("Heat", [73, 50])])
    return [backplate], [buttons, names], {**pump_classes, **heat_classes}


def level_parts(tier, mode):
    tube = _metal.tube_level("tank", "tank_tube", 7.2, 24, _metal.ladder("steel", mode), at=(40, 50), tier=tier)
    return [], [tube, caption("Tank", [68, 40]), reading("tank_txt", [68, 54])], {}


PARTS = dict(zip(FINISHES, (steel_parts, knob_parts, chrome_parts, keys_parts, brass_parts, level_parts)))


def page(name, static, live, classes, mode):
    """The lit face as the cached wall, the finish's static metal in it, and what moves above."""
    wall = _surfaces.wall(static, style=_surfaces.lift(grain=2))
    doc = {"lumilang": 1, "id": f"metal_{name}" + ("_light" if mode == "light" else ""),
           "root": {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0}, "children": [wall, *live]}}
    if classes:
        doc["classes"] = classes
        _common.tidy(doc)
    return doc


def finish(name, tier=2, mode="dark"):
    return page(name, *PARTS[name](tier, mode), mode)


def still(node):
    """The node without its touch: a gallery is a picture, and a drag or a tap in a cell would need the room to
    reach both ends of it on every board."""
    if isinstance(node, dict):
        return {key: still(value) for key, value in node.items() if key not in ("drag", "on")}
    return [still(item) for item in node] if isinstance(node, list) else node


def gallery(tier=2, mode="dark"):
    """All six on one page, three across: each finish's static part and live part in a cell of its own, so its
    percentages are the cell's. One wall holds the six static parts; nothing in it takes a touch."""
    cells = ((17, 27), (50, 27), (83, 27), (17, 73), (50, 73), (83, 73))
    static, live, classes = [], [], {}
    for name, (across, down) in zip(FINISHES, cells):
        fixed, moving, named = PARTS[name](tier, mode)
        cell = {"at": (across, down), "width": length(34), "height": length(38)}
        static.append(placed(style=None, children=fixed, **cell))
        live.append(placed(style=None, children=still(moving), **cell))
        classes.update(named)
    return page("gallery", static, live, classes, mode)


def documents():
    """Every document but the main one: the five other finishes, each finish for the light theme, the gallery."""
    named = {name: (lambda built=name: finish(built)) for name in FINISHES[1:]}
    named.update({f"{name}-light": (lambda built=name: finish(built, mode="light")) for name in FINISHES})
    named["gallery"] = gallery
    return named


def check_rules():
    """Tokens only, one cache box, no mark or conic ramp at tier 1, no glow at tier 0, a row in NOTES.md per finish."""
    notes = (Path(__file__).resolve().parent / "NOTES.md").read_text()
    for name in (*FINISHES, "gallery"):
        build = gallery if name == "gallery" else (lambda tier=2, mode="dark", built=name: finish(built, tier, mode))
        for mode in ("dark", "light"):
            text = json.dumps(build(mode=mode))
            if re.search(r'"#[0-9a-fA-F]{3,8}"', text):
                sys.exit(f"{name} {mode}: a hex colour; name a theme token")
            if text.count('"cache": true') != 1:
                sys.exit(f"{name} {mode}: the static metal belongs under exactly one cache box")
            if any(key in json.dumps(build(tier=1, mode=mode)) for key in LEVEL_TWO):
                sys.exit(f"{name} {mode}: tier 1 carries a mark or a conic ramp, which the esp32c3 does not draw")
            if "fill_glow" in json.dumps(build(tier=0, mode=mode)):
                sys.exit(f"{name} {mode}: tier 0 carries a glow, which two inks draw as a block")
        if f"| `{name}` |" not in notes:
            sys.exit(f"{name}: no `{name}` row in NOTES.md")


if __name__ == "__main__":
    if "--check" in sys.argv:
        check_rules()
    sys.exit(_common.main(__file__, lambda: finish("steel"), STATE, docs=documents()))
