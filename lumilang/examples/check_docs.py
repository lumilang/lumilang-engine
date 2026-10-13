#!/usr/bin/env python3
"""Every document doclist.py lists through lumilangcheck, in one lumilangcheck_server.mjs: CI's "Every document must pass". @req CI-3 CI-12

    python3 lumilang/examples/check_docs.py [--all | --changed REF]

The same choice and the same `lumilangcheck DOC --lib lumilang/lib` as a shell loop over doclist.py, with one node process
for all of them: a process per document spent most of its time starting node and compiling the schema.
A refused document is printed as `::error file=DOC::` and its output; exit 1 when any is refused or none is listed.
"""
import os
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from _common import _served  # noqa: E402
from check_examples import ROOT, lumilangcheck_server, scope_parser  # noqa: E402
from doclist import documents  # noqa: E402


def main():
    os.chdir(ROOT)   # doclist's paths and --lib as the shell loop gave them, relative to the repository
    docs = documents(scope_parser(__doc__).parse_args())
    if not docs:
        print("::error::git ls-files found no lumilang document")
        return 1
    bad = 0
    with lumilangcheck_server() as served:
        for doc in docs:
            reply = _served(served["LUMILANGCHECK_SOCKET"], [doc, "--lib", "lumilang/lib"])
            if reply.returncode != 0:
                bad = 1
                print(f"::error file={doc}::lumilangcheck refused it")
                print(reply.stdout + reply.stderr, end="")
    print(f"{len(docs)} documents checked")
    return bad


if __name__ == "__main__":
    sys.exit(main())
