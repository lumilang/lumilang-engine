#!/usr/bin/env python3
"""Generate torture_home_full.lumi.json - torture_home/ with every ha_widgets_* card on the overview (390 widgets,
213 KB). The budget no longer refuses it; it still cannot be built on dis03024h, esp32-2424s012 and m5dial (#4259).
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent))
from _common import example_module, main  # noqa: E402

if __name__ == "__main__":
    doc, state = example_module("torture_home").build(full=True)
    sys.exit(main(__file__, lambda: doc, state))
