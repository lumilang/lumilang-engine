"""A document's `use` inlined by lumilanglib against lumilang/lib/ (FMT-5), laid out as lumilang-format lays it.

Every Python tool that hands a document to a renderer or a check reads it
through `resolved_text()` or `resolved_path()`: a document with no `use`
comes back as written, and one naming a library lumilang/lib/ lacks stops the
caller with lumilanglib's refusal.
"""
import json
from pathlib import Path
from subprocess import run

ROOT = Path(__file__).resolve().parent.parent
LIB = ROOT / "lumilang" / "lib"


def _node(tool, args, feed=None):
    """What node_modules/.bin/<tool> prints for `args`; a refusal stops the caller."""
    done = run(["node", str(ROOT / "node_modules" / ".bin" / tool), *args], input=feed, capture_output=True, text=True)
    if done.returncode:
        raise SystemExit(f"{tool} {' '.join(args)} refused:\n{done.stderr}")
    return done.stdout


def resolved_text(doc):
    """The document at `doc` with its `use` inlined; its own text when it has none."""
    own = Path(doc).read_text()
    if "use" not in json.loads(own):
        return own
    lib = ["--lib", str(LIB)] if LIB.is_dir() else []
    return _node("lumilang-format", ["--stdin", "json"], _node("lumilanglib", ["resolve", str(doc), *lib]))


def resolved_path(doc, into):
    """`doc` itself when it has no `use`, else its inlined text written into `into`, an existing directory."""
    if "use" not in json.loads(Path(doc).read_text()):
        return Path(doc)
    out = Path(into) / Path(doc).name
    out.write_text(resolved_text(doc))
    return out
