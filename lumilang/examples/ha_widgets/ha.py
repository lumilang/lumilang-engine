"""Home Assistant's widget families as LumiLang components, shared by every ha_widgets gallery page.

Each family is one component; a page instances it per entity, so every key
and verb is the entity's own (`kitchen.on`, `kitchen.toggle`). A tap writes
its key on the panel with `set` and reports it with `emit` beside it, so a
tile switches with no server and the server's next state wins (UI-57, UI-58).
A verb is scoped only where a body writes it, so each tile kind names its own.
"""

# Phosphor glyphs the panel's icon faces carry (panel/main/theme/icons_*_24.c).
ICON = {
    "house": "", "bulb": "", "sun": "", "moon": "", "thermo": "",
    "fan": "", "drop": "", "plug": "", "power": "", "lock": "",
    "door": "", "garage": "", "tv": "", "bell": "", "couch": "",
    "camera": "", "shield": "", "timer": "", "cloud_sun": "", "eye": "",
    "sliders": "", "list": "", "washer": "", "arrow": "",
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
}


def _tile(tap, state, params=None):
    """The circle, the name and a state line, in one tappable card."""
    circle = {"type": "row", "class": "ico", "checked": {"expr": "lit"}, "style": LIT,
              "children": [{"type": "label", "text": {"param": "icon"}}]}
    text = {"type": "col", "width": "fill", "gap": 0, "children": [
        {"type": "label", "class": "name", "text": {"param": "name"}}, *state]}
    root = {"type": "row", "class": "tile", "on": {"tap": tap}, "children": [circle, text]}
    return {"params": {"icon": None, "name": None, "tone": "accent", "lit": {"expr": "on"}, **(params or {})},
            "root": root}


def _state():
    return [{"type": "label", "class": "note", "text": {"$": "state"}}]


def tile():
    """A switchable entity: a tap flips `on` on the panel and reports it as `toggle`."""
    onoff = [{"type": "label", "class": "note", "text": {"param": t}, "hidden": {"expr": f"on {op} 1"}}
             for t, op in (("on_txt", "!="), ("off_txt", "=="))]
    return _tile({"set": {"on": {"expr": "1 - on"}}, "emit": "toggle"}, onoff,
                 params={"on_txt": "On", "off_txt": "Off"})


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


def page(doc_id, components, children):
    """A gallery page: one scrolling grid, 2 columns on a compact panel, 3 regular, 4 wide."""
    grid = {"type": "row", "id": "grid", "width": "fill", "height": "fill", "columns": 2, "gap": "2mm",
            "scroll": "y", "children": children,
            "when": {"regular": {"columns": 3}, "wide": {"columns": 4}}}
    body = {"type": "col", "padding": "1.5mm", "width": "fill", "height": "fill", "children": [grid]}
    return dict(lumilang=1, id=doc_id, components=components, classes=CLASSES, root=body)

