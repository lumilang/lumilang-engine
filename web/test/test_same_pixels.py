#!/usr/bin/env python3
# @req WEB-140
"""The package's modules draw what another build of the same renderer draws, byte for byte.

    python3 web/test/test_same_pixels.py --against DIR [--modules DIR] [--examples a b ...] [--every N]

DIR holds the modules to be equal to, named render-1x.wasm, render.wasm and, when the list module is held to one,
render-list.wasm (the same names as the package's; a reference built elsewhere is renamed to them). --modules is the
package folder (default web/build/package). Each document of lumilang/ (the screens, the layout fixtures and every
example) is drawn through both modules at each panel TOUCH.md section 13 names, through node's wasm, with the same
arguments; what must be equal is every file the draw wrote (the picture), the lines it printed on stdout and on
stderr (the tree and the report) and the exit code. A difference is printed with the document and the first line
that differs, and fails the run.
"""
import argparse
import concurrent.futures
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path[:0] = [str(ROOT / "lumilang"), str(ROOT / "tools")]
import libdoc  # noqa: E402
import panelformat  # noqa: E402

RUNNER = HERE / "wasmrun.mjs"
RETRIED = []
SHIPPED = (("320x240", "rect"), ("480x320", "rect"), ("800x480", "rect"), ("480x480", "rect"), ("240x240", "round"), ("466x466", "round"))
# module file -> the arguments that module takes besides the geometry
VARIANTS = {"render-1x.wasm": [], "render.wasm": ["--density", "2"], "render-list.wasm": ["--density", "2", "--list"]}


def documents(examples):
    base = ROOT / "lumilang"
    found = (sorted(base.glob("*.lumi.json")) + sorted((base / "fixtures").glob("*.lumi.json"))
             + [p for p in sorted(base.glob("examples/*/*.lumi.json")) if not examples or p.parent.name in examples])
    stems = [p.stem for p in found]
    dupes = {s for s in stems if stems.count(s) > 1}
    if dupes:
        raise SystemExit("document stems collide, unsafe for parallel output directories: " + ", ".join(sorted(dupes)))
    return found


def draw(module, args, doc, geometry, shape, out, prefix):
    """(exit code, stdout, stderr, {file name: bytes}) of one draw, the output directory's files named from `prefix`."""
    out.mkdir(parents=True, exist_ok=True)
    command = ["node", "--no-warnings", str(RUNNER), "--", str(module), "--size", geometry, "--shape", shape, "--scale", "1",
               "--tick", "1000", "--seed", "1", "--nav", "gesture", "--doc", str(doc), "--png", str(out / prefix), *args]
    for attempt in range(3):   # node itself dies now and then (SIGSEGV, exit -11) with many wasm memories reserved at once: a draw that was killed is made again
        result = subprocess.run(command, capture_output=True, text=True)
        if 0 <= result.returncode < 128:
            break
        RETRIED.append(f"{Path(doc).name} {module.name} {geometry}: killed by a signal (exit {result.returncode}), draw {attempt + 1}")
    files = {path.name.replace(prefix, "#", 1): path.read_bytes() for path in sorted(out.glob(prefix + "*"))}
    return result.returncode, result.stdout.replace(str(out / prefix), "#"), result.stderr, files


def first_difference(a, b):
    left, right = a.splitlines(), b.splitlines()
    for number, (x, y) in enumerate(zip(left, right), 1):
        if x != y:
            return f"line {number}: {x[:160]!r} against {y[:160]!r}"
    return f"{len(left)} lines against {len(right)}"


def same(one, two):
    code1, out1, err1, files1 = one
    code2, out2, err2, files2 = two
    problems = []
    if code1 != code2:
        problems.append(f"exit {code1} against {code2}")
    if files1.keys() != files2.keys():
        problems.append(f"files {sorted(files1)} against {sorted(files2)}")
    problems += [f"{name} differs" for name in files1.keys() & files2.keys() if files1[name] != files2[name]]
    if out1 != out2:
        problems.append("stdout: " + first_difference(out1, out2))
    if err1 != err2:
        problems.append("stderr: " + first_difference(err1, err2))
    return problems


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--against", required=True, type=Path, help="the directory of the modules to be equal to")
    parser.add_argument("--modules", type=Path, default=ROOT / "web" / "build" / "package")
    parser.add_argument("--examples", nargs="*", help="only these examples of lumilang/examples (default: all)")
    parser.add_argument("--every", type=int, default=1, help="draw every Nth document (default: all)")
    parser.add_argument("--geometry", help="only these geometries, comma separated")
    parser.add_argument("--jobs", type=int, help="documents drawn at once (default: the CPUs; fewer where node is killed by memory)")
    arguments = parser.parse_args()

    variants = {name: args for name, args in VARIANTS.items() if (arguments.against / name).exists() and (arguments.modules / name).exists()}
    if not variants:
        raise SystemExit(f"no module of {arguments.against} has a twin in {arguments.modules}")
    documents_found = documents(arguments.examples)[:: arguments.every]
    geometries = [g for g in SHIPPED if not arguments.geometry or g[0] in arguments.geometry.split(",")]
    failed, drawn = [], 0
    with tempfile.TemporaryDirectory(prefix="lumilang-web-same-") as scratch:
        scratch = Path(scratch)
        lowered = scratch / "lowered"
        lowered.mkdir()
        libdoc.resolved_paths(documents_found, lowered)
        prepared = [(doc, panelformat.emitted(lowered / doc.name if (lowered / doc.name).exists() else doc)) for doc in documents_found]

        def one(job):
            doc, path = job
            problems = []
            for name, args in variants.items():
                for geometry, shape in geometries:
                    out = scratch / "out" / doc.stem / name / geometry
                    a = draw(arguments.against / name, args, path, geometry, shape, out / "a", "a")
                    b = draw(arguments.modules / name, args, path, geometry, shape, out / "b", "a")
                    found = same(a, b)
                    if found:
                        problems.append(f"{doc.relative_to(ROOT)} {name} {geometry} {shape}: " + "; ".join(found))
            return doc, problems

        with concurrent.futures.ThreadPoolExecutor(max_workers=arguments.jobs or int(subprocess.run(["nproc"], capture_output=True, text=True).stdout or 4)) as pool:
            for doc, problems in pool.map(one, prepared):
                drawn += len(variants) * len(geometries)
                failed += problems
    print(f"{drawn - len(failed)} of {drawn} draws equal ({len(documents_found)} documents x {len(geometries)} geometries x {len(variants)} modules: "
          f"{', '.join(variants)})")
    if RETRIED:
        print(f"{len(RETRIED)} draws were killed by a signal and made again (first: {RETRIED[0]})")
    for line in failed[:60]:
        print("DIFFERS", line)
    if len(failed) > 60:
        print(f"... and {len(failed) - 60} more")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
