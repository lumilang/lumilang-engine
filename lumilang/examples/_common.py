#!/usr/bin/env python3
"""The CLI every lumilang/examples/<name>/generate.py shares.

A generator supplies its document and, where it has one, its state; this
supplies the two modes check_examples.py drives: write the committed file,
or regenerate in memory, diff, and put the result through lumilangcheck.py.
Comparing text built in memory rather than round-tripping a temp file is
what makes --check give the same answer on any machine.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent


def _text(obj):
    # ensure_ascii=False so a degree sign stays one: no committed example
    # carries a \u escape, and espresso's state would grow one otherwise.
    return json.dumps(obj, indent=2, ensure_ascii=False) + "\n"


def main(gen_file, build_doc, state=None, sequence=None, argv=None, extra=None):
    """`gen_file` is the caller's __file__; the directory it sits in names
    the document (<dir>.lumi.json) and the state file beside it.

    `extra` is `{filename: obj}` for any further committed file that wants
    the same write-or-diff treatment as the state/sequence below - a second
    scenario's state file, say, that `renders.conf` never reaches because it
    only ever names one state per example."""
    here = Path(gen_file).resolve().parent
    doc = here / f"{here.name}.lumi.json"

    ap = argparse.ArgumentParser(description=f"generate {doc.name}")
    ap.add_argument("--check", action="store_true",
                    help="diff against the committed file and validate it "
                         "through lumilangcheck.py; write nothing")
    args = ap.parse_args(argv)

    want = [(doc, _text(build_doc()))]
    state_path = here / f"{here.name}.state.json"
    if state is not None:
        want.append((state_path, _text(state)))
    # A sequence is the same state as the readings that led to it. An example
    # whose point is history renders from this, not from one frozen reading.
    if sequence is not None:
        want.append((here / f"{here.name}.sequence.json", _text(sequence)))
    for name, obj in (extra or {}).items():
        want.append((here / name, _text(obj)))

    if not args.check:
        for path, text in want:
            path.write_text(text)
            print(f"wrote {path.relative_to(ROOT)}")
        return 0

    for path, text in want:
        if not path.exists() or path.read_text() != text:
            print(f"DRIFT: {path.relative_to(ROOT)} is not what generate.py "
                  f"writes - re-run it without --check and commit the diff")
            return 1

    # Matching the committed bytes is not enough on its own: an example also
    # has to survive the refusal gate a real document meets.
    cmd = [sys.executable, str(ROOT / "lumilang" / "lumilangcheck.py"), str(doc),
           "--manifest", str(ROOT / "lumilang" / "manifest.example.json")]
    if state is not None:
        cmd += ["--state", str(state_path)]
    r = subprocess.run(cmd, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, end="")
        print(r.stderr, end="", file=sys.stderr)
        print(f"DRIFT: lumilangcheck.py refuses {doc.name}")
        return 1

    print(f"{doc.relative_to(ROOT)}: matches, and lumilangcheck accepts it")
    return 0
