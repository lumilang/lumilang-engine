#!/usr/bin/env python3
"""Generate stone.lumi.json and one stone-<treatment>.lumi.json per treatment of _stone.py: six stones, each lit from a stated
direction, each under an application made of that stone. @req UI-131

The wall is one cached box. Over it the application is cut into the stone and raised from it by `_stone_ui.Kit`, which shades every
recess and key from the same light the wall is lit by: readings sit in recesses with an opaque floor, so no texture runs under a digit,
and keys stand proud, cast a shadow and sink when pressed. Each document is made for the glass the example renders it at (render.sh
draws at 150 dpi), because the recipes place a shadow's strip in millimetres from percent.
`--check` also holds every document to the library's rules: tokens only, one cache box, one wall."""
import json
import math
import pathlib
import re
import sys

sys.path.append(str(pathlib.Path(__file__).absolute().parent.parent))
import _common  # noqa: E402
import _stone  # noqa: E402
import _stone_ui  # noqa: E402
from _values import calc, pick, read, template  # noqa: E402

DPI = 150
GLASS = {name: _stone.Panel(width / DPI * 25.4, height / DPI * 25.4) for name, (width, height) in {
    "wide": (480, 320), "big": (800, 480), "square": (480, 480)}.items()}

def text_classes(ink):
    """Captions and units are `muted` in colour and `fg` on e-paper, where a grey is a dither and a small dithered word cannot be read."""
    quiet = "fg" if ink else "muted"
    return {"cap": {"font": "caption", "color": quiet}, "unit": {"font": "label", "color": quiet}, "word": {"font": "label", "color": "fg"},
            "ok_dot": {"background-color": "ok", "border-radius": 256}, "danger_dot": {"background-color": "danger", "border-radius": 256}}


def mode(ink):
    """The ladder a stone is cut from: dark on an LCD at night, and light on e-paper, which boots light."""
    return "light" if ink else "dark"


def label(text, name, **more):
    return {"type": "label", "class": name, "text": text, **more}


def screen(wall_recipe, content, classes, name, ink=False, extra=None):
    """A page: the stone's wall, then `content` over it."""
    root = {"type": "box", "width": "fill", "height": "fill", "padding": 0, "children": [wall_recipe.wall, *wall_recipe.over, content, *(extra or [])]}
    return _common.tidy({"lumilang": 1, "id": f"stone_{name}", "classes": {**text_classes(ink), **wall_recipe.classes, **classes}, "root": root})


def stack(children, **more):
    return {"type": "col", "align": "center", "justify": "center", "gap": "0.5mm", "children": children, **more}


def line_of(children, **more):
    return {"type": "row", "align": "end", "justify": "center", "gap": "1mm", "children": children, **more}


def readout(kit, key, low, high, step, font, width, height, unit, tone="fg", **more):
    """A bound number cut into a recess's floor with its unit beside it."""
    return line_of([kit.engraved({"$": key, "min": low, "max": high, "step": step}, font, width, height, tone=tone), label(unit, "unit")], **more)


# ---------------------------------------------------------------- 2. slate: a board of scenes ---------------------

SCENES = ("Morning", "Cinema", "Dinner", "Away", "Night", "Wake")


def scenes(ink=False):
    """Cleft slate lit from the upper right: six keys stand proud of it, each casting its shadow down and to the left, the chosen one pushed
    in with a brass bar under its letters; a recess above names the scene. The keys are two repeats of one key, three each."""
    light = _stone.Light(315, 35)
    stone = _stone.slate(light, GLASS["wide"], seed=11, mode=mode(ink), ink=ink)
    kit = _stone_ui.Kit(light, mode(ink), ink, floor=0, face=3, floor_opacity=78)
    names = [kit.engraved(text, "title", 26, 6, hidden=calc(f"scene != {index}")) for index, text in enumerate(SCENES)]   # LumiLang has no lookup of a string by index
    name = kit.well(66, 11, [label("Scene", "cap"), *names],
                    flow={"type": "row", "align": "center", "justify": "center", "gap": "3mm"}, fill=("width",))

    def row(source, first):   # a tap tells the server which scene; the server answers with `scene`, which pushes the key in
        key = kit.slab(20, 11.5, read("name"), state=f"scene == i + {first}", id=f"scene_{source}", on={"tap": {"emit": {"$": "verb"}}})
        return {"type": "row", "width": "fill", "gap": "3mm", "justify": "center", "children": [
            {"type": "repeat", "count": 3, "binding": {"name": {"$": source}, "verb": {"$": f"{source}_verbs"}}, "children": [key]}]}
    grid = {"type": "col", "width": "fill", "gap": "3mm", "children": [row("top", 0), row("bottom", 3)]}
    content = {"type": "col", "width": "fill", "height": "fill", "padding": "3.5mm", "gap": "3mm", "justify": "center", "children": [name, grid]}
    return screen(stone, content, kit.classes, "slate", ink)


SCENES_STATE = {"scene": 1, "top": list(SCENES[:3]), "bottom": list(SCENES[3:]),
                "top_verbs": [f"scene.{text.lower()}" for text in SCENES[:3]], "bottom_verbs": [f"scene.{text.lower()}" for text in SCENES[3:]]}

# ---------------------------------------------------------------- 3. terrazzo: kitchen timers --------------------

def kitchen(ink=False):
    """Polished terrazzo under a gloss from above, brass dividers into thirds: each third is one timer, its reading in a recess above the
    divider and its key below. Light from above, so a shadow is short and straight down."""
    light = _stone.Light(270, 70)
    stone = _stone.terrazzo(light, GLASS["big"], seed=5, mode=mode(ink), ink=ink)
    kit = _stone_ui.Kit(light, mode(ink), ink, floor=1, face=3, depth=0.8, lift=0.7)
    reading = kit.well(36, 27, [stack([
        label(read("name"), "cap", reserve="Pasta"),
        kit.engraved(template(calc("floor(left / 60)", digits=2), ":", calc("wrap(left, 60)", digits=2)), "display", 32, 11),
        label(pick(read("run"), "running", "paused"), "cap", reserve="running")], gap="1mm")],
        flow={"type": "col", "align": "center", "justify": "center"})
    key = kit.slab(36, 14, pick(read("run"), "Pause", "Start"), state="run == 1", id="timer", on={"tap": "timer.toggle"})
    timer = {"type": "col", "width": "fill", "height": "fill", "padding": "7mm", "gap": "11mm", "align": "center", "children": [reading, key]}
    row = {"type": "repeat", "count": 3, "binding": {"name": {"$": "names"}, "left": {"$": "lefts"}, "run": {"$": "runs"}}, "children": [timer]}
    title = kit.well(36, 9, [kit.engraved("Kitchen", "label", 30, 5)], flow={"type": "col", "align": "center", "justify": "center"})
    content = {"type": "box", "width": "fill", "height": "fill", "padding": 0, "children": [
        {"type": "row", "width": "fill", "height": "fill", "children": [row]}, {**title, "at": [50, 91]}]}
    return screen(stone, content, kit.classes, "kitchen", ink)


KITCHEN = {"names": ["Pasta", "Oven", "Eggs"], "lefts": [522, 1500, 190], "runs": [1, 0, 1]}

# ---------------------------------------------------------------- 4. marble: a hotel room's bathroom control --------

def bathroom(ink=False):
    """White veined marble, light from the upper left. The set point is cut into a round basin in the stone with a brass arc around it; the
    two keys are pebbles that stand proud of it and cast their shadow down and to the right, and sink when pressed."""
    light = _stone.Light(225, 60)
    stone = _stone.marble(light, GLASS["square"], seed=3, mode="light", ink=ink)
    kit = _stone_ui.Kit(light, "light", ink, floor=3, face=4, lift=1.0, depth=0.7)
    arc = {"type": "arc", "id": "ring", "width": "fill", "height": "fill", "class": "dial", "value": {"$": "sp", "min": 16, "max": 28}}
    readings = {"type": "col", "at": [50, 50], "align": "center", "gap": "0.5mm", "children": [
        label(pick(calc("sp > room"), "Heating", "Holding"), "cap", reserve="Heating"),
        readout(kit, "sp", 16, 28, 0.5, "display", 22, 10, "°C"),
        {"type": "row", "gap": "1mm", "children": [label("Room", "cap"), label({"$": "room", "min": 0, "max": 40, "step": 0.1}, "unit"), label("°C", "cap")]}]}
    dial = kit.basin(38, [arc, readings])
    less = kit.pebble(12, "-", font="title", id="down", on={"tap": {"set": {"sp": calc("clamp(sp - 0.5, 16, 28)")}}})
    more = kit.pebble(12, "+", font="title", id="up", on={"tap": {"set": {"sp": calc("clamp(sp + 0.5, 16, 28)")}}})
    title = kit.well(34, 7, [kit.engraved("Suite 12 / Bathroom", "caption", 32, 4)], flow={"type": "col", "align": "center", "justify": "center"})
    content = {"type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2.5mm", "align": "center", "justify": "center", "children": [
        title, dial, {"type": "row", "width": "fill", "gap": "22mm", "align": "center", "justify": "center", "children": [less, more]}]}
    classes = {**kit.classes, "cap": {"font": "caption", "color": "fg"}, "unit": {"font": "label", "color": "fg"},   # muted on this basin is 4.3:1; fg is 12:1
               "dial": {"arc-color": "heat", "track-color": "outline", "arc-width": "2mm", "arc-knob": False, "from": 135, "to": 45}}
    return screen(stone, content, classes, "spa", ink)


BATHROOM = {"sp": 22.5, "room": 20.5}

# ---------------------------------------------------------------- 5. plaque: a house number and a bell -------------

def doorplate(ink=False):
    """A granite slab lit from the upper left with the house number and the name cut into it and the bell raised from it: a round key
    with its shadow down and to the right that sinks under the thumb. Two screws, because a plate is fixed to something."""
    light = _stone.Light(225, 40)
    stone = _stone.plaque(light, GLASS["wide"], seed=9, mode=mode(ink), ink=ink)
    kit = _stone_ui.Kit(light, mode(ink), ink, floor=1, face=3, depth=1.0, floor_opacity=85)
    middle = {"type": "col", "align": "center", "justify": "center"}
    number = kit.well(22, 38, [kit.engraved("12", "display", 18, 13)], flow=middle, fill=("height",))
    name = kit.well(40, 14, [kit.engraved("Lindstrom", "title", 36, 7)], flow=middle, fill=("width",))
    bell = kit.pebble(16, "Ring", id="bell", on={"tap": "bell.ring"})
    right = {"type": "col", "width": "fill", "height": "fill", "justify": "space-between", "children": [name, {"type": "row", "width": "fill", "justify": "end", "children": [bell]}]}
    content = {"type": "row", "width": "fill", "height": "fill", "padding": "4mm", "gap": "3mm", "children": [number, right]}
    screws = [kit.basin(2.8, at=[x, y]) for x in (4, 96) for y in (6, 94)]
    return screen(stone, content, kit.classes, "plaque", ink, extra=screws)


# ---------------------------------------------------------------- 6. daylight: a sundial in a limestone floor -------

def sun(ink=False):
    """A plain limestone floor with a sundial set into it: a brass ring round a recessed face, on which a bead stands where the sun is, by
    its bearing round the dial and its height in from the rim. The readings are cut into one recess beside it. The floor's own ground is the
    only other thing that follows the sun: the side the sun is on stands a step lighter."""
    light = _stone.Light(270, 45)   # the window is in the top edge: the light the dial is cut in comes from there
    stone = _stone.daylight(GLASS["wide"], seed=17, mode=mode(ink), ink=ink)
    kit = _stone_ui.Kit(light, mode(ink), ink, floor=1, face=3)
    size, face = 32.0, 28.0
    toward = ("(-sin(sun_az))", "cos(sun_az)")   # toward the sun on the glass, south at the top, the window side
    reach = "(38*(90-clamp(sun_el,0,90))/90)"
    bead = {"type": "box", "class": "bead", "width": "3mm", "height": "3mm", "at": {"x": _stone.expression(f"50+{reach}*{toward[0]}"), "y": _stone.expression(f"50+{reach}*{toward[1]}")}}
    spoke = {"type": "line", "class": "spoke", "width": "100%", "height": "100%",
             "points": [[50, 50], [_stone.expression(f"50+{reach}*{toward[0]}"), _stone.expression(f"50+{reach}*{toward[1]}")]]}
    ticks = [{"type": "line", "class": "tick", "width": "100%", "height": "100%", "points": [
        [round(50 + reach_out * math.cos(math.radians(angle)), 2), round(50 + reach_out * math.sin(math.radians(angle)), 2)] for reach_out in (43, 48)]}
        for angle in range(0, 360, 30)]
    marks = {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": [*ticks, spoke, bead]}
    cardinals = [{"type": "label", "class": "cap", "text": text, "at": spot} for text, spot in (("S", [50, 15]), ("N", [50, 85]), ("E", [15, 50]), ("W", [85, 50]))]
    dial = {"type": "box", "width": f"{size}mm", "height": f"{size}mm", "padding": 0, "children": [
        {"type": "box", "class": "ring", "at": [50, 50], "width": f"{size}mm", "height": f"{size}mm"},
        {**kit.basin(face, [marks, *cardinals]), "at": [50, 50]}]}
    readings = kit.well(28, 22, [stack([
        label("Bearing", "cap"), line_of([kit.engraved({"$": "sun_az", "min": 0, "max": 360, "step": 1}, "numeral", 13, 8), label("°", "unit")]),
        label(template(read("sun_el", step=1), "° high"), "word", reserve="00° high"),
        label(template(read("rise"), " - ", read("set")), "cap")], gap="0.8mm")], flow={"type": "col", "align": "center", "justify": "center"})
    content = {"type": "row", "width": "fill", "height": "fill", "padding": "3.5mm", "gap": "3mm", "align": "end", "justify": "start", "children": [dial, readings]}
    brass, quiet = ("fg", "fg") if ink else ("light", "muted")
    classes = {**kit.classes, "ring": {"border-width": 2, "border-color": brass, "border-radius": 256}, "tick": {"stroke-color": quiet, "stroke-width": "0.3mm"},
               "spoke": {"stroke-color": brass, "stroke-width": "0.3mm"}, "bead": {"background-color": brass, "border-radius": 256}}
    return screen(stone, content, classes, "daylight", ink)


SUN_MORNING = {"sun_az": 140, "sun_el": 28, "rise": "06:42", "set": "19:51"}

BUILDS = {"slate": scenes, "terrazzo": kitchen, "marble": bathroom, "plaque": doorplate, "daylight": sun}
DOCS = {**{name: build for name, build in BUILDS.items() if name != "slate"},
        **{f"{name}-ink": (lambda build=build: build(ink=True)) for name, build in BUILDS.items()}}
STATE = {**SCENES_STATE, **KITCHEN, **BATHROOM, **SUN_MORNING}

def check_light():
    """Every shadow agrees with its light: a shadow falls away from the light, and a face that leans toward it is brighter than under the
    opposite light."""
    for bearing in range(0, 360, 45):
        light = _stone.Light(bearing, 30)
        dx, dy = light.shadow(1.0)
        if dx * light.toward_x + dy * light.toward_y > -1e-9:
            sys.exit(f"light from {bearing}: its shadow does not fall away from it")
    for bearing in range(0, 360, 45):   # a face that leans toward a light is brighter under it than under the opposite light
        tilt = math.radians(20)
        normal = (math.cos(math.radians(bearing)) * math.sin(tilt), math.sin(math.radians(bearing)) * math.sin(tilt), math.cos(tilt))
        if _stone.Light(bearing, 30).brightness(normal) <= _stone.Light(bearing + 180, 30).brightness(normal):
            sys.exit(f"light from {bearing}: a face leaning toward it is not brighter than under the opposite light")


def check_rules():
    """The library's rules, held on every document: theme tokens only, the stone in one `cache` box, and nothing that reads a moving key inside it."""
    check_light()
    for name, build in {"stone": scenes, **DOCS}.items():
        doc = build()
        text = json.dumps(doc)
        if re.search(r'"#[0-9a-fA-F]{3,8}"', text):
            sys.exit(f"{name}: a hex colour; name a theme token")
        if text.count('"cache": true') != 1:
            sys.exit(f"{name}: the stone belongs under exactly one cache box")
        wall = next(node for node in _walk(doc["root"]) if node.get("cache"))
        keys = ("sun_az", "sun_el", "g.uptime", "g.time")
        inside = json.dumps({key: value for key, value in wall.items() if key != "class"})   # the wall's own class may pick a baked ground
        if any(key in inside for key in keys):
            sys.exit(f"{name}: the cached wall reads a moving key inside it; a change inside a cache repaints all of it")


def _walk(node):
    yield node
    for child in node.get("children", []):
        yield from _walk(child)


if __name__ == "__main__":
    if "--check" in sys.argv:
        check_rules()
    sys.exit(_common.main(__file__, scenes, STATE, docs=DOCS))
