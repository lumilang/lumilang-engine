#!/usr/bin/env python3
# @req UI-137
"""A soft shadow held to the edge of its parameters, shapes, contexts and dynamics: generated documents, one verdict each.

    python3 lumilang/test_shadow_torture.py [--full] [--soak N] [--only SUBSTRING] [--jobs N] [--report FILE.json] [--keep DIR] [--plain]

The default is the small set CI runs; `--full` is the whole sweep and `--soak N` N more seeded random documents (lumilang/shadow_torture/generate.py
draws them, BOUNDARIES.md beside it records what they found). Every case is rendered by render_harness (the sanitized build when it exists, else the
plain one) and judged by these invariants: RUN the render finishes, with no sanitizer report or timeout; UB the shadow's keys reach no undefined behaviour;
BANDS the same bytes whole and in draw buffers of 1, 7, 24, 51 and 80 lines; STEPS a patched sequence equals the frame built fresh, at every step; TICKS the
same at 30 fps clock ticks; PLAIN the picture differs from the unshadowed document only where the shadow asks to show; REACH only within the shadow's
declared reach and its parent's box; KNOCK a translucent node shows the page, not its own shadow; SYMMETRY a centred shape is its own mirror image; MONO a
1-bit render holds two inks; BLEND the picture of an overlap scene equals the one composited in Python from the kernel's alpha planes in draw order (the reference never sees the renderer); TABLE a judged case states no node key its kind never reads (lumilangcheck's kind-keys.json), so what lumilangcheck refuses is the shadow's keys; DRIFT, RANGE and SILENT lumilangcheck's verdict against the engine's. Beside the cases: KERNEL lumilang_shadow_math.h's properties
over seeded shapes, and a broken kernel caught; POOL, EXHAUST and LEAK memory against the charges; CACHE, FINGER, DENSITY and IMAGE the tier-2 renders and an
image without shadows. A finding already filed is `KNOWN`: it must still fail (XFAIL) and a case in `STRICT` that stops failing is an error, so the list only
shrinks. Needs `python3 lumilang/render_harness/build.py` (and `--sanitize` for ASan and UBSan), `npm ci`.
"""
import argparse
import concurrent.futures
import json
import os
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "shadow_torture"))
import generate  # noqa: E402
import runner  # noqa: E402
import sweeps  # noqa: E402
from judge import Judge  # noqa: E402
from runner import Session  # noqa: E402


def blur_in_millimetres(case):
    """Whether the case states its blur in millimetres."""
    blur = generate.style_keys(case.doc).get("shadow_blur") if case.doc.get("classes", {}).get("f") else None
    return isinstance(blur, str) and blur.endswith("mm")


# Findings already filed: (invariant, what a case and its message must say, the issue). A finding it matches is XFAIL.
KNOWN = (
    ("UB", lambda case, message: "lumilang_shadow" in message and "signed integer overflow" in message, "#3680"),
    ("DRIFT", lambda case, message: blur_in_millimetres(case) and "shadow_blur" in message, "#3682"),
    ("RANGE", lambda case, message: blur_in_millimetres(case), "#3682"),
    ("SILENT", lambda case, message: case.name.endswith(("opacity_101", "opacity_200", "opacity_-1", "opacity_1000", "bound_shadow_opacity", "bound_shadow_color")), "#3683"),
    ("SILENT", lambda case, message: case.axis == "drift" or case.name.startswith("soak_drift"), "#3683"),
    ("DRIFT", lambda case, message: "6 different shadows" in message, "#3684"),
)
STRICT = {("line_diagonal_4096", "UB"), ("polygon_4096_thin", "UB"), ("blur_20mm_rect320", "DRIFT"), ("blur_20mm_rect320", "RANGE"), ("opacity_101", "SILENT"),
          ("bound_shadow_opacity", "SILENT"), ("group_distinct_7", "DRIFT")}
GLOBAL_KNOWN = {"DENSITY": "#3681"}   # a finding of a step that has no case


def finish(case, report):
    """Sort a case's failures into the filed ones (xfail) and the rest (failed); a STRICT finding that is gone is itself a failure."""
    report["xfail"], report["failed"] = [], []
    for invariant, message in report["failures"]:
        issue = next((number for kind, matches, number in KNOWN if kind == invariant and matches(case, message)), None)
        (report["xfail"] if issue else report["failed"]).append((invariant, message, issue))
    for name, invariant in STRICT:
        if name == case.name and not any(found == invariant for found, _ in report["failures"]):
            report["failed"].append((invariant, f"{name} is recorded as failing {invariant} and no longer does: take it out of STRICT and KNOWN", None))
    return report


def steps_beside_the_cases(session, scratch, args, report):
    """The steps that are not one case: kernel, memory, the tier-2 renders, an image without shadows."""
    failures = sweeps.resources(session, scratch, args.full, report)
    failures += sweeps.table_guard(session, scratch) + sweeps.cache(scratch, args.full) + sweeps.finger(scratch, args.full)
    if args.full:   # the 2x tier-2 render and the image without shadows are builds of 80 s and 3 min
        failures += sweeps.density(scratch, args.full) + sweeps.without_shadows(scratch, args.full, session)
    return failures


def print_global(failures, args):
    """The failures of the steps beside the cases; how many are not filed."""
    bad = 0
    for invariant, message in failures:
        if invariant in GLOBAL_KNOWN:
            print(f"XFAIL {invariant} ({GLOBAL_KNOWN[invariant]}): {message[:160]}")
        else:
            bad += 1
            print(f"FAIL  {invariant}: {message}")
    for invariant, issue in GLOBAL_KNOWN.items():
        if args.full and not args.only and not any(found == invariant for found, _ in failures):
            bad += 1
            print(f"FAIL  {invariant}: {issue} is recorded as failing and no longer does: take it out of GLOBAL_KNOWN")
    return bad


def print_cases(reports):
    """The failures of the cases; how many are not filed, and a loud line for any that crash, hang or trip a sanitizer."""
    bad = 0
    for report in reports:
        for invariant, message, issue in report["xfail"]:
            print(f"XFAIL {report['name']} {invariant} ({issue}): {message[:160]}")
        for invariant, message, _ in report["failed"]:
            bad += 1
            print(f"FAIL  {report['name']} {invariant}: {message[:300]}")
    crashes = [report["name"] for report in reports if any(invariant == "RUN" for invariant, _, _ in report["failed"] + report["xfail"])]
    if crashes:
        print(f"CRASH {len(crashes)} case(s) crash, hang or trip a sanitizer: {', '.join(crashes[:10])}")
    return bad


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--full", action="store_true")
    parser.add_argument("--soak", type=int, default=0, help="this many more seeded mutation, drift and overlap documents, for a longer hunt")
    parser.add_argument("--only", default="")
    parser.add_argument("--jobs", type=int, default=min(4, os.cpu_count() or 1))
    parser.add_argument("--report")
    parser.add_argument("--keep")
    parser.add_argument("--plain", action="store_true", help="the plain build even when the sanitized one exists")
    args = parser.parse_args()
    binary = runner.pick_binary(args.plain)
    chosen = [case for case in generate.cases(args.full, args.soak) if args.only in case.name]
    started, failures, report = time.monotonic(), [], {}
    with tempfile.TemporaryDirectory() as folder:
        scratch = Path(args.keep or folder)
        scratch.mkdir(exist_ok=True)
        if not args.only:
            failures = sweeps.kernel(scratch, args.full, report)
        session = Session(scratch, binary)
        try:
            with concurrent.futures.ThreadPoolExecutor(args.jobs) as pool:
                reports = list(pool.map(lambda case: finish(case, Judge(case, session, scratch).judge()), chosen))
            if not args.only:
                failures += steps_beside_the_cases(session, scratch, args, report)
        finally:
            session.server.stop()
    bad = print_global(failures, args) + print_cases(reports)
    if args.report:
        Path(args.report).write_text(json.dumps({"cases": reports, **report}, indent=1, default=list))
    known_count = sum(len(item["xfail"]) for item in reports)
    print(f"test_shadow_torture: {len(chosen)} cases, {session.renders} renders ({'full' if args.full else 'default'}, {binary.name}), {bad} failure(s), {known_count} known, "
          f"{time.monotonic() - started:.0f} s")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
