#!/usr/bin/env python3
"""The lumilang documents a lumilangcheck loop covers: chosen examples' own, and others when they or what checks them changed. @req CI-12

    python3 lumilang/examples/doclist.py [--all | --changed REF]

Same choice as check_examples.py: the representative examples by default, --changed REF adds the examples
changed since REF; documents outside lumilang/examples/ are listed when changed, or all when the schema, lib or
manifest moved (REF empty or unreadable: all).
"""
import argparse
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from check_examples import ROOT, SHARED, chosen, example_dirs, moved  # noqa: E402

# Fixtures that are wrong on purpose, and drafts. Joined, so ci_changes does not read them as an input of the OS job.
WRONG = ["/".join(p) + "/" for p in (("tools", "lumilang-lsp", "fixtures"), ("research",))]
OUTSIDE = ("*.lumi.json", ":!:lumilang/examples/", *(":!:" + w for w in WRONG))


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--all", action="store_true", help="every example, not the representative ones")
    ap.add_argument("--changed", metavar="REF", help="the representative ones plus those changed since REF")
    a = ap.parse_args()
    run = chosen(a, example_dirs())
    docs = [str(p.relative_to(ROOT)) for d in run for p in sorted(d.glob("*.lumi.json"))]
    others = subprocess.run(["git", "ls-files", "--", *OUTSIDE], capture_output=True, text=True, check=True, cwd=ROOT).stdout.split()
    paths = moved(a.changed) if a.changed is not None and not a.all else []
    if a.all or paths is None or any(f.startswith(SHARED) for f in paths):
        docs += others
    else:
        docs += [f for f in others if f in paths]
    print("\n".join(docs))


if __name__ == "__main__":
    main()
