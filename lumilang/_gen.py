"""The shared tail of lumilang's two model generators, motion.py and route.py.

Both derive a C header from a JSON model and both answer `check`. This is
the part of that shape which is identical in the two, written once.
"""
import sys
from pathlib import Path


def emit(text, out):
    """Write the generated header to `out`, or to stdout when it is empty."""
    if out:
        Path(out).write_text(text)
    else:
        sys.stdout.write(text)
    return text


def report(name, bad):
    """Print a check's failures and answer with the process exit status."""
    for b in bad:
        print("FAIL", b)
    print(f"{name}: ok" if not bad else f"{name}: {len(bad)} failure(s)")
    return 1 if bad else 0
