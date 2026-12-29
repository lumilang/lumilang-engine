#!/usr/bin/env python3
# @req WEB-140
"""web/copies.py finds a second copy of the package's files, tells a drifted one from a duplicate, and lets a place be allowed."""
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
WEB = HERE.parent
TOOL = WEB / "copies.py"


def run(*words):
    result = subprocess.run([sys.executable, str(TOOL), *map(str, words)], capture_output=True, text=True)
    return result.returncode, result.stdout


def main():
    with tempfile.TemporaryDirectory() as scratch:
        tree = Path(scratch)
        (tree / "tools" / "websim").mkdir(parents=True)
        (tree / "vendor").mkdir()
        (tree / "node_modules" / "x").mkdir(parents=True)
        (tree / "tools" / "websim" / "wasi.js").write_bytes((WEB / "js" / "wasi.js").read_bytes())
        (tree / "tools" / "websim" / "contexts.js").write_text("// edited\n")
        (tree / "vendor" / "render.wasm").write_bytes(b"\0asm")
        (tree / "node_modules" / "x" / "wasi.js").write_text("ignored")
        code, out = run(tree)
        assert code == 1, out
        assert "wasi.js  (same)" in out and "contexts.js  (DRIFTED)" in out and "render.wasm  (named so)" in out, out
        assert "node_modules" not in out, out
        assert "3 copies outside" in out, out
        code, out = run(tree, "--allow", "tools/websim", "vendor")
        assert code == 0 and "0 copies outside" in out, out
        code, out = run(tree, "--allow", "vendor")
        assert code == 1 and "2 copies outside" in out, out
        empty = tree / "empty"
        empty.mkdir()
        assert run(empty)[0] == 0
    print("ok: test_copies")


main()
