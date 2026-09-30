"""The room scenes' shared contract: state keys, verbs, sample states and scene paint.

room_scene, room_iso and room_pixel draw one room differently and are driven
alike. A tap reports `{"verb": "light.toggle", "from": "ceiling", "value": 0|1}`
(the node's id is the entity); a drag's release reports its key,
`{"verb": "cover.set", "from": "blind.position", "value": N}`.
"""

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
PAINT = {"wall": "surface_1", "ceiling": "surface_2", "floor": "surface_2", "wood": "surface_3",
         "sofa": "accent_container", "sky_day": "cool", "sky_night": "bg", "fabric": "shade", "lit": "light"}

# A target drawn by the scene under it: a transparent box whose press shows (TOUCH.md 6), grown to
# a finger's width round a small part by default (UI-64). Its class, for a document's `classes`.
HIT = {"background_color": "fg", "background_opacity": 0, "border_width": 0, "border_radius": "1.5mm",
       "while": [{"state": "pressed", "background_opacity": 16, "duration": [0, 120]}]}
