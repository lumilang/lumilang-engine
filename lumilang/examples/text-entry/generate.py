#!/usr/bin/env python3
"""Generate text-entry.lumi.json - three text fields a wall panel types into: a network name the
server already knows (`value` bound), a password shown as bullets and never sent to the panel, and a
door code that keeps its leading zero because a pin is text. A tap opens the panel's own keyboard;
enter reports the field's verb with the text.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _values import read  # noqa: E402


def field(id_, label, **props):
    return {"type": "col", "width": "fill", "gap": "1mm", "align": "start", "children": [
        {"type": "label", "style": {"font": "caption", "color": "muted"}, "text": label},
        {"type": "input", "id": id_, "width": "fill", "height": "10mm", **props},
    ]}


def build_doc():
    return {
        "lumilang": 1,
        "id": "text_entry",
        "root": {
            "type": "col", "width": "fill", "height": "fill", "padding": "3mm", "gap": "2.5mm",
            "children": [
                {"type": "label", "style": {"font": "title"}, "text": "Join a network"},
                field("ssid", "Network", placeholder="Network name", value={"$": "ssid"}, **{"max-length": 32},
                      on={"submit": "wifi.ssid"}),
                field("password", "Password", kind="password", placeholder="8 characters or more",
                      **{"min-length": 8}, **{"max-length": 63}, on={"submit": "wifi.join"}),
                field("code", "Door code", kind="pin", placeholder="4 to 8 digits", **{"min-length": 4}, **{"max-length": 8},
                      on={"submit": "door.code"}),
                {"type": "label", "id": "status", "style": {"color": "muted"}, "text": read("status")},
            ],
        },
    }


STATE = {"ssid": "Workshop", "status": "Not connected"}

if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE))
