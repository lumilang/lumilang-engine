#!/usr/bin/env python3
# @req CI-32
"""One fuzz campaign from the seeds alone, measured: how fast, how deep, how much of lumilang/engine it reached.

    python3 lumilang/fuzz/measure.py doc --seconds 1200 --out doc.json          doc as the nightly runs it
    python3 lumilang/fuzz/measure.py doc-bytes --seconds 1200 --out b.json      doc with libFuzzer's mutator alone
    python3 lumilang/fuzz/measure.py --table A.json B.json...                   a markdown table of results

A fresh corpus from fuzz_lumilang.py's seeds, one worker past every crash (-fork=1, as the nightly), for a fixed
wall-clock budget. Reported: executions and executions a second (libFuzzer's last status line); the share of
executions whose document parsed, was built (lumilang_load() LUMILANG_OK) and was drawn (a band flushed), and of state's
and seq's patches the share lumilang_patch() took, counted by fuzz_lumilang.c through FUZZ_LUMILANG_STATS (image, scene3d
and expr count none); libFuzzer's edges (`cov`) and features (`ft`); then the kept corpus and the seeds replayed
through a llvm-cov build, and the line, branch and function coverage of lumilang/engine alone (LVGL is not
instrumented).
Needs clang and llvm (llvm-cov, llvm-profdata). Run it on a fuzz runner or in a lab, never on the orchestrator pod.
"""
import argparse
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import fuzz_lumilang  # noqa: E402

STAGES = ("runs", "parsed", "built", "drawn", "widgets", "patches", "patched")   # fuzz_lumilang.c's STAGE_* order
STATUS = re.compile(r"^#(\d+):\s+cov: (\d+) ft: (\d+) corp: (\d+) exec/s: (\d+).*time: (\d+)s")
CHUNK = 400   # inputs a coverage replay process takes; a crash costs only its chunk's profile, replayed again


def campaign(name, seconds, work):
    """libFuzzer's numbers and the stage counts for one campaign of `seconds`; the corpus it kept in work/corpus."""
    binary = fuzz_lumilang.build((name,))[name]
    stages, log, corpus = work / "stages", work / "fuzz.log", work / "corpus"
    stages.unlink(missing_ok=True)
    os.environ["FUZZ_LUMILANG_STATS"] = str(stages)
    try:
        fuzz_lumilang.run(name.split("-")[0], binary, [f"-max_total_time={seconds}"], corpus_dir=corpus,
                       keep_going=True, artifacts=work / "artifacts", log=log)
    finally:
        del os.environ["FUZZ_LUMILANG_STATS"]
    status = [match for match in map(STATUS.match, log.read_text(errors="replace").splitlines()) if match]
    if not status:
        sys.exit(f"measure: {name} printed no status line; {log} says why")
    runs, edges, features, kept, _, elapsed = (int(group) for group in status[-1].groups())
    result = {"name": name, "seconds": seconds, "executions": runs, "exec_per_s": round(runs / max(elapsed, 1), 1),
              "edges": edges, "features": features, "corpus": kept,
              "findings": sum(1 for _ in (work / "artifacts").glob("*-*"))}
    if name.split("-")[0] in ("doc", "state", "seq"):   # the others load documents of the harness's own making
        raw = stages.read_bytes()
        counts = {stage: int.from_bytes(raw[index * 8:index * 8 + 8], "little") for index, stage in enumerate(STAGES)}
        total = counts["runs"] or 1
        result.update({f"{stage}_share": round(counts[stage] / total, 4) for stage in ("parsed", "built", "drawn")})
        result["widgets_per_built"] = round(counts["widgets"] / (counts["built"] or 1), 1)
        if counts["patches"]:
            result["patched_share"] = round(counts["patched"] / counts["patches"], 4)
        result["stage_counts"] = counts
    return result


def replay(binary, files, profiles):
    """Each file once through the coverage build; a chunk that crashes is split around its crashing input."""
    if not files:
        return 0
    environment = dict(fuzz_lumilang.sanitizer_env(), LLVM_PROFILE_FILE=str(profiles / "%p.profraw"),
                       UBSAN_OPTIONS="halt_on_error=0", ASAN_OPTIONS="detect_leaks=0")
    replayed = subprocess.run([str(binary), "-timeout=5", "-rss_limit_mb=1024", *map(str, files)], env=environment,
                              capture_output=True, text=True, errors="replace")
    if replayed.returncode == 0:
        return 0
    ran = [line.split("Running: ", 1)[1].strip() for line in replayed.stderr.splitlines()
           if line.startswith("Running: ")]
    if not ran:
        sys.exit(f"measure: the coverage replay failed before its first input:\n{replayed.stderr[-2000:]}")
    crashed = [str(path) for path in files].index(ran[-1])
    return 1 + replay(binary, files[:crashed], profiles) + replay(binary, files[crashed + 1:], profiles)


def coverage(name, corpus, work):
    """lumilang/engine's line, branch and function coverage over `corpus` and the seeds, from llvm-cov's export."""
    target = name.split("-")[0]
    binary = fuzz_lumilang.build((target + "-bytes",), coverage=True)[target + "-bytes"]   # a replay runs no mutator
    profiles, seeds = work / "profiles", work / "seeds"
    profiles.mkdir(exist_ok=True)
    fuzz_lumilang.prime(target, seeds)
    files = sorted(path for folder in (corpus, seeds) for path in folder.iterdir() if path.is_file())
    crashed = sum(replay(binary, files[start:start + CHUNK], profiles) for start in range(0, len(files), CHUNK))
    merged = work / "merged.profdata"
    subprocess.run(["llvm-profdata", "merge", "-sparse", "-o", str(merged), *map(str, profiles.glob("*.profraw"))],
                   check=True)
    export = json.loads(subprocess.run(["llvm-cov", "export", "-summary-only", str(binary), f"-instr-profile={merged}"],
                                       check=True, capture_output=True, text=True).stdout)
    engine = str(fuzz_lumilang.harness.ENGINE.resolve()) + os.sep
    sums = {kind: [0, 0] for kind in ("lines", "branches", "functions", "regions")}
    for entry in export["data"][0]["files"]:
        if not str(Path(entry["filename"]).resolve()).startswith(engine):
            continue
        for kind, pair in sums.items():
            pair[0] += entry["summary"][kind]["covered"]
            pair[1] += entry["summary"][kind]["count"]
    if not sums["lines"][1]:
        sys.exit(f"measure: llvm-cov reported no line of {engine}")
    result = {f"engine_{kind}": f"{covered}/{count}" for kind, (covered, count) in sums.items()}
    result.update({f"engine_{kind}_pct": round(100 * covered / count, 2) for kind, (covered, count) in sums.items()
                   if count})
    result.update(replayed=len(files), replay_crashes=crashed)
    return result


def table(paths):
    rows = [json.loads(Path(path).read_text()) for path in paths]
    columns = ("name", "seconds", "executions", "exec_per_s", "parsed_share", "built_share", "drawn_share",
               "patched_share", "widgets_per_built", "edges", "features", "corpus", "engine_lines_pct",
               "engine_branches_pct", "engine_functions_pct", "findings")
    lines = ["| " + " | ".join(columns) + " |", "|" + "---|" * len(columns)]
    lines += ["| " + " | ".join(str(row.get(column, "-")) for column in columns) + " |" for row in rows]
    return "\n".join(lines)


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    parser.add_argument("name", nargs="?", help="a fuzz_lumilang.py target, or TARGET-bytes for libFuzzer's mutator alone")
    parser.add_argument("--seconds", type=int, default=1200, help="the campaign's wall-clock budget")
    parser.add_argument("--out", help="write the result here as JSON")
    parser.add_argument("--table", nargs="+", metavar="JSON", help="print earlier results as one markdown table")
    options = parser.parse_args(argv)
    if options.table:
        print(table(options.table))
        return 0
    if not options.name or options.name.split("-")[0] not in fuzz_lumilang.TARGETS:
        parser.error(f"name one of {', '.join(fuzz_lumilang.TARGETS)}, optionally with -bytes")
    with tempfile.TemporaryDirectory(prefix=f"fuzz-measure-{options.name}-") as scratch:
        work = Path(scratch)
        result = campaign(options.name, options.seconds, work)
        result.update(coverage(options.name, work / "corpus", work))
    text = json.dumps(result, indent=1)
    print(text)
    if options.out:
        Path(options.out).write_text(text + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
