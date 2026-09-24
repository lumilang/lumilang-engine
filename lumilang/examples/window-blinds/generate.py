#!/usr/bin/env python3
"""Generate window-blinds.lumi.json - a motorised venetian blind.

Nine slats from one `repeat` template (UI-47), each placing itself on the
device with expr-bound `h`s (UI-41) from `i` and two bound scalars -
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

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

from blind_state import N, WINDOW_H, bottom_expr, state_for, top_expr  # noqa: E402


def slats():
    """One `repeat` template, `N` instances (UI-47), stacked in the window
    `box` rather than flowed down a `col`, so a later slat can paint over
    an earlier one: each instance is a window-tall column, a spacer down
    to its own top edge, then the slat down to the rail (gap 0: the
    default gap is not zero). Every `h` reads `i` (bound per instance by
    `repeat`) and `edge0`/`pitch` (bound scalars, same for every
    instance) - two bound scalars on the wire instead of N per-slat
    pushes (issue #787)."""
    return {"t": "col", "repeat": {"count": N}, "w": "fill", "h": "fill",
            "gap": 0, "children": [
                {"t": "box", "h": {"expr": top_expr()}},
                {"t": "box", "id": "slat", "s": "slat",
                 # round(): the device rounds each h on its own, and
                 # every slat must end on the same pixel row as the rest.
                 "h": {"expr": f"{bottom_expr()} - round({top_expr()})"}},
            ]}


def key(id_, text, drive=None):
    """A motor button. `emit` is what a plugin receives (PLG-92); the class
    condition is what the person sees, so the screen says which way the motor
    is running without the plugin having to send a second key back. Stop
    takes no condition - a screen at rest lights nothing up."""
    s = (["tall", "key"] if drive is None
         else ["tall", "key", {"$": "drive", "eq": drive, "then": "key_on"}])
    return {"t": "button", "id": id_, "grow": 1, "text": text, "s": s,
            "on": {"tap": {"emit": f"blind.{id_}"}}}


def build_doc():
    return {
        "lumilang": 1, "id": "window_blinds",
        "styles": {
            # No `round` patch - a fixed-height window does not fit one
            # (NOTES.md).
            "sheet": {"pad": "2mm", "gap": "2mm",
                      "when": {"wide": {"pad": "4mm", "gap": "3mm"}}},
            "cap": {"color": "muted", "font": "caption"},
            "num": {"color": "fg", "font": "title"},
            "glass": {"bg": "cool", "radius": "2mm"},
            # border/border_w (tank-fill's pattern) so same-colour,
            # overlapping slats read as seams, not one block.
            "slat": {"w": "fill", "bg": "surface3",
                     "border": "outline", "border_w": 1},
            # TOUCH.md 1's 7mm floor is the base value; roomier classes
            # patch upwards. Its own class since a slider is a touch
            # target too.
            "tall": {"h": "7mm",
                     "when": {"regular": {"h": "8mm"}, "wide": {"h": "10mm"}}},
            "key": {"radius": "2mm", "bg": "surface2", "color": "fg"},
            "key_on": {"bg": "accent", "color": "on_accent"},
        },
        "root": {
            "t": "col", "s": "sheet", "w": "fill", "h": "fill", "children": [
                {"t": "row", "w": "fill", "align": "center", "gap": "2mm",
                 "children": [
                     {"t": "label", "id": "room", "s": "num", "grow": 1,
                      "text": "Living room"},
                     {"t": "label", "s": "cap", "text": {"$": "tilt_txt"}},
                     {"t": "label", "s": "num", "text": {"$": "pos_txt"}},
                 ]},
                {"t": "col", "id": "stage", "w": "fill", "grow": 1, "gap": "2mm",
                 "children": [
                     # A literal height, not grow: 1: WINDOW_H is baked
                     # into every slat's own expr at generate time, so the
                     # rendered window height must match it on every panel.
                     {"t": "box", "id": "window", "s": "glass", "w": "fill",
                      "h": WINDOW_H, "children": [slats()]},
                     {"t": "col", "id": "side", "w": "fill", "gap": "2mm",
                      "when": {"wide": {"w": "60%", "align": "center"}},
                      "children": [
                          {"t": "row", "w": "fill", "gap": "2mm", "children": [
                              key("open", "Open", 1),
                              key("stop", "Stop"),
                              key("close", "Close", -1),
                          ]},
                          # The trim is the first thing a compact panel
                          # gives up - the drop and three 7mm targets fit
                          # under 42mm, a fourth control does not.
                          {"t": "row", "w": "fill", "align": "center",
                           "gap": "2mm", "when": {"compact": {"hidden": True}},
                           "children": [
                               {"t": "label", "s": "cap", "text": "Tilt"},
                               {"t": "slider", "id": "tilt", "s": "tall",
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
