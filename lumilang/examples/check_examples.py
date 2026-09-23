#!/usr/bin/env python3
"""Run every lumilang/examples/<capability>/generate.py --check in one command.

    python3 lumilang/examples/check_examples.py

The standing-practice driver issue #332 asks for (design doc §3): "a
top-level lumilang/examples/INDEX.md ... (or a --list mode on a small tools/
driver) lists every directory" and "each generate.py supports --check ... A
CI job ... runs every example's --check". This file is that CI job, and
INDEX.md (not a --list mode here) is the discovery doc - see this file's own
module docstring section below for why one, not both.

WHY INDEX.md, NOT A --list MODE: the design doc names both as options and
says to pick one. A `--list` mode here would read the same fact (which
directories exist and what they demonstrate) that INDEX.md already carries
for a human browsing the tree in a code host - building both means keeping
two lists in sync for one fact, exactly the duplication CLAUDE.md's "link,
don't duplicate" rule spends its words on. INDEX.md is also then the
long-lived record of *what a capability demonstrates*, one line each, which
a driver's --list output is not (it would be regenerated, not authored).
Instead, this script checks the two do not drift: every directory holding a
generate.py appears in INDEX.md's list, and vice versa.
"""
import re
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
INDEX = HERE / "INDEX.md"

# One line per example, `- `name/` — summary`. Anything else in INDEX.md
# (headings, prose) is not a listing and is not read here.
INDEX_LINE = re.compile(r"^- `([a-z][a-z0-9-]*)/`\s")


def example_dirs():
    return sorted(d for d in HERE.iterdir()
                  if d.is_dir() and (d / "generate.py").exists())


def indexed_names():
    if not INDEX.exists():
        return set()
    return {m.group(1) for line in INDEX.read_text().splitlines()
            if (m := INDEX_LINE.match(line))}


def main():
    dirs = example_dirs()
    names = {d.name for d in dirs}
    indexed = indexed_names()

    ok = True
    for missing in sorted(names - indexed):
        print(f"DRIFT: lumilang/examples/{missing}/ has no listing in "
              f"INDEX.md")
        ok = False
    for stale in sorted(indexed - names):
        print(f"DRIFT: INDEX.md lists '{stale}/' and there is no "
              f"lumilang/examples/{stale}/generate.py")
        ok = False

    if not dirs:
        # A hard failure, not "nothing to check": an empty corpus (the
        # directory tree not checked out, or every example accidentally
        # removed) must not read as green.
        print("lumilang/examples: no example directories found")
        return 1

    for d in dirs:
        started = time.monotonic()
        print(f"START {d.name}", flush=True)
        r = subprocess.run(
            [sys.executable, str(d / "generate.py"), "--check"],
            capture_output=True, text=True,
        )
        status = "ok" if r.returncode == 0 else "FAIL"
        print(f"{status}  {d.name} ({time.monotonic() - started:.1f}s)",
              flush=True)
        if r.returncode != 0:
            for line in (r.stdout + r.stderr).splitlines():
                print(f"      {line}")
            ok = False

    print(f"lumilang/examples: {len(dirs)} example(s), "
          f"{'all pass' if ok else 'failures above'}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
