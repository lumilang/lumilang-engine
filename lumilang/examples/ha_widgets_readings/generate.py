#!/usr/bin/env python3
"""Generate ha_widgets_readings.lumi.json - the standard tile for the 13 Home Assistant domains it reads.

`tile_info` draws the server's `<id>.state` text, lights while `<id>.on`
and reports `<id>.more`; `tile_picture` is a camera's or an image's frame,
empty until the image node (UI-60) lands. The entities are in
`ha_widgets/pages.py`, the components in `ha_widgets/ha.py`.
"""
import sys
from os import path

sys.path.insert(0, path.join(path.dirname(path.abspath(__file__)), "..", "ha_widgets"))
import pages  # noqa: E402

sys.exit(pages.write(__file__))
