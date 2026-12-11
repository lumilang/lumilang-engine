#!/usr/bin/env python3
"""Generate animations.lumi.json - one card per way a LumiLang document moves:
`while` looks moving in and out (UI-66), an eased `at` (UI-49), loops and
counted entries, one-shot motions on a tap and on a watched change, a
property with its own timing, and picked content fading through.

Every card but Press and Change is operated by its own tap and a local `set`
(UI-57); Change's count is the server's, so the docs page answers its taps (acts.js)
and its `on.change` plays when the page moves the key.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
import _values as fv  # noqa: E402

PRESSED = {"background-color": "surface-3", "state": "pressed"}

CLASSES = {
    "card": {"background-color": "surface-1", "border-radius": "1.5mm", "padding": "1.2mm",
             "gap": "0.8mm", "align": "center"},
    "cap": {"color": "muted", "font": "caption"},
    # A tap target: one look for every card's press, timed by the press roles.
    # 8 mm tall in a scrolling grid's content rows; the 7" has room for more.
    "key": {"background-color": "surface-2", "border-radius": "1.2mm", "width": "fill",
            "height": "8mm", "align": "center", "justify": "center", "gap": "1mm",
            "while": [PRESSED], "when": {"wide": {"height": "18mm"}}},
}


def card(caption, *children, **extra):
    return {"type": "col", "class": "card", **extra, "children": [
        {"type": "label", "class": "cap", "text": caption}, *children]}


def key(id_, verb, *children, **extra):
    return {"type": "row", "class": "key", "id": id_, "on": {"tap": {"emit": verb}}, **extra,
            "children": list(children)}


def toggle(id_, k, *children, **extra):
    """A key whose tap flips `k` on the panel itself and reports the new value."""
    node = key(id_, f"anim.{k}", *children, **extra)
    node["on"]["tap"]["set"] = {k: fv.calc(f"1 - {k}")}
    return node


def icon(src, alt, **extra):
    return {"type": "image", "src": src, "alt": alt, "tint": "fg", **extra}


def press():
    # The icon's scale snaps down (duration 0); the key's fill eases back on release.
    return card("Press", key("press", "anim.press", icon(
        "mdi:gesture-tap-button", "tap", **{"while": [{"state": "pressed", "scale": {"duration": 0, "to": 85}}]})))


def switch():
    # The pill fades to accent while the knob slides on an eased `at`.
    knob = {"type": "box", "width": "3.8mm", "height": "3.8mm",
            "at": {"x": {"expr": "sw * 50 + 25", "ease": {"duration": 200}}, "y": 50},
            "style": {"background-color": "fg", "border-radius": "1.9mm"}}
    # 9 mm: the key inside a 240 px round face's single column is 11 mm wide.
    pill = {"type": "box", "width": "9mm", "height": "5mm", "checked": fv.calc("sw"),
            "style": {"border-radius": "2.5mm", "background-color": "surface-3"},
            "while": [{"state": "checked", "background-color": "accent", "duration": 200}],
            "children": [knob]}
    return card("Switch", toggle("switch", "sw", pill))


def layering():
    # List order: odd n fills, n >= 3 outlines, and the press repeated last dims over both.
    return card("Layers", {
        "type": "row", "id": "layers", "class": "key",
        "style": {"border-color": "surface-2", "border-width": "0.5mm"},
        "on": {"tap": {"set": {"n": fv.calc("(n + 1) % 5")}, "emit": "anim.n"}},
        "while": [{"state": fv.calc("n % 2 == 1"), "background-color": "accent-container"},
                  {"state": fv.calc("n >= 3"), "border-color": "warn"}, PRESSED],
        "children": [{"type": "label", "text": fv.read("n")}]})


def pulse():
    # repeat -1 alternates by default: there and back for as long as it holds.
    return card("Pulse", toggle("pulse", "alarm", icon("mdi:bell-ring", "alarm"), **{"while": [
        {"state": fv.read("alarm"), "repeat": -1, "duration": 600, "background-color": "danger", "background-opacity": 40},
        PRESSED]}))


def spin():
    # alternate false: a quarter turn again and again, one way, 1000 ms a turn; the four-bladed fan looks the same each time.
    return card("Spin", toggle("spin", "fan", icon("mdi:fan", "fan", **{"while": [
        {"state": fv.read("fan"), "rotate": {"from": 0, "to": 90}, "duration": 250, "timing-function": "linear", "repeat": -1, "alternate": False}]})))


def counted():
    # Three passes, then it holds at `to`; the tap that drops `held` runs it back.
    return card("Hold", toggle("held", "held", {"type": "label", "reserve": "Held",
                                                 "text": fv.pick(fv.read("held"), "Held", "Rest")},
                               **{"while": [{"state": fv.read("held"), "background-color": "ok", "repeat": 3, "duration": 300}, PRESSED]}))


def change():
    # A tap one-shot flashes each key; the count flashes green as the server moves it
    # up, red as it moves it down: one watched change a node, so two nested rows.
    def step(verb, src):
        return key(f"cnt_{verb}", f"anim.{verb}", icon(src, verb),
                   on={"tap": {"emit": f"anim.{verb}", "scale": 92, "background-color": "accent",
                               "duration": 150}})
    watch = lambda direction, colour: {"change": {"$": "cnt", "direction": direction, "background-color": colour,
                                          "duration": 250}}
    # hug, not the cross axis's stretch: each row is as tall as the number it frames.
    count = {"type": "row", "id": "cnt_rise", "height": "hug", "style": {"border-radius": "1mm"}, "on": watch("up", "ok"),
             "children": [{"type": "row", "id": "cnt_fall", "height": "hug", "padding": "0.5mm", "style": {"border-radius": "1mm"},
                           "on": watch("down", "danger"),
                           "children": [{"text": {"$": "cnt", "min": -99, "max": 99}, "type": "label"}]}]}
    title = {"type": "label", "text": "Change", "class": "cap", "width": "fill"}
    return {"type": "col", "class": "card", "children": [
        {"type": "row", "align": "center", "width": "fill", "children": [title, count]},
        # Stacked on a round face, where side by side each would be under 7 mm; two
        # keys and the gap stated, as the grid's content row does not see a hugging col grow.
        {"type": "row", "width": "fill", "height": "hug", "gap": "1mm",
         "when": {"round": {"type": "col", "height": "17.5mm"}},
         "children": [step("down", "mdi:minus"), step("up", "mdi:plus")]}]}


def timing():
    # One entry, two timings: the icon's scale snaps while its tint fades.
    return card("Timing", toggle("timing", "big", icon("mdi:lightbulb", "bulb", tint="muted", **{"while": [
        {"state": fv.read("big"), "scale": {"to": 120, "duration": 0}, "tint": {"to": "light", "duration": 600}}]})))


def pick():
    # A picked icon and word fade out, swap at the midpoint and fade back in.
    return card("Pick", toggle(
        "pick", "lock", icon(fv.pick(fv.read("lock"), "mdi:lock", "mdi:lock-open-variant"), "lock"),
        {"type": "label", "text": fv.pick(fv.read("lock"), "Locked", "Open"), "reserve": "Locked"}))


def build_doc():
    # A scrolling grid takes content rows: two columns on a small panel, three from
    # 42 mm up, one inside a round face's inscribed square.
    cards = [press(), switch(), layering(), pulse(), spin(), counted(), change(), timing(), pick()]
    grid = {"type": "row", "id": "cards", "columns": 2, "scroll": "y", "width": "fill", "height": "fill",
            "gap": "1.5mm", "padding": "1.5mm", "children": cards,
            "when": {"round": {"columns": 1, "padding": "3.5mm"}, "regular": {"columns": 3}}}
    return {"lumilang": 1, "id": "animations", "classes": CLASSES, "root": grid}


# The looks' `on` sides, so the static renders show each held or moving.
STATE = {"sw": 1, "n": 3, "alarm": 1, "fan": 1, "held": 1, "cnt": 2, "big": 1, "lock": 1}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
