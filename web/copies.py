#!/usr/bin/env python3
# @req WEB-140
"""copies - no other tree holds a copy of what this package builds.

    python3 web/copies.py TREE [TREE ...] [--allow PATH ...] [--package DIR]

The browser host (wasi.js, contexts.js), the chip's painter and shaders and the modules are built here once. A tree that
keeps its own copy - a vendored directory, a second build of the module - is the second implementation the package
exists to end, and it drifts: the copy is edited, the original is fixed, and the page shows what nobody tested. This
lists every file of each TREE that is one of the package's by name, says whether its bytes are the package's ("same":
a duplicate) or not ("DRIFTED": another version), and exits 1 unless the file is under an --allow path (relative to its
TREE), where a tree that takes the package by copy puts the files it copied. The tree's `.git` and `node_modules` are not
searched. With --package DIR the bytes are compared with that built package (default: web/js's, and the modules by name only).

A consumer runs it from its own CI against the engine's web/copies.py; this repository's test runs it on constructed trees.
"""
import argparse
import hashlib
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
OURS = {"wasi.js": HERE / "js" / "wasi.js", "contexts.js": HERE / "js" / "contexts.js"}
BY_NAME = ("frame_list_painter.js", "frame_list.vert.glsl", "frame_list.frag.glsl")
MODULE = ("render.wasm", "render-1x.wasm", "render-list.wasm", "render-2x.wasm", "render-2x-list.wasm", "render-list-2x.wasm")
SKIP = {".git", "node_modules"}


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def known(package):
    """{file name: sha256 or None}: what a copy is compared with; None when only the name is known."""
    held = {name: digest(path) for name, path in OURS.items()}
    for name in BY_NAME + MODULE:
        held[name] = None
    if package:
        for name in held:
            if (package / name).exists():
                held[name] = digest(package / name)
    return held


def find(tree, held):
    """[(path relative to tree, 'same' | 'DRIFTED')] of every file in tree that is named like one of the package's."""
    found = []
    for path in sorted(tree.rglob("*")):
        if path.name in held and path.is_file() and not SKIP & set(path.relative_to(tree).parts):
            wanted = held[path.name]
            found.append((path.relative_to(tree), "same" if wanted and digest(path) == wanted else "DRIFTED" if wanted else "named so"))
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("trees", nargs="+", type=Path)
    parser.add_argument("--allow", nargs="*", default=[], help="paths of a tree where a copy of the package belongs")
    parser.add_argument("--package", type=Path, help="a built package folder to compare the bytes with")
    arguments = parser.parse_args()
    held = known(arguments.package)
    bad = 0
    for tree in arguments.trees:
        for relative, state in find(tree, held):
            allowed = any(relative.is_relative_to(path) for path in map(Path, arguments.allow))
            bad += not allowed
            print(f"{'allowed' if allowed else 'COPY   '} {tree / relative}  ({state})")
    print(f"{bad} copies outside the allowed places")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
