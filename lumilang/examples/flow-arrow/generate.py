#!/usr/bin/env python3
"""Generate lumilang/examples/flow-arrow/flow-arrow.lumi.json.

    python3 generate.py            write the committed document
    python3 generate.py --check    regenerate in memory, diff against the
                                    committed file, and validate the result
                                    through lumilangcheck.py; exit non-zero on
                                    drift or a refusal

The worked example for UI-35 (`cap`, a `line` node's own arrowhead): a
labelled directional flow - "Solar" into "Battery" - built from one `line`
node stating `points` and `cap.end`, the shape a power-flow-style layout
needs and could not draw honestly before this requirement (see UI-35.md's
own `need` for the real gap this closes). Literal values only, no `$`
binding - bar-progress/generate.py's own docstring has the reason:
render_harness renders a document with no state at all. The CLI shape
itself (`--check`/DRIFT/lumilangcheck) is `_common.py`'s `run()`, not a sixth
copy of the same ~60 lines every other example's generate.py already
carries (jscpd caught the would-be sixth copy).
"""
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent.parent
DOC = HERE / "flow-arrow.lumi.json"

sys.path.insert(0, str(HERE.parent))
from _common import run as run_cli  # noqa: E402


def build_doc():
    """The document, as a JSON-compatible dict. Literal values only - see
    the module docstring for why."""
    return {
        "lumilang": 1,
        "id": "flow_arrow",
        "styles": {
            "label": {"font": "sm", "color": "fg"},
            "arrow": {"line_color": "accent", "line_w": 3},
        },
        "root": {
            "t": "row", "w": "fill", "h": "fill", "pad": "2mm",
            "align": "center", "justify": "center", "gap": "2mm",
            "children": [
                {"t": "label", "id": "src", "s": "label", "text": "Solar"},
                {"t": "line", "id": "arrow", "s": "arrow", "w": "16mm", "h": "6mm",
                 "points": [[5, 50], [95, 50]], "cap": {"end": 40}},
                {"t": "label", "id": "dst", "s": "label", "text": "Battery"},
            ],
        },
    }


if __name__ == "__main__":
    sys.exit(run_cli(build_doc, DOC, ROOT))
