"""The ha_widgets gallery pages: which entities each shows, and the state they open on.

`ha_widgets` and `ha_widgets_readings` are the standard tile for
the 26 Home Assistant tile domains; `_sliders`, `_keys` and `_media` its double-width cards
with the control variants of core.py's CONTROLS; `_tall` the two-row ones;
the other pages its cards, views, header bar and settings (UI-58). A grid
page ends in the `screen` domain's `tile_nav` to another, a card page has a
back key. A page holds what LVGL's pool does, measured. A page's
generate.py names it.
"""
import base64
import struct
import sys
from pathlib import Path
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[3])
sys.path.insert(0, str(ROOT / "tools"))
from lumilangvalues import calc, pick, read  # noqa: E402


# The entities' Material Design Icons by Home Assistant's own names (UI-63), each in panel/main/images/mdi.txt
ICON = {
    "light": "mdi:lightbulb", "switch": "mdi:toggle-switch-variant", "input_boolean": "mdi:toggle-switch-outline",
    "fan": "mdi:fan", "climate": "mdi:thermostat", "media_player": "mdi:television", "lock": "mdi:lock",
    "vacuum": "mdi:robot-vacuum", "cover": "mdi:garage", "scene": "mdi:palette", "script": "mdi:script-text",
    "button": "mdi:gesture-tap-button", "humidity": "mdi:water-percent", "window": "mdi:window-open",
    "select": "mdi:format-list-bulleted", "number": "mdi:ray-vertex", "weather": "mdi:weather-partly-cloudy",
    "sun": "mdi:weather-sunny", "timer": "mdi:timer-outline", "person": "mdi:account", "alarm": "mdi:shield-home",
    "camera": "mdi:video", "image": "mdi:image", "blinds": "mdi:blinds-horizontal", "boiler": "mdi:water-boiler",
    "speaker": "mdi:speaker", "awning": "mdi:awning-outline", "rain": "mdi:weather-rainy",
    "night": "mdi:weather-night", "gate": "mdi:gate", "away": "mdi:account-arrow-right",
    "zone": "mdi:map-marker-radius", "counter": "mdi:counter", "event": "mdi:eye-check",
    "datetime": "mdi:calendar-clock", "text": "mdi:form-textbox", "humidifier": "mdi:air-humidifier",
}


USE = {"ha": "ha@4"}


def _doc(doc_id, content, padding, layers=()):
    """A page: `content` padded, every component from the `ha` library (FMT-5)."""
    body = _n("col", content, padding=padding, width="fill", height="fill")
    doc = dict(lumilang=1, id=doc_id, use=USE, root=body)
    return {**doc, "layers": list(layers)} if layers else doc


def _n(kind, *children, cls=None, **props):
    """One node: `cls` is its class, the positional arguments its children."""
    node = {"type": kind, **({"class": cls} if cls else {}), **props}
    if children:
        node["children"] = list(children)
    return node


def card_page(doc_id, *cards, layers=()):
    """A page of one card, or two side by side on a wide panel, as a tap opens it over the tiles.

    Stacked, scrolling, below `wide`: two cards on a 74 mm 3.5" panel leave a forecast's cells narrower than a glyph.
    """
    content = cards[0] if len(cards) == 1 else _n("col", *cards, id="cards", gap="3mm", height="fill", width="fill",
                                                   scroll="y", when={"wide": {"type": "row", "scroll": "none"}})
    return _doc(doc_id, content, "2mm", layers)


def page(doc_id, children, columns=(2, 3, 4), header=None, layers=()):
    """A gallery page: one scrolling grid, `columns` across on a compact, regular and wide panel, under `header`.

    One across on a round panel: a 1.28" or 1.43" disc is 20-25 mm across, and a tile's 6.5 mm icon needs half of it.
    """
    compact, regular, wide = columns
    grid = {"type": "row", "id": "grid", "width": "fill", "height": "fill", "columns": compact, "gap": "2mm",
            "scroll": "y", "children": children,
            "when": {"round": {"columns": 1}, "regular": {"columns": regular}, "wide": {"columns": wide}}}
    content = _n("col", header, grid, width="fill", height="fill", gap="2mm") if header else grid
    return _doc(doc_id, content, "1.5mm", layers)


def sample(kind, w, h):
    """A made-up picture as an inline LVGL RGB565 image, what a server would send for a camera, a floor plan
    or album art; a real panel gets an `https` link in the same key (PLG-95)."""
    px = []
    for y in range(h):
        for x in range(w):
            if kind == "porch":  # sky, a lawn, a door
                c = (90 + y * 2, 140 + y, 200) if y < h * 0.55 else (70, 120 + (x * 7 + y * 3) % 30, 60)
                c = (120, 70, 40) if w * 0.4 < x < w * 0.6 and h * 0.3 < y < h * 0.85 else c
            elif kind == "plan":  # walls on paper
                wall = x in (2, w - 3, w // 2) or y in (2, h - 3, h // 2)
                c = (60, 60, 70) if wall and not (w // 2 - 3 < y < w // 2 + 3 and x == w // 2) else (235, 232, 222)
            else:  # album art: a blue ramp with a pale disc
                disc = (x - w / 2) ** 2 + (y - h / 2) ** 2 < (w / 4) ** 2
                c = (220, 225, 240) if disc else (20 + x * 2, 40 + y * 2, 120 + x)
            red, green, blue = (min(255, int(v)) for v in c)
            px.append(red // 8 * 2048 + green // 4 * 32 + blue // 8)
    # LVGL's 12-byte image header (magic, RGB565, flags, w, h, stride), then the pixels little-endian
    head = struct.pack("<BBHHHHH", 0x19, 0x12, 0, w, h, w * 2, 0)
    return {"data": base64.b64encode(head + struct.pack(f"<{len(px)}H", *px)).decode()}


# Double-width cards one a row below `wide`: two on a 74 mm 3.5" panel leave a card's name no room.
TILES, CARDS = (2, 3, 4), (1, 1, 2)
# the scene, script and buttons both a tile page and a card page show
RUN = {"movie.state": "Scene", "night.state": "Script", "restart.state": "Press", "doorbell.state": "Press"}

def note(node_id, on, off="Off"):
    """A tile's note in the consumer's words: `on` while it is on, else `off`."""
    return {"note": pick(calc(f"{node_id}.on == 1"), on, off)}


# the first page's tiles and state, which the header page shows again; the kitchen light wears Home Assistant's own
# lit look (a 20 % circle, the glyph in the tone), the guest switch a name on two lines
ACTIONS = [
    ("light", "kitchen", "tile", "Kitchen", "light", "heat", {**note("kitchen", "64 %"), "lit_fill": 20, "lit_icon": "heat"}),
    ("switch", "coffee", "tile", "Coffee maker", "switch", "accent", {}),
    ("scene", "movie", "tile_run", "Movie night", "scene", "accent", {}),
    ("input_boolean", "guests", "tile", "Guest mode for the long weekend", "input_boolean", "accent", {"lines": 2}),
    ("fan", "fan", "tile", "Ceiling fan", "fan", "cool", {**note("fan", "Speed 2"), "spin": 1}),
    ("climate", "living", "tile", "Living room", "climate", "heat",
     note("living", "Heat 21.5 °C", "Off 19.8 °C")),
    ("media_player", "tv", "tile", "Television", "media_player", "accent", note("tv", "Playing")),
    ("lock", "front", "tile", "Front door", "lock", "ok", note("front", "Locked", "Unlocked")),
    ("vacuum", "robot", "tile", "Robot", "vacuum", "accent", note("robot", "Cleaning", "Docked")),
    ("cover", "garage", "tile", "Garage", "cover", "cool", note("garage", "Open", "Closed")),
    ("script", "night", "tile_run", "Good night", "script", "accent", {}),
    ("button", "restart", "tile_run", "Restart router", "button", "accent", {}),
    ("input_button", "doorbell", "tile_run", "Ring chime", "button", "accent", {}),
]
ACTION_STATE = {
    "kitchen.on": 1, "coffee.on": 0, "guests.on": 1, "fan.on": 1, "living.on": 1, "tv.on": 0,
    "front.on": 1, "robot.on": 0, "garage.on": 0, **RUN,
}

# per page: (domain, id, component, name, icon, tone, extra params) rows, the nav tile, the opening state, columns
PAGES = {
    "ha_widgets": (ACTIONS, ("more", "Readings", "ha_widgets_readings"), ACTION_STATE, TILES),
    "ha_widgets_readings": ([
        ("sensor", "humid", "tile_info", "Humidity", "humidity", "cool", {"act": {}}),
        ("binary_sensor", "window", "tile_info", "Window", "window", "danger", {}),
        ("select", "washer", "tile_info", "Washer", "select", "accent", {}),
        ("input_select", "mode", "tile_info", "House mode", "select", "accent", {}),
        ("number", "target", "tile_info", "Target humidity", "humidity", "accent", {}),
        ("input_number", "wake", "tile_info", "Wake-up light", "number", "accent", {}),
        ("weather", "weather", "tile_info", "Weather", "weather", "warn", {}),
        ("sun", "sun", "tile_info", "Sun", "sun", "warn", {}),
        ("timer", "oven", "tile_info", "Oven timer", "timer", "warn", {}),
        ("person", "anna", "tile_info", "Anna", "person", "ok", {}),
        ("alarm_control_panel", "alarm", "tile_info", "Alarm", "alarm", "ok", {}),
        ("camera", "porch", "tile_picture", "Porch camera", "camera", "accent", {}),
        ("image", "map", "tile_picture", "Floor plan", "image", "accent", {}),
    ], ("more", "Sliders", "ha_widgets_sliders"), {
        "humid.on": 0, "humid.state": "48 %", "window.on": 1, "window.state": "Open",
        "washer.on": 0, "washer.state": "Cotton 40", "mode.on": 0, "mode.state": "Home",
        "target.on": 0, "target.state": "45 %", "wake.on": 0, "wake.state": "20 min",
        "weather.on": 1, "weather.state": "Sunny 18 °C", "sun.on": 1, "sun.state": "Sets 20:41",
        "oven.on": 0, "oven.state": "4:32 left", "anna.on": 1, "anna.state": "Home",
        "alarm.on": 1, "alarm.state": "Armed home", "porch.picture": sample("porch", 64, 48),
        "map.picture": sample("plan", 48, 36),
    }, TILES),
    "ha_widgets_sliders": ([
        ("light", "kitchen", "ctl_slider", "Kitchen", "light", "heat", {}),
        ("switch", "coffee", "ctl_switch", "Coffee maker", "switch", "accent", {}),
        ("input_boolean", "guests", "ctl_switch", "Guest mode", "input_boolean", "accent", {}),
        ("light", "hall", "ctl_switch", "Hall", "light", "heat", {}),
        ("fan", "fan", "ctl_switch", "Ceiling fan", "fan", "cool", {}),
        ("fan", "bedfan", "ctl_slider", "Bedroom fan", "fan", "cool", {"step": 25}),
        ("cover", "garage", "ctl_slider", "Garage", "cover", "cool", {}),
        ("cover", "office", "ctl_slider", "Office slats", "blinds", "cool", {}),
        ("number", "target", "ctl_slider", "Target humidity", "humidity", "accent", {"lo": 30, "hi": 70, "step": 5}),
        ("input_number", "wake", "ctl_slider", "Wake-up light", "number", "accent",
         {"lo": 5, "hi": 60, "step": 5, "unit": "min"}),
    ], ("more", "Keys", "ha_widgets_keys"), {
        "coffee.on": 0, "guests.on": 1, "hall.on": 1, "fan.on": 0, "kitchen.v": 64, "bedfan.v": 50,
        "garage.v": 30, "office.v": 45, "target.v": 45, "wake.v": 20,
    }, CARDS),
    "ha_widgets_keys": ([
        ("climate", "living", "ctl_stepper", "Living room", "climate", "heat",
         {"lo": 7, "hi": 30, "step": 0.5, "unit": "°C"}),
        ("select", "washer", "ctl_select", "Washer", "select", "accent", {}),
        ("number", "boiler", "ctl_stepper", "Hot water", "boiler", "heat", {"lo": 40, "hi": 65, "unit": "°C"}),
        ("input_number", "snooze", "ctl_stepper", "Snooze", "number", "accent",
         {"lo": 5, "hi": 30, "step": 5, "unit": "min"}),
        ("input_select", "mode", "ctl_select", "House mode", "select", "accent", {}),
        ("vacuum", "robot", "keys_vacuum", "Robot", "vacuum", "accent", {"on_txt": "Cleaning", "off_txt": "Docked"}),
        ("cover", "gate", "keys_cover", "Gate", "gate", "cool", {}),
        ("timer", "oven", "keys_timer", "Oven timer", "timer", "warn", {"on_txt": "Running", "off_txt": "4:32 left"}),
    ], ("more", "Media", "ha_widgets_media"), {
        "living.v": 21.5, "living.state": "Heating", "boiler.v": 55, "boiler.state": "Hot water",
        "snooze.v": 10, "snooze.state": "Snooze", "washer.sel": 0,
        "washer.options": ["Cotton", "Synthetics", "Wool", "Quick"], "mode.sel": 0,
        "mode.options": ["Home", "Away", "Night", "Vacation"], "robot.on": 0, "gate.on": 0, "gate.moving": 0, "gate.state": "Closed", "oven.on": 0,
    }, CARDS),
    "ha_widgets_media": ([
        ("media_player", "tv", "ctl_volume", "Television", "media_player", "accent", {}),
        ("climate", "study", "ctl_modes", "Study", "climate", "heat", {}),
        ("media_player", "speaker", "keys_media", "Kitchen speaker", "speaker", "accent",
         {"on_txt": "Playing", "off_txt": "Paused"}),
        *[(d, i, "ctl_run", n, g, t, e) for d, i, c, n, g, t, e in ACTIONS if c == "tile_run"],
    ], ("more", "Tall cards", "ha_widgets_tall"), {
        "tv.v": 35, "tv.muted": 0, "speaker.on": 1, "study.mode": 1, "study.state": "Heat", **RUN,
    }, CARDS),
    "ha_widgets_tall": ([
        ("cover", "blind", "tall_cover_keys", "Living blind", "blinds", "cool", {}),
        ("climate", "living", "tall_climate", "Living room", "climate", "heat", {"card": "ha_widgets_climate"}),
        ("cover", "awning", "tall_cover_sliders", "Awning", "awning", "cool", {}),
    ], ("more", "Lights", "ha_widgets_light"), {
        "living.v": 21.5, "living.mode": 1, "living.state": "Heating", "blind.v": 60, "blind.t": 45,
        "blind.on": 0, "awning.v": 30, "awning.t": 50,
    }, CARDS),
    "ha_widgets_climate": ([
        ("climate", "living", "climate_card", "Living room", None, None, {"back": "ha_widgets_tall"}),
    ], None, {
        "living.v": 21.5, "living.mode": 1, "living.on": 1, "living.state": "Heating, 19.8 °C now",
        "living.fan": 0, "living.swing": 0,
    }, None),
    "ha_widgets_light": ([
        ("light", "desk", "light_card", "Desk lamp", None, None, {"back": "ha_widgets_tall"}),
        ("light", "strip", "light_colour", "LED strip", None, None,
         {"back": "ha_widgets_tall", "effects": "ha_widgets_effects", "lamps": "ha_widgets_group"}),
    ], None, {
        "desk.v": 64, "desk.on": 1, "desk.state": "Brightness", "strip.v": 80, "strip.hue": 30, "strip.k": 3000,
        "strip.on": 1,
    }, None),
    "ha_widgets_effects": ([
        ("light", "strip", "effects_card", "LED strip", None, None, {"back": "ha_widgets_light"}),
    ], None, {
        "strip.effect": "Rainbow", "strip.palette": "Party", "strip.preset": "Evening", "strip.speed": 128,
        "strip.intensity": 200, "pick.open": 0, "pick.list": 0, "pick.sel": 3, "pick.title": "Effect",
        **{f"pick.n{k}": n for k, n in enumerate(("Solid", "Blink", "Breathe", "Rainbow", "Fireworks", "Twinkle"))},
    }, None),
    "ha_widgets_group": ([
        ("light", "left", "lamp", "Left", "light", "heat", {}),
        ("light", "right", "lamp", "Right", "light", "heat", {}),
        ("light", "hall", "lamp", "Hall", "light", "heat", {}),
        ("light", "stairs", "lamp", "Stairs", "light", "heat", {}),
    ], ("more", "Actions", "ha_widgets"), {
        "left.v": 70, "left.on": 1, "left.more": 1, "left.hue": 40, "right.v": 40, "right.on": 1, "right.more": 0, "right.hue": 200,
        "hall.v": 0, "hall.on": 0, "hall.more": 0, "hall.hue": 0, "stairs.v": 25, "stairs.on": 1,
        "stairs.more": 0, "stairs.hue": 120,
    }, CARDS),
    "ha_widgets_weather": ([
        ("weather", "here", "forecast_tile", "Home", "weather", "warn", {}),
        ("weather", "wx", "weather_card", "Weather", None, None, {"back": "ha_widgets_readings"}),
    ], None, {
        "here.v": 18, "here.state": "Partly cloudy", "here.days": ["Today", "Tue", "Wed", "Thu"],
        "here.glyphs": [ICON["weather"], ICON["rain"], ICON["sun"], ICON["weather"]], "here.ranges": ["18° 9°", "14° 8°", "21° 11°", "19° 10°"],
        "wx.v": 18, "wx.state": "Partly cloudy, feels like 16 °C",
        "wx.hours": ["13:00", "14:00", "15:00", "16:00", "17:00", "18:00"],
        "wx.hour_glyphs": [ICON["weather"], ICON["weather"], ICON["sun"], ICON["sun"], ICON["weather"], ICON["night"]],
        "wx.hour_temps": ["18°", "19°", "19°", "18°", "16°", "14°"],
        "wx.days": ["Today", "Tue", "Wed", "Thu", "Fri"], "wx.glyphs": [ICON["weather"], ICON["rain"], ICON["sun"], ICON["weather"], ICON["rain"]],
        "wx.lows": ["9°", "8°", "11°", "10°", "7°"], "wx.highs": ["18°", "14°", "21°", "19°", "16°"],
        "wx.lo": [9, 8, 11, 10, 7], "wx.hi": [18, 14, 21, 19, 16],
    }, None),
    "ha_widgets_nowplaying": ([
        ("media_player", "tv", "media_card", "Living room TV", None, None, {"back": "ha_widgets"}),
    ], None, {
        "tv.title": "Blue in Green", "tv.artist": "Miles Davis, Kind of Blue", "tv.pos": 124, "tv.dur": 337,
        "tv.elapsed": "2:04", "tv.duration": "5:37", "tv.art": sample("art", 48, 48), "tv.on": 1, "tv.muted": 0, "tv.v": 35,
    }, None),
    "ha_widgets_camera": ([
        ("camera", "porch", "camera_view", "Porch camera", None, None, {"back": "ha_widgets_readings"}),
    ], None, {"porch.stamp": "12:04:31", "porch.cam": sample("porch", 64, 48)}, None),
    "ha_widgets_history": ([
        ("sensor", "humid", "history_view", "Humidity", None, None, {"back": "ha_widgets_readings", "lo": 30, "hi": 70}),
    ], None, {
        "humid.values": [44, 45, 47, 50, 53, 55, 52, 49, 48, 46, 45, 47, 51, 54, 50, 48], "humid.hour": 8,
        "humid.readings": [f"{v} % at {h * 3 // 2:02d}:{h % 2 * 30:02d}" for h, v in enumerate(
            (44, 45, 47, 50, 53, 55, 52, 49, 48, 46, 45, 47, 51, 54, 50, 48))],
        "humid.span": "Last 24 h", "humid.runs": [20, 10, 30, 15, 15, 10], "humid.run_on": [0, 1, 0, 1, 0, 1],
    }, None),
    "ha_widgets_lock": ([
        ("lock", "front", "lock_card", "Front door", None, None, {"back": "ha_widgets"}),
    ], None, {"front.locked": 1, "front.busy": 0, "front.state": "Locked"}, None),
    "ha_widgets_alarm": ([
        ("alarm_control_panel", "alarm", "alarm_keypad", "Alarm", None, None, {"back": "ha_widgets_readings"}),
    ], None, {"alarm.want": 1, "alarm.code": 0, "alarm.len": 0, "alarm.triggered": 0,
                "alarm.state": "Disarmed, enter the code"}, None),
    "ha_widgets_header": (ACTIONS[:4], ("more", "Settings", "ha_widgets_settings"), {
        **{k: v for k, v in ACTION_STATE.items() if k.split(".")[0] in ("kitchen", "coffee", "movie", "guests")},
        "top.glyphs": [ICON[k] for k in ("away", "zone", "counter", "event", "datetime", "text", "boiler", "humidifier")],
        "top.texts": ["Anna away", "2 home", "Visitors 3", "Doorbell 5 min ago", "Wake 07:00", "Buy milk",
                      "Water 55 °C", "Humidifier 45 %"],
        "alert.up": 0, "alert.title": "Someone at the door", "alert.message": "The doorbell rang at 12:04.",
    }, TILES),
    "ha_widgets_settings": ([
        ("screen", "panel", "settings_screen", "Settings", None, None, {"back": "ha_widgets_header"}),
    ], None, {
        "panel.light": 80, "panel.dark": 1, "panel.home_s": 120, "panel.screen": "Hall panel",
        "panel.address": "192.0.2.164", "panel.armed": 0,
    }, None),
}

# the picker the effects card's rows open, over the page: a tap outside closes it; the alert an automation raises.
# A layer's root paints its own ground: the panel's sheet is transparent, and `bg` is the scrim's own colour, so the
# card is a surface above it. A component's root takes no inline style.
GROUND = {"background-color": "surface-2", "border-radius": "2mm"}
KEY = {"background-color": "surface-3", "border-radius": "1mm"}


def grounded(node):
    return {"type": "col", "width": "fill", "align": "start", "style": GROUND, "children": [node]}


LAYERS = {"ha_widgets_effects": [{
    "id": "picker", "anchor": "center", "dismiss": "tap-outside", "hidden": read("pick.open", eq=0),
    "on": {"dismiss": {"set": {"pick.open": 0}, "emit": "pick.dismiss"}}, "root": grounded({"type": "ha.picker", "id": "pick"})}],
    "ha_widgets_header": [{"id": "notice", "anchor": "center", "dismiss": "button", "hidden": read("alert.up", eq=0),
                           "root": grounded({"type": "ha.alert", "id": "alert"})}]}

def more_sheets(rows):
    """A demo sheet per tile whose head opens `more`: shown while `<id>.more`, every key on it."""
    import json
    lib = ROOT / "lumilang" / "lib" / "ha" / "components"
    out = []
    for _, node_id, comp, title, *_ in rows:
        d = json.loads((lib / f"{comp}.json").read_text())
        if not any(isinstance(a, dict) and a.get("emit") == "more" for n in _walk(d["root"]) for a in (n.get("on") or {}).values()):
            continue
        keys = [n["id"] for n in _walk(d["root"]) if n.get("id") and "key" in _classes(n)]
        buttons = [{"type": "button", "id": f"{node_id}_all_{key}", "text": key.replace("_", " "), "width": "fill", "height": "7mm",
                    "style": KEY, "on": {"tap": f"{node_id}.{key}"}} for key in keys]
        out.append({"id": f"{node_id}_more", "anchor": "center", "dismiss": "tap-outside",
                    "hidden": read(f"{node_id}.more", eq=0), "on": {"dismiss": {"set": {f"{node_id}.more": 0}}},
                    "root": grounded({"type": "col", "width": "fill", "gap": "2mm", "padding": "2mm", "children": [
                        {"type": "label", "text": title}, *buttons,
                        {"type": "button", "id": f"{node_id}_more_done", "text": "Done", "width": "fill", "height": "7mm",
                         "style": KEY, "on": {"tap": {"set": {f"{node_id}.more": 0}}}}]})})
    return out


def _walk(n):
    yield n
    for k in n.get("children", []):
        yield from _walk(k)


def _classes(n):
    k = n.get("class")
    return [k] if isinstance(k, str) else [x for x in (k or []) if isinstance(x, str)]


# the bar over a page's tiles
HEADERS = {"ha_widgets_header": {"type": "ha.header_bar", "id": "top", "name": "Hall"}}


def build(name):
    rows, nav, _, columns = PAGES[name]
    layers = [*LAYERS.get(name, []), *more_sheets(rows)]
    header = HEADERS.get(name)
    tiles = [{"type": f"ha.{comp}", "id": node_id, "name": title, **({"icon": ICON[icon], "tone": tone} if icon else {}),
              **extra} for _, node_id, comp, title, icon, tone, extra in rows]
    if not nav:
        return card_page(name, *tiles, layers=layers)
    nav_id, nav_name, target = nav
    return page(name, [*tiles, {"type": "ha.tile_nav", "id": nav_id, "name": nav_name, "to": target}], columns,
                header, layers)


def write(gen_file):
    """generate.py's whole job: the page named by the directory it sits in."""
    import sys
    from pathlib import PurePath
    here = PurePath(gen_file).parent
    sys.path.append(str(here.parent))
    from _common import main
    rows, _, state, _ = PAGES[here.name]
    sheets = {layer["hidden"].expr.split()[0]: 0 for layer in more_sheets(rows)}   # each demo sheet closed
    return main(gen_file, lambda: build(here.name), {**state, **sheets})
