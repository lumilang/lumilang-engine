#!/usr/bin/env python3
"""Generate pages_sonos.lumi.json - pages/ with sonos_mixer as page 2, built by `_pages.py`. It was refused on
every board until the budget charged the page a key shows rather than all four (#1445).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _pages import variant  # noqa: E402

if __name__ == "__main__":
    doc, state = variant("pages_sonos")
    sys.exit(main(__file__, lambda: doc, state))
