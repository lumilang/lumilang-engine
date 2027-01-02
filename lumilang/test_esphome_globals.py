#!/usr/bin/env python3
"""The ESPHome component gives a design the same time, battery and system values as LumiLang's own firmware.

    python3 lumilang/test_esphome_globals.py

Their names in globals.cpp are those of SPEC.md's table of global keys, which is generated from the published contract.

@req UI-89
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FED = "g.time.", "g.batt.", "g.sys."  # g.screen.* is the Android app's

contract = [key for key in re.findall(r"^\| `(g\.[\w.]+)` \|", (ROOT / "lumilang/SPEC.md").read_text(), re.MULTILINE) if key.startswith(FED)]
fed = re.findall(r'"(g\.[\w.]+)"', (ROOT / "esphome/components/lumilang/globals.cpp").read_text())
if not contract or fed != contract:
    sys.exit(f"esphome globals: FAIL: not the same keys in the same order: {sorted(set(fed) ^ set(contract))}")
print(f"esphome globals: ok: {len(fed)} keys, those of SPEC.md")
