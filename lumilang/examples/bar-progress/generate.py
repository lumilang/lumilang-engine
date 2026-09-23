#!/usr/bin/env python3
"""Generate bar-progress.lumi.json - a firmware download screen.

`bar`'s worked example for issue #332: version, bytes downloaded, and
percent are each a `$` binding driven by `bar-progress.sequence.json`
(`espresso/`'s pour uses the same shape), not a literal - so the bar
actually climbs.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402

# Inside panel/PARTITIONS.md's esp32 OTA slot (1,900,544 B).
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


# A steady climb to 62%, sixteen whole ticks of progress (espresso's pour
# is the same shape: no interpolation between readings).
_PCT = [round(62 * (i + 1) / 16) for i in range(16)]
SEQUENCE = [_reading(p) for p in _PCT]
STATE = SEQUENCE[-1]


if __name__ == "__main__":
    sys.exit(main(__file__, build_doc, STATE, SEQUENCE))
