#!/usr/bin/env python3
"""A room's controls as Home Assistant's tile cards: two dimmable lights, a blind, a fan, a television and two scenes. Writes the document in English and German."""
import json
import sys
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import _common  # noqa: E402
import dial  # noqa: E402

ICONS = json.loads((HERE / "icons.json").read_text())   # Material Design Icons (Apache-2.0), `lumilang-icons shape`

# Home Assistant's default theme: state colours, then page, card, border and text by day and by night.
AMBER, PURPLE, CYAN, SKY, SLATE, GREY = "#ffc107", "#926bc7", "#00bcd4", "#03a9f4", "#4a7ba8", "#9e9e9e"
# Greys a 16-bit panel shows without a green or pink cast: the nearest one to each of the theme's.
PAGE, CARD, EDGE, REST = ("#f7f7f7", "#101010"), ("#ffffff", "#202020"), ("#dedede", "#393939"), ("#e7e7e7", "#393939")
WARM = ("#fff7de", "#422c18")   # what lies over the card of a light at full level
EMBER = "#5a3c10"   # amber on the dark card, mixed towards brown: a plain share of amber turns olive there
INK, SOFT = ("#141414", "#efefef"), ("#5e5e5e", "#b5b5b5")
STUB = 9   # percent of a slider its handle takes: the fill at the lowest level
QUICK = {"timing-function": "ease-out", "duration": 260}

WORDS = {
    "en": {"room": "Living room", "ceiling": "Ceiling light", "floor": "Floor lamp", "blind": "Blinds", "fan": "Fan", "tv": "Television",
           "movie": "Movie night", "night": "Good night", "humid": "Humidity", "window": "Window", "on": "On", "off": "Off", "open": "Open",
           "closed": "Closed", "now": "Now", "before": "1 minute ago", "earlier": "Yesterday", "percent": "%", "warmth": "21.4 °C"},
    "de": {"room": "Wohnzimmer", "ceiling": "Deckenlampe", "floor": "Stehlampe", "blind": "Jalousie", "fan": "Lüfter", "tv": "Fernseher",
           "movie": "Filmabend", "night": "Gute Nacht", "humid": "Luftfeuchte", "window": "Fenster", "on": "An", "off": "Aus", "open": "Offen",
           "closed": "Geschlossen", "now": "Jetzt", "before": "Vor 1 Minute", "earlier": "Gestern", "percent": " %", "warmth": "21,4 °C"},
}
# `ring`: the device the arc of the round panel belongs to, 0 to 2 for ceiling light, floor lamp and blinds; no server needs it.
STATE = {"dark": 0, "ring": 0, "ceiling.v": 72, "ceiling.was": 72, "floor.v": 0, "floor.was": 40, "blind.v": 60, "blind.was": 60, "fan.on": 0, "tv.on": 1, "movie.on": 1, "movie.ago": 2, "night.on": 1, "night.ago": 2,
         "humid.on": 1, "window.on": 0}


def themed(day, dark="/dark"):
    """The class `day`, or the one of its name for the night; outside a component the key takes no slash."""
    return f"{{{dark} ? '{day}_n' : '{day}'}}"


def by_level(key, looks):
    """Four looks a light's level steps through, each fading into the next. `was` is never 0: it only tells neighbours apart for the checker."""
    return [{"state": state, key: look, "duration": 220} for state, look in zip(("{v > 0}", "{was && v > 20}", "{v > 45}", "{was && v > 70}"), looks)]


def pairs(**looks):
    """Each look as two classes, by day and by night."""
    return {name + night: look for name, both in looks.items() for night, look in zip(("", "_n"), both)}


def night(**look):
    """The look of the dark theme. Only text and flat boxes pick a class by theme: a pick on a box with looks builds the whole screen again."""
    return {"state": "{/dark}", **look, "duration": 0}


def ember():
    """The lit ground of a light in the dark theme."""
    return {"state": "{/dark && v > 0}", "background-color": EMBER, "background-opacity": 100, "duration": 220}


def ground(hue, *more):
    """What lies under an icon or a slider: grey while off, a quarter of the state's colour while on."""
    return {"background-color": REST[0], "while": [night(**{"background-color": REST[1]}), {"state": "checked", "background-color": hue, "background-opacity": 24, "duration": 220}, *more]}


def classes():
    return {**pairs(page=[{"background-color": page} for page in PAGE], name=[{"color": ink} for ink in INK], note=[{"color": ink} for ink in SOFT]),
            "card": {"border-width": 1, "border-radius": 15, "background-color": CARD[0], "border-color": EDGE[0], "when": {"wide": {"border-radius": 19}},
                     "while": [night(**{"background-color": CARD[1], "border-color": EDGE[1]})]},
            "track": {"border-radius": 15, "when": {"wide": {"border-radius": 18}}}, "cover": {"border-radius": 14, "when": {"wide": {"border-radius": 18}}}, 
            "title": {"font": "body", "when": {"wide": {"font": "title"}, "round": {"font": "title"}}}, "line": {"font": "label", "when": {"wide": {"font": "body"}, "round": {"font": "body"}}}}


def cover(style):
    """A layer over a whole card, under what the card holds."""
    return {"type": "box", "width": "fill", "height": "fill", "class": "cover", "style": {"opacity": 0, **style}}


def icon(hue, lit, *paths, looks=None, glow=()):
    """The icon twice in its round: grey for off, and over it in the state's colour, as strong as the level."""
    def layer(colour, style):
        return {"type": "shapes", "style": style, "width": 30, "height": 30, "at": [50, 50], "when": {"wide": {"width": 38, "height": 38}, "round": {"width": 46, "height": 46}}, "children": [
            {"type": "path", "view": [0, 0, 24, 24], "style": {"fill-color": colour}, **path} for path in paths]}
    return {"type": "box", "width": 44, "height": 44, "when": {"wide": {"width": 56, "height": 56}, "round": {"width": 72, "height": 72}}, "style": {"border-radius": "10mm", **ground(hue, *glow, {"state": "pressed", "background-color": hue, "background-opacity": 45, "duration": [0, 220]})}, "checked": lit, "children": [
        layer(GREY, {"while": [{"state": lit, "opacity": 0, "duration": 220}]}), layer(hue, {"opacity": 0, "while": looks or [{"state": lit, "opacity": 100, "duration": 220}]})]}


def text(note):
    return {"type": "col", "width": "fill", "gap": 1, "margin-top": 5, "when": {"round": {"margin-top": 12}}, "children": [
        {"type": "label", "class": ["title", themed("name")], "width": "fill", "text": {"param": "name"}}, {"type": "label", "class": ["line", themed("note")], "width": "fill", "text": note}]}


def head(*children, **more):
    return {"type": "row", "width": "fill", "height": 70, "padding": 12, "gap": 12, "align": "center",
            "when": {"wide": {"height": 88, "padding": 16, "gap": 14}, "round": {"height": 110, "padding": 19, "gap": 16}}, "children": list(children), **more}


def slider(hue, shown, low, *glow):
    """Home Assistant's feature slider: the fill ends in a white handle that stays under the finger."""
    edge = {"type": "spacer", "width": 12, "when": {"wide": {"width": 16}, "round": {"width": 19}}}
    track = {"type": "box", "id": "slider", "class": "track", "style": ground(hue, *glow), "checked": f"{{{shown}}}", "width": "fill", "height": 61, "when": {"wide": {"height": 78}, "round": {"height": 92}},
             "drag": {"x": {"set": "v", "min": low, "max": 100, "step": 1}, "start": "press"}, "on": {"drag-end": "set"},
             "children": [{"type": "shapes", "width": "fill", "height": "fill", "binding": {
                 "end": {"expr": f"({shown} ? {STUB} + v * {(100 - STUB) / 100:g} : 0) * w / 100", "ease": QUICK}, "full": "{max(w, 1)}", "stub": f"{{w * {STUB / 100:g}}}"}, "children": [
                 {"type": "box", "width": "{round(end)}", "height": "100%", "at": {"x": "{floor(round(end) / 2) * 100 / full}", "y": 50}, "class": "track", "style": {"background-color": hue}},
                 {"type": "box", "width": 5, "height": "50%", "at": {"x": "{(end - stub / 2) * 100 / full}", "y": 50}, "hidden": "{end < stub - 1}",
                  "style": {"background-color": "#ffffff", "border-radius": 3}}]}]}
    return {"type": "row", "width": "fill", "gap": 0, "children": [edge, track, edge]}


def tall(*children, under=()):
    size = {"height": 152, "when": {"wide": {"height": 190}, "round": {"height": 232}}}
    return {"type": "box", "class": "card", **size, "children": [*under, {"type": "col", "width": "fill", "height": "fill", "gap": 7, "when": {"wide": {"gap": 8}, "round": {"gap": 10}}, "children": list(children)}]}


# A tap on the head switches: off keeps the level for the way back.
TOGGLE = {"tap": {"set": {"v": "{v > 0 ? 0 : was}", "was": "{v > 0 ? v : was}"}, "emit": "toggle"}}


def dimmer(words):
    """The card, the round and the icon warm with the level."""
    warmth = cover({"while": by_level("opacity", (25, 50, 75, 100))})
    return {"params": {"name": None, "icon": None}, "classes": pairs(warm=[{"background-color": colour} for colour in WARM]), "root": tall(
        head(icon(AMBER, "{v > 0}", {"d": {"param": "icon"}}, looks=by_level("opacity", (60, 72, 86, 100)), glow=[ember()]),
             text("{v > 0 ? '{round(v)}%s' : '%s'}" % (words["percent"], words["off"])), id="head", on=TOGGLE),
        slider(AMBER, "v > 0", 1, ember()), under=[{**warmth, "class": ["cover", themed("warm")]}])}


def blind(words):
    return {"params": {"name": None}, "root": tall(
        head(icon(PURPLE, "{v > 0}", {"d": ICONS["blinds-horizontal"], "hidden": "{v < 1}"}, {"d": ICONS["blinds-horizontal-closed"], "hidden": "{v >= 1}"}),
             text("{v > 0 ? '%s · {round(v)}%s' : '%s'}" % (words["open"], words["percent"], words["closed"])), id="head", on=TOGGLE),
        slider(PURPLE, "1", 0))}


def tile():
    """A card one row high; a finger veils it: darker by day, lighter by night. Its key `on` lights the icon; what it says and does comes from where it is placed."""
    veil = cover({"background-color": GREY, "while": [{"state": "pressed", "opacity": 22, "duration": [0, 200]}]})
    return {"params": {"name": None, "icon": None, "hue": SLATE, "note": None, "act": {}}, "root": {
        "type": "box", "class": "card", "width": "fill", "height": 70, "when": {"wide": {"height": 88}, "round": {"height": 110}}, "on": {"param": "act"},
        "children": [veil, head(icon({"param": "hue"}, "{on}", {"d": {"param": "icon"}}), text({"param": "note"}))]}}


def switch(key, name, icon_name, hue, words, **more):
    return {"type": "tile", "id": key, "name": name, "icon": ICONS[icon_name], "hue": hue, "note": f"{{{key}.on ? '{words['on']}' : '{words['off']}'}}",
            "act": {"tap": {"set": {f"{key}.on": f"{{1 - {key}.on}}"}, "emit": f"{key}.toggle"}}, **more}


def scene(key, name, icon_name, words, action):
    return {"type": "tile", "id": key, "name": name, "icon": ICONS[icon_name], "act": action,
            "note": "".join(f"{{{key}.ago == {ago} ? '{words[when]}' : ''}}" for ago, when in enumerate(("now", "before", "earlier")))}


def reading(key, name, icon_name, note, **more):
    return {"type": "tile", "id": key, "name": name, "icon": ICONS[icon_name], "note": note, **more}


def play(key, other, values):
    remember = {f"{light}.was": f"{{{light}.v > 0 ? {light}.v : {light}.was}}" for light in ("ceiling", "floor")}
    return {"tap": {"set": {**values, **remember, f"{key}.ago": 0, f"{other}.ago": f"{{{other}.ago == 0 ? 1 : {other}.ago}}"}, "emit": f"{key}.turn_on"}}


def sign(name, style):
    return {"type": "shapes", "width": 24, "height": 24, "when": {"wide": {"width": 28, "height": 28}}, "children": [
        {"type": "path", "view": [0, 0, 24, 24], "d": ICONS[name], "style": style}]}


def build(language):
    words = WORDS[language]
    away = {"round": {"hidden": True}}   # the round panel has room for one light and one tile
    pair = lambda *children: {"type": "col", "gap": 12, "children": list(children)}   # noqa: E731
    doc = {"lumilang": 1, "id": "ha_controls", "classes": classes(), "components": {"dimmer": dimmer(words), "blind": blind(words), "tile": tile()},
           "root": {"type": "col", "width": "fill", "height": "fill", "padding": 14, "gap": 12, "class": themed("page", "dark"),
                    "when": {"wide": {"padding": 16}, "round": {"padding": 56}}, "children": [
               {"type": "row", "width": "fill", "height": 40, "align": "center", "gap": 8, "when": {"wide": {"height": 44}, **away}, "children": [
                   sign("sofa", {"fill-color": GREY}),
                   {"type": "label", "width": "fill", "class": themed("name", "dark"), "style": {"font": "title"}, "text": words["room"]},
                   sign("thermometer", {"fill-color": SLATE}),
                   {"type": "label", "class": ["title", themed("name", "dark")], "text": words["warmth"]}]},
               {"type": "row", "width": "fill", "columns": 2, "gap": 12,
                "when": {"compact": {"columns": 1, "height": "fill", "scroll": "y"}, "wide": {"columns": 3}, "portrait": {"columns": 1, "height": "fill", "scroll": "y"},
                         "round": {"height": "hug", "scroll": "none", "width": 320, "margin-left": 34}}, "children": [
                   {"type": "dimmer", "id": "ceiling", "name": words["ceiling"], "icon": ICONS["ceiling-light"]},
                   {"type": "dimmer", "id": "floor", "name": words["floor"], "icon": ICONS["floor-lamp"], "when": {"wide": {"height": 190}, **away}},
                   {"type": "blind", "id": "blind", "name": words["blind"], "when": {"wide": {"height": 190}, **away}},
                   pair(switch("fan", words["fan"], "fan", CYAN, words),
                        switch("tv", words["tv"], "television", SKY, words, when={"wide": {"height": 88}, **away})),
                   {"type": "row", "span": 2, "width": "fill", "gap": 12, "when": {"compact": {"span": 1}, "wide": {"type": "col", "span": 1}, "portrait": {"span": 1}, "round": {"hidden": True}}, "children": [
                       scene("movie", words["movie"], "movie-open", words, play("movie", "night", {"ceiling.v": 0, "floor.v": 20, "blind.v": 0, "tv.on": 1})),
                       scene("night", words["night"], "weather-night", words, play("night", "movie", {"ceiling.v": 0, "floor.v": 0, "blind.v": 0, "tv.on": 0, "fan.on": 0}))]},
                   {**pair(reading("humid", words["humid"], "water-percent", f"46{words['percent']}"),
                           reading("window", words["window"], "window-closed-variant", words["closed"])),
                    "hidden": True, "when": {"wide": {"hidden": False}}}]}]}}
    return doc


def round_document(language):
    return _common.tidy(dial.document(sys.modules[__name__], WORDS[language]))


if __name__ == "__main__":
    sys.exit(_common.main(__file__, lambda: build("en"), STATE, docs={"de": lambda: build("de"), "round": lambda: round_document("en"), "round-de": lambda: round_document("de")}))
