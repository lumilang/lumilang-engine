#!/usr/bin/env python3
# @req CI-34
"""lumilangcheck against the renderer: every input of a fuzz corpus judged by both, on two boards, and each
disagreement classed, deduplicated and filed once.

    python3 lumilang/fuzz/differential.py run doc CORPUS... --out DIR      judge a doc corpus (doc, NUL, its state)
    python3 lumilang/fuzz/differential.py run state CORPUS... --out DIR    the same for state inputs (doc, NUL, state)
    python3 lumilang/fuzz/differential.py file DIR...                      one issue per class no issue carries yet
    python3 lumilang/fuzz/differential.py keep DIR SIG NAME --issue N      a class's input into the per-PR set
    python3 lumilang/fuzz/differential.py manifest BOARD                   the manifest a board is judged against

The renderer is render_harness-san (`python3 lumilang/render_harness/build.py --sanitize`) with --verdict, at the
board's screen and LVGL pool; lumilangcheck is node_modules' (`npm ci`), with the board's manifest:
lumilang/manifest.example.json given the board's panel and size classes, and the max_nodes, pool_bytes and
pointer_bytes the renderer itself reports at that pool (a 64-bit renderer is charged CAP-1's 64-bit table). A doc
or state input is its document and its first state part.

A disagreement: lumilangcheck accepts and the renderer refuses (`accept/refuse`), crashes or runs out of time
(`accept/crash`), or holds, drops or ignores part of it (`accept/hold`: a lumilang_guard() counter, an unknown type,
an ignored property, a truncated `each`); or lumilangcheck refuses what the renderer drew whole (`refuse/render`, one
class per kind of finding). A crash is a class whatever lumilangcheck says (`refuse/crash`): a document published to a
panel's topic reaches the renderer without lumilangcheck. A class is keyed by its direction, the lumilangcheck finding or
renderer error, and the top frame of the tree's own code; its smallest input is kept. `file` (GITHUB_TOKEN,
GITHUB_REPOSITORY) opens an issue labelled `fuzz` and `differential` for a class none carries, and exits 1 when it
opened one.
"""
import argparse
import concurrent.futures
import functools
import hashlib
import json
import os
import queue
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).absolute().parent
# Hazard: a module imported beside a test resolves through the lumilang link, so the firmware root is found by walking up.
ROOT = next((p for p in Path(__file__).resolve().parents if (p / "plugin" / "host").is_dir()), Path(__file__).resolve().parents[2])
sys.path.insert(0, str(HERE))
sys.path.insert(0, str(ROOT / "lumilang" / "examples"))
import sanitizer_report as report  # noqa: E402

RENDERER = ROOT / "lumilang" / "render_harness" / "build" / "render_harness-san"
LUMILANGCHECK = ROOT / "node_modules" / ".bin" / "lumilangcheck"
MANIFEST = ROOT / "lumilang" / "manifest.example.json"
CASES, EXPECT = HERE / "differential", HERE / "differential.json"
SERVER = ROOT / "lumilang" / "examples" / "lumilangcheck_server.mjs"
TIMEOUT = 30          # the renderer's, per input
CHECK_TIMEOUT = 5     # lumilangcheck's, per input: a 75 KB document takes it 1 s; a fuzzed one has hung it
LABELS = ["fuzz", "differential"]
# Screens from boards/*.yml; each pool is the firmware's CONFIG_PANEL_LVGL_POOL_SIZE (CONFIG_LV_MEM_SIZE before it) in the sdkconfig its build reads.
BOARDS = {
    "esp32-4848s040c": {"size": "480x480", "dpi": 170, "shape": "rect", "sdkconfig": "panel/sdkconfig.defaults"},
    "esp32-2424s012": {"size": "240x240", "dpi": 188, "shape": "round", "sdkconfig": "panel/sdkconfig.esp32c3-4mb"},
    # The classic ESP32 class (20 KB, as the C3), so a pool disagreement found on the C3 stays reproducible.
    "dis03024h": {"size": "320x240", "dpi": 167, "shape": "rect", "sdkconfig": "panel/sdkconfig.esp32-4mb"},
}
HELD = ("unknown_types", "ignored_props", "truncated", "percent_of_content", "states_refused", "duplicate_keys",
        "sizes_clamped", "numbers_held")
FINDING = re.compile(r"^\[ FAIL \] (\S+)\s+(.*?): (.*)$")
QUOTED = re.compile(r"`[^`]*`|'[^']*'|\"[^\"]*\"")
NODE_WORD = re.compile(r"\b(of|in) an? \w+")
SIGNATURE = re.compile(r"differential-signature: ([0-9a-f]{12})")
MINIMISE_SECONDS, MINIMISE_TOTAL = 45, 900   # per class, and for the whole run


@functools.cache
def pool_of(board):
    text = (ROOT / BOARDS[board]["sdkconfig"]).read_text()
    return int(re.search(r"^CONFIG_(?:PANEL_LVGL_POOL_SIZE|LV_MEM_SIZE)=(\d+)$", text, re.M).group(1))


def environment():
    return dict(os.environ, DEBUGINFOD_URLS="", ASAN_OPTIONS="detect_leaks=0",
                UBSAN_OPTIONS=f"halt_on_error=1:print_stacktrace=1:suppressions={HERE / 'ubsan.supp'}")


def render(board, document, state=None):
    """The renderer's answer for one input on `board`: its @@VERDICT, or how it failed, and its output."""
    screen = BOARDS[board]
    command = [str(RENDERER), "--doc", str(document), "--size", screen["size"], "--dpi", str(screen["dpi"]),
               "--shape", screen["shape"], "--pool", str(pool_of(board)), "--out", os.devnull, "--verdict"]
    if state:
        command += ["--state", str(state)]
    try:
        done = subprocess.run(command, capture_output=True, text=True, errors="replace", timeout=TIMEOUT,
                              env=environment())
    except subprocess.TimeoutExpired:
        return {"kind": "crash", "code": f"timeout after {TIMEOUT} s", "frame": "", "output": ""}
    output = done.stdout + done.stderr
    line = next((line for line in output.splitlines() if line.startswith("@@VERDICT ")), None)
    sanitizer = any(mark in output for mark in ("ERROR: AddressSanitizer", "runtime error:", "LVGL assert"))
    if not line or sanitizer or done.returncode not in (0, 3):
        return crashed(output)
    return judged(json.loads(line.split(" ", 1)[1]), output)


def crashed(output):
    """A crash, an assert or a sanitizer report: its kind and the tree's own top frame below the harness."""
    frames = [frame for frame in report.frames(output, 6) if frame not in ("main", "run_cli", "render_document")]
    return {"kind": "crash", "code": report.error_type(output), "frame": (frames or [""])[0], "output": output}


def judged(verdict, output):
    """A load the renderer finished: refused, held part of it, or drew it whole; its first error or warning."""
    held = [name for name in HELD if verdict.get(name)]
    refused = verdict["result"] != "ESP_OK"
    said = [normalised(line) for line in output.splitlines() if line.startswith("E (" if refused else "W (")]
    kind = "refuse" if refused else "hold" if held else "render"
    return {"kind": kind, "code": verdict["result"] if refused else "+".join(held),
            "frame": (said or [""])[0] if kind != "render" else "", "said": said, "verdict": verdict,
            "output": output}


def normalised(text):
    """A message with what the input put in it - numbers, quoted names - taken out: one finding, one class."""
    return NODE_WORD.sub(r"\1 a node", report.NUMBER.sub("N", QUOTED.sub("X", text))).strip()[:120]


def findings(output):
    """lumilangcheck's findings as (rule, kind): the kind its message's first clause, what the input put in it out."""
    found = []
    for line in output.splitlines():
        match = FINDING.match(line)
        if match:
            rule, _, message = match.groups()
            found.append((rule, normalised(message).split(": ")[0]))
    if not found and output.strip():
        found.append(("unreadable", normalised(output.strip().splitlines()[-1])))
    return found


class LumiLangcheck:
    """One lumilangcheck_server.mjs for many documents, started again when a document hangs it."""

    def __init__(self, scratch, timeout=CHECK_TIMEOUT):
        self.socket_path, self.process, self.timeout = str(scratch / f"lumilangcheck-{id(self)}.sock"), None, timeout

    def start(self):
        self.process = subprocess.Popen(["node", "--no-warnings", str(SERVER), self.socket_path],
                                        stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
        if self.process.stdout.readline().strip() != "ready":
            sys.exit("differential: lumilangcheck_server.mjs did not start")

    def stop(self):
        if self.process:
            self.process.kill()
            self.process.wait()

    def ask(self, arguments):
        """lumilangcheck's exit code and output for `arguments`; None when it gave no answer in time."""
        if not self.process or self.process.poll() is not None:
            self.start()
        try:
            with socket.socket(socket.AF_UNIX) as connection:
                connection.settimeout(self.timeout)
                connection.connect(self.socket_path)
                connection.sendall(json.dumps({"argv": arguments}).encode())
                connection.shutdown(socket.SHUT_WR)
                reply = json.loads(b"".join(iter(lambda: connection.recv(65536), b"")))
        except (socket.timeout, ValueError, OSError):
            self.stop()
            return None
        return reply["code"], reply["stdout"] + reply["stderr"]


def checked(server, manifest, document, state=None):
    """lumilangcheck's answer: accepted, or the findings that refused it, or that it hung."""
    answer = server.ask([str(document), "--manifest", str(manifest)] + (["--state", str(state)] if state else []))
    if answer is None:
        return {"accepted": False, "findings": [], "output": f"lumilangcheck gave no answer in {server.timeout} s",
                "hang": True}
    code, output = answer
    return {"accepted": code == 0, "findings": findings(output), "output": output[-4000:]}


def manifest_for(board, scratch):
    """manifest.example.json as `board` declares itself, its node and pool budget the renderer's own at its pool."""
    import _roomcheck   # a board's panel and size classes; here, since it reads lumilang-tools and filing needs none
    screen = BOARDS[board]
    probe = scratch / "probe.json"
    probe.write_text('{"lumilang":1,"id":"probe","root":{"type":"box"}}')
    answer = render(board, probe)
    if answer["kind"] != "render":
        sys.exit(f"differential: the renderer cannot draw a plain box on {board}:\n{answer['output'][-2000:]}")
    geometry = (screen["size"], screen["dpi"], screen["shape"])
    manifest = dict(json.loads(MANIFEST.read_text()), panel=_roomcheck.panel(geometry),
                    classes=_roomcheck.size_classes(geometry), max_nodes=answer["verdict"]["max_nodes"],
                    pool_bytes=answer["verdict"]["pool_free"], pointer_bytes=answer["verdict"]["pointer_bytes"],
                    device=board)
    path = scratch / f"manifest-{board}.json"
    path.write_text(json.dumps(manifest, indent=1))
    return path


def split_input(path, scratch, index):
    """The input as a document file and a state file when it carries one: what both judges read."""
    data = path.read_bytes()
    parts = data.split(b"\0")
    document = scratch / f"{index}.doc.json"
    document.write_bytes(parts[0])
    state = None
    if len(parts) > 1:
        try:
            if isinstance(json.loads(parts[1]), dict):
                state = scratch / f"{index}.state.json"
                state.write_bytes(parts[1])
        except ValueError:
            pass
    return document, state


def disagreement(check, answer):
    """(direction, code, frame) for the classes this pair makes, none when the two agree: a refusal of what the
    renderer drew is one class per lumilangcheck rule, the rule's messages its kinds (refusal_kinds())."""
    if check.get("hang"):
        return [(f"hang/{answer['kind']}", answer["code"], "")]
    if answer["kind"] == "crash":   # a document published to the panel's topic meets no lumilangcheck
        return [(f"{'accept' if check['accepted'] else 'refuse'}/crash", answer["code"], answer["frame"])]
    if any(rule.startswith("lib-") for rule, _ in check["findings"]):   # `use` is resolved before a document is sent
        return []
    if check["accepted"] and answer["kind"] != "render":
        return [(f"accept/{answer['kind']}", answer["code"], answer["frame"])]
    if not check["accepted"] and answer["kind"] == "render":
        return [("refuse/render", rule, "") for rule in dict.fromkeys(rule for rule, _ in check["findings"])]
    return []


def expected_reason(direction, code, check, answer):
    """Why a disagreement is the design and no defect, or "": the renderer holds or refuses whole what it was hardened
    to and counts it, or lumilangcheck refuses before sending what the panel would draw. Reported, never filed."""
    if direction == "accept/hold":
        return f"the renderer holds or drops it by design and counts it ({code}): the panel survives it"
    guarded = any(answer.get("verdict", {}).get(name) for name in ("states_refused", "duplicate_keys"))
    if direction == "accept/refuse" and guarded:
        return "the renderer refuses it whole by design and counts it (states_refused or duplicate_keys)"
    claims = [line for line in check["output"].splitlines() if FINDING.match(line)
              and FINDING.match(line).group(1) == code and "the panel refuses" in line]
    if direction == "refuse/render" and not claims:
        return f"lumilangcheck's {code} rule is stricter than the panel by design: it refuses before the panel is sent it"
    return ""


def refusal_kinds(check, rule):
    return sorted({kind for found, kind in check["findings"] if found == rule})


def signature(direction, code, frame):
    return hashlib.sha1(f"{direction}|{code}|{frame}".encode()).hexdigest()[:12]


def classify(server, board, manifest, document, state=None):
    """Each class the input makes on `board`, as (direction, code, frame), and both judges' answers."""
    check, answer = checked(server, manifest, document, state), render(board, document, state)
    return disagreement(check, answer), check, answer


def judge_one(servers, manifests, target, path, scratch, index):
    document, state = split_input(path, scratch, index)
    found = []
    server = servers.get()
    try:
        for board, manifest in manifests.items():
            classes, check, answer = classify(server, board, manifest, document, state)
            for direction, code, frame in classes:
                kinds = refusal_kinds(check, code) if direction == "refuse/render" else []
                found.append({"sig": signature(direction, code, frame), "direction": direction, "code": code,
                              "frame": frame, "board": board, "input": str(path), "bytes": path.stat().st_size,
                              "kinds": {kind: 1 for kind in kinds}, "lumilangcheck": check["output"],
                              "renderer": answer["output"][-6000:],
                              "expected": expected_reason(direction, code, check, answer)})
    finally:
        servers.put(server)
    return found


# ------------------------------------------------------------ minimising --

def member_paths(value, path=()):
    """(size, path) of every member and item under `value`, its JSON text's length the size."""
    items = value.items() if isinstance(value, dict) else enumerate(value) if isinstance(value, list) else ()
    for key, item in items:
        yield len(json.dumps(item)), path + (key,)
        yield from member_paths(item, path + (key,))


def without(value, path):
    """`value` with the member or item at `path` dropped; the rest shared, not copied."""
    if len(path) == 1:
        if isinstance(value, dict):
            return {key: item for key, item in value.items() if key != path[0]}
        return value[:path[0]] + value[path[0] + 1:]
    head = path[0]
    if isinstance(value, dict):
        return {**value, head: without(value[head], path[1:])}
    return value[:head] + [without(value[head], path[1:])] + value[head + 1:]


def smaller_values(value):
    """`value` with one member or item dropped, the largest first."""
    for _, path in sorted(member_paths(value), key=lambda found: -found[0]):
        yield without(value, path)


def smaller_texts(text):
    """The text with a chunk cut, halves first: for an input that is not JSON."""
    chunk = len(text) // 2
    while chunk:
        for start in range(0, len(text), chunk):
            yield text[:start] + text[start + chunk:]
        chunk //= 2


def minimise(entry, manifest, scratch, deadline):
    """The class's input cut, structure first, while it still makes the class: its direction and code, and the
    renderer still saying its frame, among whatever else it says."""
    document = Path(entry["dir"], "doc.json")
    state = Path(entry["dir"], "state.json")
    state = state if state.exists() else None
    trial = scratch / f"trial-{entry['sig']}.json"
    server = LumiLangcheck(scratch, timeout=3 if entry["direction"].startswith("hang") else CHECK_TIMEOUT)

    def same(text):
        trial.write_bytes(text)
        classes, _, answer = classify(server, entry["board"], manifest, trial, state)
        said = answer.get("said", []) + [answer["frame"]]
        return any((direction, code) == (entry["direction"], entry["code"]) and (not entry["frame"] or
                   entry["frame"] in said or frame == entry["frame"]) for direction, code, frame in classes)

    best, structured = document.read_bytes(), False
    try:
        compact = json.dumps(json.loads(best), separators=(",", ":")).encode()
        structured = same(compact)   # a duplicated member does not survive a parse: cut it as text
        best = compact if structured else best
    except ValueError:
        pass

    def candidates(text):
        if not structured:
            return smaller_texts(text)
        return (json.dumps(value, separators=(",", ":")).encode() for value in smaller_values(json.loads(text)))

    try:
        while time.monotonic() < deadline:
            better = next((text for text in candidates(best) if time.monotonic() < deadline and same(text)), None)
            if better is None:
                break
            best = better
        if len(best) < document.stat().st_size:   # the issue shows what both said about the input it shows
            document.write_bytes(best)
            _, check, answer = classify(server, entry["board"], manifest, document, state)
            entry.update(minimised_bytes=len(best), lumilangcheck=check["output"], renderer=answer["output"][-6000:])
    finally:
        server.stop()


def run(target, corpus_paths, out, workers):
    """Every input judged; one entry per class, with its smallest input copied to out/<sig>/."""
    out.mkdir(parents=True, exist_ok=True)
    inputs = sorted(path for corpus in corpus_paths for path in Path(corpus).rglob("*") if path.is_file())
    classes, judged = {}, 0
    with tempfile.TemporaryDirectory(prefix="differential-") as scratch_name:
        scratch = Path(scratch_name)
        servers = queue.Queue()
        for _ in range(workers):
            servers.put(LumiLangcheck(scratch))
        manifests = {board: manifest_for(board, scratch) for board in BOARDS}
        try:
            with concurrent.futures.ThreadPoolExecutor(workers) as pool:
                jobs = [pool.submit(judge_one, servers, manifests, target, path, scratch, index)
                        for index, path in enumerate(inputs)]
                for job in concurrent.futures.as_completed(jobs):
                    judged += 1
                    for entry in job.result():
                        merge_class(classes, entry)
        finally:
            while not servers.empty():
                servers.get().stop()
        for entry in classes.values():
            keep_example(entry, target, scratch, out, manifests)
        minimise_real(classes, manifests, scratch)
    summary = sorted(classes.values(), key=lambda entry: (entry["direction"], -entry["count"]))
    (out / "differential.json").write_text(json.dumps(summary, indent=1))
    print_summary(summary)
    print(f"differential: {judged} inputs, {len(summary)} classes")
    return 0


def minimise_real(classes, manifests, scratch):
    """The classes to be filed minimised, accepted ones first, within MINIMISE_TOTAL."""
    finish = time.monotonic() + MINIMISE_TOTAL
    real = [known for known in classes.values() if not known["expected"]]
    for entry in sorted(real, key=lambda known: (known["direction"] == "refuse/render", -known["count"])):
        minimise(entry, manifests[entry["board"]], scratch, min(finish, time.monotonic() + MINIMISE_SECONDS))


def print_summary(summary):
    for entry in summary:
        expected = f" EXPECTED: {entry['expected']}" if entry["expected"] else ""
        print(f"differential: {entry['sig']} {entry['direction']:14} x{entry['count']:<5} {entry['code']} "
              f"{entry['frame']} [{', '.join(entry['boards'])}]{expected}")


def merge_class(classes, entry):
    """`entry` counted into its class, which keeps the smallest input seen and counts each kind of refusal."""
    known = classes.setdefault(entry["sig"], dict(entry, count=0, boards=[], kinds={}))
    count, boards = known["count"] + 1, sorted(set(known["boards"]) | {entry["board"]})
    kinds = {kind: known["kinds"].get(kind, 0) + entry["kinds"].get(kind, 0)
             for kind in {**known["kinds"], **entry["kinds"]}}
    if entry["bytes"] < known["bytes"]:
        known.update(entry)
    known.update(count=count, boards=boards, kinds=kinds)


def keep_example(entry, target, scratch, out, manifests):
    where = out / entry["sig"]
    where.mkdir(exist_ok=True)
    document, state = split_input(Path(entry["input"]), scratch, f"keep-{entry['sig']}")
    shutil.copyfile(document, where / "doc.json")
    if state:
        shutil.copyfile(state, where / "state.json")
    shutil.copyfile(manifests[entry["board"]], where / "manifest.json")
    entry["dir"] = str(where)


# ------------------------------------------------------------- issues --

def kinds_table(entry):
    """A refusal class's messages, the commonest first: which of the rule's checks the renderer disagreed with."""
    if not entry.get("kinds"):
        return ""
    rows = sorted(entry["kinds"].items(), key=lambda kind: -kind[1])[:25]
    return "Its findings, by message:\n\n| inputs | message |\n|---|---|\n" + \
        "".join(f"| {count} | {kind.replace('|', '/')} |\n" for kind, count in rows) + "\n"


def body_of(entry, run_url):
    document = Path(entry["dir"], "doc.json").read_bytes()
    state = Path(entry["dir"], "state.json")
    shown = report.shown(document)
    if state.exists():
        shown += "\n\nState:\n" + report.shown(state.read_bytes())
    what = {"accept/refuse": "lumilangcheck accepts it and the renderer refuses it",
            "accept/crash": "lumilangcheck accepts it and the renderer crashes or runs out of time on it",
            "refuse/crash": "lumilangcheck refuses it, and the renderer, which a panel's own topic reaches past lumilangcheck, "
                            "crashes or runs out of time on it",
            "accept/hold": "lumilangcheck accepts it and the renderer holds, drops or ignores part of it",
            "refuse/render": "lumilangcheck refuses it and the renderer draws it whole: check whether the rule is "
                             "justified before changing either"}.get(entry["direction"],
                                                                     f"lumilangcheck gives no answer in {CHECK_TIMEOUT} s")
    return (f"A nightly differential run (CI-34) found a document where {what}.\n\n"
            f"differential-signature: {entry['sig']}\n\nClass: `{entry['direction']}` `{entry['code']}` "
            f"`{entry['frame'] or '-'}` on {', '.join(entry['boards'])}; {entry['count']} input(s) tonight.\n\n"
            f"{kinds_table(entry)}"
            f"Smallest input:\n{shown}\n\nReproduce: `python3 lumilang/fuzz/differential.py keep` it into the per-PR "
            f"set, or run lumilangcheck and `render_harness-san --verdict` on it with the board's manifest "
            f"(`differential.py manifest {entry['board']}`).\n\nRun: {run_url}\n\n"
            f"<details><summary>lumilangcheck</summary>\n\n```\n{entry['lumilangcheck'][-3000:]}\n```\n</details>\n\n"
            f"<details><summary>renderer</summary>\n\n```\n{entry['renderer'][-3000:]}\n```\n</details>\n")


def filed_signatures(repository, with_duplicates=False):
    """Signature to issue number for every issue labelled `differential`, open or closed, by one listing; with
    `with_duplicates`, every number a signature has but those already closed as a duplicate."""
    numbers, page = {}, 1
    while True:
        issues = report.api("GET", f"/repos/{repository}/issues?labels=differential&state=all&per_page=100"
                                   f"&page={page}")
        for issue in issues:
            if with_duplicates and issue["state"] != "open" and issue.get("state_reason") == "duplicate":
                continue
            for signature_hash in SIGNATURE.findall(issue.get("body") or ""):
                numbers.setdefault(signature_hash, []).append(issue["number"])
        if len(issues) < 100:
            return numbers if with_duplicates else {key: min(value) for key, value in numbers.items()}
        page += 1


def file_classes(folders):
    """Exit 1 when a class was new, 2 when no run left a differential.json: no classes is not no run."""
    listings = sorted(listing for folder in folders for listing in Path(folder).rglob("differential.json"))
    if not listings:
        print(f"differential: no differential.json under {', '.join(folders)}: the judging step did not run")
        return 2
    seen = {}
    for listing in listings:   # doc's and state's runs: one class each, counted over both
        for entry in json.loads(listing.read_text()):
            entry["dir"] = str(listing.parent / entry["sig"])
            known = seen.setdefault(entry["sig"], dict(entry, count=0, boards=[], kinds={}))
            known.update(count=known["count"] + entry["count"], boards=sorted({*known["boards"], *entry["boards"]}))
            for kind, count in entry.get("kinds", {}).items():
                known["kinds"][kind] = known["kinds"].get(kind, 0) + count
    print(f"differential: {len(seen)} class(es) from {len(listings)} run(s)")
    if not seen:
        return 0
    repository = os.environ["GITHUB_REPOSITORY"]
    run_url = f"{os.environ.get('GITHUB_SERVER_URL', 'https://github.com')}/{repository}/actions/runs/" \
              f"{os.environ.get('GITHUB_RUN_ID', '')}"
    for label in LABELS:
        report.ensure_label(repository, label)
    filed = filed_signatures(repository)
    new = 0
    for entry in seen.values():
        if entry.get("expected"):
            print(f"differential: {entry['sig']} expected, not filed: {entry['direction']} {entry['code']}: "
                  f"{entry['expected']}")
            continue
        if entry["sig"] in filed:
            print(f"differential: {entry['sig']} known, not filed again")
            continue
        title = f"differential: {entry['direction']} {entry['code']} {entry['frame']}".strip()[:200]
        issue = report.api("POST", f"/repos/{repository}/issues",
                           {"title": title, "body": body_of(entry, run_url), "labels": LABELS})
        print(f"differential: {entry['sig']} NEW, filed #{issue['number']}")
        filed[entry["sig"]] = issue["number"]
        new += 1
    close_duplicates(repository, filed_signatures(repository, with_duplicates=True))
    return 1 if new else 0


def close_duplicates(repository, numbers_by_signature):
    """Every issue but the first of one signature closed as its duplicate: two filing jobs at once, or a listing
    that had not caught up, can each file one."""
    for signature_hash, numbers in numbers_by_signature.items():
        for duplicate in sorted(numbers)[1:]:
            report.api("POST", f"/repos/{repository}/issues/{duplicate}/comments",
                       {"body": f"Duplicate of #{min(numbers)} (differential-signature: {signature_hash})."})
            report.api("PATCH", f"/repos/{repository}/issues/{duplicate}",
                       {"state": "closed", "state_reason": "duplicate"})
            print(f"differential: #{duplicate} closed as a duplicate of #{min(numbers)}")


def keep(folder, class_signature, name, issue):
    """The class's input as lumilang/fuzz/differential/NAME.*, expected to disagree until issue `issue` is fixed."""
    listed = json.loads(Path(folder, "differential.json").read_text())
    entry = next(entry for entry in listed if entry["sig"] == class_signature)
    source = Path(folder, class_signature)
    CASES.mkdir(exist_ok=True)
    shutil.copyfile(source / "doc.json", CASES / f"{name}.doc.json")
    if (source / "state.json").exists():
        shutil.copyfile(source / "state.json", CASES / f"{name}.state.json")
    expected = json.loads(EXPECT.read_text()) if EXPECT.exists() else {}
    expected[name] = {"board": entry["board"], "class": f"{entry['direction']} {entry['code']}", "issue": issue}
    EXPECT.write_text(json.dumps(dict(sorted(expected.items())), indent=1) + "\n")
    print(f"differential: kept {name} ({entry['direction']} {entry['code']}, #{issue})")
    return 0


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0],
                                     formatter_class=argparse.RawDescriptionHelpFormatter, epilog=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    judge = commands.add_parser("run", help="judge corpora")
    judge.add_argument("target", choices=("doc", "state"))
    judge.add_argument("corpora", nargs="+")
    judge.add_argument("--out", required=True)
    judge.add_argument("--workers", type=int, default=2)
    filing = commands.add_parser("file", help="file new classes as issues")
    filing.add_argument("folders", nargs="+")
    keeping = commands.add_parser("keep", help="a class's input into the per-PR set")
    keeping.add_argument("dir")
    keeping.add_argument("signature")
    keeping.add_argument("name")
    keeping.add_argument("--issue", type=int, required=True)
    showing = commands.add_parser("manifest", help="print the manifest a board is judged against")
    showing.add_argument("board", choices=sorted(BOARDS))
    options = parser.parse_args(argv)
    if options.command in ("run", "manifest"):
        for needed, how in ((RENDERER, "python3 lumilang/render_harness/build.py --sanitize"), (LUMILANGCHECK, "npm ci")):
            if not needed.exists():
                sys.exit(f"differential: {needed.relative_to(ROOT)} is missing: {how}")
    if options.command == "run":
        return run(options.target, options.corpora, Path(options.out), options.workers)
    if options.command == "file":
        return file_classes(options.folders)
    if options.command == "keep":
        return keep(options.dir, options.signature, options.name, options.issue)
    with tempfile.TemporaryDirectory() as scratch:
        print(manifest_for(options.board, Path(scratch)).read_text())
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
