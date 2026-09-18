#!/usr/bin/env python3
"""Generate lumilang/examples/line-gauge/line-gauge.lumi.json.

    python3 generate.py            write the committed document
    python3 generate.py --check    regenerate in memory, diff against the
                                    committed file, and validate the result
                                    through lumilangcheck.py; exit non-zero on
                                    drift or a refusal

The worked example for issue #333 (design doc §1/§3/§4 item 3): `line`'s
first example, and it is deliberately the composite case, not a bare
`{"t": "line", ...}` fixture (the owner's own instruction, restated in the
issue: "never rendered bare"). A tank-level gauge - a `bar` showing the
level, `lumilang/components.py`'s `axis()` drawing the tick-mark scale under it
from `line` nodes. A bare-line fixture belongs in `lumilang/fixtures/`
(parser/renderer coverage); this directory is "here is the use case".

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
DOC = HERE / "line-gauge.lumi.json"

sys.path.insert(0, str(ROOT / "lumilang"))
from components import axis  # noqa: E402


def build_doc():
    """The document, as a JSON-compatible dict. A literal `value`, not a `$`
    binding - render_harness renders a document with no state at all, the
    same reason bar-progress/generate.py gives."""
    return {
        "lumilang": 1,
        "id": "line_gauge",
        "styles": {
            "card": {"bg": "surface", "radius": "1.5mm", "pad": "1.2mm"},
            "title": {"font": "lg", "color": "fg"},
            "tick": {"line_color": "outline", "line_w": 1},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill", "pad": "1.5mm", "gap": "1mm",
            "children": [
                {"t": "label", "id": "title", "s": "title", "text": "Tank level"},
                {
                    "t": "col", "s": "card", "w": "fill", "gap": "0.8mm",
                    "children": [
                        {"t": "bar", "id": "level", "w": "fill", "h": 12,
                         "value": 68},
                        axis(9, tick_len="3mm", style="tick"),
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
