#!/usr/bin/env python3
"""Generate lumilang/examples/bar-progress/bar-progress.lumi.json.

    python3 generate.py            write the committed document
    python3 generate.py --check    regenerate in memory, diff against the
                                    committed file, and validate the result
                                    through lumilangcheck.py; exit non-zero on
                                    drift or a refusal

The worked example for issue #332 (lumilang/examples/'s own standing-practice
convention, design doc §3): a `bar` node, already in `KNOWN_KINDS` today, so
this proves the generate.py / --check / render.sh / NOTES.md pipeline against
something real rather than leaving the convention unexercised. See NOTES.md
for what it demonstrates. `bar-progress.state.json` does not exist: this
example writes a literal `value`, not a `$` binding, because
`render_harness` renders a document with no state at all (`render_document()`
in render_harness.c calls `lumilang_render(doc_json, NULL, &rep)`) - a bound
example needs a different render path and is not this example's job to
invent.

Same discipline as tools/lumilanggen.py's own --check (its own header: "Output
is committed, not built... `--check` re-runs the generator and diffs"): the
document is built in memory and compared as text, never round-tripped through
a path-dependent temp file, so `--check` gives the same answer on any
machine.
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent.parent
DOC = HERE / "bar-progress.lumi.json"

sys.path.insert(0, str(HERE.parent))
from _common import run as run_cli


def build_doc():
    """The document, as a JSON-compatible dict. Literal values only - see
    the module docstring for why this example carries no `$` binding."""
    return {
        "lumilang": 1,
        "id": "bar_progress",
        "styles": {
            "card": {"bg": "surface", "radius": "1.5mm", "pad": "1.2mm"},
            "title": {"font": "lg", "color": "fg"},
            "muted": {"font": "sm", "color": "muted"},
        },
        "root": {
            "t": "col", "w": "fill", "h": "fill", "pad": "1.5mm", "gap": "1mm",
            "children": [
                {"t": "label", "id": "title", "s": "title", "text": "Download"},
                {
                    "t": "col", "s": "card", "w": "fill", "gap": "0.6mm",
                    "children": [
                        {"t": "bar", "id": "progress", "w": "fill", "h": 12,
                         "value": 62},
                        {"t": "label", "id": "progress_txt", "s": "muted",
                         "text": "62%"},
                    ],
                },
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(run_cli(build_doc, DOC, ROOT))
