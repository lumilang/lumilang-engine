#!/usr/bin/env python3
"""Generate flight_controls.lumi.json - a small flight display flown by the finger (UI-91): the attitude
indicator is an x+y stick from touch-down that springs back to level (`release: spring`), a pad on the
same keys lets go with `restore` instead, and a relative drag along the heading tape keeps its bug.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _instrument import ATTITUDE_CLASSES, attitude_children, inline_single_use  # noqa: E402
from _values import calc, pick, read  # noqa: E402


ROLL, PITCH = 45, 20       # the stick's travel: bank and pitch at full deflection
SPRING = {"duration": 700}
HDG_W, HDG_SPAN = 36, 60   # the heading tape: mm wide, degrees across, so the bug moves with the finger
K_SPD, K_ALT, K_HDG = 50 / 30, 50 / 300, 100 / HDG_SPAN    # percent of a tape per kt, ft, degree
MAGENTA = "#e04ad8"


def attitude_dial():
    # no `ease` on the binding: the finger moves it, the drag's spring animates, a restore jumps
    return {"type": "shapes", "width": "fill", "height": "fill",
            "binding": {"pitch": {"$": "pitch"}, "roll": {"$": "roll"}},
            # no `hidden` on a rung: a finger writes `pitch`, so the corner masks cover a rung past the dial
            "children": attitude_children(hide_far_rungs=False)}


def fcap(text, **kw):
    return {"type": "label", "class": "fcap", "text": text, **kw}


def stick():
    """The attitude indicator is the stick: absolute from touch-down, x banks, y pitches, springs to level (#1666)."""
    return {"type": "box", "id": "stick", "width": "fill", "height": "fill", "padding": 0,
            "drag": {"x": {"set": "roll", "min": -ROLL, "max": ROLL, "rest": 0, "ease": SPRING},
                     "y": {"set": "pitch", "min": -PITCH, "max": PITCH, "rest": 0, "ease": SPRING},
                     "start": "press", "pressed": "stick_dn", "release": "spring"},
            "children": [
                attitude_dial(),
                {"type": "col", "at": [9, 14], "gap": 0, "when": {"round": {"hidden": True}}, "children": [
                    fcap("Stick", style={"while": [{"state": read("stick_dn", eq=1), "color": "fg", "duration": 0}]}),
                    fcap("springs")]},
                {"type": "col", "at": [91, 14], "gap": 0, "align": "end", "when": {"round": {"hidden": True}}, "children": [
                    {"type": "row", "gap": "1mm", "children": [fcap("P"), {"type": "label", "class": "fnum", "text": {"$": "pitch", "min": -99, "max": 99, "step": 1}}]},
                    {"type": "row", "gap": "1mm", "children": [fcap("R"), {"type": "label", "class": "fnum", "text": {"$": "roll", "min": -99, "max": 99, "step": 1}}]}]}]}


def tape(tid, key, k, step, labels, side, trend):
    """A vertical tape centred on `key`: ticks every `step`, a label repeat from the state's arrays,
    a trend bar the stick's pitch drives, and the reading boxed at the centre."""
    tick_x, label_x = (88, 40) if side == "right" else (12, 60)
    base = f"floor({key} / {step}) * {step} - {7 * step}"
    ticks = {"type": "repeat", "count": 15, "children": [
        {"type": "box", "class": pick(calc(f"(tb + i * {step}) % {2 * step} == 0"), "tick_major", "tick"),
         "at": {"x": tick_x, "y": calc(f"50 - (tb + i * {step} - {key}) * {k:.4f}")}}]}
    bar = {"type": "box", "class": "trend", "height": calc("abs(pitch) * 1.5 * 1%"),
           "at": {"x": tick_x, "y": calc(f"50 + pitch * {0.75 * trend}")}}
    marks = {"type": "repeat", "count": len(STATE[f"{labels}_d"]),
             "binding": {"t": {"$": f"{labels}_t"}, "d": {"$": f"{labels}_d"}}, "children": [
                 {"type": "label", "class": "fcap", "text": read("t"),
                  "at": {"x": label_x, "y": calc(f"50 - (d - {key}) * {k:.4f}")}}]}
    reading = {"type": "box", "class": "readout", "width": "fill", "height": "5mm", "at": [50, 50], "children": [
        {"type": "label", "class": "fnum", "width": "fill", "text-align": "center",
         "text": {"$": key, "min": 0, "max": 99999, "step": 1}}]}
    return {"type": "box", "id": tid, "class": "tape", "height": "fill", "padding": 0,
            "when": {"round": {"hidden": True}},
            "children": [{"type": "shapes", "width": "fill", "height": "fill",
                          "binding": {"tb": calc(base)}, "children": [ticks, bar]}, marks, reading]}


def heading():
    """A heading tape; a drag along it moves the magenta bug, relative, the finger's own distance, kept."""
    off = "((hdg_bug - hdg + 540) % 360 - 180)"
    ticks = {"type": "repeat", "count": 15, "children": [
        {"type": "box", "class": pick(calc("(hb + i * 5) % 10 == 0"), "htick_major", "htick"),
         "at": {"x": calc(f"50 + (hb + i * 5 - hdg) * {K_HDG:.4f}"), "y": 0}}]}
    bug = {"type": "box", "class": "bug", "at": {"x": calc(f"clamp(50 + {off} * {K_HDG:.4f}, 3, 97)"), "y": 10}}
    lubber = {"type": "polygon", "class": "lubber", "width": "3mm", "height": "2mm", "at": [50, 9],
              "points": [[0, 0], [100, 0], [50, 100]]}
    marks = {"type": "repeat", "count": len(STATE["hdg_d"]),
             "binding": {"t": {"$": "hdg_t"}, "d": {"$": "hdg_d"}}, "children": [
                 {"type": "label", "class": "fcap", "text": read("t"),
                  "at": {"x": calc(f"50 + (d - hdg) * {K_HDG:.4f}"), "y": 70}}]}
    return {"type": "box", "id": "hdg_tape", "class": "tape", "width": f"{HDG_W}mm", "height": "fill", "padding": 0,
            "drag": {"x": {"set": "hdg_bug", "min": 0, "max": 360, "cyclic": True,
                           "travel": f"{HDG_W * 360 // HDG_SPAN}mm"}, "mode": "relative"},
            "children": [{"type": "shapes", "width": "fill", "height": "fill",
                          "binding": {"hb": calc("floor(hdg / 5) * 5 - 35")}, "children": [ticks, bug, lubber]},
                         marks]}


def snap_pad():
    """A second stick on the same keys that lets go with `restore`: the dial jumps back instead of sweeping."""
    dot = {"x": calc(f"50 + roll * {40 / ROLL:.4f}"), "y": calc(f"50 + pitch * {40 / PITCH:.4f}")}
    return {"type": "box", "id": "snap", "width": "14mm", "height": "fill", "padding": 0,
            "style": {"background-color": "surface-2", "border-radius": "2mm",
                      "while": [{"state": read("snap_dn", eq=1), "background-color": "accent-container", "duration": 0}]},
            "drag": {"x": {"set": "roll", "min": -ROLL, "max": ROLL, "travel": "20mm"},
                     "y": {"set": "pitch", "min": -PITCH, "max": PITCH, "travel": "20mm"},
                     "mode": "relative", "start": "press", "pressed": "snap_dn", "release": "restore"},
            "children": [
                {"type": "shapes", "width": "fill", "height": "fill", "children": [
                    {"type": "box", "class": "cross", "width": "70%", "height": 1},
                    {"type": "box", "class": "cross", "width": 1, "height": "70%"},
                    {"type": "box", "class": "dot", "width": "1.6mm", "height": "1.6mm", "at": dot}]},
                fcap("Snap", at=[50, 18], style={"color": "fg", "while": [{"state": read("snap_dn", eq=1), "color": "on-accent-container", "duration": 0}]})]}


def build_doc():
    readouts = {"type": "col", "gap": 0, "justify": "center", "height": "fill", "when": {"round": {"hidden": True}},
                "children": [
                    {"type": "row", "gap": "1mm", "children": [fcap("HDG"), {"type": "label", "class": "fnum",
                                                                             "text": {"$": "hdg", "min": 0, "max": 360, "step": 1}}]},
                    {"type": "row", "gap": "1mm", "children": [fcap("BUG", style={"color": "fg"}), {"type": "label", "class": "fnum",
                                                                             "text": {"$": "hdg_bug", "min": 0, "max": 360, "step": 1}}]}]}
    doc = {
        "lumilang": 1,
        "id": "flight_controls",
        "classes": {
            **ATTITUDE_CLASSES,
            "fcap": {"font": "caption", "color": "muted"},
            "fnum": {"font": "label", "color": "fg"},
            "tape": {"background-color": "surface-1", "border-radius": "1mm"},
            "tick": {"background-color": "muted", "width": "1.2mm", "height": 1},
            "tick_major": {"background-color": "fg", "width": "2mm", "height": 1},
            "trend": {"background-color": MAGENTA, "width": "0.8mm"},
            "readout": {"background-color": "bg", "border-width": 1, "border-color": "fg", "border-radius": "0.5mm", "padding": 0},
            "htick": {"background-color": "muted", "width": 1, "height": "1.2mm"},
            "htick_major": {"background-color": "fg", "width": 1, "height": "2.2mm"},
            "bug": {"background-color": MAGENTA, "width": "2.4mm", "height": "1.6mm", "border-radius": "0.4mm"},
            "lubber": {"fill-color": "fg"},
            "cross": {"background-color": "outline"},
        },
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "2mm",
            "when": {"round": {"padding": "11mm"}},
            "children": [
                {"type": "row", "width": "fill", "height": "fill", "gap": "1.5mm", "children": [
                    {**tape("spd_tape", "spd", K_SPD, 5, "spd", "right", 1), "width": "10mm"},
                    stick(),
                    {**tape("alt_tape", "alt", K_ALT, 50, "alt", "left", -1), "width": "12mm"}]},
                {"type": "row", "width": "fill", "height": "10mm", "gap": "2mm", "justify": "center",
                 "children": [heading(), readouts, snap_pad()]}]},
    }
    return inline_single_use(doc)


# The tapes' labels are the server's: the marks within reach of the reading, as text and as a position.
SPD, ALT, HDG = 112, 2450, 274
CARD = {0: "N", 90: "E", 180: "S", 270: "W"}
STATE = {
    "pitch": 0, "roll": 0, "stick_dn": 0, "snap_dn": 0,
    "spd": SPD, "spd_d": list(range(80, 150, 10)), "spd_t": [str(v) for v in range(80, 150, 10)],
    "alt": ALT, "alt_d": list(range(2200, 2800, 100)), "alt_t": [str(v) for v in range(2200, 2800, 100)],
    "hdg": HDG, "hdg_bug": 290,
    "hdg_d": list(range(250, 310, 10)), "hdg_t": [CARD.get(v % 360, str(v % 360 // 10)) for v in range(250, 310, 10)],
}

# The stick held banked right and nose up, the bug dragged on to 300.
HELD = {**STATE, "roll": 25, "pitch": 8, "stick_dn": 1, "hdg_bug": 300}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, extra={"flight_controls-held.state.json": HELD}))
