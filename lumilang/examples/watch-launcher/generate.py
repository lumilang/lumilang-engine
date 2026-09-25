#!/usr/bin/env python3
"""Generate watch-launcher.lumi.json - a watch-style launcher: eight app
buttons on a ring from one `repeat` node (UI-51), each placed with `at` at
`{"radius": R, "angle": i*360/total}` and labelled and wired from
`repeat.binding` - an icon array and a verb array - with the time in the
middle.

Every size is a percentage of the ring's `fill` box, so the picture is the
same at any density; what that means for a finger is in NOTES.md.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

# (icon, verb): Phosphor Regular codepoints this build's icon face carries.
APPS = [
    ("", "app.music"),     # music-notes
    ("", "app.calendar"),  # calendar
    ("", "app.timer"),     # timer
    ("", "app.weather"),   # sun
    ("", "app.camera"),    # camera
    ("", "app.settings"),  # gear
    ("", "app.alarms"),    # bell
    ("", "app.lights"),    # lightbulb
]

# Of the ring box (50 reaches its edge): the largest button eight can have
# with 2 mm between neighbours and every corner on a round glass.
BUTTON = "17%"
RADIUS = 37

NOTE = ("under the 7 mm floor on purpose: eight targets round a 1.28-1.43 in "
        "watch face fit about 4 mm each - a demo of the watch-style ring, "
        "not a launcher to ship")


def build_doc():
    return {
        "lumilang": 1,
        "id": "watch_launcher",
        "styles": {
            "app": {"font": "icon", "radius": 256, "bg": "surface2", "color": "fg"},
            "time": {"font": "title"},
        },
        "root": {
            "t": "box", "id": "ring", "w": "fill", "h": "fill", "pad": 0,
            "children": [
                {
                    "t": "repeat", "count": len(APPS),
                    "binding": {"icon": {"$": "icons"}, "verb": {"$": "verbs"}},
                    "children": [
                        {"t": "button", "id": "app", "s": "app",
                         "w": BUTTON, "h": BUTTON, "text": {"$": "icon"},
                         "at": {"radius": RADIUS, "angle": {"expr": "i*360/total"}},
                         "on": {"tap": {"emit": {"$": "verb"}}},
                         "note": NOTE},
                    ],
                },
                {"t": "label", "id": "time", "s": "time",
                 "text": {"$": "time"}, "at": [50, 50]},
            ],
        },
    }


STATE = {
    "icons": [icon for icon, _ in APPS],
    "verbs": [verb for _, verb in APPS],
    "time": "10:09",
}


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
