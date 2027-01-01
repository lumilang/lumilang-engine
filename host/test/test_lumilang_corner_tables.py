#!/usr/bin/env python3
"""Build and run test_lumilang_corner_tables.c: the corner tables LVGL keeps take a bounded part of its pool and give way when it is short.

    python3 host/test/test_lumilang_corner_tables.py            build and run
    python3 host/test/test_lumilang_corner_tables.py --help     this text

@req CAP-1
"""
import sys

from lumilang_cc import run

if __name__ == "__main__":
    sys.exit(run("test_lumilang_corner_tables", __doc__))
