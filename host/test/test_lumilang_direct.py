#!/usr/bin/env python3
"""Build and run test_lumilang_direct.c: a direct display with two buffers draws the frames between two screens.

    python3 host/test/test_lumilang_direct.py            build and run
    python3 host/test/test_lumilang_direct.py --help     this text

@req UI-208
"""
import sys

from lumilang_cc import run

if __name__ == "__main__":
    sys.exit(run("test_lumilang_direct", __doc__))
