#!/usr/bin/env python3
"""Build and run test_lumilang_picture_age.c: a linked picture's age, `<key>.secondsSinceUpdate`.

    python3 host/test/test_lumilang_picture_age.py            build and run
    python3 host/test/test_lumilang_picture_age.py --keep     ...and keep the binary
    python3 host/test/test_lumilang_picture_age.py --help     this text

The engine provides the key to a document that reads it: -1 before the first answer, then whole seconds since the last
frame or "unchanged" a host reported, for any linked picture. A link no node shows is asked for at 16 x 16.

@req PLG-95
"""
import sys

from lumilang_cc import run

if __name__ == "__main__":
    sys.exit(run("test_lumilang_picture_age", __doc__,
                 cflags=["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-O0"]))
