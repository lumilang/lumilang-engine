"""The room scenes' shared contract: state keys, verbs, sample states and scene paint.

room_scene, room_iso and room_pixel draw one room differently and are driven
alike. A tap reports `{"verb": "light.toggle", "from": "ceiling", "value": 0|1}`
(the node's id is the entity); a drag's release reports its key,
`{"verb": "cover.set", "from": "blind.position", "value": N}`.
"""
from _values import pick, read  # noqa: E402

# Node ids: the entity each drawn part stands for.
CEILING, LAMP, BLIND, TV = "ceiling", "lamp", "blind", "tv"

ON = {CEILING: "ceiling.on", LAMP: "lamp.on", TV: "tv.playing"}
BRIGHTNESS = "ceiling.level"      # 0-100 brightness; a key the panel writes is at most 15 bytes
POSITION = "blind.position"         # 0-100, 100 fully open
DAYLIGHT = "sun.up"                 # 1 day, 0 night: what the window shows

VERB = {CEILING: "light.toggle", LAMP: "light.toggle", BLIND: "cover.toggle", TV: "media.toggle"}
SET = {BRIGHTNESS: "light.set", POSITION: "cover.set"}


def state(ceiling=0, brightness=70, position=100, lamp=0, tv=0, sun=1):
    return {ON[CEILING]: ceiling, BRIGHTNESS: brightness, POSITION: position,
            ON[LAMP]: lamp, ON[TV]: tv, DAYLIGHT: sun}


SCENES = {
    "day": state(position=80, sun=1),
    "night": state(ceiling=1, brightness=60, position=0, lamp=1, tv=1, sun=0),
    "all_off": state(position=0, sun=0),
    "all_on": state(ceiling=1, brightness=100, position=100, lamp=1, tv=1, sun=1),
}


def extra(name):
    """`{"<name>-<scene>.state.json": state}` for _common.main's `extra`."""
    return {f"{name}-{k}.state.json": v for k, v in SCENES.items()}


def hides(size_class):
    """A `when` that drops a node on boards of `size_class`."""
    return {size_class: {"hidden": True}}


# Paint: each scene part a theme token (SPEC 5), so a room follows the seed and mode.
PAINT = {"wall": "surface-1", "ceiling": "surface-2", "floor": "surface-2", "wood": "surface-3",
         "sofa": "accent-container", "sky_day": "cool", "sky_night": "bg", "fabric": "shade", "lit": "light"}

# A target drawn by the scene under it: a transparent box whose press shows (TOUCH.md 6), grown to
# a finger's width round a small part by default (UI-64). Its class, for a document's `classes`.
HIT = {"background-color": "fg", "background-opacity": 0, "border-width": 0, "border-radius": "1.5mm",
       "while": [{"state": "pressed", "background-opacity": 16, "duration": [0, 120]}]}


FINGER = {"min-width": "7mm", "min-height": "7mm"}   # a target's floor, grown round a small part (TOUCH.md 1)


def lit(key):
    """The class pair a fixture's glass switches between with its entity."""
    return pick(read(key, eq=1), "lit", "unlit")


def canvas(children, **kw):
    """A `shapes` widget over the whole of its parent."""
    return {"type": "shapes", "width": "100%", "height": "100%", "at": [50, 50], "children": children, **kw}


def blind(x, y, w, h):
    """The window's target: a relative drag as tall as the rail's travel moves the blind's edge as far as the finger,
    and a hold toggles it (a relative drag's release below the slop moves and reports nothing)."""
    return {"type": "box", "id": BLIND, "class": "hit", "at": [x, y], "width": w, "height": h, **FINGER,
            "drag": {"mode": "relative", "y": {"set": POSITION, "min": 0, "max": 100, "step": 1, "direction": "to-top"}},
            "on": {"drag-end": SET[POSITION], "hold": VERB[BLIND]}}


def dimmer(x, y):
    """A drag up or down in the light under the pendant dims it; none on a compact panel."""
    return {"type": "box", "id": "dimmer", "at": [x, y], "width": "14%", "height": "18%", **FINGER,
            "when": hides("compact"),
            "drag": {"mode": "relative", "y": {"set": BRIGHTNESS, "min": 1, "max": 100, "step": 1,
                                               "direction": "to-top", "travel": "20mm"}},
            "on": {"drag-end": SET[BRIGHTNESS]}}
