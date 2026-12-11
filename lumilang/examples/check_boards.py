#!/usr/bin/env python3
"""Every example on every board in boards/*.yml: lumilangcheck against the board's manifest and the sanitised renderer at
its own screen, density, shape, pixels, LVGL pool and LumiLang heap. @req SEC-22

    python3 lumilang/examples/check_boards.py [--all | --changed REF] [--boards ID,...] [--jobs N]
    --changed REF: check_examples.py's choice, plus the examples whose boards.json outcomes moved; all on an edit here
    python3 lumilang/examples/check_boards.py --all --write      record every outcome in boards.json

check_examples.py checks an example against lumilang/manifest.example.json (320x240, 150 dpi) and render.sh draws it at
renders.conf's sizes at 150 dpi; neither is a board. This draws each document as the board would get it: `use`
inlined, its own state (lumilangcheck reads <name>.state.json; the renderer draws render.sh's choice, <name>.sequence.json
before it), against
tools/fleetboards.py's profile of the board. The board's manifest is manifest.example.json with the board's panel,
size classes and display kind, and the max_nodes, pool_bytes and pointer_bytes the renderer reports at the board's
pool (differential.py's manifest_for(), so the two judges count one budget). The renderer holds LumiLang's heap at the
board's room (fleetboards' `heap`), so a document the board cannot hold is the renderer's own refusal,
`render:ESP_ERR_NO_MEM`, recorded like any other; lumilangcheck charges no heap yet (#4231). @req CAP-2

An outcome is `ok` (lumilangcheck accepts, the renderer builds it), `check:RULE,...` (lumilangcheck refuses it on that board:
it is never sent), `render:ERR` (lumilangcheck accepts and the renderer refuses it cleanly) or `crash` (a sanitizer report,
an LVGL assert, an exit other than 0 or 3, or no answer in TIMEOUT seconds). boards.json holds every outcome that is
not `ok`, keyed `example/document.lumi.json@board`. The check fails on any crash, on any outcome boards.json does not
hold, on a held outcome that has changed or gone: refusing on a board is a fact to record, never a silent skip; and on
a built document whose load holds more pool than the fixed figure every load is admitted with (the verdict's pool_used
over pool_need): the engine costs no document, so that figure has to cover them all. @req CAP-1
Needs `npm ci` and `python3 lumilang/render_harness/build.py --sanitize`.
"""
import collections
import concurrent.futures
import json
import os
import queue
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "tools"))
sys.path.insert(0, str(ROOT / "lumilang" / "fuzz"))
import fleetboards  # noqa: E402
from check_examples import chosen, example_dirs, moved, scope_parser  # noqa: E402
from differential import LumiLangcheck, findings  # noqa: E402
sys.path.insert(0, str(ROOT / "lumilang"))
import panelformat  # noqa: E402

RENDERER = ROOT / "lumilang" / "render_harness" / "build" / "render_harness-san"
EXPECT = HERE / "boards.json"
TIMEOUT = 60
CHECK_TIMEOUT = 60    # lumilangcheck on the largest example, under a full runner
REPORTS = ("ERROR: AddressSanitizer", "runtime error:", "LVGL assert", "ERROR: LeakSanitizer")
LIBRARY = ["--lib", str(ROOT / "lumilang" / "lib")]


def environment():
    suppressions = ROOT / "lumilang" / "fuzz" / "ubsan.supp"
    return dict(os.environ, DEBUGINFOD_URLS="", ASAN_OPTIONS="detect_leaks=0",
                UBSAN_OPTIONS=f"halt_on_error=1:print_stacktrace=1:suppressions={suppressions}")


def render(board, document, state=None):
    """("built" | "refused" | "crash", the verdict or what broke) for one document on one board."""
    command = [str(RENDERER), "--doc", str(panelformat.emitted(document)), *fleetboards.harness_args(board), "--out", os.devnull,
               "--verdict"] + (["--state", str(state)] if state else [])
    try:
        done = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=TIMEOUT,
                              env=environment())
    except subprocess.TimeoutExpired:
        return "crash", f"no answer in {TIMEOUT} s"
    output = done.stdout + done.stderr
    hit = next((line for line in output.splitlines() if any(mark in line for mark in REPORTS)), None)
    verdict = next((line.split(" ", 1)[1] for line in output.splitlines() if line.startswith("@@VERDICT ")), None)
    if hit or verdict is None or done.returncode not in (0, 3):
        return "crash", hit or f"exit {done.returncode}, no verdict"
    verdict = json.loads(verdict)
    return ("built" if verdict["result"] == "ESP_OK" else "refused"), verdict


def manifest_for(board, scratch):
    """The board's manifest, its node and pool budget the renderer's own at the board's pool."""
    probe = scratch / "probe.lumi.json"
    probe.write_text('{"lumilang":1,"id":"probe","root":{"type":"box"}}')
    kind, verdict = render(board, probe)
    if kind != "built":
        sys.exit(f"check_boards: the renderer cannot draw a plain box on {board['id']}: {verdict}")
    manifest = dict(fleetboards.manifest(board), max_nodes=verdict["max_nodes"], pool_bytes=verdict["pool_free"],
                    pointer_bytes=verdict["pointer_bytes"], device=board["id"])
    path = scratch / f"manifest-{board['id']}.json"
    path.write_text(json.dumps(manifest, indent=1))
    return path


def states_of(document):
    """The state lumilangcheck reads (<name>.state.json) and the one the renderer draws (render.sh's choice:
    <name>.sequence.json, a run of readings, else the state), each None when the example has none."""
    name, here = document.parent.name, document.parent
    state = here / f"{name}.state.json"
    state = state if state.exists() else None
    sequence = here / f"{name}.sequence.json"
    return state, sequence if sequence.exists() else state


def inlined(document, scratch):
    """The document as a panel is sent it: `use` resolved by lumilanglib (FMT-5)."""
    if '"use"' not in document.read_text():
        return document
    done = subprocess.run(["node", "--no-warnings", str(ROOT / "node_modules" / ".bin" / "lumilanglib"), "resolve",
                           str(document), *LIBRARY], capture_output=True, text=True)
    if done.returncode:
        sys.exit(f"check_boards: lumilanglib cannot resolve {document.relative_to(ROOT)}:\n{done.stderr}")
    path = scratch / f"{document.parent.name}--{document.name}"
    path.write_text(done.stdout)
    return path


def outcome(check, kind, verdict):
    if kind == "crash":
        return "crash"
    if check is None:
        return "check:no-answer"
    code, output = check
    if code != 0:
        rules = sorted({rule for rule, _ in findings(output) if not rule.startswith("lib-")})
        return "check:" + ",".join(rules or ["unreadable"])
    return "ok" if kind == "built" else f"render:{verdict['result']}"


def judge(servers, manifests, board, key, document, sent, states):
    checked, drawn = states
    server = servers.get()
    try:
        check = server.ask([str(document), "--manifest", str(manifests[board["id"]]), *LIBRARY]
                           + (["--state", str(checked)] if checked else []))
    finally:
        servers.put(server)
    kind, verdict = render(board, sent, drawn)
    if kind == "built" and verdict.get("pool_used", 0) > verdict.get("pool_need", 0):
        return key, outcome(check, kind, verdict), f"undercharged: its load holds {verdict['pool_used']} B of pool, the charge {verdict['pool_need']} B"
    return key, outcome(check, kind, verdict), verdict if kind == "crash" else ""


def close(server):
    """The server ended by closing its stdin, which it exits on: a portable lab refuses the kill stop() sends."""
    if server.process and server.process.poll() is None:
        server.process.stdin.close()
        server.process.wait(timeout=30)


def chosen_boards(wanted):
    """Every board in boards/*.yml, or the comma-separated ids `wanted` names."""
    boards = fleetboards.profiles()
    if not wanted:
        return boards
    ids = wanted.split(",")
    unknown = set(ids) - {board["id"] for board in boards}
    if unknown:
        sys.exit(f"check_boards: no such board in boards/: {', '.join(sorted(unknown))}")
    return [board for board in boards if board["id"] in ids]


def judge_all(documents, boards, jobs):
    """(key, outcome, why) for every document on every board, `jobs` at once."""
    with tempfile.TemporaryDirectory() as scratch_name:
        scratch = Path(scratch_name)
        manifests = {board["id"]: manifest_for(board, scratch) for board in boards}
        servers = queue.Queue()
        pool = [LumiLangcheck(scratch, timeout=CHECK_TIMEOUT) for _ in range(jobs)]
        for server in pool:
            servers.put(server)
        work = []
        for document in documents:
            sent, states = inlined(document, scratch), states_of(document)
            name = str(document.relative_to(HERE))
            work += [(board, f"{name}@{board['id']}", document, sent, states) for board in boards]
        try:
            with concurrent.futures.ThreadPoolExecutor(jobs) as executor:
                return list(executor.map(lambda job: judge(servers, manifests, *job), work))
        finally:
            for server in pool:
                close(server)


def compared(got, expect, seen, write):
    """The outcomes that moved against boards.json, none when `write` records them instead."""
    if write:
        kept = {key: value for key, value in expect.items() if key not in seen}
        kept.update({key: value for key, value in got.items() if value not in ("ok", "crash")})
        EXPECT.write_text(json.dumps(dict(sorted(kept.items())), indent=1) + "\n")
        print(f"check_boards: wrote {EXPECT.relative_to(ROOT)}, {len(kept)} outcomes that are not ok")
        return []
    moved = [f"{key}: {value}, and boards.json holds {expect.get(key, 'ok')}"
             for key, value in sorted(got.items()) if value != "crash" and value != expect.get(key, "ok")]
    for line in moved:
        print(f"CHANGED {line}")
    if moved:
        print("check_boards: an outcome moved - when it is meant to, run with --all --write and commit boards.json")
    return moved


def failures(results):
    """Each crash, and each load that holds more pool than its charge, printed; how many."""
    found = [(f"CRASH {key}", why) for key, value, why in results if value == "crash"]
    found += [(f"UNDERCHARGED {key}", why) for key, _, why in results if isinstance(why, str) and why.startswith("undercharged")]
    for head, why in found:
        print(f"{head}: {why}")
    return len(found)


def moved_outcomes(before, after):
    """The examples whose boards.json keys were added, removed or changed between two of its contents."""
    keys = {key for key in before.keys() | after.keys() if before.get(key) != after.get(key)}
    return {key.split("/", 1)[0] for key in keys}


def recorded_at(revision):
    """boards.json as `revision` holds it ({} when absent there), None when the revision cannot be read."""
    done = subprocess.run(["git", "cat-file", "-e", revision + "^{commit}"], capture_output=True, cwd=ROOT)
    if done.returncode:
        return None
    done = subprocess.run(["git", "show", f"{revision}:{EXPECT.relative_to(ROOT)}"], capture_output=True, text=True, cwd=ROOT)
    return json.loads(done.stdout) if done.returncode == 0 else {}


def chosen_examples(arguments):
    """check_examples' choice, all of them when this file moved, plus the examples whose boards.json outcomes moved."""
    folders = example_dirs()
    run = chosen(arguments, folders)
    paths = moved(arguments.changed) if arguments.changed is not None and not arguments.all else []
    if paths and str(Path(__file__).absolute().relative_to(ROOT)) in paths:
        return folders
    if paths and str(EXPECT.relative_to(ROOT)) in paths:
        before = recorded_at(arguments.changed)
        if before is None:
            return folders
        after = json.loads(EXPECT.read_text()) if EXPECT.exists() else {}
        names = {folder.name for folder in run} | moved_outcomes(before, after)
        return [folder for folder in folders if folder.name in names]
    return run


def main():
    parser = scope_parser(__doc__)
    parser.add_argument("--boards", help="comma-separated board ids (default: every board in boards/*.yml)")
    parser.add_argument("--jobs", type=int, default=min(8, os.cpu_count() or 2))
    parser.add_argument("--write", action="store_true", help="record every outcome that is not ok in boards.json")
    arguments = parser.parse_args()
    if not RENDERER.exists():
        sys.exit(f"check_boards: {RENDERER.relative_to(ROOT)} is missing: python3 lumilang/render_harness/build.py --sanitize")
    boards = chosen_boards(arguments.boards)
    documents = [path for folder in chosen_examples(arguments) for path in sorted(folder.glob("*.lumi.json"))]
    expect = json.loads(EXPECT.read_text()) if EXPECT.exists() else {}
    results = judge_all(documents, boards, arguments.jobs)
    got = {key: value for key, value, _ in results}
    tally = collections.Counter(value.split(":")[0] for value in got.values())
    broken = failures(results)
    moved = compared(got, expect, set(got), arguments.write)
    print(f"check_boards: {len(documents)} documents x {len(boards)} boards = {len(got)} pairs: "
          + ", ".join(f"{count} {kind}" for kind, count in sorted(tally.items())))
    return 1 if broken or moved else 0


if __name__ == "__main__":
    sys.exit(main())
