"""The LumiLang document as the panel reads it: `lumilangcheck --emit`. @req FMT-25

The checker reads kebab-case keys and values as their wire spelling and moves paint written on a node into its `style`;
the renderer reads only the wire form. Every tool that draws a document from a file runs it through `emitted` first, so a
document written in the taught form draws the same pixels as its wire twin, with no engine change. A document with
nothing to convert is drawn as it is: no node process is started for it.
"""
import atexit
import re
import shutil
import subprocess
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LUMILANGCHECK = ROOT / "node_modules" / ".bin" / "lumilangcheck"
# A kebab-case key (`"text-align":`) or enum value (`: "surface-2"`); ids and state keys have no hyphen.
KEBAB = re.compile(r'"[A-Za-z0-9]+(?:-[A-Za-z0-9]+)+"\s*:|:\s*"[a-z0-9]+(?:-[a-z0-9]+)+"')
_scratch = []


def needs_emit(text):
    return KEBAB.search(text) is not None


def emitted(document):
    """The path to draw for `document`: itself when it has nothing to convert or the checker refuses it (the refusal is the checker's to
    name), else a file in the panel's format."""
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
    if not _scratch:
        _scratch.append(tempfile.mkdtemp(prefix="panelformat-"))
        atexit.register(shutil.rmtree, _scratch[0], True)
    out = Path(_scratch[0]) / f"{len(list(Path(_scratch[0]).iterdir()))}-{document.name}"
    out.write_text(done.stdout)
    return out
