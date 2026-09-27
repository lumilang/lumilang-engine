"""The ha_widgets gallery pages: which entities each shows, and the state they open on.

Both pages are the standard tile (UI-58): `ha_widgets` the thirteen
domains a tap acts on, `ha_widgets_readings` the thirteen it reads, each
ending in the `screen` domain's `tile_nav` to the other. 26 tiles on one
page overflow LVGL's pool, so there are two. A page's generate.py names it.
"""
from ha import ICON, page, tile, tile_info, tile_nav, tile_picture, tile_run

COMPONENTS = {f.__name__: f for f in (tile, tile_run, tile_info, tile_picture, tile_nav)}

# per page: (domain, id, component, name, icon, tone, extra params) rows, the nav tile, the opening state
PAGES = {
    "ha_widgets": ([
        ("light", "kitchen", "tile", "Kitchen", "bulb", "heat", {"on_txt": "64 %"}),
        ("switch", "coffee", "tile", "Coffee maker", "plug", "accent", {}),
        ("scene", "movie", "tile_run", "Movie night", "couch", "accent", {}),
        ("input_boolean", "guests", "tile", "Guest mode", "power", "accent", {}),
        ("fan", "fan", "tile", "Ceiling fan", "fan", "cool", {"on_txt": "Speed 2"}),
        ("climate", "living", "tile", "Living room", "thermo", "heat",
         {"on_txt": "Heat 21.5 °C", "off_txt": "Off 19.8 °C"}),
        ("media_player", "tv", "tile", "Television", "tv", "accent", {"on_txt": "Playing"}),
        ("lock", "front", "tile", "Front door", "lock", "ok", {"on_txt": "Locked", "off_txt": "Unlocked"}),
        ("vacuum", "robot", "tile", "Robot", "house", "accent", {"on_txt": "Cleaning", "off_txt": "Docked"}),
        ("cover", "garage", "tile", "Garage", "garage", "cool", {"on_txt": "Open", "off_txt": "Closed"}),
        ("script", "night", "tile_run", "Good night", "moon", "accent", {}),
        ("button", "restart", "tile_run", "Restart router", "power", "accent", {}),
        ("input_button", "doorbell", "tile_run", "Ring chime", "bell", "accent", {}),
    ], ("more", "Readings", "ha_widgets_readings"), {
        "kitchen.on": 1, "coffee.on": 0, "guests.on": 1, "fan.on": 1, "living.on": 1, "tv.on": 0,
        "front.on": 1, "robot.on": 0, "garage.on": 0, "movie.state": "Scene", "night.state": "Script",
        "restart.state": "Press", "doorbell.state": "Press",
    }),
    "ha_widgets_readings": ([
        ("sensor", "humid", "tile_info", "Humidity", "drop", "cool", {}),
        ("binary_sensor", "window", "tile_info", "Window", "door", "danger", {}),
        ("select", "washer", "tile_info", "Washer", "washer", "accent", {}),
        ("input_select", "mode", "tile_info", "House mode", "list", "accent", {}),
        ("number", "target", "tile_info", "Target humidity", "sliders", "accent", {}),
        ("input_number", "wake", "tile_info", "Wake-up light", "sliders", "accent", {}),
        ("weather", "weather", "tile_info", "Weather", "cloud_sun", "warn", {}),
        ("sun", "sun", "tile_info", "Sun", "sun", "warn", {}),
        ("timer", "oven", "tile_info", "Oven timer", "timer", "warn", {}),
        ("person", "anna", "tile_info", "Anna", "house", "ok", {}),
        ("alarm_control_panel", "alarm", "tile_info", "Alarm", "shield", "ok", {}),
        ("camera", "porch", "tile_picture", "Porch camera", "camera", "accent", {}),
        ("image", "map", "tile_picture", "Floor plan", "eye", "accent", {}),
    ], ("back", "Actions", "ha_widgets"), {
        "humid.on": 0, "humid.state": "48 %", "window.on": 1, "window.state": "Open",
        "washer.on": 0, "washer.state": "Cotton 40", "mode.on": 0, "mode.state": "Home",
        "target.on": 0, "target.state": "45 %", "wake.on": 0, "wake.state": "20 min",
        "weather.on": 1, "weather.state": "Sunny 18 °C", "sun.on": 1, "sun.state": "Sets 20:41",
        "oven.on": 0, "oven.state": "4:32 left", "anna.on": 1, "anna.state": "Home",
        "alarm.on": 1, "alarm.state": "Armed home",
    }),
}


def build(name):
    rows, (nav_id, nav_name, target), _ = PAGES[name]
    used = sorted({row[2] for row in rows} | {"tile_nav"})
    tiles = [{"type": comp, "id": node_id, "name": title, "icon": ICON[icon], "tone": tone, **extra}
             for _, node_id, comp, title, icon, tone, extra in rows]
    nav = {"type": "tile_nav", "id": nav_id, "name": nav_name, "to": target}
    return page(name, {c: COMPONENTS[c]() for c in used}, [*tiles, nav])


def write(gen_file):
    """generate.py's whole job: the page named by the directory it sits in."""
    import sys
    from pathlib import PurePath
    here = PurePath(gen_file).parent
    sys.path.append(str(here.parent))
    from _common import main
    return main(gen_file, lambda: build(here.name), PAGES[here.name][2])
