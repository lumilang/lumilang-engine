"""The value strings a generator writes, for lumilang/examples (tools/lumilangvalues.py holds them)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent.parent.parent / "tools"))
from lumilangvalues import Pick, Val, calc, lit, pick, read, template  # noqa: E402,F401
