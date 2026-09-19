#!/usr/bin/env python3
"""Generate bar-progress.lumi.json - a firmware download screen.

The worked example for issue #332 started as a `bar` in a card with a label
- proving the `generate.py` / `--check` / `render.sh` / `NOTES.md` pipeline
against a node kind that already ships (`bar`). It carried a hardcoded
`value: 62` and a hardcoded `"62%"` label: a picture of a download, not one.

This is what an OTA screen plausibly shows while a firmware image is in
flight (`panel/PARTITIONS.md`'s own OTA slots, `panel/base.txt`'s own
version scheme): the version being fetched, bytes moved against the total,
and the same percentage as a number - and every one of those three is a `$`
binding now, not a literal, driven by `bar-progress.sequence.json` the way
`espresso/`'s pour drives its readings. Speed/ETA is left off: three bound
lines already fill a 320x240 card without a fourth.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

# A plausible OTA image against panel/PARTITIONS.md's own esp32 slot
# (1,900,544 B) - comfortably inside it, the way a real build is.
TOTAL_BYTES = 1_600_000
VERSION = "v0.1.3"  # panel/base.txt is "0.1.2"; this is the next one


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "bar_progress",
        "styles": {
            "card": {"bg": "surface", "radius": "1.5mm", "pad": "1.2mm"},
            "title": {"font": "lg", "color": "fg"},
            "muted": {"font": "sm", "color": "muted"},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill", "pad": "1.5mm", "gap": "1mm",
            "children": [
                {"t": "label", "id": "title", "s": "title", "text": "Download"},
                {
                    "t": "col", "s": "card", "w": "fill", "gap": "0.6mm",
                    "children": [
                        {"t": "label", "id": "version", "s": "muted",
                         "text": {"$": "version_txt"}},
                        {"t": "bar", "id": "progress", "w": "fill", "h": 12,
                         "value": {"$": "pct", "min": 0, "max": 100}},
                        {
                            "t": "row", "w": "fill", "justify": "between",
                            "children": [
                                {"t": "label", "id": "bytes_txt", "s": "muted",
                                 "text": {"$": "bytes_txt"}},
                                {"t": "label", "id": "progress_txt",
                                 "s": "muted", "text": {"$": "pct_txt"}},
                            ],
                        },
                    ],
                },
            ],
        },
    }


def _reading(pct):
    downloaded = round(TOTAL_BYTES * pct / 100)
    return {
        "version_txt": VERSION,
        "pct": pct,
        "pct_txt": f"{pct}%",
        "bytes_txt": f"{downloaded / 1e6:.1f} / {TOTAL_BYTES / 1e6:.1f} MB",
    }


# A slow, steady climb to 62% - the settled reading the original literal
# document carried - stepped the way espresso's pour is: sixteen readings,
# each a whole tick of real progress, not an interpolation between two.
_PCT = [round(62 * (i + 1) / 16) for i in range(16)]
SEQUENCE = [_reading(p) for p in _PCT]
STATE = SEQUENCE[-1]


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, SEQUENCE))
