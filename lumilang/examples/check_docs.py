#!/usr/bin/env python3
"""Every document doclist.py lists through lumilangcheck, in one lumilangcheck_server.mjs: CI's "Every document must pass". @req CI-3 CI-12

    python3 lumilang/examples/check_docs.py [--all | --changed REF]

The same choice and the same `lumilangcheck DOC --lib lumilang/lib` as a shell loop over doclist.py, with one node process
for all of them: a process per document spent most of its time starting node and compiling the schema.
The panel's own screens (panel/main/screens/) are checked as screenpack.py packs them and as system documents:
the example manifest with kind "system", so the system's own way out (sys.home) is theirs to draw.
A refused document is printed as `::error file=DOC::` and its output; exit 1 when any is refused or none is listed.
"""
import json
import os
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).absolute().parent))
from _common import _served  # noqa: E402
from check_examples import ROOT, lumilangcheck_server, scope_parser  # noqa: E402
from doclist import documents  # noqa: E402

SCREENS = "panel/main/screens/"   # the panel firmware's own screens, where this runs inside display-fleet
if (ROOT / SCREENS).is_dir():
    sys.path.insert(0, str(ROOT / SCREENS))
    import screenpack  # noqa: E402


def system_screen(doc, scratch):
    """lumilangcheck's arguments for the panel screen `doc`: its packed text in `scratch`, held to the system manifest there."""
    packed = Path(scratch, Path(doc).name)
    packed.write_text(screenpack.substituted(Path(doc).read_text(encoding="utf-8")), encoding="utf-8")
    return [str(packed), "--manifest", str(Path(scratch, "system.json"))]


def main():
    os.chdir(ROOT)   # doclist's paths and --lib as the shell loop gave them, relative to the repository
    docs = documents(scope_parser(__doc__).parse_args())
    if not docs:
        print("::error::git ls-files found no lumilang document")
        return 1
    bad = 0
    with lumilangcheck_server() as served, tempfile.TemporaryDirectory() as scratch:
        manifest = json.loads(Path("lumilang/manifest.example.json").read_text(encoding="utf-8"))
        Path(scratch, "system.json").write_text(json.dumps({**manifest, "kind": "system"}), encoding="utf-8")
        for doc in docs:
            args = system_screen(doc, scratch) if doc.startswith(SCREENS) else [doc]
            reply = _served(served["LUMILANGCHECK_SOCKET"], [*args, "--lib", "lumilang/lib"])
            if reply.returncode != 0:
                bad = 1
                print(f"::error file={doc}::lumilangcheck refused it")
                print(reply.stdout + reply.stderr, end="")
    print(f"{len(docs)} documents checked")
    return bad


if __name__ == "__main__":
    sys.exit(main())
