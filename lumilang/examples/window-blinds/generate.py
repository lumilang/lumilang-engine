#!/usr/bin/env python3
"""Generate window-blinds.lumi.json - a motorised venetian blind.

Nine slats from one `repeat` template (UI-47), each an expr-bound `h`
(UI-41) that computes its own height on the device from `i` and two
bound scalars - `blind_state.py`'s own docstring has the formula and why
it is shaped the way it is. Slats move continuously as `pos`/`tilt`
change, closing the gap `research/screens/window-blinds.md` opened this
whole design track for: the original class-flip version (`git log` before
this commit) only had 8 distinct pictures across a full close, because a
slat could only ever be entirely present or entirely gone.

`espresso/` is the example to read for `when` itself. This document keeps
its rectangular size-class chrome (padding, the compact slider) but NOT a
size-varying window: `blind_state.WINDOW_H` is baked into every slat's own
expr string at generate time, so the glass box's height is one literal
number, not `grow: 1`. NOR the `round` class at all any more - a fixed
pixel window cannot be sized to fit both a real round panel's density and
a rectangular one's without the collected-stack floor (9*GATHER) eating
most of the window; NOTES.md has the measurement and why the class-flip
original's own "clean at round" claim did not actually hold at TOUCH.md's
real round density either.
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
    every instance). Replaces the pre-`repeat` version's Python-authored
    list of N literal `box` children, each with its own `slat{i}_h` state
    key - one document-author-time template instead of N hand-written
    nodes, and two bound scalars on the wire instead of N per-slat pushes
    (issue #787)."""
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
            # A 7" panel is not a phone; no `round` patch (generate.py's
            # own docstring - a fixed-height window does not fit one).
            "sheet": {"pad": "2mm", "gap": "2mm",
                      "when": {"wide": {"pad": "4mm", "gap": "3mm"}}},
            "cap": {"color": "muted", "font": "caption"},
            "num": {"color": "fg", "font": "title"},
            # gap 0 explicitly: a container's default gap is not zero, and a
            # blind whose slats are spaced by the DEFAULT is one whose shut
            # state still shows daylight between them.
            "glass": {"bg": "cool", "radius": "2mm", "gap": 0},
            # No h here: each slat's own expr-bound `h` decides it, and the
            # flex column does the position work - `height_i` sums
            # telescopically to `y(i)` at every prefix (blind_state.py),
            # so a plain top-aligned column reproduces the collected-stack
            # picture with no position binding anywhere in this document.
            # border/border_w (tank-fill's own pattern) so same-colour,
            # no-gap slats read as seams, not one block - PR report has why.
            "slat": {"w": "fill", "bg": "surface3",
                     "border": "outline", "border_w": 1},
            # TOUCH.md 1's 7 mm floor is the BASE value, because the base is
            # what the smallest panel gets; roomier classes patch upwards.
            # Its own class because a slider is a touch target too - uicheck
            # graded the first draft's slider at 2.4 mm, LVGL's own default.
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
                     # A literal height, not `grow: 1`: `blind_state.WINDOW_H`
                     # is baked into every slat's own expr at generate time,
                     # so the window's rendered height has to match it on
                     # every panel - the pre-`repeat` version's four-geometry
                     # adaptive glass does not carry over. NOTES.md says why.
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
                          # The trim is the first thing a compact panel gives
                          # up - under 42 mm the drop and three 7 mm targets
                          # fit and a fourth control does not, which is both
                          # rectangular 320x240 and the 1.43" round panel.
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


# Mostly closed (pos 20%, drop 80%), a shallow tilt, motor idle. Not the
# pre-`repeat` version's 40%/45deg default: at `WINDOW_H=100` (sized to
# fit real touch-panel chrome, not a standalone 220px render), 40%/45deg
# gathers to one uniform slat height everywhere - correct physics
# (blind_state.py's docstring), an unconvincing default screenshot. 20%/10deg
# still shows real variation ([4,4,6,11,11,11,11,11,11] at GATHER=4 -
# blind_state.slat_heights_reference()) at this window size, now visible
# slat-to-slat as borders, not just as a number; LumiLang formats no numbers,
# so the server owns the units either way.
STATE = state_for(20, 10)


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
