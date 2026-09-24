#!/usr/bin/env python3
"""Generate window-blinds.lumi.json - a motorised venetian blind.

Three slats from one `repeat` template (UI-47), each an expr-bound `h`
(UI-41) computing its own height on the device from `i` and two bound
scalars - `blind_state.py`'s own docstring has the formula. Slats move
continuously as `pos`/`tilt` change.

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

from blind_state import N, WINDOW_H, repeat_h_expr, state_for  # noqa: E402


def slats():
    """One `repeat` template, `N` instances (UI-47): each slat is a plain
    `box` whose own `h` is the shared expr string, reading `i` (bound per
    instance by `repeat`) and `edge0`/`pitch` (bound scalars, same for
    every instance) - one document-author-time template, two bound scalars
    on the wire instead of N per-slat pushes (issue #787)."""
    return {"t": "box", "repeat": {"count": N}, "id": "slat", "s": "slat",
            "h": {"expr": repeat_h_expr()}}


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
            # gap 0 explicit: the default gap is not zero, and a shut blind
            # spaced by it would still show daylight between slats.
            "glass": {"bg": "cool", "radius": "2mm", "gap": 0},
            # No h here: each slat's own expr-bound h decides it, and a
            # plain top-aligned column reproduces the collected-stack
            # picture (height_i sums telescopically, blind_state.py).
            # border/border_w (tank-fill's pattern) so same-colour,
            # no-gap slats read as seams, not one block.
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
                     {"t": "col", "id": "window", "s": "glass", "w": "fill",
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
# slat_heights_reference()); a deeper drop gathers to one uniform height.
STATE = state_for(20, 10)


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
