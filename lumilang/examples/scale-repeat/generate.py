#!/usr/bin/env python3
"""Generate scale-repeat.lumi.json - a 270-degree dial of 41 ticks, every fifth a labelled major, drawn by one `shapes`
group: the ticks a repeat of lines, the nine numbers the group's own labels (UI-59, UI-31), a needle beside it.

A step of 6.75 degrees is no whole degree, which `line.ticks` cannot take; a repeat turns each tick by its own index.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import calc  # noqa: E402

DIAL = "40mm"
TICKS, EVERY, SWEEP, START = 41, 5, 270, 135   # START: the first tick, degrees clockwise from three o'clock


def tick(length, style, turn, hidden=None):
    """One tick from the rim inwards, at twelve o'clock in its own 0-100 box, turned into place."""
    shape = {"type": "line", "style": style, "points": [[50, 0], [50, length]], "rotate": calc(turn)}
    if hidden:
        shape["hidden"] = calc(hidden)
    return shape


def dial():
    step = SWEEP / (TICKS - 1)
    position = "(k * 11 + i)"   # 41 ticks as 4 x 11: a repeat counts to 16
    minor = tick(4, {"stroke-color": "muted", "stroke-width": "0.3mm"}, f"{position} * {step} - {360 - START - 90}", f"({position} > {TICKS - 1}) + ({position} % {EVERY} == 0)")
    major = tick(7, {"stroke-color": "fg", "stroke-width": "0.4mm"}, f"i * {step * EVERY} - {360 - START - 90}")
    numbers = [{"type": "label", "class": "number", "text": str(major_index * 10),
                "at": {"radius": 33, "angle": round((START + major_index * step * EVERY) % 360, 2)}}
               for major_index in range((TICKS - 1) // EVERY + 1)]
    return {"type": "shapes", "width": "100%", "height": "100%", "children": [
        {"type": "repeat", "count": 4, "as": "k", "children": [{"type": "repeat", "count": 11, "children": [minor]}]},
        {"type": "repeat", "count": (TICKS - 1) // EVERY + 1, "children": [major]}, *numbers]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "scale_repeat",
        "classes": {"number": {"font": "caption", "color": "fg"}},
        "root": {"type": "col", "width": "fill", "height": "fill", "align": "center", "justify": "center", "gap": "2mm", "children": [
            {"type": "box", "width": DIAL, "height": DIAL, "children": [
                dial(),
                {"type": "line", "style": {"stroke-color": "accent", "stroke-width": "0.6mm"}, "width": "100%", "height": "100%",
                 "needle": {"value": {"$": "speed", "min": 0, "max": 80}, "length": 40, "from": START, "to": (START + SWEEP) % 360}}]},
            {"type": "label", "style": {"font": "title", "color": "fg"}, "text": {"$": "speed", "step": 1, "min": 0, "max": 80}}]},
    }


STATE = {"speed": 47}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
