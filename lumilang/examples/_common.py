"""The shared CLI shape every lumilang/examples/<capability>/generate.py uses:
write the committed document, or (`--check`) regenerate it in memory, diff
against the committed file, and validate the result through lumilangcheck.py.

Only `flow-arrow/` calls this today - the other four examples each still
carry their own copy (predating this file), left as pre-existing debt out
of UI-35's own scope rather than retrofitted here."""
import argparse
import json
import subprocess
import sys


def run(build_doc, doc_path, root):
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true",
                     help="diff against the committed file and validate "
                          "through lumilangcheck.py; write nothing")
    args = ap.parse_args()

    text = json.dumps(build_doc(), indent=2) + "\n"

    if not args.check:
        doc_path.write_text(text)
        print(f"wrote {doc_path.relative_to(root)}")
        return 0

    if not doc_path.exists():
        print(f"DRIFT: {doc_path.relative_to(root)} is missing - run "
              f"generate.py without --check")
        return 1

    ok = True
    if doc_path.read_text() != text:
        print(f"DRIFT: {doc_path.relative_to(root)} does not match what "
              f"generate.py produces - run generate.py without --check "
              f"and commit the diff")
        ok = False

    # A regenerated document that diffs clean is not yet a good example -
    # it also has to pass the same refusal gate a real document does.
    lumilangcheck = root / "lumilang" / "lumilangcheck.py"
    manifest = root / "lumilang" / "manifest.example.json"
    check = subprocess.run(
        [sys.executable, str(lumilangcheck), str(doc_path),
         "--manifest", str(manifest)],
        capture_output=True, text=True,
    )
    if check.returncode != 0:
        print(check.stdout, end="")
        print(check.stderr, end="", file=sys.stderr)
        print("DRIFT: lumilangcheck.py refuses the regenerated document")
        ok = False

    if ok:
        print(f"{doc_path.relative_to(root)}: matches, and lumilangcheck "
              f"accepts it")
    return 0 if ok else 1
