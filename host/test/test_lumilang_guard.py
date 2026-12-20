#!/usr/bin/env python3
"""Build and run test_lumilang_guard.c: the hardening corpus's documents against real lumilang.c on the records build.

    python3 host/test/test_lumilang_guard.py            build and run
    python3 host/test/test_lumilang_guard.py --keep     ...and keep the binary

@req SEC-20
@req SEC-22
"""
import sys

from lumilang_cc import HERE, run

CORPUS = HERE / "hardening"   # the documents of the 2026-10 hardening corpus this test reads

if __name__ == "__main__":
    sys.exit(run("test_lumilang_guard", __doc__, env={"LUMILANG_CORPUS": str(CORPUS)},
                 # -O0: lumilang.c under ASan compiles in 8 s, not 20 s at -O1, and the sanitizers see no less.
                 cflags=["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-O0",
                         "-DLUMILANG_DEBUG_HOOKS=1"]))   # lumilang_built_hook: a rebuild counted, as the original's new widgets
