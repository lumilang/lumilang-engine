#!/usr/bin/env python3
"""Build and run test_lumilang_picture_age.c: an image's `age` and `pause`.

    python3 host/test/test_lumilang_picture_age.py            build and run
    python3 host/test/test_lumilang_picture_age.py --keep     ...and keep the binary
    python3 host/test/test_lumilang_picture_age.py --help     this text

The engine writes the seconds since a linked picture last arrived to the local key `age` names, goes on asking for it
while the image is hidden, and stops while `pause` is true.

@req PLG-95
"""
import sys

from lumilang_cc import run

if __name__ == "__main__":
    sys.exit(run("test_lumilang_picture_age", __doc__,
                 cflags=["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-O0"]))
