#!/usr/bin/env python3
"""room_glass on the five boards in its four sample states (_roomcheck.py says what is held).

    python3 lumilang/examples/room_glass/test_room.py

"""
from pathlib import Path
from sys import path

ROOM = Path(__file__).absolute().parent
path.insert(0, str(ROOM.parent))
import _roomcheck  # noqa: E402


def targets(classes):
    """room_scene's targets: fewer where 7 mm ones 2 mm apart do not fit, never smaller ones."""
    if "round" in classes:
        return {"blind", "ceiling"}
    return {"blind", "ceiling", "lamp"} | (set() if "compact" in classes else {"dimmer", "tv"})


raise SystemExit(_roomcheck.main(ROOM / "room_glass.lumi.json", targets))
