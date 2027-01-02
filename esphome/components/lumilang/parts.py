"""What of LumiLang a program can leave out, in the words the YAML uses, and how to see that a design needs it.

lumilang/test_esphome_parts.py holds both to the engine: each example is drawn or refused as it says here."""

from collections.abc import Iterator
from dataclasses import dataclass
import re

NAMES = ("classes", "components", "globals", "state", "params", "with", "set", "on")  # their keys are the design's own words


@dataclass(frozen=True)
class Font:
    flag: str  # of lumilang/engine/lumilang_parts.h
    saves: int  # KB, as Part.saves


TEXT_SIZES = {12: Font("", 0), 14: Font("FACE_LABEL_14", 9), 17: Font("FACE_BODY_17", 12), 22: Font("FACE_TITLE_22", 17)}  # 12 always stays
NUMBER_SIZES = {44: Font("FACE_NUMERAL_44", 5), 62: Font("FACE_DISPLAY_62", 10)}
ICON_SETS = {"outline": Font("FACE_ICON_24", 13), "filled": Font("FACE_ICON_FILL_24", 14)}


@dataclass(frozen=True)
class Part:
    what: str  # for the person whose design is refused
    saves: int  # KB of a program for an ESP32-S3 (esphome/FLASH.md says how it was measured)
    flags: str  # of lumilang/engine/lumilang_parts.h
    refused: str  # the beginnings of the engine's own names for it
    docs: str
    types: str = ""  # a design needs it that has one of these types
    keys: str = ""  # or one of these keys
    needs: tuple[str, ...] = ()  # it goes with any of these, whose `saves` counts it


DOCS = "https://lumilang.ai/docs/"
PARTS = {
    "3d": Part("a 3D scene", 28, "SCENE3D", "part:scene", "https://github.com/lumilang/lumilang-engine/blob/main/lumilang/SPEC.md#a-group-with-a-camera-is-a-3d-scene-ui-104", keys="camera", needs=("lines", "shapes")),
    "lines": Part("lines, polygons or paths", 62, "LINES", "kind:line kind:polygon part:lines part:paths part:routes part:flows", DOCS + "shapes/#scales-lines-and-polygons", types="line polygon polyline path"),
    "shapes": Part("a group of shapes that are not all plain boxes", 63, "SHAPES", "kind:shapes", DOCS + "shapes/#the-shapes-group", types="shapes"),
    "input": Part("a text field with its keyboard", 13, "TEXT_INPUT", "kind:input", DOCS + "interaction/#text-input", types="input"),
    "dials": Part("a dial (arc)", 8, "ARC", "kind:arc", DOCS + "keys/#node-arc", types="arc"),
    "scrolling": Part("scrolling", 9, "SCROLL LISTS OVERSCROLL", "part:scroll", DOCS + "layout/#scrolling", keys="scroll each"),
    "dragging": Part("something a finger drags", 9, "DRAG", "part:drag", DOCS + "interaction/#drag", keys="drag bind"),
    "images": Part("an image", 7, "IMAGES", "kind:image", DOCS + "shapes/#images-and-icons", types="image"),
    "animations": Part("a movement (ease or repeat)", 7, "EASE TIMED", "part:ease part:timed", DOCS + "animation/", keys="ease repeat"),
}
FONT_DOCS = DOCS + "text/#font-roles"


BOX_KEYS = {"type", "id", "class", "style", "width", "height", "at", "hidden", "on"}


def plain_boxes(shapes: list, nests: bool = True) -> bool:
    """Whether a group's shapes are still boxes the engine draws without `shapes` (tree_group_box() in lumilang/engine)."""
    for shape in shapes:
        if shape.get("type") == "repeat" and nests and "as" not in shape:
            if not plain_boxes(shape.get("children", []), False):
                return False
        elif shape.get("type") != "box" or shape.keys() - BOX_KEYS or "uptime" in str(shape):  # a clock moves it
            return False
    return True


def members(value: object) -> Iterator[tuple[str, object]]:
    """Each key the engine reads in `value`, with what it says."""
    if isinstance(value, list):
        for member in value:
            yield from members(member)
    elif isinstance(value, dict):
        plain = value.get("type") == "shapes" and not {"binding", "camera"} & value.keys() and plain_boxes(value.get("children", []))
        for key, member in value.items():
            if key == "type" and plain:
                continue
            if not (key == "repeat" and isinstance(member, dict) and "count" in member):  # copies of a shape, not a movement
                yield key, member
            yield from members(list(member.values()) if key in NAMES and isinstance(member, dict) else member)


def needed(design: dict) -> set[str]:
    """The parts `design` needs."""
    found = list(members(design))
    keys = {key for key, _ in found}
    types = {value for key, value in found if key == "type" and isinstance(value, str)}
    used = {name for name, part in PARTS.items() if types & set(part.types.split()) or keys & set(part.keys.split())}
    return used | {other for name in used for other in PARTS[name].needs}


def left_out(chosen: dict[str, list[str]]) -> set[str]:
    """The parts a program is built without, from `exclude` or `include` in the YAML."""
    if "include" in chosen:
        kept = set(chosen["include"])
        return PARTS.keys() - kept - {name for part in kept for name in PARTS[part].needs}
    gone = set(chosen["exclude"])
    return gone | {name for name, part in PARTS.items() if gone & set(part.needs)}


def roles(design: dict) -> set[str]:
    """The sizes and icon sets `design` asks for, in the engine's words."""
    return {word for key, value in members(design) if key == "font" for word in re.findall(r"[a-z-]+", str(value))}
