#!/usr/bin/env python3
"""Generate pages.lumi.json - four existing examples as the pages of one document, a local key picking one.

Every variant in pages_* is built by `_pages.py`; this one shows a page while
`page` names it, and the dots set `page` on the panel. over_budget/pages_sonos
is the same document with sonos_mixer as page 2, kept past the device's
budget on purpose.
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))
from _common import main  # noqa: E402
from _pages import variant  # noqa: E402

DOC, STATE = variant("pages")
# each page shown, for the renders
EXTRA = {f"pages-p{n}.state.json": {**STATE, "page": n} for n in (2, 4, 5)}

if __name__ == "__main__":
    sys.exit(main(__file__, lambda: DOC, STATE, extra=EXTRA,
                  over_budget={"pages_sonos": variant("pages_sonos")}))
