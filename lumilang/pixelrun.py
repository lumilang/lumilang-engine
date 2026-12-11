"""What lumilang/test_arc.py and lumilang/test_line.py share: one tier-2 build and one
lumilangcheck for a whole run, and the --keep DIR both take. @req CI-12

    with pixelrun.session(__doc__, CARRIER, SIZE) as tmp:
        pixelrun.draw("--doc", ..., "--png", ...)    # harness.py render's flags
        pixelrun.lumilangcheck(path)                    # as `lumilangcheck PATH --manifest ...`
        pixelrun.sendable(tmp, name, doc)            # fail() unless lumilangcheck accepts it
"""
import argparse
import contextlib
import json
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[1])
sys.path[:0] = [str(ROOT / "plugin" / "host"), str(HERE / "examples")]
import harness                                                  # noqa: E402
from _common import _served                                     # noqa: E402
from check_examples import lumilangcheck_server                    # noqa: E402

MANIFEST = HERE / "manifest.example.json"
_run = {}
FAILS = []


def fail(msg):
    FAILS.append(msg)
    print(f"FAIL  {msg}")


def draw(*args):
    """One render, as subprocess.run returns it; `session()` built the binary."""
    return _run["draw"](*args)


def lumilangcheck(path):
    return _served(_run["sock"], [str(path), "--manifest", str(MANIFEST)])


def sendable(tmp, name, document):
    """lumilangcheck must accept what the renderer draws: a property the validator
    refuses is a feature nobody can use."""
    src = tmp / f"{name}.lumi.json"
    src.write_text(json.dumps(document, indent=1))
    r = lumilangcheck(src)
    if r.returncode != 0:
        fail(f"{name}: lumilangcheck refused a document the renderer draws:\n{r.stdout}")


@contextlib.contextmanager
def session(doc, carrier, size):
    """The directory renders go to, with `carrier`'s render built at `size` and lumilangcheck served."""
    ap = argparse.ArgumentParser(description=doc, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--keep", help="write the renders here instead of a temporary directory")
    a = ap.parse_args()
    _run["draw"] = harness.renderer(carrier, "--size", size)
    with tempfile.TemporaryDirectory() as td, lumilangcheck_server() as env:
        _run["sock"] = env["LUMILANGCHECK_SOCKET"]
        tmp = Path(a.keep) if a.keep else Path(td)
        tmp.mkdir(parents=True, exist_ok=True)
        yield tmp
        if a.keep:
            print(f"renders in {tmp}")
