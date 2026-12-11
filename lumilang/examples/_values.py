"""The value strings a generator writes, for lumilang/examples (tools/lumilangvalues.py holds them)."""
import sys
from pathlib import Path

# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])
sys.path.insert(0, str(ROOT / "tools"))
from lumilangvalues import Pick, Val, calc, lit, pick, read, template  # noqa: E402,F401
