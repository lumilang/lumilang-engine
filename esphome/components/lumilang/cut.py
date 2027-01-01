"""What the designs in the YAML use of the engine, for `features: designs`: parts of lumilang_parts.h, letters, icons.

Read from the keys and words of a design, wherever they stand: a part too many costs flash, a part too few is refused by
the engine, which names it. lumilang/test_esphome_cut.py draws every example with its own cut."""

import json
import re

ROLES = {"display": "DISPLAY_62", "numeral": "NUMERAL_44", "title": "TITLE_22", "label": "LABEL_14", "icon": "ICON_24", "icon-fill": "ICON_FILL_24"}
INPUT_LETTERS = "«±×–•"  # the keyboard's own, lumilang_input.inc

# A part, what in the compact JSON asks for it, and the part it needs on.
PARTS = [
    ("SHAPES", r'"type":"(shapes|line|polygon)"', None),
    ("LINES", r'"type":"(line|polygon|polyline|path)"|"camera":', "SHAPES"),
    ("SCENE3D", r'"camera":', "LINES"),
    ("SCENE_TEXT", r'"lie":', "SCENE3D"),
    ("SCENE_SHADOWS", r'"cast":', "SCENE3D"),
    ("SCENE_LEADS", r'"lead":', "SCENE3D"),
    ("SCENE_PRESS", r'"hit-items":', "SCENE3D"),
    ("SCENE_TURN", r'"angle":["{]', "SCENE3D"),
    ("ROUTES", r'"route":', "LINES"),
    ("FLOWS", r'"motion":', "LINES"),
    ("PATHS", r'"type":"path"', "LINES"),
    ("SHAPE_TEXT", r'"type":"label"', "SHAPES"),
    ("SLIDER", r'"type":"slider"', None),
    ("BAR", r'"type":"bar"', None),
    ("ARC", r'"type":"arc"', None),
    ("TOGGLE", r'"type":"toggle"', None),
    ("CONTROLS", r'"type":"(slider|bar|arc|toggle)"', None),
    ("TEXT_INPUT", r'"type":"input"', None),
    ("INPUT_SELECT", r'"select"', "TEXT_INPUT"),
    ("INPUT_MULTISELECT", r'"multiselect"', "TEXT_INPUT"),
    ("INPUT_SEGMENTED", r'"segmented"', "TEXT_INPUT"),
    ("INPUT_NUMBER", r'"number"', "TEXT_INPUT"),
    ("INPUT_PATTERNS", r'"pattern":', "TEXT_INPUT"),
    ("FILL_KEYS", r'"(fill-[a-z-]+|gradient-(shape|via))":', None),
    ("FILL_RADIAL", r"\bradial\b", "FILL_KEYS"),
    ("FILL_GRAIN", r'"fill-grain":', "FILL_KEYS"),
    ("FILL_GLOW", r'"fill-glow":', "FILL_KEYS"),
    ("IMAGES", r'"type":"image"', None),
    ("IMAGE_PICTURES", r'"src":({|"(https?:|{))|"data":', "IMAGES"),
    ("IMAGE_TRANSFORM", r'"type":"image"', "IMAGES"),
    ("IMAGE_FORMATS", r'"data":', "IMAGE_PICTURES"),
    ("DRAG", r'"(drag|bind)":', None),
    ("DRAG_POLAR", r'"(angle|radius|bind)":', "DRAG"),
    ("DRAG_FLING", r"\bfling\b", "DRAG"),
    ("DRAG_SPRING", r'\bspring\b|"rest":', "DRAG"),
    ("DRAG_THRESHOLD", r'"(threshold|past)":', "DRAG"),
    ("DRAG_EASE", r'"ease":', "DRAG"),
    ("TIMED", r"", None),  # a text's own fade and a look's sweep are drawn by it: always
    ("EASE", r'"ease":', None),
    ("SCROLL", r'"(scroll|each)":', None),
    ("OVERSCROLL", r'"overscroll":', None),
    ("LISTS", r'"each":', "SCROLL"),
    ("LOOK_SCALE", r'"scale[a-z-]*":', None),
    ("GRID", r'"columns":', None),
    ("DOC_LAYERS", r'"layers":', None),
    ("COMPONENTS", r'"components":', None),
    ("MATH", r"\b(a?cos|a?sin|a?tan2?|sqrt|log10|pow|hypot)\(", None),
    ("COLOR_VALUES", r'\b(mix|ramp)\(|\'#|"{[^"]*#', None),
    ("GLOBALS", r'"globals":', None),
]  # fmt: skip


def strings(value):
    if isinstance(value, str):
        yield value
    elif isinstance(value, dict):
        for member in value.values():
            yield from strings(member)
    elif isinstance(value, list):
        for member in value:
            yield from strings(member)


def cut(designs):
    """The engine's parts, its fill level, whether it draws shadows, and the letters beyond ASCII that `designs` use."""
    text = "\n".join(json.dumps(design, separators=(",", ":"), ensure_ascii=False) for design in designs)
    parts = set()
    for name, pattern, needs in PARTS:
        if (needs is None or needs in parts) and re.search(pattern, text):
            parts.add(name)
    words = set(re.findall(r"[a-z-]+", " ".join(re.findall(r'"font":("[^"]*"|{[^}]*})', text))))
    words |= {"title", "label"} if "TEXT_INPUT" in parts else set()
    words |= {"title"} if words & {"display", "numeral"} else set()  # their letters
    parts |= {f"FACE_{face}" for role, face in ROLES.items() if role in words}
    parts.add("FACE_BODY_17")  # the default, and behind an icon
    parts |= {"FACE_SYMBOLS_14"} if re.search("[\uf000-\uf8ff]", text) else set()  # LV_SYMBOL_*
    fill = 2 if "FILL_KEYS" in parts else 1 if '"gradient-' in text else 0
    letters = {letter for design in designs for word in strings(design) for letter in word if ord(letter) > 0x7E}
    letters |= set(INPUT_LETTERS) if "TEXT_INPUT" in parts else set()
    return sorted(parts), fill, re.search(r'"(shadow|cast)', text) is not None, "".join(sorted(letters))
