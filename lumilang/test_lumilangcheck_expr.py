#!/usr/bin/env python3
"""CI's entry to test_lumiexpr.mjs: the checker refuses a value string where
lumilang_value.inc does. @req UI-42 @req FMT-29"""
import subprocess
import sys
from pathlib import Path

sys.exit(subprocess.run(["node", "--no-warnings", "test_lumiexpr.mjs"],
                        cwd=Path(__file__).absolute().parent).returncode)
