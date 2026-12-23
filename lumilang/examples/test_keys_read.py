#!/usr/bin/env python3
"""No example holds a key or a node type the engine reports as not read: a mark nobody draws is missing without a refusal. @req FMT-2

    python3 lumilang/examples/test_keys_read.py [DOCUMENT...]    (none: every example)

Each document is drawn as a panel is sent it (libdoc.py writes out `use`, `scale`, `ticks` and `needle`; panelformat.py moves
its paint), and the render report's counts of ignored keys and unknown types must be 0. clock-face as its file writes it is
the known answer: the engine reads neither its ring of ticks nor its three hands, so the check has to fail on it.
"""
import concurrent.futures
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE.parent))
import libdoc  # noqa: E402
import panelformat  # noqa: E402

RENDERER = HERE.parent / "render_harness" / "build" / "render_harness"
KNOWN_ANSWER = (HERE / "clock-face" / "clock-face.lumi.json", ["'needle' on a line is not read here", "'ticks' on a line is not read here"])


def unread(document):
    """What the engine reports it does not read in `document`, one line each; empty when it reads all of it."""
    with tempfile.TemporaryDirectory() as folder:
        drawn = subprocess.run([str(RENDERER), "--doc", str(document), "--size", "480x480", "--verdict", "--out", str(Path(folder) / "drawn.png")],
                               capture_output=True, text=True, timeout=120)
    verdict = re.search(r"@@VERDICT (\{.*\})", drawn.stderr)
    if drawn.returncode or not verdict:
        return [f"it does not draw: exit {drawn.returncode}, {drawn.stderr.strip()[-200:]}"]
    counts = json.loads(verdict[1])
    if not counts["ignored_props"] and not counts["unknown_types"]:
        return []
    named = {line.split("(lumilang) ")[1] for line in drawn.stderr.splitlines() if line.startswith("W (lumilang) ")}
    return sorted(named) or [f"{counts['ignored_props']} keys and {counts['unknown_types']} types, none of them named in the log"]


def main():
    documents = [Path(name) for name in sys.argv[1:]] or sorted(HERE.glob("*/*.lumi.json"))
    failures = [] if len({path.name for path in documents}) == len(documents) else ["two documents share a file name: libdoc writes one over the other"]
    with tempfile.TemporaryDirectory() as folder, concurrent.futures.ThreadPoolExecutor(int(os.environ.get("HOST_JOBS", 4))) as pool:
        sent = libdoc.resolved_paths(documents, folder)
        for document, lines in zip(documents, pool.map(lambda path: unread(panelformat.emitted(path)), sent)):
            failures += [f"{document.parent.name}/{document.name}: {line}" for line in lines]
        found = unread(KNOWN_ANSWER[0])
    if found != KNOWN_ANSWER[1]:
        failures.append(f"clock-face as written should name its unread ticks and needles, and names {found}")
    for failure in failures:
        print(f"FAIL {failure}")
    print(f"test_keys_read: {len(documents)} documents, {len(failures)} failure(s)")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
