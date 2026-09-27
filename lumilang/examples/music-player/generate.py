#!/usr/bin/env python3
"""Generate music-player.lumi.json - an unconstrained design; NOTES.md
has the gap list of what it cannot build today, and why."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

RAY_COUNT = 7

STATE = {"position": 12}


CAPTION = {"font": "caption", "color": "#8f88a0"}


def _row(children, **extra):
    node = {"type": "row", "align": "center", "children": children}
    node.update(extra)
    return node


def _lbl(style, text, **extra):
    """`style` is a class name, or a single-use look as an inline dict."""
    return {"type": "label", "class" if isinstance(style, str) else "style": style,
            "text": text, **extra}


def _rays():
    # 2N+1 points (closing repeat) must fit LUMILANG_POINTS_MAX_EXPANDED (16).
    step = 360.0 / (RAY_COUNT * 2)
    pts = {"repeat": {"count": RAY_COUNT * 2 + 1,
                      "x": {"expr": "50%% + (42%%+8%%*cos(i*180))"
                                    "*cos(i*%g)" % step},
                      "y": {"expr": "50%% + (42%%+8%%*cos(i*180))"
                                    "*sin(i*%g)" % step}}}
    return {"type": "line", "width": "44mm", "height": "44mm",
            "style": {"stroke_color": "#a6b8ff", "stroke_width": "0.6mm"},
            "points": [pts]}


def _disc():
    return {"type": "box", "width": "44mm", "height": "44mm", "children": [
        _rays(),
        _row([{"type": "box", "width": "20mm", "height": "20mm",
               "style": {"background_color": "#3a3550", "gradient_to": "#7a5aa0", "gradient_direction": "to_bottom",
                         "border_radius": "40mm"}}],
             width="fill", height="fill", justify="center"),
    ]}


def _header():
    return {"type": "col", "gap": "0.3mm", "children": [
        _lbl({"font": "title", "color": "#2b2440"}, "Waiting for true love"),
        _lbl({"font": "body", "color": "#6a6080"}, "The John Smith Band"),
        _lbl(CAPTION, "Rock · 1997"),
    ]}


def _transport():
    # Escaped: literal private-use glyphs get silently stripped by tooling.
    return _row([
        _lbl("icn", "\ue422", id="shuffle"),
        _lbl("icn", "\ue5a4", id="prev"),
        _lbl({"background_color": "#7a5aff", "gradient_to": "#5a3adf", "gradient_direction": "to_bottom",
              "border_radius": "40mm", "color": "#ffffff", "font": "icon"},
             "\ue39e", id="play_pause"),
        _lbl("icn", "\ue5a6", id="next"),
    ], gap="3mm")


def _scrub_row():
    return _row([
        {"type": "bar", "id": "scrub", "grow": 1, "height": "1.6mm",
         "style": {"background_color": "#e3ddee", "gradient_to": "#8a5cff", "gradient_direction": "to_right",
                   "border_radius": "1mm"},
         "value": {"$": "position", "min": 0, "max": 100}},
        _lbl(CAPTION, "0:16"),
    ], gap="1.6mm")


def _left_col():
    return {"type": "col", "grow": 1, "gap": "2mm", "children": [
        _header(),
        _transport(),
        _scrub_row(),
        _lbl({"font": "caption", "color": "#8a5cff"}, "ALL TRACKS"),
    ]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "music_player",
        "classes": {"icn": {"font": "icon", "color": "#4a4260"}},
        "root": {
            "type": "row", "width": "fill", "height": "fill",
            "style": {"background_color": "#c23a7a", "gradient_to": "#e0679f", "gradient_direction": "to_bottom",
                      "padding": "6mm"},
            "align": "center", "children": [
                {"type": "box", "grow": 1,
                 "style": {"background_color": "#ffffff", "opacity": 92, "border_radius": "5mm",
                           "padding": "4mm", "gap": "2mm"},
                 "children": [
                    _row([_left_col(), _disc()], width="fill"),
                ]},
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
