#!/usr/bin/env python3
"""CI's entry to test_lumiexpr.mjs: the checker counts an expression the way
lumilang_expr.inc compiles it. @req UI-42"""
import subprocess
import sys
from pathlib import Path

sys.exit(subprocess.run(["node", "--no-warnings", "test_lumiexpr.mjs"],
                        cwd=Path(__file__).resolve().parent).returncode)
