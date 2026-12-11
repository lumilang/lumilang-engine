#!/usr/bin/env python3
"""garden on the five boards in its four sample states (_roomcheck.py says what is held).

    python3 lumilang/examples/garden/test_garden.py

@req UI-64 @req UI-65
"""
from pathlib import Path
from sys import path

HERE = Path(__file__).absolute().parent
path.insert(0, str(HERE.parent))
import _roomcheck  # noqa: E402


def targets(classes):
    """A round panel keeps the outer two beds and drops the middle one and the lamp."""
    return {"z1", "z3"} if "round" in classes else {"z1", "z2", "z3", "lamp"}


raise SystemExit(_roomcheck.main(HERE / "garden.lumi.json", targets))
