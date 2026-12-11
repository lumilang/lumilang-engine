#!/usr/bin/env python3
"""Generate window-blinds.lumi.json - a motorised venetian blind.

Nine slats from one `repeat` node (UI-51), each placing itself on the
device with expr-bound `height`s (UI-41) from `i` and two bound scalars -
`blind_state.py`'s own docstring has the formula. Slats move
continuously as `pos`/`tilt` change, overlapping at the top once the
stack is squeezed.

`espresso/` is the example to read for `when` itself. This document keeps
its rectangular size-class chrome (padding, the compact slider) but not a
size-varying window - `blind_state.WINDOW_H` is baked into every slat's
own expr string at generate time, so the glass box's height is one
literal number, not `grow: 1` - and no `round` class: NOTES.md has why a
fixed-pixel window does not fit one.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

from blind_state import N, WINDOW_H, bottom_expr, state_for, top_expr  # noqa: E402
from _values import calc, pick, read  # noqa: E402


def slats():
    """One `repeat` node, `N` instances (UI-51), stacked in the window
    `box` rather than flowed down a `col`, so a later slat can paint over
    an earlier one: each instance is a window-tall column, a spacer down
    to its own top edge, then the slat down to the rail (gap 0: the
    default gap is not zero). Every `height` reads `i` (bound per instance by
    `repeat`) and `edge0`/`pitch` (bound scalars, same for every
    instance) - two bound scalars on the wire instead of N per-slat
    pushes (issue #787)."""
    return {"type": "repeat", "count": N, "children": [
        {"type": "col", "width": "fill", "height": "fill", "gap": 0, "children": [
            {"type": "box", "height": calc(top_expr())},
            # border/border_w (tank-fill's pattern) so same-colour,
            # overlapping slats read as seams, not one block.
            {"type": "box", "id": "slat",
             "style": {"width": "fill", "background-color": "surface-3", "border-color": "outline", "border-width": 1},
             # round(): the device rounds each h on its own, and
             # every slat must end on the same pixel row as the rest.
             "height": calc(f"{bottom_expr()} - round({top_expr()})")},
        ]}]}


def key(id_, text, drive=None):
    """A motor button. `emit` is what a plugin receives (PLG-92); the class
    condition is what the person sees, so the screen says which way the motor
    is running without the plugin having to send a second key back. Stop
    takes no condition - a screen at rest lights nothing up."""
    s = (["tall", "key"] if drive is None
         else ["tall", "key", pick(read("drive", eq=drive), "key_on")])
    return {"type": "button", "id": id_, "grow": 1, "text": text, "class": s,
            "on": {"tap": {"emit": f"blind.{id_}"}}}


def build_doc():
    return {
        "lumilang": 1, "id": "window_blinds",
        "classes": {
            "cap": {"color": "muted", "font": "caption"},
            "num": {"color": "fg", "font": "title"},
            # TOUCH.md 1's 7mm floor is the base value; roomier classes
            # patch upwards. Its own class since a slider is a touch
            # target too.
            "tall": {"height": "7mm",
                     "when": {"regular": {"height": "8mm"}, "wide": {"height": "10mm"}}},
            "key": {"border-radius": "2mm", "background-color": "surface-2", "color": "fg"},
            "key_on": {"background-color": "accent", "color": "on-accent"},
        },
        "root": {
            # No `round` patch - a fixed-height window does not fit one (NOTES.md).
            "type": "col", "width": "fill", "height": "fill",
            "style": {"padding": "2mm", "gap": "2mm",
                      "when": {"wide": {"padding": "4mm", "gap": "3mm"}}},
            "children": [
                {"type": "row", "width": "fill", "align": "center", "gap": "2mm",
                 "children": [
                     {"type": "label", "id": "room", "class": "num", "grow": 1,
                      "text": "Living room"},
                     {"type": "label", "class": "cap", "reserve": "90°", "text-align": "end", "text": read("tilt_txt")},
                     {"type": "label", "class": "num", "reserve": "100%", "text-align": "end", "text": read("pos_txt")},
                 ]},
                {"type": "col", "id": "stage", "width": "fill", "grow": 1, "gap": "2mm",
                 "children": [
                     # A literal height, not grow: 1: WINDOW_H is baked
                     # into every slat's own expr at generate time, so the
                     # rendered window height must match it on every panel.
                     {"type": "box", "id": "window", "width": "fill", "height": WINDOW_H,
                      "style": {"background-color": "cool", "border-radius": "2mm"},
                      "children": [slats()]},
                     {"type": "col", "id": "side", "width": "fill", "gap": "2mm",
                      "when": {"wide": {"width": "60%", "align": "center"}},
                      "children": [
                          {"type": "row", "width": "fill", "gap": "2mm", "children": [
                              key("open", "Open", 1),
                              key("stop", "Stop"),
                              key("close", "Close", -1),
                          ]},
                          # The trim is the first thing a compact panel
                          # gives up - the drop and three 7mm targets fit
                          # under 42mm, a fourth control does not.
                          {"type": "row", "width": "fill", "align": "center",
                           "gap": "2mm", "when": {"compact": {"hidden": True}},
                           "children": [
                               {"type": "label", "class": "cap", "text": "Tilt"},
                               {"type": "slider", "id": "tilt", "class": "tall",
                                "grow": 1,
                                "value": {"$": "tilt", "min": 0, "max": 90},
                                "on": {"change": {"emit": "blind.tilt"}}},
                           ]},
                      ]},
                 ]},
            ],
        },
    }


# Mostly closed (pos 20%, drop 80%), a shallow tilt, motor idle - chosen
# to show real slat-height variation at this window size (blind_state.py's
# edges_reference()); a deeper drop gathers to one uniform height.
STATE = state_for(20, 10)


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
