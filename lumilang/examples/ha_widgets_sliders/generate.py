#!/usr/bin/env python3
"""Generate this directory's ha_widgets gallery page: its entities are in
`ha_widgets/pages.py`, every widget family's component in the `ha` library, `lumilang/lib/ha/`.
"""
import sys
from os import path

sys.path.insert(0, path.join(path.dirname(path.abspath(__file__)), "..", "ha_widgets"))
import pages  # noqa: E402

sys.exit(pages.write(__file__))
