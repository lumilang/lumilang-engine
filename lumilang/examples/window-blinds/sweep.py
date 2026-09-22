#!/usr/bin/env python3
"""Reproduces research/screens/window-blinds.md's "distinct pictures"
measurement against this directory's document: render_harness renders the
SAME document once per state (a fresh boot every time, which is what
render_harness always does - UI-27), only the `--state` file changes, and
only the window's own pixels are hashed - the header's `pos_txt`/`tilt_txt`
change every frame too and are not part of the claim.

    python3 sweep.py --harness ../../render_harness/build/render_harness

Requires Pillow (`apt-get install python3-pil` in a lab; not a project
dependency - this script is a one-off measurement, not shipped code).
"""
import argparse
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from blind_state import state_for

HERE = Path(__file__).resolve().parent
DOC = HERE / "window-blinds.lumi.json"
SIZE = "480x360"


def render(harness, state, out_png):
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
        json.dump(state, f)
        state_path = f.name
    r = subprocess.run([str(harness), "--doc", str(DOC), "--size", SIZE,
                        "--state", state_path, "--out", str(out_png)],
                       capture_output=True, text=True)
    Path(state_path).unlink()
    if r.returncode != 0:
        raise RuntimeError(f"render_harness failed: {r.stdout}\n{r.stderr}")


def window_bbox(harness, tmpdir, lo_state, hi_state):
    """The rectangle that differs between two extreme states, found rather
    than hard-coded against the layout. The header's own `pos_txt`/`tilt_txt`
    is pinned identical on both renders first - it sits close enough above
    the window that its own digit-count change (e.g. "0%" -> "100%") was
    bleeding into the diff bbox otherwise, which let a frozen window (a real
    bug this same script's own header comment names) still read as
    "distinct" through header-text noise alone, not window motion."""
    from PIL import Image, ImageChops
    a, b = tmpdir / "lo.png", tmpdir / "hi.png"
    render(harness, {**lo_state, "pos_txt": "", "tilt_txt": ""}, a)
    render(harness, {**hi_state, "pos_txt": "", "tilt_txt": ""}, b)
    diff = ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB"))
    box = diff.getbbox()
    if not box:
        raise RuntimeError("the two extreme states render identically - nothing to crop to")
    pad = 4
    return (max(0, box[0] - pad), max(0, box[1] - pad),
            box[2] + pad, box[3] + pad)


def distinct_count(harness, tmpdir, states, bbox):
    from PIL import Image
    seen = set()
    for i, st in enumerate(states):
        out = tmpdir / f"f{i}.png"
        render(harness, st, out)
        crop = Image.open(out).convert("RGB").crop(bbox)
        seen.add(hashlib.sha256(crop.tobytes()).hexdigest())
    return len(seen)


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--harness", required=True, type=Path)
    args = ap.parse_args()

    with tempfile.TemporaryDirectory() as td:
        tmpdir = Path(td)

        # pos: percent OPEN (unchanged convention) - 0 (fully closed) to
        # 100 (fully open), the inverse sense of blind_state's own `drop`.
        drop_bbox = window_bbox(args.harness, tmpdir,
                                state_for(100, 45), state_for(0, 45))
        drops = [i * 2 for i in range(51)]
        drop_states = [state_for(100 - d, 45) for d in drops]
        drop_distinct = distinct_count(args.harness, tmpdir, drop_states, drop_bbox)
        print(f"drop 0->100% (2% steps): {drop_distinct}/{len(drops)} distinct "
             f"pictures of the window, bbox={drop_bbox}")

        tilt_bbox = window_bbox(args.harness, tmpdir,
                                state_for(50, 0), state_for(50, 90))
        tilts = [i * 2 for i in range(46)]
        tilt_states = [state_for(50, t) for t in tilts]
        tilt_distinct = distinct_count(args.harness, tmpdir, tilt_states, tilt_bbox)
        print(f"tilt 0->90 (2 deg steps): {tilt_distinct}/{len(tilts)} distinct "
             f"pictures of the window, bbox={tilt_bbox}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
