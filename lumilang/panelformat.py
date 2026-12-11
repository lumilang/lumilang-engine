"""Paint written on a node, moved into `style` before a document is drawn: `lumilangcheck --emit`. @req FMT-25

The renderer reads paint only from `style`. Every tool that draws a document from a file runs it through `emitted` first, so paint on
a node draws the same pixels as the `style` it means. A document with no such paint is drawn as it is: no node process is started for it.
    python3 lumilang/panelformat.py DOCUMENT   exit 0 when DOCUMENT needs `--emit`, for render.sh
"""
import atexit
import functools
import json
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[1])
LUMILANGCHECK = ROOT / "node_modules" / ".bin" / "lumilangcheck"
SCHEMA = ROOT / "lumilang-tools" / "packages" / "lumilangcheck" / "lumilang.schema.json"


@functools.cache
def _paint_keys():
    """The node kinds, each with the keys it takes itself, and the style keys no kind takes: paintonnode.js's PAINT_KEYS."""
    definitions = json.loads(SCHEMA.read_text())["$defs"]
    kinds = {name.split("_", 1)[1]: set(definition["properties"]) for name, definition in definitions.items()
             if name.startswith(("node_", "shape_")) and "properties" in definition}
    own = set().union(*kinds.values())
    return set(kinds), set(definitions["style"]["properties"]) - own - {"when", "while"}


def _writes_paint(value, kinds, paint):
    if isinstance(value, list):
        return any(_writes_paint(item, kinds, paint) for item in value)
    if not isinstance(value, dict):
        return False
    if value.get("type") in kinds:
        patches = value.get("when")
        keys = set(value).union(*(patch for patch in patches.values() if isinstance(patch, dict))) if isinstance(patches, dict) else set(value)
        if keys & paint or (value["type"] == "arc" and keys & {"from", "to"}):
            return True
    return any(_writes_paint(item, kinds, paint) for item in value.values())


def needs_emit(text):
    try:
        document = json.loads(text)
    except ValueError:
        return False
    return _writes_paint(document, *_paint_keys())


def emitted(document):
    """The path to draw for `document`: itself when it has no paint to move or the checker refuses it (the refusal is the checker's to
    name), else a file with the paint in `style`."""
    document = Path(document)
    try:
        text = document.read_text()
    except OSError:
        return document
    if not needs_emit(text):
        return document
    done = subprocess.run(["node", "--no-warnings", str(LUMILANGCHECK), str(document), "--emit"], capture_output=True, text=True, timeout=120)
    if done.returncode != 0:
        return document
    scratch = tempfile.mkdtemp(prefix="panelformat-")   # one a call: check_boards.py emits one document on several threads at once
    atexit.register(shutil.rmtree, scratch, True)
    out = Path(scratch) / document.name
    out.write_text(done.stdout)
    return out


if __name__ == "__main__":
    sys.exit(0 if needs_emit(Path(sys.argv[1]).read_text()) else 1)
