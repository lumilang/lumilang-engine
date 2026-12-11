#!/usr/bin/env python3
"""Generate pages_overview.lumi.json - a grid of the four pages; a tap opens one full screen, a key comes back.

The pages and their content are pages/'s, built by `_pages.py`.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _pages import variant  # noqa: E402

DOC, STATE = variant("pages_overview")

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: DOC, STATE))
