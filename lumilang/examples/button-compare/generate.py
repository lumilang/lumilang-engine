#!/usr/bin/env python3
"""Generate button-compare.lumi.json - the native `button` beside one
composed from `row` + `label` (#887), at rest, pressed, checked, disabled.

The composed button is one class whose `states` bodies carry every look
(UI-54); its `checked` is bound to state and a tap only asks (UI-56). The
native button is left exactly as it draws itself. The pressed row is held
down in the static renders by `press` (render.sh's `--press`).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import read  # noqa: E402

# One face for both, so the only difference is where the state looks come
# from: the native button draws its own pressed colour, `key` states all four.
FACE = {"background-color": "surface-2", "color": "fg", "height": "7mm", "grow": 1}
KEY = {"align": "center", "justify": "center",
       "while": [{"state": "pressed", "background-color": "surface-3"},
                 {"state": "checked", "background-color": "accent", "color": "on-accent"},
                 {"state": "disabled", "background-opacity": 40, "color": "muted"}]}

ROWS = [("rest", {}), ("press", {}), ("checked", {"checked": read("on", eq=1)}), ("off", {"disabled": True})]
CAPTION = {"rest": "Rest", "press": "Pressed", "checked": "Checked", "off": "Disabled"}


def pair(row, extra):
    """One row: its caption, the native button, the composed one."""
    return {"type": "row", "width": "fill", "gap": "2mm", "align": "center", "children": [
        {"type": "label", "class": "caption", "text": CAPTION[row]},
        # Both emit on tap; `checked` is set by the state that comes back, never by the tap.
        {"type": "button", "id": f"n_{row}", "class": "face", "text": "Native",
         "on": {"tap": f"compare.{row}"}, **extra},
        {"type": "row", "id": f"c_{row}", "class": ["face", "key"], "on": {"tap": f"compare.{row}"}, **extra,
         "children": [{"type": "label", "text": "Composed"}]},
    ]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "button_compare",
        "classes": {"face": FACE, "key": KEY, "caption": {"font": "label", "color": "muted", "width": "14mm"}},
        "root": {"type": "col", "width": "fill", "height": "fill", "padding": "1.5mm", "gap": "1.5mm",
                 "justify": "center", "children": [pair(r, e) for r, e in ROWS]},
    }


STATE = {"on": 1}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
