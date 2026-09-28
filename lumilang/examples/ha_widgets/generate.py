#!/usr/bin/env python3
"""Generate ha_widgets.lumi.json - the standard tile for the 13 Home Assistant domains a tap acts on.

`tile` flips `<id>.on` on the panel and reports `<id>.toggle`; `tile_run`
reports `<id>.run`; the last tile, `tile_nav`, opens the page of readings.
The entities are in `pages.py`, every widget family's component in the `ha` library, `lumilang/lib/ha/`.
"""
from pages import write

raise SystemExit(write(__file__))
