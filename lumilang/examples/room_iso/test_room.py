#!/usr/bin/env python3
"""room_iso held on the five boards in its four sample states, by the check the rooms share."""
# @req UI-64 @req UI-65
import os.path
import sys

ROOM = os.path.dirname(os.path.abspath(__file__))
sys.path.append(os.path.dirname(ROOM))
from _roomcheck import main  # noqa: E402

PARTS = {"ceiling", "lamp", "tv", "blind", "cord"}


def targets(classes):
    """A disc keeps the ceiling light alone; a compact panel drops the cord's grip."""
    return {"ceiling"} if "round" in classes else PARTS - ({"cord"} if "compact" in classes else set())


sys.exit(main(os.path.join(ROOM, "room_iso.lumi.json"), targets))
