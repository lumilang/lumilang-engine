#!/usr/bin/env python3
"""room_scene on the five boards in its four sample states (_roomcheck.py says what is held).

    python3 lumilang/examples/room_scene/test_room.py

@req UI-64 @req UI-65
"""
from pathlib import Path
from sys import path

ROOM = Path(__file__).absolute().parent
path.insert(0, str(ROOM.parent))
import _roomcheck  # noqa: E402


def targets(classes):
    """Fewer targets where 7 mm ones 2 mm apart do not fit, never smaller ones."""
    if "round" in classes:
        return {"blind", "ceiling"}
    return {"blind", "ceiling", "lamp"} | (set() if "compact" in classes else {"dimmer", "tv"})


raise SystemExit(_roomcheck.main(ROOM / "room_scene.lumi.json", targets))
