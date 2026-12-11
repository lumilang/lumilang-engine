#!/usr/bin/env python3
"""Generate metal.lumi.json (a hi-fi amplifier front: the faceplate's metal as the wall, a display window, the
turned-aluminium knob, printed legends), metal-light.lumi.json (the same in the light theme) and metal-gallery.lumi.json
(the two finishes, a faceplate and a knob, side by side). One metal wall, the light from the upper left, the static metal
under one `cache` box and what moves above it. `--check` also holds each document, and its esp32c3 and 1-bit tiers, to
the library's rules. @req UI-131"""
import json
import re
import sys
from pathlib import Path

sys.path.append(str(Path(__file__).absolute().parent.parent))
import _common  # noqa: E402
import _metal  # noqa: E402
import _surfaces  # noqa: E402
from _metal import length, placed  # noqa: E402
from _values import calc, pick, read  # noqa: E402

STATE = {"vol": 62, "vol_txt": "62%", "living": "21.5°"}
LEVEL_TWO = ("fill-pattern", '"conic"')   # what an esp32c3 does not draw
FRONT = (72, 46)   # mm: what the amplifier designs to, a front that fits the 480 x 320 glass of 3.5 inches (74.5 x 49.7)
PANE = {"dark": ("bg", "fg"), "light": ("fg", "bg")}   # a display's glass and its ink
SHEEN = {"dark": "surface-3", "light": "muted"}   # the glass's light, a step off its own tone
RING = {"dark": "surface-2", "light": "surface-3"}   # the frame the glass sits in, a step off the plate
SEGMENTS = 10
CELL = {"seg": {"width": "1.9mm", "height": "1.2mm", "border-radius": "0.3mm", "background-color": "accent"}}


def spot(across, down, frame=FRONT):
    """A place on a frame (the front), in mm from its top left, as the percent `at` takes."""
    return [round(100 * across / frame[0], 2), round(100 * down / frame[1], 2)]


def front(children):
    return placed([50, 50], length(FRONT[0]), length(FRONT[1]), None, children=list(children))


def printed(text, across, down, font="caption"):
    """A legend printed on the metal at (across, down) mm of the front, in the theme's ink."""
    return [{"type": "label", "text": text, "at": spot(across, down), "style": {"font": font, "color": "fg"}}]


def caption(text, at, color="fg"):
    return {"type": "label", "text": text, "at": list(at), "style": {"font": "caption", "color": color}}


def reading(source, at, color="fg", font="body"):
    return {"type": "label", "text": read(source), "at": list(at), "style": {"font": font, "color": color}}


def screws(tones, tier):
    """Four screws at the corners of the glass, each slot turned its own way."""
    turns = (32, -20, 58, 8)
    corners = ((3.2, 4.8), (96.8, 4.8), (3.2, 95.2), (96.8, 95.2))
    return [_metal.screw(corner, "2.6mm", tones, turn, tier) for corner, turn in zip(corners, turns)]


# ---------------------------------------------------------------- the finishes ----------------------------------
# Each returns (static, live): the static metal for the wall's cache, what changes above it.

def steel_parts(tier, mode):
    """The faceplate: brushed steel, its glint, and a reading window the glint passes under."""
    width, height = 46, 25
    tones = _metal.ladder("steel", mode)
    glass, ink = PANE[mode]
    bezel = _metal.window_bezel(28, 15, tones, RING[mode])
    window = _metal.reading_window(28, 15, tones, glass, SHEEN[mode])
    window["style"]["color"] = ink
    window["children"] += [caption("Living room", [50, 24], ink), reading("living", [50, 62], ink, "numeral")]
    readout = placed([50, 50], length(width), length(height), None, children=[window])
    live = [*([_metal.shine(width, height, tones=tones)] if tier > 1 else []), readout]
    bezel_layer = placed([50, 50], length(width), length(height), None, children=[bezel])
    return [_metal.steel_plate(width, height, tones, tier=tier), bezel_layer], live


def knob_parts(tier, mode):
    """The turned-aluminium knob and its reading."""
    static, live = _metal.turned_knob("vol", 26, _metal.ladder("steel", mode), at=(50, 44), tier=tier)
    return [static], [live, reading("vol_txt", [50, 84])]


# ---------------------------------------------------------------- the amplifier --------------------------------

def level_bar(centre, pane, across=24.0):
    """Ten cells on the glass in one `shapes` group, a cell lit while it is under `vol` (rounded to the nearest cell);
    an unlit cell is the glass's ink dimmed. In percent of a pane `pane` mm wide, the cells `across` mm of it."""
    pitch = across / SEGMENTS
    cell = {"type": "box", "class": ["seg", pick(calc("lit > i"), "", "dim")],
            "at": {"x": calc(f"{round(100 * ((pane - across) / 2 + pitch / 2) / pane, 2)}"
                                 f" + i * {round(100 * pitch / pane, 2)}"),
                   "y": 50}}
    return {"type": "shapes", "width": "100%", "height": "12%", "at": [50, centre],
            "binding": {"lit": calc(f"clamp(floor((vol + 5) / {100 // SEGMENTS}), 0, {SEGMENTS})")},
            "children": [{"type": "repeat", "count": SEGMENTS, "children": [cell]}]}


def display(mode, tones, size, centre, captioned, source, font):
    """A display in the metal: (its bezel, for the cache; its glass, with a caption, a reading and a level bar, above)."""
    glass, ink = PANE[mode]
    bezel = _metal.window_bezel(*size, tones, RING[mode], at=spot(*centre))
    pane = _metal.reading_window(*size, tones, glass, SHEEN[mode], at=spot(*centre))
    pane["style"]["color"] = ink   # the pane's own text colour is the ink too, as the dump grades the box by it
    pane["children"] += [caption(captioned, [50, 17], ink), reading(source, [50, 50], ink, font),
                         level_bar(86, size[0] - 2 * _metal.GLASS_INSET)]
    return bezel, pane


def scale(centre):
    """The scale round the knob, printed: eleven ticks over 270 degrees from the lower left, and its two ends."""
    box = 34
    ticks = placed(spot(*centre), length(box), length(box), None,
                   children=[_metal.scale_ticks(11, -135, 270, 82, 94, "fg")])
    ends = [*printed("0", centre[0] - 15, centre[1] + 12.5), *printed("10", centre[0] + 15, centre[1] + 12.5)]
    return ticks, ends


def amplifier(tier, mode):
    """A hi-fi front: a graphite plate for the wall, a display window, the turned knob inside its printed scale, and
    legends on a grid; (the wall's metal, what goes under the cache, what is above it)."""
    plate, steel = _metal.ladder("graphite", mode), _metal.ladder("steel", mode)
    centre = (55, 22)
    knob, pointer = _metal.turned_knob("vol", 22, steel, at=spot(*centre), tier=tier, travel="16mm")
    ticks, ends = scale(centre)
    bezel, window = display(mode, plate, (33, 22), (20.5, 14), "Master", "vol_txt", "numeral")
    legends = [*printed("Stereo amplifier", 20.5, 31, "label"), *printed("2 x 60 W", 20.5, 36.5),
               *printed("Volume", centre[0], 40.5), *ends]
    return (_metal.brushed_steel(plate, band=26, tier=tier), [*screws(steel, tier), front([bezel, ticks, knob])],
            [front([window, pointer, *legends])])


# ---------------------------------------------------------------- the documents --------------------------------

def page(name, material, static, live, mode, classes=None):
    """The metal wall as the cached page, the static metal in it, and what moves above."""
    wall = _surfaces.wall(static, style=material)
    return {"lumilang": 1, "id": f"metal_{name}" + ("_light" if mode == "light" else ""),
            **({"classes": classes} if classes else {}),
            "root": {"type": "box", "width": "fill", "height": "fill", "style": {"padding": 0}, "children": [wall, *live]}}


def product(tier=2, mode="dark"):
    dim = {"background-color": PANE[mode][1], "background-opacity": 22}
    return page("amp", *amplifier(tier, mode), mode, {**CELL, "dim": dim})


def gallery(tier=2, mode="dark"):
    """The two finishes side by side, each in a cell of its own so its percentages are the cell's, on the lit face. Each
    is as it is on the amplifier; nothing in it takes a touch but the knob."""
    static, live = [], []
    for build, across in ((steel_parts, 27), (knob_parts, 77)):
        fixed, moving = build(tier, mode)
        cell = {"at": (across, 50), "width": length(52), "height": length(52)}
        static.append(placed(style=None, children=fixed, **cell))
        live.append(placed(style=None, children=moving, **cell))
    return page("gallery", _surfaces.lift(grain=2), static, live, mode)


def documents():
    """Every document but the main one: the amplifier in the light theme, the gallery."""
    return {"light": lambda: product(mode="light"), "gallery": gallery}


def check_rules():
    """Tokens only, one cache box, no mark or conic ramp at tier 1, no glow at tier 0, a row in NOTES.md per document."""
    notes = (Path(__file__).absolute().parent / "NOTES.md").read_text()
    for name, build in (("amp", product), ("gallery", gallery)):
        for mode in ("dark", "light"):
            text = json.dumps(build(mode=mode))
            if re.search(r'"#[0-9a-fA-F]{3,8}"', text):
                sys.exit(f"{name} {mode}: a hex colour; name a theme token")
            if text.count('"cache": true') != 1:
                sys.exit(f"{name} {mode}: the static metal belongs under exactly one cache box")
            if any(key in json.dumps(build(tier=1, mode=mode)) for key in LEVEL_TWO):
                sys.exit(f"{name} {mode}: tier 1 carries a mark or a conic ramp, which the esp32c3 does not draw")
            if "fill-glow" in json.dumps(build(tier=0, mode=mode)):
                sys.exit(f"{name} {mode}: tier 0 carries a glow, which two inks draw as a block")
        if f"| `{name}` |" not in notes:
            sys.exit(f"{name}: no `{name}` row in NOTES.md")


if __name__ == "__main__":
    if "--check" in sys.argv:
        check_rules()
    sys.exit(_common.main(__file__, product, STATE, docs=documents()))
