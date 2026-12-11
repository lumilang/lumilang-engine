#!/usr/bin/env python3
"""Generate pages_snap.lumi.json - the four pages stacked in a column that scrolls and snaps a page at a time.

The pages and their content are pages/'s, built by `_pages.py`.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _pages import variant  # noqa: E402

DOC, STATE = variant("pages_snap")

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: DOC, STATE))
