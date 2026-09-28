"""Home Assistant's widget families as LumiLang components, shared by every ha_widgets gallery page.

Each family is one component; a page instances it per entity, so every key
and verb is the entity's own (`kitchen.on`, `kitchen.toggle`). A tap writes
its key on the panel with `set` and reports it with `emit` beside it, so a
tile switches with no server and the server's next state wins (UI-57, UI-58).
A verb is scoped only where a body writes it, so each tile kind names its own.
An icon is an `mdi:` built-in by Home Assistant's name (UI-63); a picture an
`image` bound to a key, as a server's rotating link binds (UI-60, PLG-95).
"""

# Material Design Icons by Home Assistant's own names (UI-63): every one is in the panel's subset,
# panel/main/images/mdi.txt
ICON = {
    "light": "mdi:lightbulb", "switch": "mdi:toggle-switch-variant", "input_boolean": "mdi:toggle-switch-outline",
    "fan": "mdi:fan", "climate": "mdi:thermostat", "media_player": "mdi:television", "lock": "mdi:lock",
    "vacuum": "mdi:robot-vacuum", "cover": "mdi:garage", "scene": "mdi:palette", "script": "mdi:script-text",
    "button": "mdi:gesture-tap-button", "humidity": "mdi:water-percent", "window": "mdi:window-open",
    "select": "mdi:format-list-bulleted", "number": "mdi:ray-vertex", "weather": "mdi:weather-partly-cloudy",
    "sun": "mdi:weather-sunny", "timer": "mdi:timer-outline", "person": "mdi:account", "alarm": "mdi:shield-home",
    "camera": "mdi:video", "image": "mdi:image", "screen": "mdi:chevron-right", "blinds": "mdi:blinds-horizontal",
    "boiler": "mdi:water-boiler", "clock": "mdi:clock-outline", "speaker": "mdi:speaker",
    "awning": "mdi:awning-outline", "bell": "mdi:bell", "play": "mdi:play", "pause": "mdi:pause",
    "prev": "mdi:skip-previous", "next": "mdi:skip-next", "up": "mdi:arrow-up", "down": "mdi:arrow-down",
    "stop": "mdi:stop", "plus": "mdi:plus", "minus": "mdi:minus", "left": "mdi:chevron-left",
    "right": "mdi:chevron-right", "x": "mdi:close", "check": "mdi:check", "back": "mdi:chevron-left",
    "dots": "mdi:dots-horizontal", "list": "mdi:menu", "power": "mdi:power", "home": "mdi:home",
    "volume": "mdi:volume-high", "mute": "mdi:volume-off", "heat": "mdi:fire", "cool": "mdi:snowflake",
    "unlock": "mdi:lock-open-variant", "warning": "mdi:alert", "music": "mdi:music", "rain": "mdi:weather-rainy",
    "night": "mdi:weather-night", "gate": "mdi:gate",
    # the header bar's domains
    "away": "mdi:account-arrow-right", "zone": "mdi:map-marker-radius", "counter": "mdi:counter",
    "event": "mdi:eye-check", "datetime": "mdi:calendar-clock", "text": "mdi:form-textbox",
    "humidifier": "mdi:air-humidifier",
}

# the tile's colour token, shown while `lit`
LIT = {"states": {"checked": {"background_color": {"param": "tone"}}}}

PRESSED = {"pressed": {"background_color": "surface_2"}}
HELD = {"pressed": {"background_color": "surface_3"}}  # a key's, a step darker than the card's


def _disc(ground, compact):
    """An 8 mm circle, `compact` across on a compact panel, centring what it holds."""
    return dict(width="8mm", height="8mm", border_radius="4mm", align="center", justify="center",
                background_color=ground, when={"compact": {"width": compact, "height": compact}})


CLASSES = {
    "tile": {"background_color": "surface_1", "border_radius": "2mm", "padding": "1.5mm", "gap": "1.5mm",
             "width": "fill", "height": "12mm", "align": "center", "states": PRESSED},
    "ico": _disc("surface_3", "6.5mm"),
    "name": {"font": "label", "width": "fill"},
    "note": {"font": "caption", "color": "muted", "width": "fill"},
    "key": {**_disc("surface_2", "7mm"), "states": {"checked": {"background_color": "accent_container"}, **HELD}},
    "panel": {"background_color": "surface_1", "border_radius": "2mm", "padding": "2mm", "gap": "2mm"},
    "today": {"border_radius": "2mm", "background_color": "surface_2"},
    **{name: {"background_color": token} for name, token in (("safe", "ok"), ("open", "danger"))},
    "dot": {"background_color": "surface_3", "border_radius": "1.5mm"},
    "chip": {"background_color": "surface_1", "border_radius": "3mm", "padding": "1mm", "gap": "1mm",
             "align": "center", "height": "7mm"},
    "bar": {"background_color": "cool", "border_radius": "0.5mm"},
    **{name: {"background_color": token} for name, token in (("now", "accent"), ("run", "surface_3"), ("lit", "danger"))},
    "seg": {"height": "7mm", "border_radius": "3.5mm", "align": "center", "justify": "center",
            "background_color": "surface_2", "font": "label",
            "states": {"checked": {"background_color": "accent", "color": "on_accent"}, **HELD}},
}
TRACK = {"border_radius": "1mm", "background_color": "surface_3"}
COMPACT_HIDDEN = dict(compact={"hidden": True})
COMPACT_HUG = dict(compact={"height": "hug"})


def _comp(root, **params):
    return {"params": params, "root": root}


def _card(root, **params):
    """A card page's component: its name and the page its back key returns to come first."""
    return _comp(root, name=None, back=None, **params)


def _head(state):
    """The lit circle, the name and the state line under it."""
    circle = _n("row", *_swap("lit", {"param": "icon"}, {"param": "icon"}, on_tint="bg"), cls="ico",
                checked={"expr": "lit"}, style=LIT)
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
                 params={"to": None, "icon": ICON["screen"], "lit": 0})


def tile_picture():
    """camera, image: the picture `<id>.picture` names fills the card under its name; a tap reports `more`."""
    name = {"type": "label", "at": [50, 84], "text": {"param": "name"},
            "style": {"font": "caption", "background_color": "surface_1", "background_opacity": 80,
                      "border_radius": "1mm", "padding": "0.5mm"}}
    root = {"type": "box", "class": "tile", "padding": 0, "on": {"tap": "more"},
            "children": [_picture("picture", {"param": "name"}, at=[50, 50], width="100%", height="100%"), name]}
    return _comp(root, icon=None, name=None, tone="accent")


def _n(kind, *children, cls=None, **props):
    """One node: `cls` is its class, the positional arguments its children."""
    node = {"type": kind, **({"class": cls} if cls else {}), **props}
    if children:
        node["children"] = list(children)
    return node


def _glyph(icon, tint="fg", **props):
    """An `mdi:` built-in, a 24 px mask drawn in `tint`; `tint` is fixed at build, so a lit look swaps two."""
    alt = icon.removeprefix("mdi:") if isinstance(icon, str) else "icon"
    return _n("image", src=icon, alt=alt, tint=tint, **props)


def _title(text, **props):
    return _n("label", text=text, style={"font": "title"}, **props)


def _swap(key, off, on, tint="fg", on_tint=None):
    """Two glyphs: `off` while `key` is 0, `on` while it is 1."""
    return (_glyph(off, tint, hidden={"expr": key}),
            _glyph(on, on_tint or tint, hidden={"expr": f"{key} == 0"}))


def _key(node_id, tap, *face, **props):
    return _n("row", *face, cls="key", id=node_id, on={"tap": tap}, **props)


def _set_key(node_id, key, expr, verb):
    """A key named for its glyph that writes `key` from `expr` on the panel and reports it as `verb`."""
    return _key(node_id, {"set": {key: {"expr": expr}}, "emit": verb}, _glyph(ICON[node_id]))


def _unit():
    return _n("label", cls="note", width="hug", text={"param": "unit"})


# The card's range and step: the number keeps its decimals and its width at every value (UI-7).
VALUE = {"$": "v", "min": {"param": "lo"}, "max": {"param": "hi"}, "step": {"param": "step"}}


def _reading():
    return [_n("row", _n("label", cls="note", width="hug", text=VALUE, text_align="end"), _unit(), width="fill", gap="0.5mm")]


def ctl_switch():
    """toggle: the card flips `on` and the switch's knob slides to it."""
    return _tile(TOGGLE, _onoff(), ONOFF, [_switch("on", LIT)])


def _switch(key, look, **props):
    """A pill whose knob slides, eased, to where `key` stands; lit by `look` while it is 1."""
    knob = _n("box", width="4.5mm", height="4.5mm", at={"x": {"expr": f"{key} * 50 + 25", "ease": {}}, "y": 50},
              style={"background_color": "fg", "border_radius": "2.25mm"})
    return _n("box", knob, width="11mm", **{"height": "6mm", **props}, checked={"expr": key},
              style={**TRACK, "border_radius": "3mm", **look})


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
    return _tile(None, _reading(), {**SLIDER, **params}, [*keys, _slider()], "50%")


def ctl_slider():
    """brightness, speed, position, tilt, a number: the card's line reads the value the finger sets."""
    return _slider_card({})


def _mute():
    return _key("mute", {"set": {"muted": {"expr": "1 - muted"}}, "emit": "mute"},
                *_swap("muted", ICON["volume"], ICON["mute"]), checked={"expr": "muted"})


def ctl_volume():
    """volume: a mute key beside the slider; muted, the card goes dark and the level keeps its place."""
    return _slider_card({"lit": {"expr": "muted == 0"}}, _mute())


def ctl_stepper():
    """-/+ keys step `v` on the panel, clamped to lo..hi, and report `set`; the card's line is the server's."""
    value = _n("row", _n("label", style={"font": "label"}, text=VALUE, text_align="end"), _unit(),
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
    keys[3]["when"] = COMPACT_HIDDEN  # three 7 mm keys are what half a compact card holds
    return _tile(None, _state(), MODES, keys)


def _mode_keys():
    # written out, not a repeat: a `set` is read at the tap, where a repeat's `i` is not bound
    return [_key(f"m{k}", {"set": {"mode": k}, "emit": "mode"}, _glyph({"param": f"m{k}"}),
                 checked={"expr": f"mode == {k}"}) for k in range(4)]


# off, heat, cool, fan only
MODES = {"lit": {"expr": "mode > 0"},
         **dict(zip(("m0", "m1", "m2", "m3"), (ICON["power"], ICON["heat"], ICON["cool"], ICON["fan"])))}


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
    "keys_cover": (("up", "open", None), ("stop", "stop", None), ("down", "close", None)),
    "keys_media": (("prev", "previous", None), ("play", "play_pause", "pause"), ("next", "next", None)),
    "keys_vacuum": (("play", "start_pause", "pause"), ("x", "stop", None), ("home", "dock", None)),
    "keys_timer": (("play", "start_pause", "pause"), ("x", "cancel", None)),
}


def _panel(*children, **props):
    return _n("col", *children, cls="panel", width="fill", **props)


def _card_col(*children, **props):
    """A card's page: its bar and its blocks, one under another."""
    return _n("col", *children, width="fill", height="fill", gap="2mm", **props)


def _bar_card(*blocks, params=None, **col):
    """A card page's component: the top bar with the back key, then `blocks` one under another."""
    params = {"tone": "accent", **(params or {})}
    return _card(_card_col(_bar(), *blocks, **col), **params)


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
    return _line(_glyph(ICON[icon]), _slider(**slider))


def _cover(top):
    return _tall(_reading(), SLIDER, top, _marked("blinds", **TILT))


def tall_cover_keys():
    """buttons_tilt: open, stop and close, and under them the slats' tilt."""
    return _cover(_line(*_key_row(KEYS["keys_cover"]), justify="center"))


def tall_cover_sliders():
    """position_tilt: the position and, under it, the slats' tilt."""
    return _cover(_marked("cover"))


def _setpoint(font="title", value=VALUE, **label):
    return _n("row", _n("label", style={"font": font}, text=value, text_align="end", **label), _unit(), gap="0.3mm",
              align="center")


# The weather now: a server reading in whole degrees, two digits reserved; colder than -9 widens it.
OUTSIDE = {"value": {"$": "v", "step": 1}, "reserve": "88"}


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
    rows = _panel(_line(_n("label", text="Fan", width="12mm"), *_segments("fan", "fan", ("Auto", "Low", "High"))),
                  _line(_n("label", text="Swing", width="12mm"), *_segments("swing", "swing", ("Off", "On"))))
    root = _card_col(_bar(_power()), _n("label", cls="note", text={"$": "state"}), setpoint,
                     _line(*_mode_keys(), justify="space_between"), rows, scroll="y")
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
                 _title({"param": "name"}, width="fill"), *keys)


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
    return _card(root, tone="heat", unit="%", lo=0, hi=100, step=1)


WHITE = {"background_color": "#ffa757", "gradient_to": "#dbe8ff", "border_radius": "1mm"}


def light_colour():
    """A light's colour card: brightness, hue and white, and keys to its effects and its lamps."""
    rows = _panel(_marked("light"),
                  _line(_n("label", text="Hue", width="12mm"),
                        _slider(key="hue", node_id="hue", lo=0, hi=360, step=1, verb="hue", paint=_rainbow())),
                  _line(_n("label", text="White", width="12mm"),
                        _slider(key="k", node_id="white", lo=2200, hi=6500, step=100, verb="kelvin",
                                paint=_n("box", width="fill", height="fill", style=WHITE))))
    effects = _key("effects", {"nav": {"param": "effects"}}, _glyph(ICON["dots"]))
    lamps = _key("lamps", {"nav": {"param": "lamps"}}, _glyph(ICON["list"]))
    root = _n("col", _bar(effects, lamps, _power()), rows, width="fill", gap="2mm")
    return _card(root, effects=None, lamps=None, **{**SLIDER, "tone": "heat"})


def effects_card():
    """A light's effects: a row per list the lamp offers, each opening the picker, and its speed and intensity."""
    rows = [_n("row", _n("label", text=title, width="18mm"), _n("label", cls="note", text={"$": key}),
               _glyph(ICON["right"]), id=key, width="fill", gap="2mm", align="center",
               min_height="7mm", on={"tap": {"set": {"/pick.open": 1, "/pick.list": k}, "emit": "pick"}},
               style={"states": PRESSED})
            for k, (title, key) in enumerate((("Effect", "effect"), ("Palette", "palette"), ("Preset", "preset")))]
    sliders = [_line(_n("label", text=title, width="18mm"),
                     _slider(key=key, node_id=key, lo=0, hi=255, step=1, verb=key)) for title, key in
               (("Speed", "speed"), ("Intensity", "intensity"))]
    return _bar_card(_panel(*rows), _panel(*sliders), scroll="y")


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
    # a stated height: in a grid, a card that hugs images measures short (#1110)
    root = _panel(_line(*_head(_reading()), more, _power()), _slider(), hue,
                  height={"expr": "more == 1 ? 31mm : 22mm"})
    return _comp(root, **{**PARAMS, **SLIDER})


def forecast_tile():
    """A weather card a double cell wide: the weather now, then a column per day, today on a pale pill."""
    day = _n("col", _n("label", cls="note", width="hug", text={"$": "day"}), _glyph({"$": "glyph"}),
             _n("label", width="hug", text={"$": "range"}, style={"font": "caption"}), align="center", gap=0,
             width="fill", cls=[{"expr": "i == 0", "then": "today"}])
    days = _n("repeat", day, count=4, binding={"day": {"$": "days"}, "glyph": {"$": "glyphs"}, "range": {"$": "ranges"}})
    now = _n("col", _n("label", cls="name", width="hug", text={"param": "name"}), _setpoint(**OUTSIDE),
             _n("label", cls="note", text={"$": "state"}), width="hug", gap=0)
    head = _n("row", _n("row", _glyph({"param": "icon"}, "bg"), cls="ico", checked=True, style=LIT), now, gap="1.5mm",
              align="center")
    # the days beside the weather now, or on a compact panel under it (forecast_tile.h's `side` and `stacked`)
    root = _n("row", head, _n("row", days, width="fill", height="14mm", gap="1mm"), cls="tile", on={"tap": "more"},
              height="18mm",
              when={"compact": {"type": "col", "height": "28mm", "align": "start"}})
    return _comp(root, name=None, icon=None, tone="warn", unit="°C")


def weather_card():
    """The weather card: now and the next hours, then a row per day with its range on one scale for the week."""
    hour = _n("col", _n("label", cls="note", width="hug", text={"$": "at"}), _glyph({"$": "glyph"}),
              _n("label", width="hug", text={"$": "temp"}, style={"font": "caption"}), align="center", gap=0, width="fill")
    hours = _n("row", _n("repeat", hour, count=6, binding={"at": {"$": "hours"}, "glyph": {"$": "hour_glyphs"},
                                                          "temp": {"$": "hour_temps"}}), width="fill")
    # the bar spans lo..hi of the week's lo_week..hi_week, as percent of its lane
    span = "(hi - lo) * 100 / (hi_week - lo_week)"
    mid = "((lo + hi) / 2 - lo_week) * 100 / (hi_week - lo_week)"
    bar = _n("box", width={"expr": f"{span} * 1%"}, height="2mm", at={"x": {"expr": mid}, "y": 50},
             style={"background_color": "warn", "border_radius": "1mm"})
    row = _line(_n("label", text={"$": "day"}, width="12mm"), _glyph({"$": "glyph"}),
                _n("label", cls="note", width="8mm", text={"$": "low"}),
                _n("box", bar, width="fill", height="4mm", style=TRACK),
                _n("label", width="8mm", text={"$": "high"}, style={"font": "label"}))
    days = _n("repeat", row, count=5, binding={k: {"$": v} for k, v in (
        ("day", "days"), ("glyph", "glyphs"), ("low", "lows"), ("high", "highs"), ("lo", "lo"), ("hi", "hi"))})
    now = _n("row", _n("row", _glyph(ICON["weather"], "bg"), cls="ico", checked=True, style=LIT),
             _setpoint("numeral", **OUTSIDE), _n("label", cls="note", text={"$": "state"}), gap="2mm", align="center")
    return _bar_card(_panel(now, hours), _panel(days), scroll="y",
                     params={"tone": "warn", "unit": "°C", "lo_week": 0, "hi_week": 30})


def _picture(key, alt, **props):
    """A picture the server serves, bound to `key` as PLG-95's rotating link is: an `https` link on a panel,
    a sample inline image in the gallery; cropped to fill its box."""
    return _n("image", src={"$": key}, alt=alt, fit="cover", radius="2mm", **{"width": "fill", "height": "fill",
                                                                             **props})


def media_card():
    """Now playing: the album art, the title and artist, the progress, previous/play/next and the volume."""
    progress = _n("box", _n("box", height="fill", width={"expr": "pos * 100 / dur * 1%"},
                            style={"background_color": {"param": "tone"}, "border_radius": "1mm"}),
                  width="fill", height="1.5mm", style=TRACK)
    times = _line(_n("label", cls="note", width="hug", text={"$": "elapsed"}), _n("spacer"),
                  _n("label", cls="note", width="hug", text={"$": "total"}))
    texts = _n("col", _n("label", text={"$": "title"}, style={"font": "title"}),
               _n("label", cls="note", text={"$": "artist"}), progress, times,
               _line(*_key_row(KEYS["keys_media"]), justify="center"), _line(_mute(), _slider()),
               width="fill", height="hug", gap="2mm")
    art = _n("col", _picture("art", "Album art"), width="40%", height="fill", when=COMPACT_HIDDEN)
    body = _n("row", art, texts, width="fill", height="fill", gap="3mm", when=COMPACT_HUG)
    # scrolls on a compact panel, where the art gives way and the rest is still taller than the glass
    return _bar_card(body, scroll="y", params=SLIDER)


def camera_view():
    """A camera full screen: the picture, its name and when it was taken; a tap asks for a new one."""
    stamp = _n("label", at=[50, 92], text={"$": "stamp"},
               style={"font": "caption", "background_color": "surface_1", "background_opacity": 80, "padding": "0.5mm"})
    frame = _n("box", _picture("cam", {"param": "name"}, at=[50, 50], width="100%", height="100%"), stamp,
               id="frame", on={"tap": "refresh"}, width="fill", height="fill",
               style={"border_radius": "2mm", "states": PRESSED})
    return _bar_card(frame)


def history_view():
    """A day of a sensor in 16 readings: a bar each, a finger reading any of them, and the on/off timeline under."""
    # a bar stands on the floor: its centre is half its height up
    height = "(v - lo) * 90 / (hi - lo) + 2"
    bars = _n("shapes", _n("repeat", _n("box", width="4%", height={"expr": f"({height}) * 1%"},
                                         at={"x": {"expr": "i * 6.25 + 3"}, "y": {"expr": f"100 - ({height}) / 2"}},
                                         cls=["bar", {"expr": "i == hour", "then": "now"}]),
                           count=16, binding={"v": {"$": "values"}}), width="fill", height="fill")
    cursor = _n("box", width=2, height="fill", at={"x": {"expr": "hour * 6.25 + 3"}, "y": 50},
                style={"background_color": "fg"})
    chart = _n("box", bars, cursor, id="chart", width="fill", height="fill",
               drag={"x": {"set": "hour", "min": 0, "max": 15, "step": 1}}, on={"drag_end": "hour"})
    reading = _n("repeat", _n("label", text={"$": "txt"}, hidden={"expr": "i != hour"}, style={"font": "title"}),
                 count=16, binding={"txt": {"$": "readings"}})
    runs = _n("row", _n("repeat", _n("box", height="fill", width={"expr": "run * 1%"},
                                     cls=["run", {"expr": "lit == 1", "then": "lit"}]),
                        count=6, binding={"run": {"$": "runs"}, "lit": {"$": "run_on"}}), width="fill", height="3mm", gap=0)
    readout = _line(_n("col", reading, width="fill"), _n("label", cls="note", width="hug", text={"$": "span"}),
                    height="9mm")
    return _bar_card(readout, _panel(chart, runs, height="fill"), params={"lo": 0, "hi": 100})


def lock_card():
    """A lock's card: green while locked, red while not, and lock, unlock and open keys that say so on the panel."""
    face = _n("row", *_swap("locked", ICON["unlock"], ICON["lock"], tint="bg"), id="face", width="24mm",
              height="24mm", align="center", justify="center",
              cls=[{"expr": "locked == 1", "then": "safe", "else": "open"}], style={"border_radius": "12mm"})
    keys = [_n("row", _n("label", text=title), cls="seg", id=verb, grow=1,
               on={"tap": {"set": {"locked": value}, "emit": verb}} if value is not None else {"tap": verb})
            for title, verb, value in (("Lock", "lock", 1), ("Unlock", "unlock", 0), ("Open", "open", None))]
    return _bar_card(_n("col", face, _n("label", cls="note", width="hug", text={"$": "state"}), width="fill",
                        align="center", gap="2mm"), _line(*keys), scroll="y")


def _digit(d):
    # a seventh digit is dropped, as the code has six places on the panel
    return _n("row", _n("label", text=str(d)), cls="seg", id=f"d{d}", height="fill",
              on={"tap": {"set": {"code": {"expr": f"len < 6 ? code * 10 + {d} : code"},
                                  "len": {"expr": "min(len + 1, 6)"}}}})


def alarm_keypad():
    """An alarm panel's card: the mode to arm, the code as dots, digits, clear and enter."""
    modes = _segments("want", "mode", ("Off", "Home", "Away", "Night"))
    dots = _n("shapes", _n("repeat", _n("box", width="10%", height="60%", at={"x": {"expr": "i * 16 + 10"}, "y": 50},
                                        cls=["dot", {"expr": "i < len", "then": "lit"}]), count=6),
              width="40mm", height="5mm")
    clear = _n("row", _glyph(ICON["x"]), cls="seg", id="clear", height="fill",
               on={"tap": {"set": {"code": 0, "len": 0}}})
    # the code reaches the server once, as `sent`, and the panel forgets it
    enter = _n("row", _glyph(ICON["check"]), cls="seg", id="enter", height="fill",
               on={"tap": {"set": {"sent": {"expr": "code"}, "target": {"expr": "want"}, "code": 0, "len": 0},
                           "emit": "submit"}})
    # four rows of 7 mm keys at least: on a compact panel the card scrolls rather than squeezing them
    pad = _n("row", *[_digit(d) for d in range(1, 10)], clear, _digit(0), enter, id="pad", width="fill",
             height="fill", min_height="35mm", columns=3, gap="2mm")
    # the state beside the dots, not over them: a column of the two resizes wrong in a resident renderer
    return _bar_card(_line(*modes), _line(_n("label", cls="note", text={"$": "state"}), dots), pad, scroll="y")


def header_bar():
    """The bar above the tiles: the screen's name, then what the server put there, one chip each."""
    chip = _n("row", _glyph({"$": "glyph"}), _n("label", text={"$": "text"}, width="hug"),
              cls="chip")
    chips = _n("row", _n("repeat", chip, count=8, binding={"glyph": {"$": "glyphs"}, "text": {"$": "texts"}}),
               id="chips", width="fill", gap="2mm", scroll="x")
    bell = _key("ring", {"set": {"/alert.up": 1}, "emit": "ring"}, _glyph(ICON["bell"]))
    root = _line(_n("label", text={"param": "name"}, width="hug", style={"font": "title"}), chips, bell)
    return _comp(root, name=None)


def alert():
    """What an automation puts over the whole screen: a glyph, a title, a message and the key that closes it."""
    ok = _n("row", _n("label", text="OK"), cls="seg", id="ok", width="fill",
            on={"tap": {"set": {"up": 0}, "emit": "ack"}})
    return _comp(_n("col", _glyph(ICON["warning"], tint="warn"),
                    _title({"$": "title"}), _n("label", cls="note", text={"$": "message"}, max_lines=3), ok,
                    width="fill", gap="2mm",
                    align="center"))


def _setting(title, *control):
    return _line(_n("label", text=title, width="fill"), *control, min_height="8mm")


def settings_screen():
    """The screen's own settings: brightness, dark mode, the page keys, going back to page 1, and a restart
    that asks for a second tap."""
    dark = _switch("dark", {"states": {**LIT["states"], **PRESSED}}, height="7mm", id="dark",
                   on={"tap": {"set": {"dark": {"expr": "1 - dark"}}, "emit": "dark"}})
    back_after = [_set_key("minus", "home_s", "clamp(home_s - 30, 0, 600)", "home_s"),
                  _n("label", text={"$": "home_s"}, width="10mm", style={"text_align": "center"}),
                  _set_key("plus", "home_s", "clamp(home_s + 30, 0, 600)", "home_s")]
    arm = _n("row", _n("label", text="Restart"), cls="seg", id="arm", width="30mm",
             hidden={"expr": "armed"}, on={"tap": {"set": {"armed": 1}}})
    confirm = _n("row", _n("label", text="Tap again"), cls="seg", id="restart", width="30mm", checked=True,
                 hidden={"expr": "armed == 0"}, on={"tap": {"set": {"armed": 0}, "emit": "restart"}})
    rows = _panel(_setting("Brightness", _slider(key="light", node_id="light", lo=5, hi=100, step=5, verb="light")),
                  _setting("Dark mode", dark), _setting("Back to page 1 after (s)", *back_after),
                  _setting("Screen", _n("label", cls="note", width="hug", text={"$": "screen"})),
                  _setting("Address", _n("label", cls="note", width="hug", text={"$": "address"})),
                  _setting("", arm, confirm))
    return _bar_card(rows, scroll="y")


COMPONENTS = {f.__name__: f for f in (tile, tile_run, tile_info, tile_picture, tile_nav, ctl_switch, ctl_slider,
                                       ctl_volume, ctl_stepper, ctl_select, ctl_modes, ctl_run, tall_cover_keys,
                                       tall_cover_sliders, tall_climate, climate_card, light_card, light_colour,
                                       effects_card, picker, lamp, forecast_tile, weather_card, media_card,
                                       camera_view, history_view, lock_card, alarm_keypad, header_bar, alert,
                                       settings_screen)}
COMPONENTS.update({name: (lambda spec=spec: _keys(*spec)) for name, spec in KEYS.items()})


def _doc(doc_id, components, content, padding, layers=()):
    body = _n("col", content, padding=padding, width="fill", height="fill")
    classes = _used(CLASSES, [components, content, list(layers)])
    doc = dict(lumilang=1, id=doc_id, components=components, classes=classes, root=body)
    return {**doc, "layers": list(layers)} if layers else doc


def card_page(doc_id, components, *cards, layers=()):
    """A page of one card, or two side by side on a wide panel, as a tap or a hold opens it over the tiles."""
    content = cards[0] if len(cards) == 1 else _n("row", *cards, id="cards", gap="3mm", height="fill", width="fill",
                                                   when={"compact": {"type": "col", "scroll": "y"}})
    return _doc(doc_id, components, content, "2mm", layers)


def _used(classes, drawn):
    """The classes nodes in `drawn` share. A class one node names as its only class becomes that node's `style`
    (UI-52): check_examples refuses a page carrying it, or one nothing names."""
    uses = _class_refs(drawn)
    for name, nodes in uses.items():
        if len(nodes) == 1 and nodes[0] and nodes[0]["class"] == name:
            node = nodes.pop()
            del node["class"]
            node["style"] = _merged(classes[name], node.get("style", {}))
    return {k: v for k, v in classes.items() if uses.get(k)}


def _dicts(tree):
    """Every dict in `tree`, depth first."""
    if isinstance(tree, dict):
        yield tree
        tree = list(tree.values())
    for part in tree if isinstance(tree, list) else ():
        yield from _dicts(part)


def _class_refs(drawn):
    """{class: [each node naming it plainly]}; a name a condition picks counts as a use by no node (None)."""
    uses = {}
    for node in _dicts(drawn):
        ref = node.get("class")
        for r in [ref] if isinstance(ref, (str, dict)) else ref or []:
            picks = [r] if isinstance(r, str) else [r.get(k) for k in ("then", "else") if isinstance(r.get(k), str)]
            for name in picks:
                uses.setdefault(name, []).append(node if isinstance(r, str) else None)
    return uses


def _merged(base, over):
    """`over` on top of `base`, a state's look merged rather than replaced."""
    states = {k: {**base.get("states", {}).get(k, {}), **v} for k, v in over.get("states", {}).items()}
    return {**base, **over, **({"states": {**base.get("states", {}), **states}} if "states" in base or states else {})}


def page(doc_id, components, children, columns=(2, 3, 4), header=None, layers=()):
    """A gallery page: one scrolling grid, `columns` across on a compact, regular and wide panel, under `header`."""
    compact, regular, wide = columns
    grid = {"type": "row", "id": "grid", "width": "fill", "height": "fill", "columns": compact, "gap": "2mm",
            "scroll": "y", "children": children,
            "when": {"regular": {"columns": regular}, "wide": {"columns": wide}}}
    content = _n("col", header, grid, width="fill", height="fill", gap="2mm") if header else grid
    return _doc(doc_id, components, content, "1.5mm", layers)

