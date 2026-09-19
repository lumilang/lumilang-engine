#!/usr/bin/env python3
"""One-off: emit window-blinds-bound-height.lumi.json. Not wired into
examples/check_examples.py (no generate.py in the sense that check's own
convention expects) - this probes an undecided design track, not a shipped
capability; NOTES.md says why.

tools/websim/test_resident.js carries a named, filed exception for this
example (issue #750): 2+ objects with a literal pixel `h` and a
`bg`-carrying style anywhere in the document render one geometry wrong the
second time a display is re-created in one process - reproduced with plain
literals, not a UI-41 binding defect, and predates the resident renderer.
Not worked around here; the document keeps its real styling."""
import json
from blinds_physics import N

styles = {
    "sheet": {"pad": "2mm", "gap": "2mm"},
    "cap": {"color": "muted", "font": "caption"},
    "num": {"color": "fg", "font": "title"},
    "glass": {"bg": "cool", "radius": "2mm", "gap": 0},
    "slat": {"w": "fill", "bg": "surface3"},
}

slats = [
    {"t": "box", "s": "slat", "h": {"$": f"slat{i}_h"}}
    for i in range(N)
]

doc = {
    "lumilang": 1,
    "id": "window_blinds_bound_height",
    "styles": styles,
    "root": {
        "t": "col", "s": "sheet", "w": "fill", "h": "fill",
        "children": [
            {
                "t": "row", "w": "fill", "align": "center", "gap": "2mm",
                "children": [
                    {"t": "label", "s": "num", "grow": 1, "text": "Living room"},
                    {"t": "label", "s": "cap", "text": {"$": "tilt_txt"}},
                    {"t": "label", "s": "num", "text": {"$": "pos_txt"}},
                ],
            },
            {
                "t": "col", "id": "window", "s": "glass", "w": "fill", "h": 220,
                "children": [
                    {
                        "t": "col", "id": "slats", "w": "fill",
                        "children": slats,
                    }
                ],
            },
        ],
    },
}

print(json.dumps(doc, indent=2))
