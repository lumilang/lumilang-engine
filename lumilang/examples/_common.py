#!/usr/bin/env python3
"""The CLI every lumilang/examples/<name>/generate.py shares, and the knobs' touch.

A generator supplies its document and, where it has one, its state; this
supplies the two modes check_examples.py drives: write the committed file,
or regenerate in memory, diff, and put the result through lumilangcheck.js.
Comparing text built in memory rather than round-tripping a temp file is
what makes --check give the same answer on any machine.
"""
import argparse
import json
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent.parent
# FMT-5: lumilangcheck resolves a document's `use` against lumilang/lib/, once it exists.
LIBS = ["--lib", str(ROOT / "lumilang" / "lib")] if (ROOT / "lumilang" / "lib").is_dir() else []

# A knob a finger covers turns by the angle travelled; its middle holds the value (UI-57).
KNOB_TOUCH = {"mode": "relative", "zone": {"pad": "2mm", "ring": {"inner": "3.5mm"}}}


def _text(obj):
    # ensure_ascii=False so a degree sign stays one: no committed example
    # carries a \u escape, and espresso's state would grow one otherwise.
    return json.dumps(obj, indent=2, ensure_ascii=False) + "\n"


def _doc_text(obj):
    """The document as lumilang-format lays it out (WEB-14): one formatter, not a second in Python."""
    fmt = ["node", str(ROOT / "node_modules" / ".bin" / "lumilang-format"), "--stdin", "json"]
    try:
        return subprocess.check_output(fmt, input=json.dumps(obj, ensure_ascii=False), text=True)
    except subprocess.CalledProcessError as e:
        sys.exit(f"lumilang-format refused the document (exit {e.returncode})")


def _plan(here, build_doc, state, sequence, extra):
    """Every file this generator writes, and every state file lumilangcheck.js
    should later be asked to accept the document against.

    `extra` is `{filename: obj}` for any further committed file that wants
    the same write-or-diff treatment as the state/sequence below - a second
    scenario's state file (`heatpump/`'s defrost), or `clock-face/`'s
    several further times, neither the one `render.sh` draws. A name ending
    `.state.json` also gets the refusal-gate check below - a demonstrative
    reading nobody renders still cannot silently rot.
    """
    doc = here / f"{here.name}.lumi.json"
    want = [(doc, _doc_text(build_doc()))]
    state_path = here / f"{here.name}.state.json"
    if state is not None:
        want.append((state_path, _text(state)))
    # A sequence is the same state as the readings that led to it. An example
    # whose point is history renders from this, not from one frozen reading.
    if sequence is not None:
        want.append((here / f"{here.name}.sequence.json", _text(sequence)))
    variants = [state_path] if state is not None else []
    for name, obj in (extra or {}).items():
        p = here / name
        want.append((p, _text(obj)))
        if name.endswith(".state.json"):
            variants.append(p)
    return doc, want, variants


def _drift(want):
    """True (and printed), the first committed file that would change."""
    for path, text in want:
        if not path.exists() or path.read_text() != text:
            print(f"DRIFT: {path.relative_to(ROOT)} is not what generate.py "
                  f"writes - re-run it without --check and commit the diff")
            return True
    return False


def _refused(doc, variants):
    """True (and printed), the first state lumilangcheck.js refuses `doc` with.

    Matching the committed bytes is not enough on its own: an example also
    has to survive the refusal gate a real document meets - the canonical
    state and every extra one, since a demonstrative reading lumilangcheck
    never sees is a claim nobody has checked."""
    for state_file in variants or [None]:
        # --no-warnings: lumilangcheck.js's JSON module imports are stable
        # syntax but still print an ExperimentalWarning on this node - noise
        # that would otherwise land ahead of a real DRIFT message below.
        cmd = ["node", "--no-warnings", str(ROOT / "node_modules" / ".bin" / "lumilangcheck"), *LIBS,
               str(doc), "--manifest", str(ROOT / "lumilang" / "manifest.example.json")]
        if state_file is not None:
            cmd += ["--state", str(state_file)]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if r.returncode != 0:
            print(r.stdout, end="")
            print(r.stderr, end="", file=sys.stderr)
            suffix = f" with {state_file.name}" if state_file else ""
            print(f"DRIFT: lumilangcheck.js refuses {doc.name}{suffix}")
            return True
    return False


def main(gen_file, build_doc, state=None, sequence=None, argv=None, extra=None):
    """`gen_file` is the caller's __file__; the directory it sits in names
    the document (<dir>.lumi.json) and the state file beside it."""
    here = Path(gen_file).resolve().parent
    ap = argparse.ArgumentParser(description=f"generate {here.name}.lumi.json")
    ap.add_argument("--check", action="store_true",
                    help="diff against the committed file and validate it "
                         "through lumilangcheck.js; write nothing")
    args = ap.parse_args(argv)

    doc, want, variants = _plan(here, build_doc, state, sequence, extra)

    if not args.check:
        for path, text in want:
            path.write_text(text)
            print(f"wrote {path.relative_to(ROOT)}")
        return 0

    if _drift(want) or _refused(doc, variants):
        return 1

    print(f"{doc.relative_to(ROOT)}: matches, and lumilangcheck accepts it")
    return 0
