#!/usr/bin/env python3
"""Generate button-events.lumi.json - one control for each thing a finger's press delivers: a tap, a hold, a held
button's run, a key that is 1 only while the finger is down, and the list pulled down past its start. Each shows what
the panel delivered. @req UI-197 @req UI-207
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402

FACE = {"width": "fill", "height": "9mm", "background-color": "surface-2", "border-radius": "2mm"}
LIT = {"background-color": "accent", "color": "on-accent", "duration": 0}   # a finger is there


def heard(key, verb):
    """An action that counts itself in `key` and reports `verb` with the count."""
    return {"set": {key: "{" + key + " + 1}"}, "emit": verb}


def button(id_, text, actions):
    return {"type": "button", "id": id_, "class": "face", "text": text, "while": [{"state": "pressed", **LIT}],
            "on": actions}


def build_doc():
    step = heard("steps", "button.step")
    talk = {"type": "col", "id": "talk", "class": "face", "align": "center", "justify": "center",
            "while": [{"state": "{talking == 1}", **LIT}],
            "drag": {"pressed": "talking"},   # no parts: the key alone, and nothing is reported
            "children": [{"type": "label", "id": "talk_heard", "text": "{talking == 1 ? 'Talking' : 'Hold to talk'}"}]}
    return {
        "lumilang": 1,
        "id": "button_events",
        "classes": {"face": FACE},
        # scrolls where the four do not fit, and the scroll then takes a press that moves
        "root": {"type": "col", "id": "controls", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2.5mm", "scroll": "y",
                 "overscroll": "bounce", "when": {"compact": {"overscroll": "clamp"}},
                 # a pull sets `refreshing` until the server clears it, so a second pull meanwhile reports nothing
                 "on": {"pull": {"set": {"pulls": "{pulls + 1}", "refreshing": 1}, "emit": "button.pull"}}, "refreshing": "{refreshing == 1}",
                 "children": [
                     {"type": "label", "id": "pulled", "width": "fill", "text": "Pulled: {pulls}"},
                     {"type": "label", "id": "refreshing", "text": "Refreshing until the server answers", "hidden": "{refreshing == 0}"},
                     button("tap", "Tap: {taps}", {"tap": heard("taps", "button.tap")}),
                     button("hold", "Hold: {holds}, tap: {short_taps}",
                            {"tap": heard("short_taps", "button.short"), "hold": heard("holds", "button.hold")}),
                     # a tap steps once; held, the same action runs at the panel's rate
                     button("step", "Step: {steps}", {"tap": step, "repeat": step}),
                     talk,
                 ]},
    }


STATE = {"taps": 0, "short_taps": 0, "holds": 0, "steps": 0, "talking": 0, "pulls": 0, "refreshing": 0}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
