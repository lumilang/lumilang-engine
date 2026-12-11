#!/usr/bin/env python3
# @req FMT-5
"""A node tool libdoc.py runs that gives no answer stops its caller with a named failure, not a hang.

    python3 lumilang/test_libdoc.py

A stand-in `node_modules/.bin/lumilanglib` that sleeps is run through libdoc._node() with a 2 s limit, in a child process held
to 60 s: the child must exit non-zero well inside that, naming the tool and the limit. Before the limit existed, the shadow
torture step waited 4,103 s on a resolve that spun (OWNER/display-fleet#4225).
"""
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).absolute().parent
CHILD = """
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import libdoc
libdoc.ROOT, libdoc.NODE_SECONDS = Path(sys.argv[2]), 2
libdoc._node("lumilanglib", ["resolve", "x.lumi.json"])
"""


def main():
    with tempfile.TemporaryDirectory() as folder:
        tool = Path(folder) / "node_modules" / ".bin" / "lumilanglib"
        tool.parent.mkdir(parents=True)
        tool.write_text("setTimeout(() => {}, 600000);\n")   # a tool that never answers
        started = time.monotonic()
        try:
            done = subprocess.run([sys.executable, "-c", CHILD, str(HERE), folder], capture_output=True, text=True, timeout=60)
        except subprocess.TimeoutExpired:
            print("FAIL a node tool that gives no answer hangs its caller (60 s and still waiting)")
            return 1
        seconds = time.monotonic() - started
    said = done.stderr.strip().splitlines()[-1] if done.stderr.strip() else ""
    if done.returncode == 0 or "lumilanglib" not in said or "2 s" not in said:
        print(f"FAIL a node tool that gives no answer should stop its caller naming the tool and its limit: exit {done.returncode}, {said!r}")
        return 1
    print(f"ok   a node tool that gives no answer stops its caller in {seconds:.1f} s: {said}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
