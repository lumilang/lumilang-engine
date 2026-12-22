#!/usr/bin/env python3
"""Build and run test_lumilang_round_fill.c: a rounded box filled straight into the band is LVGL's, pixel for pixel.

    python3 host/test/test_lumilang_round_fill.py            build and run
    python3 host/test/test_lumilang_round_fill.py --help     this text

@req UI-92
"""
import sys

from lumilang_cc import run

if __name__ == "__main__":
    sys.exit(run("test_lumilang_round_fill", __doc__))
