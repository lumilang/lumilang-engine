# @req UI-137 @req FMT-24
"""What a node kind reads on its node, from lumilangcheck's own key table (kind-keys.json, measured off the renderer, read by tools/lumilanggen.py): a generator builds the nodes of a
kind it does not know by name and leaves out the keys the table says that kind never reads."""
import json
import sys
from pathlib import Path

# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])
sys.path.insert(0, str(ROOT / "tools"))
import lumilanggen  # noqa: E402

TABLE = json.loads(lumilanggen.KIND_KEYS.read_text())


def tidy_node(node, kind):
    """`node` of `kind` (as the table names it) without the node keys that kind never reads; a kind the table does not list keeps all."""
    if kind in TABLE["reads"]:
        for key in [key for key in node if not lumilanggen.table_uses(TABLE, kind, "node", key)]:
            del node[key]
    return node
