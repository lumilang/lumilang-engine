#!/usr/bin/env python3
"""Generate toggle-settings.lumi.json - a settings card of `toggle`s, the
example the native toggle (UI-124) is drawn against: on, off, bound to state
and disabled, at a panel's own size and wider.

Each toggle's `value` is bound and its `change` only asks; the state that
comes back moves the knob (SPEC.md: the server owns it).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

ROWS = [
    ("wifi", "Wi-Fi", "Home network", {}),
    ("bluetooth", "Bluetooth", "Off", {}),
    ("night", "Night mode", "From 22:00", {}),
    ("update", "Auto update", "Set by the installer", {"disabled": True}),
]


def row(key, title, detail, extra):
    """One setting: its title and a line under it, the toggle at the end."""
    return {"type": "row", "width": "fill", "align": "center", "justify": "space-between", "children": [
        {"type": "col", "gap": "0.3mm", "align": "start", "children": [
            {"type": "label", "text": title},
            {"type": "label", "class": "detail", "text": detail},
        ]},
        {"type": "toggle", "id": key, "value": {"$": key}, "on": {"change": f"settings.{key}"}, **extra},
    ]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "toggle_settings",
        "classes": {"detail": {"font": "label", "color": "muted"}},
        "root": {"type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1mm", "children": [
            {"type": "label", "style": {"font": "title", "color": "fg"}, "text": "Settings"},
            {"type": "col", "width": "fill", "gap": "1.2mm",
             "style": {"background-color": "surface-1", "border-radius": "1.5mm", "padding": "1.5mm"},
             "children": [row(*r) for r in ROWS]},
        ]},
    }


STATE = {"wifi": 1, "bluetooth": 0, "night": 1, "update": 1}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
