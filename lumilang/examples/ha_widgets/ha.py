"""Home Assistant's widget families as LumiLang components, shared by every ha_widgets gallery page.

Each family is one component; a page instances it per entity, so every key
and verb is the entity's own (`kitchen.on`, `kitchen.toggle`). A tap writes
its key on the panel with `set` and reports it with `emit` beside it, so a
tile switches with no server and the server's next state wins (UI-57, UI-58).
A verb is scoped only where a body writes it, so each tile kind names its own.
"""

# Phosphor glyphs the panel's icon faces carry (panel/main/theme/icons_*_24.c).
ICON = {
    "house": "\ue2c2", "bulb": "\ue2dc", "sun": "\ue472", "moon": "\ue330", "thermo": "\ue5c6", "fan": "\ue9f2",
    "drop": "\ue210", "plug": "\ue946", "power": "\ue3da", "lock": "\ue2fa", "door": "\ue61c", "garage": "\uecd6",
    "tv": "\ue754", "bell": "\ue0ce", "couch": "\ue7f6", "camera": "\ue10e", "shield": "\ue40c", "timer": "\ue492",
    "cloud_sun": "\ue540", "eye": "\ue220", "sliders": "\ue434", "list": "\ue2f0", "washer": "\uede8",
    "arrow": "\ue06c", "snow": "\ue5aa", "flame": "\ue624", "speaker": "\ue44a", "mute": "\ue45a", "play": "\ue3d0",
    "pause": "\ue39e", "prev": "\ue5a4", "next": "\ue5a6", "up": "\ue13c", "down": "\ue136", "left": "\ue138",
    "right": "\ue13a", "plus": "\ue3d4", "minus": "\ue32a", "x": "\ue4f6", "clock": "\ue19a",
    "back": "\ue058", "dots": "\ue1fe", "check": "\ue182",
}

# the tile's colour token, shown while `lit`
LIT = {"states": {"checked": {"background_color": {"param": "tone"}, "color": "bg"}}}

PRESSED = {"pressed": {"background_color": "surface_2"}}

CLASSES = {
    "tile": {"background_color": "surface_1", "border_radius": "2mm", "padding": "1.5mm", "gap": "1.5mm",
             "width": "fill", "height": "12mm", "align": "center", "states": PRESSED},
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
    "panel": {"background_color": "surface_1", "border_radius": "2mm", "padding": "2mm", "gap": "2mm"},
    "seg": {"height": "7mm", "border_radius": "3.5mm", "align": "center", "justify": "center",
            "background_color": "surface_2", "font": "label",
            "states": {"checked": {"background_color": "accent", "color": "on_accent"},
                       "pressed": {"background_color": "surface_3"}}},
}
TRACK = {"border_radius": "1mm", "background_color": "surface_3"}


def _comp(root, **params):
    return {"params": params, "root": root}


def _card(root, **params):
    """A card page's component: its name and the page its back key returns to come first."""
    return _comp(root, name=None, back=None, **params)


def _head(state):
    """The lit circle, the name and the state line under it."""
    circle = {"type": "row", "class": "ico", "checked": {"expr": "lit"}, "style": LIT,
              "children": [{"type": "label", "text": {"param": "icon"}}]}
    return [circle, _n("col", _n("label", cls="name", text={"param": "name"}), *state, width="fill", gap=0)]


PARAMS = {"icon": None, "name": None, "tone": "accent", "lit": {"expr": "on"}}


def _tile(tap, state, params=None, control=None, width="hug"):
    """The circle, the name and a state line; a double-width card adds one control group at the right."""
    root = {"type": "row", "class": "tile", **({"on": {"tap": tap}} if tap else {}), "children": _head(state)}
    if control:
        root["children"].append({"type": "row", "width": width, "gap": "2mm", "align": "center", "justify": "end",
                                 "children": control})
    return _comp(root, **{**PARAMS, **(params or {})})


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
    return _comp(root, icon=None, name=None, tone="accent")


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


def _slider(key="v", node_id="slider", lo="lo", hi="hi", step="step", verb="set", paint=None):
    """A track a drag writes `key` into, lo to hi in `step`s (parameter names or numbers); reports `verb` on release.
    `paint` draws the track instead of the fill: a hue's rainbow, a white's warm-to-cool ramp."""
    share = f"({key} - {lo}) * 100 / ({hi} - {lo})"
    fill = paint or _n("box", height="fill", width={"expr": f"{share} * 1%"},
                       style={"border_radius": "1mm", "background_color": {"param": "tone"}})
    thumb = _n("box", width="1.5mm", height="fill", at={"x": {"expr": share}, "y": 50},
               style={"states": {"dragging": {"background_color": "accent"}}, "background_color": "fg",
                      "border_radius": "0.75mm"})
    part = {"set": key, **{k: {"param": p} if isinstance(p, str) else p
                           for k, p in (("min", lo), ("max", hi), ("step", step))}}
    return _n("box", fill, thumb, id=node_id, style=TRACK, width="fill", height="7mm", padding="1mm",
              drag={"x": part}, on={"drag_end": verb})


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
    keys = _mode_keys()
    keys[3]["when"] = dict(compact={"hidden": True})  # three 7 mm keys are what half a compact card holds
    return _tile(None, _state(), MODES, keys)


def _mode_keys():
    # written out, not a repeat: a `set` is read at the tap, where a repeat's `i` is not bound
    return [_key(f"m{k}", {"set": {"mode": k}, "emit": "mode"}, _glyph({"param": f"m{k}"}),
                 checked={"expr": f"mode == {k}"}) for k in range(4)]


# off, heat, cool, fan only
MODES = {"lit": {"expr": "mode > 0"},
         **dict(zip(("m0", "m1", "m2", "m3"), (ICON["power"], ICON["flame"], ICON["snow"], ICON["fan"])))}


def ctl_run():
    """run: one key that reports `run` and changes nothing on the panel."""
    return _tile(None, _state(), {"lit": 0}, [_key("run", "run", _glyph(ICON["play"]))])


def _key_row(keys):
    """Keys, each `(icon, verb, icon while on)`: a key with a second icon flips `on` as it reports."""
    return [_key(verb, verb, _glyph(ICON[icon])) if on_icon is None else
            _key(verb, {**TOGGLE, "emit": verb}, *_swap("on", ICON[icon], ICON[on_icon]), checked={"expr": "on"})
            for icon, verb, on_icon in keys]


def _keys(*keys):
    return _tile(None, _onoff(), ONOFF, _key_row(keys))


KEYS = {
    "keys_cover": (("up", "open", None), ("pause", "stop", None), ("down", "close", None)),
    "keys_media": (("prev", "previous", None), ("play", "play_pause", "pause"), ("next", "next", None)),
    "keys_vacuum": (("play", "start_pause", "pause"), ("x", "stop", None), ("house", "dock", None)),
    "keys_timer": (("play", "start_pause", "pause"), ("x", "cancel", None)),
}


def _line(*children, **props):
    return _n("row", *children, width="fill", gap="2mm", align="center", **props)


def _tall(state, params, *lines, tap=None):
    """A card two rows high: the head, then its control groups one under another (tall_tile.h)."""
    opens = {"id": "head", "on": {"tap": tap}, "min_height": "7mm", "style": {"border_radius": "2mm", "states": PRESSED}}
    head = _line(*_head(state), **(opens if tap else {}))
    root = _n("col", head, *lines, cls="tile", height="32mm", align="start", gap="2mm")
    return _comp(root, **{**PARAMS, **params})


TILT = dict(key="t", node_id="tilt", lo=0, hi=100, step=5, verb="tilt")


def _marked(icon, **slider):
    """A slider with the glyph of what it moves before it."""
    return _line(_glyph(ICON[icon], style={"font": "icon"}), _slider(**slider))


def _cover(top):
    return _tall(_reading("v"), SLIDER, top, _marked("sliders", **TILT))


def tall_cover_keys():
    """buttons_tilt: open, stop and close, and under them the slats' tilt."""
    return _cover(_line(*_key_row(KEYS["keys_cover"]), justify="center"))


def tall_cover_sliders():
    """position_tilt: the position and, under it, the slats' tilt."""
    return _cover(_marked("garage"))


def _setpoint(font="title"):
    return _n("row", _n("label", style={"font": font}, text={"$": "v"}), _unit(), gap="0.3mm", align="center")


def tall_climate():
    """setpoint_mode: the setpoint between - and +, and the mode keys under it (climate_tile.h's big form)."""
    return _tall(_state(), {"lo": 7, "hi": 30, "step": 0.5, "unit": "°C", "card": None, **MODES},
                 _line(_set_key("minus", "v", "clamp(v - step, lo, hi)", "set"), _setpoint(),
                       _set_key("plus", "v", "clamp(v + step, lo, hi)", "set"), justify="space_between"),
                 _line(*_mode_keys(), justify="space_between"), tap={"nav": {"param": "card"}})


def _segments(key, verb, names):
    """One key per name; the one `key` holds is checked and a tap picks another."""
    return [_n("row", _n("label", text=name), cls="seg", id=f"{key}{k}", grow=1, checked={"expr": f"{key} == {k}"},
               on={"tap": {"set": {key: k}, "emit": verb}}) for k, name in enumerate(names)]


def climate_card():
    """The card a hold opens on a thermostat: power in the top bar, the setpoint, the modes, fan and swing."""
    setpoint = _n("row", _set_key("minus", "v", "clamp(v - step, lo, hi)", "set"),
                  _setpoint("numeral"),
                  _set_key("plus", "v", "clamp(v + step, lo, hi)", "set"),
                  cls="panel", width="fill", justify="space_between", align="center")
    rows = _n("col", _line(_n("label", text="Fan", width="12mm"), *_segments("fan", "fan", ("Auto", "Low", "High"))),
              _line(_n("label", text="Swing", width="12mm"), *_segments("swing", "swing", ("Off", "On"))),
              cls="panel", width="fill")
    root = _n("col", _bar(_power()), _n("label", cls="note", text={"$": "state"}), setpoint,
              _line(*_mode_keys(), justify="space_between"), rows,
              width="fill", height="fill", gap="2mm", scroll="y")
    return _card(root, lo=7, hi=30, step=0.5, unit="°C", **MODES)


# ten hues, 0 to 324 degrees, the hue slider's track
HUES = ('#ff0000', '#ff9900', '#ccff00', '#33ff00', '#00ff66', '#00ffff', '#0066ff', '#3300ff', '#cc00ff', '#ff0099')


def _rainbow():
    """The hue track as one `shapes` widget: ten cells, none of them a widget of its own (UI-59)."""
    return _n("shapes", *[_n("box", width="10%", at=[10 * k + 5, 50], style={"background_color": hue})
                          for k, hue in enumerate(HUES)], width="fill", height="fill")


def _bar(*keys):
    """A card's top bar: back to the page `back` names, the name, then its own keys."""
    return _line(_key("back", {"nav": {"param": "back"}}, _glyph(ICON["back"])),
                 _n("label", text={"param": "name"}, width="fill", style={"font": "title"}), *keys)


def _power():
    return _key("power", TOGGLE, _glyph(ICON["power"]), checked={"expr": "on"})


def light_card():
    """A hold on a light without colour: power in the top bar, a standing slider, the value beside it."""
    fill = _n("box", width="fill", height={"expr": "v * 1%"}, at={"x": 50, "y": {"expr": "100 - v / 2"}},
              style={"background_color": {"param": "tone"}, "border_radius": "3mm"})
    standing = _n("box", fill, id="slider", width="24mm", height="fill", style={**TRACK, "border_radius": "3mm"},
                  drag={"y": {"set": "v", "min": 0, "max": 100, "step": 1, "direction": "to_top"}},
                  on={"drag_end": "set"})
    value = _n("col", _setpoint("numeral"), _n("label", cls="note", width="hug", text={"$": "state"}), gap="1mm",
               width="fill")
    root = _n("col", _bar(_power()), _n("row", standing, value, width="fill", height="fill", gap="4mm", align="center",
                                      justify="center"), width="fill", height="fill", min_height="36mm", gap="2mm")
    return _card(root, tone="heat", unit="%")


WHITE = {"background_color": "#ffa757", "gradient_to": "#dbe8ff", "border_radius": "1mm"}


def light_colour():
    """A light's colour card: brightness, hue and white, and keys to its effects and its lamps."""
    rows = _n("col", _marked("bulb"),
              _line(_n("label", text="Hue", width="12mm"),
                    _slider(key="hue", node_id="hue", lo=0, hi=360, step=1, verb="hue", paint=_rainbow())),
              _line(_n("label", text="White", width="12mm"),
                    _slider(key="k", node_id="white", lo=2200, hi=6500, step=100, verb="kelvin",
                            paint=_n("box", width="fill", height="fill", style=WHITE))),
              cls="panel", width="fill")
    effects = _key("effects", {"nav": {"param": "effects"}}, _glyph(ICON["dots"]))
    lamps = _key("lamps", {"nav": {"param": "lamps"}}, _glyph(ICON["list"]))
    root = _n("col", _bar(effects, lamps, _power()), rows, width="fill", gap="2mm")
    return _card(root, effects=None, lamps=None, **{**SLIDER, "tone": "heat"})


def effects_card():
    """A light's effects: a row per list the lamp offers, each opening the picker, and its speed and intensity."""
    rows = [_n("row", _n("label", text=title, width="18mm"), _n("label", cls="note", text={"$": key}),
               _glyph(ICON["right"], style={"font": "icon"}), id=key, width="fill", gap="2mm", align="center",
               min_height="7mm", on={"tap": {"set": {"/pick.open": 1, "/pick.list": k}, "emit": "pick"}},
               style={"states": PRESSED})
            for k, (title, key) in enumerate((("Effect", "effect"), ("Palette", "palette"), ("Preset", "preset")))]
    sliders = [_line(_n("label", text=title, width="18mm"),
                     _slider(key=key, node_id=key, lo=0, hi=255, step=1, verb=key)) for title, key in
               (("Speed", "speed"), ("Intensity", "intensity"))]
    root = _n("col", _bar(), _n("col", *rows, cls="panel", width="fill"), _n("col", *sliders, cls="panel", width="fill"),
              width="fill", height="fill", gap="2mm", scroll="y")
    return _card(root, tone="accent")


def picker():
    """The names of one list, a row each: a tap picks one on the panel and reports it, the check key closes."""
    rows = [_n("row", _n("label", text={"$": f"n{k}"}), cls="seg", id=f"n{k}", width="fill",
               checked={"expr": f"sel == {k}"}, on={"tap": {"set": {"sel": k}, "emit": "choose"}}) for k in range(6)]
    done = _key("done", {"set": {"open": 0}, "emit": "close"}, _glyph(ICON["check"]))
    return {"root": _n("col", _line(_n("label", text={"$": "title"}, width="fill", style={"font": "title"}), done),
                       _n("col", *rows, id="names", width="fill", height="30mm", gap="2mm", scroll="y",
                          scroll_snap="child"), gap="2mm", width="fill")}


def lamp():
    """One lamp of a group: power, brightness, and under the ellipsis its hue."""
    more = _key("more", {"set": {"more": {"expr": "1 - more"}}}, _glyph(ICON["dots"]), checked={"expr": "more"})
    hue = _line(_n("label", text="Hue", width="12mm"),
                _slider(key="hue", node_id="hue", lo=0, hi=360, step=1, verb="hue", paint=_rainbow()),
                hidden={"expr": "more == 0"})
    root = _n("col", _line(*_head(_reading("v")), more, _power()), _slider(), hue, cls="panel", width="fill")
    return _comp(root, **{**PARAMS, **SLIDER})


COMPONENTS = {f.__name__: f for f in (tile, tile_run, tile_info, tile_picture, tile_nav, ctl_switch, ctl_slider,
                                       ctl_volume, ctl_stepper, ctl_select, ctl_modes, ctl_run, tall_cover_keys,
                                       tall_cover_sliders, tall_climate, climate_card, light_card, light_colour,
                                       effects_card, picker, lamp)}
COMPONENTS.update({name: (lambda spec=spec: _keys(*spec)) for name, spec in KEYS.items()})


def _doc(doc_id, components, content, padding, layers=()):
    body = _n("col", content, padding=padding, width="fill", height="fill")
    classes = _used(CLASSES, [components, content, list(layers)])
    doc = dict(lumilang=1, id=doc_id, components=components, classes=classes, root=body)
    return {**doc, "layers": list(layers)} if layers else doc


def card_page(doc_id, components, *cards, layers=()):
    """A page of one card, or two side by side on a wide panel, as a tap or a hold opens it over the tiles."""
    content = cards[0] if len(cards) == 1 else _n("row", *cards, id="cards", width="fill", height="fill", gap="3mm",
                                                   when={"compact": {"type": "col", "scroll": "y"}})
    return _doc(doc_id, components, content, "2mm", layers)


def _used(classes, drawn):
    """The classes nodes in `drawn` share. A class one node names as its only class becomes that node's `style`
    (UI-52): check_examples refuses a page carrying it, or one nothing names."""
    uses, todo = {}, [drawn]
    while todo:
        v = todo.pop()
        if isinstance(v, dict):
            ref = v.get("class")
            for name in [ref] if isinstance(ref, str) else [r for r in ref or [] if isinstance(r, str)]:
                uses.setdefault(name, []).append(v)
            todo.extend(v.values())
        elif isinstance(v, list):
            todo.extend(v)
    for name, nodes in uses.items():
        if len(nodes) == 1 and nodes[0]["class"] == name:
            node = nodes.pop()
            del node["class"]
            node["style"] = _merged(classes[name], node.get("style", {}))
    return {k: v for k, v in classes.items() if uses.get(k)}


def _merged(base, over):
    """`over` on top of `base`, a state's look merged rather than replaced."""
    states = {k: {**base.get("states", {}).get(k, {}), **v} for k, v in over.get("states", {}).items()}
    return {**base, **over, **({"states": {**base.get("states", {}), **states}} if "states" in base or states else {})}


def page(doc_id, components, children, columns=(2, 3, 4)):
    """A gallery page: one scrolling grid, `columns` across on a compact, regular and wide panel."""
    compact, regular, wide = columns
    grid = {"type": "row", "id": "grid", "width": "fill", "height": "fill", "columns": compact, "gap": "2mm",
            "scroll": "y", "children": children,
            "when": {"regular": {"columns": regular}, "wide": {"columns": wide}}}
    return _doc(doc_id, components, grid, "1.5mm")

