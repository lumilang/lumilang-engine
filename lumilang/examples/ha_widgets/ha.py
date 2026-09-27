"""Home Assistant's widget families as LumiLang components, shared by every ha_widgets gallery page.

Each family is one component; a page instances it per entity, so every key
and verb is the entity's own (`kitchen.on`, `kitchen.toggle`). A tap writes
its key on the panel with `set` and reports it with `emit` beside it, so a
tile switches with no server and the server's next state wins (UI-57, UI-58).
A verb is scoped only where a body writes it, so each tile kind names its own.
"""
import json

# Phosphor glyphs the panel's icon faces carry (panel/main/theme/icons_*_24.c).
ICON = {
    "house": "\ue2c2", "bulb": "\ue2dc", "sun": "\ue472", "moon": "\ue330", "thermo": "\ue5c6", "fan": "\ue9f2",
    "drop": "\ue210", "plug": "\ue946", "power": "\ue3da", "lock": "\ue2fa", "door": "\ue61c", "garage": "\uecd6",
    "tv": "\ue754", "bell": "\ue0ce", "couch": "\ue7f6", "camera": "\ue10e", "shield": "\ue40c", "timer": "\ue492",
    "cloud_sun": "\ue540", "eye": "\ue220", "sliders": "\ue434", "list": "\ue2f0", "washer": "\uede8",
    "arrow": "\ue06c", "snow": "\ue5aa", "flame": "\ue624", "speaker": "\ue44a", "mute": "\ue45a", "play": "\ue3d0",
    "pause": "\ue39e", "prev": "\ue5a4", "next": "\ue5a6", "up": "\ue13c", "down": "\ue136", "left": "\ue138",
    "right": "\ue13a", "plus": "\ue3d4", "minus": "\ue32a", "x": "\ue4f6", "clock": "\ue19a",
}

# the tile's colour token, shown while `lit`
LIT = {"states": {"checked": {"background_color": {"param": "tone"}, "color": "bg"}}}

CLASSES = {
    "tile": {"background_color": "surface_1", "border_radius": "2mm", "padding": "1.5mm", "gap": "1.5mm",
             "width": "fill", "height": "12mm", "align": "center",
             "states": {"pressed": {"background_color": "surface_2"}}},
    "ico": {"width": "8mm", "height": "8mm", "border_radius": "4mm", "align": "center", "justify": "center",
            "background_color": "surface_3", "color": "fg", "font": "icon",
            "when": {"compact": {"width": "6.5mm", "height": "6.5mm"}}},
    "name": {"font": "label", "width": "fill"},
    "note": {"font": "caption", "color": "muted", "width": "fill"},
    "key": {"width": "8mm", "height": "8mm", "border_radius": "4mm", "align": "center", "justify": "center",
            "background_color": "surface_2", "color": "fg", "font": "icon",
            "states": {"checked": {"background_color": "accent_container", "color": "on_accent_container"},
                       "pressed": {"background_color": "surface_3"}},
            "when": {"compact": {"width": "7mm", "height": "7mm"}}},
}
TRACK = {"border_radius": "1mm", "background_color": "surface_3"}


def _tile(tap, state, params=None, control=None, width="hug"):
    """The circle, the name and a state line; a double-width card adds one control group at the right."""
    circle = {"type": "row", "class": "ico", "checked": {"expr": "lit"}, "style": LIT,
              "children": [{"type": "label", "text": {"param": "icon"}}]}
    text = {"type": "col", "width": "fill", "gap": 0, "children": [
        {"type": "label", "class": "name", "text": {"param": "name"}}, *state]}
    root = {"type": "row", "class": "tile", **({"on": {"tap": tap}} if tap else {}), "children": [circle, text]}
    if control:
        root["children"].append({"type": "row", "width": width, "gap": "2mm", "align": "center", "justify": "end",
                                 "children": control})
    return {"params": {"icon": None, "name": None, "tone": "accent", "lit": {"expr": "on"}, **(params or {})},
            "root": root}


def _state():
    return [{"type": "label", "class": "note", "text": {"$": "state"}}]


def _onoff():
    return [{"type": "label", "class": "note", "text": {"param": t}, "hidden": {"expr": f"on {op} 1"}}
            for t, op in (("on_txt", "!="), ("off_txt", "=="))]


TOGGLE = {"set": {"on": {"expr": "1 - on"}}, "emit": "toggle"}
ONOFF = {"on_txt": "On", "off_txt": "Off"}


def tile():
    """A switchable entity: a tap flips `on` on the panel and reports it as `toggle`."""
    return _tile(TOGGLE, _onoff(), params=ONOFF)


def tile_run():
    """scene, script, button: a tap reports `run` and changes nothing on the panel."""
    return _tile({"emit": "run"}, _state(), params={"lit": 0})


def tile_info():
    """A reading: the state line is the server's text, a tap reports `more` for the entity's card."""
    return _tile({"emit": "more"}, _state())


def tile_nav():
    """screen: a tap opens another page on the panel, with no round trip."""
    return _tile({"nav": {"param": "to"}}, [{"type": "label", "class": "note", "text": "Page"}],
                 params={"to": None, "icon": ICON["arrow"], "lit": 0})


def tile_picture():
    """camera, image: the picture fills the card under its name; a tap reports `more`."""
    # TODO(UI-60): an `image` node draws the snapshot in this frame; until it lands the frame holds its place.
    frame = {"type": "box", "width": "100%", "height": "100%", "at": [50, 50],
             "style": {"background_color": "surface_2", "border_width": 1, "border_color": "outline",
                       "border_radius": "1.5mm"}}
    root = {"type": "box", "class": "tile", "padding": 0, "on": {"tap": "more"}, "children": [
        frame,
        {"type": "label", "at": [50, 38], "style": {"font": "icon", "color": "muted"}, "text": {"param": "icon"}},
        {"type": "label", "at": [50, 78], "style": {"font": "caption"}, "text": {"param": "name"}}]}
    return {"params": {"icon": None, "name": None, "tone": "accent"}, "root": root}


def _n(kind, *children, cls=None, **props):
    """One node: `cls` is its class, the positional arguments its children."""
    node = {"type": kind, **({"class": cls} if cls else {}), **props}
    if children:
        node["children"] = list(children)
    return node


def _glyph(icon, **props):
    return _n("label", text=icon, **props)


def _swap(key, off, on):
    """Two glyphs: `off` while `key` is 0, `on` while it is 1."""
    return _glyph(off, hidden={"expr": key}), _glyph(on, hidden={"expr": f"{key} == 0"})


def _key(node_id, tap, *face, **props):
    return _n("row", *face, cls="key", id=node_id, on={"tap": tap}, **props)


def _set_key(node_id, key, expr, verb):
    """A key named for its glyph that writes `key` from `expr` on the panel and reports it as `verb`."""
    return _key(node_id, {"set": {key: {"expr": expr}}, "emit": verb}, _glyph(ICON[node_id]))


def _unit():
    return _n("label", cls="note", width="hug", text={"param": "unit"})


def _reading(key):
    return [_n("row", _n("label", cls="note", width="hug", text={"$": key}), _unit(), width="fill", gap="0.5mm")]


def ctl_switch():
    """toggle: the card flips `on` and the switch's knob slides to it."""
    knob = _n("box", width="4.5mm", height="4.5mm", at={"x": {"expr": "on * 50 + 25", "ease": {}}, "y": 50},
              style={"background_color": "fg", "border_radius": "2.25mm"})
    pill = _n("box", knob, width="11mm", height="6mm", checked={"expr": "on"},
              style={**TRACK, "border_radius": "3mm", **LIT})
    return _tile(TOGGLE, _onoff(), ONOFF, [pill])


def _slider():
    """A track a drag writes `v` into, lo to hi in `step`s; reports `set` once on release."""
    share = "(v - lo) * 100 / (hi - lo)"
    fill = _n("box", height="fill", width={"expr": f"{share} * 1%"},
              style={"border_radius": "1mm", "background_color": {"param": "tone"}})
    thumb = _n("box", width="1.5mm", height="fill", at={"x": {"expr": share}, "y": 50},
               style={"states": {"dragging": {"background_color": "accent"}}, "background_color": "fg",
                      "border_radius": "0.75mm"})
    part = {"set": "v", **{k: {"param": p} for k, p in (("min", "lo"), ("max", "hi"), ("step", "step"))}}
    return _n("box", fill, thumb, id="slider", style=TRACK, width="fill", height="7mm", padding="1mm",
              drag={"x": part}, on={"drag_end": "set"})


SLIDER = {"lo": 0, "hi": 100, "step": 1, "unit": "%", "lit": {"expr": "v > 0"}}


def _slider_card(params, *keys):
    return _tile(None, _reading("v"), {**SLIDER, **params}, [*keys, _slider()], "50%")


def ctl_slider():
    """brightness, speed, position, tilt, a number: the card's line reads the value the finger sets."""
    return _slider_card({})


def ctl_volume():
    """volume: a mute key beside the slider; muted, the card goes dark and the level keeps its place."""
    mute = _key("mute", {"set": {"muted": {"expr": "1 - muted"}}, "emit": "mute"},
                *_swap("muted", ICON["speaker"], ICON["mute"]), checked={"expr": "muted"})
    return _slider_card({"lit": {"expr": "muted == 0"}}, mute)


def ctl_stepper():
    """-/+ keys step `v` on the panel, clamped to lo..hi, and report `set`; the card's line is the server's."""
    value = _n("row", _n("label", style={"font": "label"}, text={"$": "v"}), _unit(),
               gap="0.3mm", width="hug", align="center")
    return _tile(None, _state(), {"lo": 0, "hi": 100, "step": 1, "unit": "", "lit": 1},
                 [_set_key("minus", "v", "clamp(v - step, lo, hi)", "set"), value,
                  _set_key("plus", "v", "clamp(v + step, lo, hi)", "set")])


def ctl_select():
    """Chevrons step `sel` through the four `options` the server sent, wrapping at either end."""
    name = _n("label", width="fill", text={"$": "opt"}, hidden={"expr": "sel != i"},
              style={"text_align": "center", "font": "label"})
    names = _n("col", _n("repeat", name, count=4, binding={"opt": {"$": "options"}}),
               width="16mm", justify="center", when={"compact": {"width": "13mm"}})
    return _tile(None, [], {"lit": 1}, [_set_key("left", "sel", "(sel + 3) % 4", "select"), names,
                                        _set_key("right", "sel", "(sel + 1) % 4", "select")])


def ctl_modes():
    """mode: four keys, glyphs `m0`..`m3`; the one `mode` names is checked, a tap selects another, 0 being off."""
    # written out, not a repeat: a `set` is read at the tap, where a repeat's `i` is not bound
    keys = [_key(f"m{k}", {"set": {"mode": k}, "emit": "mode"}, _glyph({"param": f"m{k}"}),
                 checked={"expr": f"mode == {k}"}) for k in range(4)]
    keys[3]["when"] = dict(compact={"hidden": True})  # three 7 mm keys are what half a compact card holds
    glyphs = dict(zip(("m0", "m1", "m2", "m3"), (ICON["power"], ICON["flame"], ICON["snow"], ICON["fan"])))
    return _tile(None, _state(), {"lit": {"expr": "mode > 0"}, **glyphs}, keys)


def ctl_run():
    """run: one key that reports `run` and changes nothing on the panel."""
    return _tile(None, _state(), {"lit": 0}, [_key("run", "run", _glyph(ICON["play"]))])


def _keys(*keys):
    """A row of keys, each `(icon, verb, icon while on)`: a key with a second icon flips `on` as it reports."""
    row = [_key(verb, verb, _glyph(ICON[icon])) if on_icon is None else
           _key(verb, {**TOGGLE, "emit": verb}, *_swap("on", ICON[icon], ICON[on_icon]), checked={"expr": "on"})
           for icon, verb, on_icon in keys]
    return _tile(None, _onoff(), ONOFF, row)


KEYS = {
    "keys_cover": (("up", "open", None), ("pause", "stop", None), ("down", "close", None)),
    "keys_media": (("prev", "previous", None), ("play", "play_pause", "pause"), ("next", "next", None)),
    "keys_vacuum": (("play", "start_pause", "pause"), ("x", "stop", None), ("house", "dock", None)),
    "keys_timer": (("play", "start_pause", "pause"), ("x", "cancel", None)),
}


COMPONENTS = {f.__name__: f for f in (tile, tile_run, tile_info, tile_picture, tile_nav, ctl_switch, ctl_slider,
                                       ctl_volume, ctl_stepper, ctl_select, ctl_modes, ctl_run)}
COMPONENTS.update({name: (lambda spec=spec: _keys(*spec)) for name, spec in KEYS.items()})


def page(doc_id, components, children, columns=(2, 3, 4)):
    """A gallery page: one scrolling grid, `columns` across on a compact, regular and wide panel."""
    compact, regular, wide = columns
    grid = {"type": "row", "id": "grid", "width": "fill", "height": "fill", "columns": compact, "gap": "2mm",
            "scroll": "y", "children": children,
            "when": {"regular": {"columns": regular}, "wide": {"columns": wide}}}
    body = {"type": "col", "padding": "1.5mm", "width": "fill", "height": "fill", "children": [grid]}
    # a class is kept when its quoted name appears anywhere in the page: check_examples refuses an unused one
    named = json.dumps([components, children])
    classes = {k: v for k, v in CLASSES.items() if f'"{k}"' in named}
    return dict(lumilang=1, id=doc_id, components=components, classes=classes, root=body)

