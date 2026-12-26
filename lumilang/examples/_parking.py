"""What the parking_* examples share: one state key, a state file for each zone, paint in `style`, and an arc of points."""
import json
import math
import subprocess
import sys
import tempfile
from pathlib import Path

from _common import ROOT, main

# `d`, the distance to the stop line in cm, once in each zone: above 100 keep coming, 100 down to
# 15 slow down, 15 down to -15 stop, below -15 back up.
ZONES = {"go": 240, "slow": 62, "stop": 4, "back": -28}


def painted(doc):
    """`doc` with the paint its nodes state moved into their `style` by the checker (FMT-25): the renderer reads paint
    from `style` alone, and a committed example is also drawn by tools that do not run the checker first."""
    with tempfile.TemporaryDirectory() as scratch:
        written = Path(scratch) / "document.lumi.json"
        written.write_text(json.dumps(doc, ensure_ascii=False))
        done = subprocess.run(["node", "--no-warnings", str(ROOT / "node_modules" / ".bin" / "lumilangcheck"), str(written), "--emit"],
                              capture_output=True, text=True)
    if done.returncode:
        sys.exit(f"lumilangcheck refused the document it was asked to emit (exit {done.returncode}):\n{done.stdout}{done.stderr}")
    return json.loads(done.stdout)


def parking(generator_file, build_doc, zones=ZONES, default="stop", **local):
    """_common.main() with the reading of `default` as the example's own state and a state file per other zone; `local` are keys only the panel writes."""
    name = Path(generator_file).absolute().parent.name
    others = {f"{name}-{zone}.state.json": {"d": distance, **local} for zone, distance in zones.items() if zone != default}
    return main(generator_file, lambda: painted(build_doc()), {"d": zones[default], **local}, extra=others)


def ellipse_arc(centre_x, centre_y, radius_x, radius_y, start, end, count):
    """`count` points along an ellipse from `start` to `end` degrees, both ends included."""
    turn = (end - start) / (count - 1)
    angles = [math.radians(start + turn * step) for step in range(count)]
    return [(centre_x + radius_x * math.cos(angle), centre_y + radius_y * math.sin(angle)) for angle in angles]
