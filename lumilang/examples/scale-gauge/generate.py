#!/usr/bin/env python3
"""Generate lumilang/examples/scale-gauge/scale-gauge.lumi.json.

    python3 generate.py            write the committed document
    python3 generate.py --check    regenerate in memory, diff against the
                                    committed file, and validate the result
                                    through lumilangcheck.py; exit non-zero on
                                    drift or a refusal

The second worked example for the `scale` node kind (issue #363, UI-31) -
`bar-progress/`'s own convention, applied to a real second use of the
primitive rather than a second clock skin. Where the shipped clock face
(plugin/plugins/clock-faces/greenglow.lumi.json) demonstrates the round
mode and value-bound needles, this one demonstrates the OTHER half:
`scale_mode: horizontal_bottom` and pure tick graduations, no needles at
all - LVGL's own `lv_scale_set_line_needle_value()` is a no-op off the two
round modes (its own source, read at the vendored commit; lumilangcheck's
check_scale() catches a document that tries anyway), so a linear scale's
own current value is a `bar` composed beside it, not a needle on the scale
itself. See NOTES.md for what that buys.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent.parent
DOC = HERE / "scale-gauge.lumi.json"


def build_doc():
    """The document, as a JSON-compatible dict. Literal values only - see
    bar-progress/generate.py's own docstring for why: render_harness renders
    a document with no state at all."""
    level = 68
    return {
        "lumilang": 1,
        "id": "scale_gauge",
        "styles": {
            "title": {"font": "lg", "color": "fg"},
            "muted": {"font": "sm", "color": "muted"},
            "card": {"bg": "surface", "radius": "1.5mm", "pad": "1.2mm"},
            "gauge": {"scale_color": "outline", "scale_w": "0.6mm",
                      "scale_tick_len": "1.4mm"},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill", "pad": "1.5mm", "gap": "1mm",
            "children": [
                {"t": "label", "id": "title", "s": "title",
                 "text": "Tank level"},
                {
                    "t": "col", "s": "card", "w": "fill", "gap": "0.6mm",
                    "children": [
                        {"t": "bar", "id": "level", "w": "fill", "h": 12,
                         "value": level},
                        {
                            "t": "scale", "id": "ticks", "s": "gauge",
                            "w": "fill", "h": 18,
                            "scale_mode": "horizontal_bottom",
                            "scale_min": 0, "scale_max": 100,
                            "scale_ticks": 11, "scale_major_every": 5,
                        },
                        {"t": "label", "id": "level_txt", "s": "muted",
                         "text": f"{level}%"},
                    ],
                },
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
