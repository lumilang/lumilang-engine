#!/usr/bin/env python3
"""Generate pages_sheet.lumi.json - pages/'s local key, and a sheet over it for what a page has no room for.

The pages and their content are pages/'s, built by `_pages.py`.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import main  # noqa: E402
from _pages import variant  # noqa: E402

DOC, STATE = variant("pages_sheet")
# the sheet up, for the renders
EXTRA = {"pages_sheet-open.state.json": {**STATE, "more": 1}}

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: DOC, STATE, extra=EXTRA))
