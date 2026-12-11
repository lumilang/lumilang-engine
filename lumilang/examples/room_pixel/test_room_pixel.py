#!/usr/bin/env python3
"""room_pixel on the five boards in its four sample states (_roomcheck.py says what is held; @req UI-64, @req UI-65),
and crisp on each: the room is whole art pixels of a whole, even number of device pixels, each one flat colour."""
import tempfile
from json import loads
from pathlib import Path
from sys import path

PIXEL = Path(__file__).absolute().parent
path[:0] = [str(PIXEL), str(PIXEL.parent), str(PIXEL.parents[1])]
from _roomcheck import ha, main  # noqa: E402
from displaysim import read_png  # noqa: E402
from generate import H, W  # noqa: E402

DOC = PIXEL / "room_pixel.lumi.json"


def targets(classes):
    """A round face has room for one target 7 mm clear of the rest."""
    return {"ceiling"} if "round" in classes else {"blind", "ceiling", "lamp", "tv"}


def crisp(exe, board, state, tmp):
    """None, or what is wrong with the art pixels `board` draws in `state`."""
    tmp = Path(tempfile.mkdtemp(dir=tmp))
    nodes = ha.dump(exe, DOC, board, loads(state.read_text()), 1000, tmp)
    room = next(n for n in nodes if n.get("name") == "room")
    p = room["w"] // W
    if room["w"] != p * W or room["h"] != p * H or p % 2:
        return f"the room is {room['w']}x{room['h']}: not {W}x{H} art pixels of an even p"
    _, _, rows = read_png(next(tmp.glob("*/r.png")))   # dump() renders beside its tree
    at = lambda x, y: tuple(rows[y][3 * x:3 * x + 3])  # noqa: E731
    mixed = [(ax, ay) for ay in range(H) for ax in range(W)
             if len({at(room["x"] + ax * p + dx, room["y"] + ay * p + dy) for dx in range(p) for dy in range(p)}) > 1]
    return f"{len(mixed)} art pixel(s) of two colours at p={p}, first {mixed[0]}" if mixed else None


def crisp_findings(exe):
    """What is not crisp, a line per board and state."""
    with tempfile.TemporaryDirectory(prefix="crisp") as t:
        return [f"FAIL  {board[0]} {board[2]} {st.name}: {why}" for board in ha.BOARDS
                for st in sorted(PIXEL.glob("room_pixel-*.state.json")) if (why := crisp(exe, board, st, Path(t)))]


unclean = main(DOC, targets)
blurred = crisp_findings(ha.harness())
print(*blurred, sep="\n", end="\n" if blurred else "")
raise SystemExit(1 if unclean or blurred else 0)
