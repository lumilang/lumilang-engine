#!/usr/bin/env python3
"""Build and run test_lumilang_drag.c, a drag's arithmetic, twice: with the FPU and as a soft-float chip computes it.

    python3 host/test/test_lumilang_drag.py
"""
import sys

from lumilang_cc import run_alone

if __name__ == "__main__":
    sys.exit(run_alone("test_lumilang_drag", [[], ["-DLUMILANG_SOFT_FLOAT=1"]]))
