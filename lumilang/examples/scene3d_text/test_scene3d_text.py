#!/usr/bin/env python3
# @req UI-135
"""scene3d_text: a word space keeps the font's own advance, so two words do not run together.

    python3 lumilang/examples/scene3d_text/test_scene3d_text.py [--print]

"I I" and "II" drawn on the example's wall in red, stems read off the pixels: the second stem lies one space
further from the first in the first string than in the second, and that extra is a good part of an `I`'s own
advance (the title font's space is 5 of an `I`'s 6 texels). A layout that took a letter's ink for its extent
would drop the space, and the two words would touch.
Needs `python3 lumilang/render_harness/build.py`.
"""
import json
import subprocess
import sys
from pathlib import Path
from tempfile import TemporaryDirectory

ROOT = Path(__file__).absolute().parents[3]
sys.path.insert(0, str(ROOT / "lumilang"))
from displaysim import read_png  # noqa: E402

BIN = ROOT / "lumilang" / "render_harness" / "build" / "render_harness"
DOC = Path(__file__).with_name("scene3d_text.lumi.json")
SPACE_SHARE_MIN = 0.5   # the font has 5/6; a dropped space has 0


def red_stems(text, scratch):
    """Centres of the columns the red text covers, left to right."""
    doc = json.loads(DOC.read_text())
    label = doc["root"]["children"][0]["children"][0]["children"][0]
    assert label["type"] == "label", label
    label["text"], label["style"] = text, {"color": "#ff0000"}
    src, out = Path(scratch) / "doc.json", Path(scratch) / "out.png"
    src.write_text(json.dumps(doc))
    subprocess.run([str(BIN), "--doc", str(src), "--size", "480x320", "--display", "colour", "--tick", "1000",
                    "--out", str(out)], check=True, capture_output=True, timeout=60)
    _, _, rows = read_png(out)
    count = {}
    for row in rows:
        for x in range(0, len(row) // 3):
            red, green, blue = row[x * 3:x * 3 + 3]
            if red > 180 and green < 140 and blue < 140:
                count[x] = count.get(x, 0) + 1
    stems, run = [], []
    for x in sorted(count):
        if run and x != run[-1] + 1:
            stems.append(run)
            run = []
        run.append(x)
    stems.append(run)
    return [sum(x * count[x] for x in stem) / sum(count[x] for x in stem) for stem in stems]


def main():
    with TemporaryDirectory() as scratch:
        close, spaced = red_stems("II", scratch), red_stems("I I", scratch)
    if len(close) != 2 or len(spaced) != 2:
        sys.exit(f"FAIL  expected two stems in each: {close} / {spaced}")
    pitch, wider = close[1] - close[0], spaced[1] - spaced[0]
    share = (wider - pitch) / pitch
    print(f"stem pitch {pitch:.1f} px, with a space {wider:.1f} px: the space is {share:.2f} of an I's advance")
    if share < SPACE_SHARE_MIN:
        sys.exit(f"FAIL  a word space is {share:.2f} of an I's advance, want at least {SPACE_SHARE_MIN}")
    print("ok")


if __name__ == "__main__":
    main()
