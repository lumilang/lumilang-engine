#!/usr/bin/env python3
"""Generate music-player.lumi.json - an unconstrained design; NOTES.md
has the gap list of what it cannot build today, and why."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

RAY_COUNT = 7

STATE = {"position": 12}


def _styles():
    return {
        "root": {"bg": "#c23a7a", "bg_to": "#e0679f", "bg_axis": "v",
                  "pad": "6mm"},
        "card": {"bg": "#ffffff", "opa": 235, "radius": "5mm", "pad": "4mm",
                   "gap": "2mm"},
        "title": {"font": "title", "color": "#2b2440"},
        "artist": {"font": "body", "color": "#6a6080"},
        "genre": {"font": "caption", "color": "#8f88a0"},
        "icn": {"font": "icon", "color": "#4a4260"},
        "time": {"font": "caption", "color": "#8f88a0"},
        "link": {"font": "caption", "color": "#8a5cff"},
        "scrub": {"bg": "#e3ddee", "bg_to": "#8a5cff", "bg_axis": "h",
                    "radius": "1mm"},
        "disc": {"bg": "#3a3550", "bg_to": "#7a5aa0", "bg_axis": "v",
                   "radius": "40mm"},
        "ray": {"line_color": "#a6b8ff", "line_w": "0.6mm"},
        "playbtn": {"bg": "#7a5aff", "bg_to": "#5a3adf", "bg_axis": "v",
                     "radius": "40mm", "color": "#ffffff", "font": "icon"},
    }


def _row(children, **extra):
    node = {"t": "row", "align": "center", "children": children}
    node.update(extra)
    return node


def _lbl(style, text, **extra):
    return {"t": "label", "s": style, "text": text, **extra}


def _rays():
    # 2N+1 points (closing repeat) must fit LUMILANG_POINTS_MAX_EXPANDED (16).
    step = 360.0 / (RAY_COUNT * 2)
    pts = {"each": {"count": RAY_COUNT * 2 + 1,
                      "x": {"expr": "50%% + (42%%+8%%*cos(i*180))"
                                    "*cos(i*%g)" % step},
                      "y": {"expr": "50%% + (42%%+8%%*cos(i*180))"
                                    "*sin(i*%g)" % step}}}
    return {"t": "line", "s": "ray", "w": "44mm", "h": "44mm",
            "points": [pts]}


def _disc():
    return {"t": "box", "w": "44mm", "h": "44mm", "children": [
        _rays(),
        _row([{"t": "box", "w": "20mm", "h": "20mm", "s": "disc"}],
             w="fill", h="fill", justify="center"),
    ]}


def _header():
    return {"t": "col", "gap": "0.3mm", "children": [
        _lbl("title", "Waiting for true love"),
        _lbl("artist", "The John Smith Band"),
        _lbl("genre", "Rock · 1997"),
    ]}


def _transport():
    # Escaped: literal private-use glyphs get silently stripped by tooling.
    return _row([
        _lbl("icn", "\ue422", id="shuffle"),
        _lbl("icn", "\ue5a4", id="prev"),
        _lbl("playbtn", "\ue39e", id="play_pause"),
        _lbl("icn", "\ue5a6", id="next"),
    ], gap="3mm")


def _scrub_row():
    return _row([
        {"t": "bar", "id": "scrub", "s": "scrub", "grow": 1, "h": "1.6mm",
         "value": {"$": "position", "min": 0, "max": 100}},
        _lbl("time", "0:16"),
    ], gap="1.6mm")


def _left_col():
    return {"t": "col", "grow": 1, "gap": "2mm", "children": [
        _header(),
        _transport(),
        _scrub_row(),
        _lbl("link", "ALL TRACKS"),
    ]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "music_player",
        "styles": _styles(),
        "root": {
            "t": "row", "w": "fill", "h": "fill", "s": "root",
            "align": "center", "children": [
                {"t": "box", "s": "card", "grow": 1, "children": [
                    _row([_left_col(), _disc()], w="fill"),
                ]},
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
