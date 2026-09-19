#!/usr/bin/env python3
"""Generate window-blinds.lumi.json - a motorised venetian blind.

A control screen rather than a readout, and one whose GRAPHICS adapt and
not only its text and spacing: the slats divide the window between them, so
the same seven fill a 240x240 round watch face and an 800x480 dashboard. The only lengths in the file are padding, gaps and the touch
ladder - the things a finger measures. `espresso/` is the example to read
for `when` itself; `when`'s boundaries are millimetres (UI-5) so a patch
means the same thing on a 2.4" board and a 1.43" round one.

LumiLang has no primitive for N live-varying bands, so a slat here is a `box`
inside a `grow: 1` cell: the cells divide the window exactly however tall it
is, and the class the tilt picks says how much of its own cell a slat face
covers. What it does not cover is the daylight between slats.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

# Seven slats. The count is a budget decision as much as a drawing one:
# every slat costs three bound properties, and the renderer records 32
# before it stops patching and rebuilds the whole tree on every motor step.
SLATS = 7


def slat(i):
    """One slat, in the cell that spaces it.

    Cells `grow` rather than take a share each: seven of any whole per cent
    leave a remainder, and `justify: between` rounds the gaps it spends it
    on UP, which hung the bottom slat out of the glass (uicheck TOUCH-16).

    A retracted slat goes transparent rather than `hidden`, so the cells
    below keep their place. `pos` is per cent OPEN, and a slat goes when the
    blind's bottom edge passes its middle: the lowest at 7%, the top at
    93%."""
    return {"t": "col", "s": "pitch", "children": [
        {"t": "box", "s": ["slat",
                           {"$": "tilt", "gt": 30, "then": "slat_half"},
                           {"$": "tilt", "gt": 60, "then": "slat_open"},
                           {"$": "pos", "gt": round((SLATS - i - 0.5) * 100 / SLATS),
                            "then": "up"}]},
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
            # A round panel has no corners to put padding in and a 7" one
            # is not a phone.
            "sheet": {"pad": "2mm", "gap": "2mm",
                      "when": {"round": {"pad": "5mm"},
                               "wide": {"pad": "4mm", "gap": "3mm"}}},
            "cap": {"color": "muted", "font": "caption"},
            "num": {"color": "fg", "font": "title"},
            # gap 0 explicitly: a container's default gap is not zero, and a
            # blind whose slats are spaced by the DEFAULT is one whose shut
            # state still shows daylight between them.
            "glass": {"bg": "cool", "radius": "2mm", "gap": 0},
            "pitch": {"w": "fill", "grow": 1, "justify": "start"},
            # The tilt, in three classes that differ only in how much of its
            # own cell a slat face covers. What it leaves is the daylight, so
            # one number does both halves of the effect at any panel size.
            "slat": {"w": "fill", "h": "100%", "bg": "surface3"},
            "slat_half": {"h": "60%"},
            "slat_open": {"h": "28%", "bg": "surface2"},
            "up": {"opa": 0},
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
                # Centred only when the panel is round: at the top of a disc
                # the glass narrows away from both ends of this row.
                {"t": "row", "w": "fill", "align": "center", "gap": "2mm",
                 "when": {"round": {"justify": "center"}},
                 "children": [
                     {"t": "label", "id": "room", "s": "num", "grow": 1,
                      "text": "Living room",
                      "when": {"round": {"hidden": True}}},
                     {"t": "label", "s": "cap", "text": {"$": "tilt_txt"}},
                     {"t": "label", "s": "num", "text": {"$": "pos_txt"}},
                 ]},
                # Stacked on a phone-sized panel, side by side on a
                # dashboard: a 7" screen given the stacked arrangement is a
                # window a yard wide with a button strip under it.
                {"t": "col", "id": "stage", "w": "fill", "grow": 1, "gap": "2mm",
                 "when": {"wide": {"t": "row", "gap": "4mm"},
                          "round": {"align": "center"}},
                 "children": [
                     {"t": "col", "id": "window", "s": "glass", "w": "fill",
                      "grow": 1,
                      "children": [slat(i) for i in range(SLATS)]},
                     # The controls sit near the bottom, where a disc is
                     # narrowest: full width there puts the outer buttons'
                     # corners off the glass (uicheck TOUCH-13).
                     {"t": "col", "id": "side", "w": "fill", "gap": "2mm",
                      "when": {"wide": {"w": "32%", "grow": 0,
                                        "justify": "center"},
                               "round": {"w": "85%"}},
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


# Four slats down, half turned, motor idle. LumiLang formats no numbers - the
# server owns the screen, so it owns the units too.
STATE = {"pos": 40, "pos_txt": "40%", "tilt": 45, "tilt_txt": "45°", "drive": 0}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
