#!/usr/bin/env python3
# @req UI-42
"""The engine's shared kernels equal the forms they replaced, bit for bit (test_shared_kernels.c says which and how).

    python3 lumilang/test_shared_kernels.py [exhaustive]
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent


def main():
    with tempfile.TemporaryDirectory() as folder:
        executable = Path(folder) / "shared_kernels"
        compiler = shutil.which("cc") or shutil.which("gcc")
        if not compiler:
            sys.exit("test_shared_kernels needs a C compiler (cc or gcc) on PATH; none is there")
        built = subprocess.run([compiler, "-std=c99", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(HERE), "-I", str(HERE / "include"),
                                "-I", str(HERE / "engine"), str(HERE / "test_shared_kernels.c"),
                                str(HERE / "engine" / "theme" / "lumilang_theme.c"), "-lm", "-o", str(executable)],
                               capture_output=True, text=True)
        if built.returncode:
            sys.exit(f"test_shared_kernels.c does not compile:\n{built.stderr[-1200:]}")
        run = subprocess.run([str(executable), *sys.argv[1:2]], capture_output=True, text=True)
        print(run.stdout, end="")
        if run.returncode:
            sys.exit(f"a shared kernel differs from the form it replaced:\n{run.stderr[-1200:]}")


if __name__ == "__main__":
    main()
