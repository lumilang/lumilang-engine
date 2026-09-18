#!/usr/bin/env python3
"""Generate lumilang/examples/clock-face/clock-face.lumi.json.

    python3 generate.py            write the committed document
    python3 generate.py --check    regenerate in memory, diff against the
                                    committed file, and validate the result
                                    through lumilangcheck.py; exit non-zero on
                                    drift or a refusal

The worked example for UI-32: a classical dial (`lumilang/components.py`'s
`dial()`, a `line` node's `ticks`) and one hand (`hand()`, a `line` node's
`needle`) nudging the dial's own nearby marks inward as it sweeps past them
- a remark of the owner that is not kept. A literal `value`, not a
`$` binding - render_harness renders a document with no state at all, the
same reason bar-progress/generate.py and line-gauge/generate.py both give;
the sweep and the per-frame nudge are proven on a real QEMU boot instead
(panel/test/test_lumilang_action.c and the register's own `accepts`), not
here.

`value` is chosen (48, not a round number) so the hand's own angle - 82
degrees, `line_sweep_angle()`'s exact output for this document's
`from`/`to`/`min`/`max` - sits close enough to one tick (90 degrees, the
90-degree mark) to nudge it and far enough from its neighbour (60 degrees)
not to: exactly the "1-3 ticks nudged" the brief described, at its lower
bound, so a single render_harness frame shows the effect isolated to one
mark. `length=55` keeps the hand well short of the dial's own `inner=70` -
long enough to show its own angle clearly, short enough that its stroke
never overlaps a tick's own pixels, which a first (too-long) draft of this
document did, and which is why NOTES.md's own regression case renders a
SECOND, undialed hand of comparable length instead of trusting the drawing
"looks right" at a glance.

Same discipline as bar-progress/generate.py and tools/lumilanggen.py's own
--check: the document is built in memory and compared as text, so --check
gives the same answer on any machine.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent.parent
DOC = HERE / "clock-face.lumi.json"
SIZE = 200

sys.path.insert(0, str(ROOT / "lumilang"))
from components import dial, hand  # noqa: E402


def build_doc():
    """The document, as a JSON-compatible dict."""
    return {
        "lumilang": 1,
        "id": "clock_face",
        "styles": {
            "dial_style": {"line_color": "outline", "line_w": 2},
            "hand_style": {"line_color": "fg", "line_w": 3},
        },
        "root": {
            "t": "box", "w": SIZE, "h": SIZE,
            "children": [
                dial(w=SIZE, h=SIZE, count=12, id="dial", style="dial_style"),
                hand(w=SIZE, h=SIZE, value=48, length=55, id="hand",
                     style="hand_style", nudge_ticks="dial",
                     nudge_within=15, nudge_shift=35),
            ],
        },
    }


def render_text(doc):
    return json.dumps(doc, indent=2) + "\n"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true",
                     help="diff against the committed file and validate "
                          "through lumilangcheck.py; write nothing")
    args = ap.parse_args()

    text = render_text(build_doc())

    if not args.check:
        DOC.write_text(text)
        print(f"wrote {DOC.relative_to(ROOT)}")
        return 0

    if not DOC.exists():
        print(f"DRIFT: {DOC.relative_to(ROOT)} is missing - run "
              f"generate.py without --check")
        return 1

    ok = True
    if DOC.read_text() != text:
        print(f"DRIFT: {DOC.relative_to(ROOT)} does not match what "
              f"generate.py produces - run generate.py without --check "
              f"and commit the diff")
        ok = False

    lumilangcheck = ROOT / "lumilang" / "lumilangcheck.py"
    manifest = ROOT / "lumilang" / "manifest.example.json"
    check = subprocess.run(
        [sys.executable, str(lumilangcheck), str(DOC), "--manifest", str(manifest)],
        capture_output=True, text=True,
    )
    if check.returncode != 0:
        print(check.stdout, end="")
        print(check.stderr, end="", file=sys.stderr)
        print("DRIFT: lumilangcheck.py refuses the regenerated document")
        ok = False

    if ok:
        print(f"{DOC.relative_to(ROOT)}: matches, and lumilangcheck accepts it")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
