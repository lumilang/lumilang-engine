#!/usr/bin/env python3
"""Build and run test_lumilang_hit.c, a hit shape's arithmetic against a reference that never sees its pieces.

    python3 host/test/test_lumilang_hit.py
"""
import sys

from lumilang_cc import run_alone

if __name__ == "__main__":
    sys.exit(run_alone("test_lumilang_hit", [[]]))
