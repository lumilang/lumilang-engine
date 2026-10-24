#!/usr/bin/env python3
# @req CI-32
"""Minimise, dedupe and file the findings a lumilang/fuzz run left: one GitHub issue per unique stack.

    python3 lumilang/fuzz/triage.py TARGET ART_DIR [--out DIR] [--minimise-secs 120]
    python3 lumilang/fuzz/triage.py file DIR... [--unfiled OUT]   every findings.json under DIR..., deduped, filed as issues
    python3 lumilang/fuzz/triage.py perf CORPUS [--out DIR] [--minimise-secs 120]   the worst documents per counter

Each crash-/timeout-/oom-/leak- file in ART_DIR is replayed on TARGET's binary (fuzz_lumilang.py builds it),
given a signature: its kind, the sanitizer's error type (its numbers dropped) and the first three frames of
the tree's own code (function names, no line numbers, so an unrelated edit does not make a known bug new).
The first input of each signature is minimised (libFuzzer -minimize_crash); the rest only counted. `--out`
gets one directory per signature: the minimised input, the trace and finding.json.

`file` (GITHUB_TOKEN and GITHUB_REPOSITORY in the environment) looks for an issue, open or closed,
labelled `fuzz` whose body carries `fuzz-signature: <sig>`, and opens one for a signature none carries, with the
target, the trace and the input (as text when it is UTF-8, small and NUL-free, else base64). Exit 1 when a signature
is new, so the nightly job goes red on a new finding and stays green on known ones. The token is read from
the environment and never printed. When GitHub cannot be reached after sanitizer_report.api()'s retries, every
signature not yet filed or found known is copied, input and trace, to OUT (default fuzz-unfiled) with a
findings.json, and the run fails naming them: `file OUT` files them later.

A seq finding that broke one of the target's rules (`lumilang-seq: RULE`, CI-35) is signed by its rule and the frames,
as a crash is. An `estimate` finding (a document costing more than budget_check() charged it, CAP-1) is kept only when
lumilangcheck accepts it against the 4848S040 manifest; its signature is the counter and the widget kinds the
minimised document holds, and its issue is labelled `fuzz` and `perf`. `perf` measures every corpus input in a
process of its own, keeps the TOP worst per counter by count per input byte, minimises the worst (a floor at its
ratio made a crash, FUZZ_LUMILANG_PERF_FLOOR) and names its hottest engine function: perf.json and perf.md in DIR,
deduplicated by counter and function. Not filed: a worst case is a ranking, not a defect (CI-33). A `patchperf` finding
(a one-key patch doing more work than it changes, patch_cost.inc) is signed by its cause alone, minimised against that
cause only (FUZZ_LUMILANG_PATCHPERF_ONLY) and kept whole when minimising loses it; its issue is labelled `fuzz` and `perf`.
"""
import concurrent.futures
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.parse
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
import fuzz_lumilang  # noqa: E402
from sanitizer_report import REQUEST_FAILURES, api, ensure_label, error_type, frames, shown  # noqa: E402

KINDS = ("crash", "timeout", "oom", "leak", "slow-unit")
MANIFEST = HERE / "4848s040.manifest.json"   # the 4848S040 panel estimate findings are judged on (CI-33)
LUMILANGCHECK = ROOT / "node_modules" / ".bin" / "lumilangcheck"
TOP = 3
UNRANKED = ("pool_estimate", "nodes_estimate", "frames")
# lumilangcheck's own charge on the written-out document: budget findings on a 1-byte, 1-widget panel carry it.
LUMILANGCHECK_COST = """
import { readFileSync } from "node:fs";
import { checkBudget, NODE_TYPES } from "@lumilang/check";
import { expand } from "@lumilang/check/lumilangexpand";
const doc = JSON.parse(readFileSync(process.argv[1], "utf8"));
const problems = [];
checkBudget(doc.components ? expand(doc, NODE_TYPES).doc : doc, { pool_bytes: 1, max_nodes: 1 }, problems);
const bytes = problems.find((p) => p.data?.bytes)?.data.bytes ?? 0;
const nodes = Number(problems.map((p) => /has (\\d+) widgets/.exec(p.message)?.[1]).find(Boolean) ?? 0);
console.log(JSON.stringify({ bytes, nodes }));
"""


def replay(binary, path):
    result = subprocess.run([str(binary), fuzz_lumilang.timeout_of(Path(binary).name), "-rss_limit_mb=1024", "-runs=1",
                             str(path)],
                            capture_output=True, text=True, errors="replace", env=fuzz_lumilang.sanitizer_env(),
                            timeout=300)
    return f"exit {result.returncode}\n{result.stdout}{result.stderr}"   # a finding exits nonzero; its report is the data


def signature(kind, trace):
    fs = frames(trace)
    key = f"{kind}|{error_type(trace)}|{'>'.join(fs)}"
    return hashlib.sha1(key.encode()).hexdigest()[:12], key


def minimise(binary, path, out, seconds, environment=None):
    """The smallest input libFuzzer finds in `seconds` that still fails; the original when it finds none."""
    try:   # -max_total_time binds each child, not the whole minimisation: the deadline is ours
        subprocess.run([str(binary), "-minimize_crash=1", f"-max_total_time={seconds}",
                        fuzz_lumilang.timeout_of(Path(binary).name), "-rss_limit_mb=1024", f"-exact_artifact_path={out}",
                        str(path)], capture_output=True,
                       env=environment or fuzz_lumilang.sanitizer_env(), timeout=seconds, cwd=out.parent)
    except subprocess.TimeoutExpired:
        pass
    if not out.exists() or out.stat().st_size == 0:
        shutil.copyfile(path, out)
    return out


def widget_kinds(path):
    """The `type`s a document holds, sorted: an estimate finding's cause."""
    try:
        doc = json.loads(Path(path).read_bytes())
    except (ValueError, UnicodeDecodeError):
        return ["unparsed"]
    kinds, todo = set(), [doc]
    while todo:
        value = todo.pop()
        if isinstance(value, dict):
            if isinstance(value.get("type"), str):
                kinds.add(value["type"])
            todo += value.values()
        elif isinstance(value, list):
            todo += value
    return sorted(kinds)


def lumilangcheck(path):
    """lumilangcheck's verdict on `path` against MANIFEST, and its own charge; refuses to guess without it (CI-14)."""
    if not LUMILANGCHECK.exists():
        sys.exit("triage: lumilangcheck is missing: npm ci --prefix lumilang-tools && npm ci")
    accepted = subprocess.run([str(LUMILANGCHECK), str(path), "--manifest", str(MANIFEST)], capture_output=True,
                              timeout=120).returncode == 0
    cost = subprocess.run(["node", "--input-type=module", "-e", LUMILANGCHECK_COST, str(path)], capture_output=True,
                          text=True, cwd=ROOT, timeout=120)
    return accepted, json.loads(cost.stdout) if cost.returncode == 0 else {"bytes": 0, "nodes": 0}


def estimate_finding(found, small, trace):
    """Cause and lumilangcheck's view of an estimate finding; None when lumilangcheck refuses the document."""
    accepted, cost = lumilangcheck(small)
    if not accepted:
        return None
    measured = re.search(r"ERROR: lumilang-estimate: (\w+) (\d+) over (\d+)", trace)
    found.update(kinds=widget_kinds(small), lumilangcheck=cost, counter=measured[1] if measured else "?",
                 real=int(measured[2]) if measured else 0, estimate=int(measured[3]) if measured else 0)
    return found


def hashed(key):
    """A signature's id and its key: one root cause, whatever stack the abort had."""
    return hashlib.sha1(key.encode()).hexdigest()[:12], key


def kept_input(binary, artifact, out, seconds, kind, cause):
    """The input a finding keeps and its trace: a crash, timeout or OOM minimised, a patchperf one against its cause
    alone, and the input as found when minimising kept another cause."""
    if kind not in ("crash", "timeout", "oom"):
        return artifact, replay(binary, artifact)
    environment = dict(fuzz_lumilang.sanitizer_env(), FUZZ_LUMILANG_PATCHPERF_ONLY=cause) if cause else None
    small = minimise(binary, artifact, out / f"min-{artifact.name}", seconds, environment)
    trace = replay(binary, small)
    return (artifact, replay(binary, artifact)) if cause and patch_cause(trace) != cause else (small, trace)


def patch_cause(trace):
    """A patchperf finding's signature as patch_cost.inc printed it; None for any other report."""
    match = re.search(r"ERROR: lumilang-patchperf: (\S+): ", trace)
    return match and match[1]


def kind_of(name):
    return next((k for k in KINDS if name.startswith(k + "-")), None)


def estimate_signature(binary, found, artifact, small, trace):
    """An estimate finding's signature and the input it keeps; None when lumilangcheck refuses it (CAP-1)."""
    if not estimate_finding(found, small, trace):   # minimising keeps the engine's yes, not lumilangcheck's
        small, trace = artifact, replay(binary, artifact)
        found.update(error=error_type(trace), bytes=small.stat().st_size, minimised=False)
        if not error_type(trace).startswith("lumilang-estimate") or not estimate_finding(found, small, trace):
            print(f"triage: {artifact.name}: over its estimate, but lumilangcheck refuses it: not a finding")
            return None
    key = f"estimate|{found['counter']}|{','.join(found['kinds'])}"
    return hashlib.sha1(key.encode()).hexdigest()[:12], key, small, trace


def triage(target, art, out, seconds):   # namecheck: ok an English word
    binary = fuzz_lumilang.build((target,))[target]
    found = {}
    for artifact in sorted(Path(art).iterdir()):
        kind = kind_of(artifact.name)
        if not kind:
            continue
        trace = replay(binary, artifact)
        if trace.startswith("exit 0\n"):   # it failed in a long-running worker only; nothing to file or keep
            print(f"triage: {artifact.name}: passes in a fresh process, not a finding")
            continue
        cause = patch_cause(trace)
        signature_id, key = signature(kind, trace) if not cause else hashed(f"patchperf|{cause}")
        over = error_type(trace).startswith("lumilang-estimate")
        if signature_id in found and not over:   # deduped on the input as found: only a stack's first is minimised
            found[signature_id]["count"] += 1
            continue
        small, trace = kept_input(binary, artifact, out, seconds, kind, cause)
        if not over and not cause:   # two inputs of one bug reach it by different paths; minimised, their stacks meet
            signature_id, key = signature(kind, trace)
            if signature_id in found:
                found[signature_id]["count"] += 1
                continue
        finding = {"kind": kind, "target": target, "error": error_type(trace), "frames": frames(trace), "count": 1,
                   "bytes": small.stat().st_size}
        if cause:
            finding.update(cause=cause, measured=re.search(r"ERROR: lumilang-patchperf: \S+: (.*)", trace)[1])
        if over:   # one estimate signature per counter and widget kinds
            kept = estimate_signature(binary, finding, artifact, small, trace)
            if not kept:
                continue
            signature_id, key, small, trace = kept
            if signature_id in found:
                found[signature_id]["count"] += 1
                continue
        directory = out / signature_id
        directory.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(small, directory / "input")
        (directory / "trace.txt").write_text(trace[-20000:])
        found[signature_id] = dict(finding, sig=signature_id, key=key, dir=str(directory))
        (directory / "finding.json").write_text(json.dumps(found[signature_id], indent=1))
    for leftover in out.glob("min-*"):
        leftover.unlink()
    return list(found.values())


# --------------------------------------------------------------- perf --

def hottest(row):
    """The engine function that ran the most edges, else the hottest one at all."""
    hot = row.get("hot") or []
    engine = [entry for entry in hot if "/lumilang/engine/" in entry["file"]]
    return (engine or hot or [{"function": "?"}])[0]["function"]


def per_byte(row, counter):
    return row["counts"][counter] / max(row["bytes"], 1)


def worst_case(binary, rows, counter, out, seconds):
    """`counter`'s TOP rows by count per byte, the worst minimised at its own ratio and its hottest function."""
    ranked = sorted(rows, key=lambda row: per_byte(row, counter), reverse=True)[:TOP]
    if not ranked[0]["counts"][counter]:
        return None
    environment = dict(fuzz_lumilang.sanitizer_env(), FUZZ_LUMILANG_PERF_FLOOR=f"{counter}:{per_byte(ranked[0], counter)}")
    small = minimise(binary, Path(ranked[0]["file"]), out / f"min-{counter}", seconds, environment)
    measured = (fuzz_lumilang.counters(binary, [small], hot=True)   # minimising may have kept a crash instead
                or fuzz_lumilang.counters(binary, [Path(ranked[0]["file"])], hot=True))[0]
    function = hottest(measured)
    signature_id = hashlib.sha1(f"perf|{counter}|{function}".encode()).hexdigest()[:12]
    directory = out / signature_id
    directory.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(small, directory / "input")
    small.unlink()
    return {"sig": signature_id, "function": function, "dir": str(directory), "input": measured,
            "minimised": {"bytes": measured["bytes"], "count": measured["counts"][counter]},
            "top": [{"file": Path(row["file"]).name, "bytes": row["bytes"], "count": row["counts"][counter],
                     "per_byte": float(f"{per_byte(row, counter):.4g}")} for row in ranked]}


def rank_worst(corpus, out, seconds):
    """Every corpus input measured, a process each; the worst per counter, deduplicated by counter and function."""
    binary = fuzz_lumilang.build(("perf",))["perf"]
    files = sorted(path for path in Path(corpus).iterdir() if path.is_file())
    with concurrent.futures.ThreadPoolExecutor(2) as pool:   # the fuzz runner's two cores
        rows = [row for part in pool.map(lambda path: fuzz_lumilang.counters(binary, [path]), files) for row in part]
    if not rows:
        sys.exit(f"triage: perf: nothing measured in {corpus}")   # an empty ranking is not a clean one (CI-14)
    worst = {counter: worst_case(binary, rows, counter, out, seconds) for counter in rows[0]["counts"]
             if counter not in UNRANKED}
    worst = {counter: case for counter, case in worst.items() if case}
    causes = {}
    for counter, case in worst.items():
        causes.setdefault(case["sig"], {"sig": case["sig"], "function": case["function"], "counters": []})
        causes[case["sig"]]["counters"].append(counter)
    (out / "perf.json").write_text(json.dumps({"inputs": len(rows), "worst": worst, "causes": list(causes.values())},
                                              indent=1))
    lines = [f"lumilang perf: {len(rows)} inputs, {len(causes)} distinct worst cases (counter + hottest engine function)",
             "", "| counter | worst per byte | its count | minimised | hottest function |", "|---|---|---|---|---|"]
    for counter, case in worst.items():
        top = case["top"][0]
        lines.append(f"| {counter} | {top['per_byte']} | {top['count']} ({top['bytes']} B) | "
                     f"{case['minimised']['count']} ({case['minimised']['bytes']} B) | `{case['function']}` |")
    (out / "perf.md").write_text("\n".join(lines) + "\n")
    print("\n".join(lines))
    return 0


# ------------------------------------------------------------- issues --

def known(repository, signature_hash):
    """Whether an issue labelled `fuzz`, open or closed, carries `fuzz-signature: signature_hash`."""
    # is:issue: the search API refuses (422) a query that names neither issues nor pull requests
    query = urllib.parse.quote(f'repo:{repository} is:issue label:fuzz in:body "fuzz-signature: {signature_hash}"')
    return api("GET", f"/search/issues?q={query}&per_page=1")["total_count"] > 0


def estimate_body(finding, input_text, run_url):
    """An estimate finding's issue: CAP-1's promise broken, not a crash."""
    check = finding["lumilangcheck"]
    return (f"A nightly lumilang fuzz run found a document lumilangcheck accepts on the 4848S040 whose "
            f"{finding['counter']} costs more than budget_check() charged it: {finding['real']} over "
            f"{finding['estimate']} (lumilangcheck: {check['bytes']} B, {check['nodes']} widgets). An under-estimate "
            f"lets a panel run its pool out (CAP-1).\n\nfuzz-signature: {finding['sig']}\n\n"
            f"Widget kinds: `{', '.join(finding['kinds'])}`\n\n"
            f"Input{', minimised' if finding.get('minimised', True) else ''}:\n{input_text}\n\n"
            f"Reproduce: save it as `case` and run\n`python3 lumilang/fuzz/fuzz_lumilang.py estimate --repro case`\n\n"
            f"Run: {run_url}\n")


def patch_body(finding, input_text, run_url):
    """A patchperf finding's issue: over-work, not a crash; how to suppress it once it is understood."""
    return (f"A nightly lumilang fuzz run found a one-key state patch that does more work than it changes: "
            f"`{finding['cause']}` ({finding['measured']}). The input is a document, its state and the patch, "
            f"NUL-separated (CI-33).\n\nfuzz-signature: {finding['sig']}\n\n"
            f"Input:\n{input_text}\n\nReproduce: save it as `case` and run\n"
            f"`FUZZ_LUMILANG_COUNTERS=1 python3 lumilang/fuzz/fuzz_lumilang.py patchperf --repro case`\n\n"
            f"Once this cause is tracked, a line `{finding['cause']} #<this issue> <reason>` in "
            f"lumilang/fuzz/patchperf.known stops the target stopping on it.\n\nRun: {run_url}\n")


def body_of(finding, run_url):
    data = (Path(finding["dir"]) / "input").read_bytes()
    trace = (Path(finding["dir"]) / "trace.txt").read_text()
    input_text = shown(data)
    tail = "\n".join(trace.splitlines()[-60:])
    if finding.get("kinds"):
        return estimate_body(finding, input_text, run_url)
    if finding.get("cause"):
        return patch_body(finding, input_text, run_url)
    return (f"A nightly lumilang fuzz run found a {finding['kind']} in target `{finding['target']}`: "
            f"{finding['error']}.\n\nfuzz-signature: {finding['sig']}\n\n"
            f"Stack (the tree's own frames): `{' > '.join(finding['frames']) or '-'}`\n\n"
            f"Input, minimised:\n{input_text}\n\nReproduce: save it as `case` and run\n"
            f"`python3 lumilang/fuzz/fuzz_lumilang.py {finding['target']} --repro case`\n\n"
            f"Run: {run_url}\n\n<details><summary>Sanitizer output</summary>\n\n```\n{tail}\n```\n</details>\n")


def keep_unfiled(findings, unfiled, error):
    """Each finding GitHub did not take, its input and trace with it, in `unfiled`, one line naming them."""
    unfiled.mkdir(parents=True, exist_ok=True)
    for finding in findings:
        if Path(finding["dir"]).resolve() != (unfiled / finding["sig"]).resolve():   # `file OUT` kept them there
            shutil.copytree(finding["dir"], unfiled / finding["sig"], dirs_exist_ok=True)
    (unfiled / "findings.json").write_text(json.dumps(findings, indent=1))
    print(f"::error::triage: GitHub did not take them ({error}); {len(findings)} signature(s) not filed, kept in "
          f"{unfiled}: {' '.join(finding['sig'] for finding in findings)}")


def file_issues(findings, unfiled):
    """How many signatures are new or could not be checked; those GitHub did not take are kept in `unfiled`."""
    repository = os.environ["GITHUB_REPOSITORY"]
    run_url = f"{os.environ.get('GITHUB_SERVER_URL', 'https://github.com')}/{repository}/actions/runs/" \
              f"{os.environ.get('GITHUB_RUN_ID', '')}"
    new, done = 0, set()
    try:
        for name, description in (("fuzz", "found by lumilang/fuzz"), ("perf", "a cost lumilang/fuzz measured (CI-33)")):
            ensure_label(repository, name, description)
        for finding in findings:
            if known(repository, finding["sig"]):
                print(f"triage: {finding['sig']} {finding['target']} {finding['error']}: known, not filed again")
                done.add(finding["sig"])
                continue
            title = f"fuzz: {finding['target']} {finding['kind']}, {finding['error']} in " \
                    f"{(finding['frames'] or ['?'])[0]}"
            labels = ["fuzz"]
            if finding.get("kinds"):
                title = f"fuzz: {finding['counter']} over budget_check's estimate for " \
                        f"{', '.join(finding['kinds'])} (CAP-1)"
                labels.append("perf")
            if finding.get("cause"):
                title = f"fuzz: A one-key patch does more work than it changes: {finding['cause']}."
                labels.append("perf")
            response = api("POST", f"/repos/{repository}/issues",
                           {"title": title[:200], "body": body_of(finding, run_url), "labels": labels})
            print(f"triage: {finding['sig']} NEW, filed #{response['number']}")
            done.add(finding["sig"])
            new += 1
    except REQUEST_FAILURES as error:   # api() retried already; an HTTP refusal keeps them too
        left = [finding for finding in findings if finding["sig"] not in done]
        keep_unfiled(left, unfiled, error)
        return new + len(left)
    return new


def main(argv):
    if len(argv) < 2 or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    if argv[0] == "file":   # after every target's job: one stack found by two targets is one issue
        directories, unfiled = argv[1:], Path("fuzz-unfiled")
        if "--unfiled" in directories:
            at = directories.index("--unfiled")
            unfiled = Path(directories[at + 1])
            del directories[at:at + 2]
        seen = {}
        for directory in directories:
            for listing in sorted(Path(directory).rglob("findings.json")):
                for finding in json.loads(listing.read_text()):
                    finding["dir"] = str(listing.parent / finding["sig"])
                    seen.setdefault(finding["sig"], finding)
        print(f"triage: {len(seen)} unique signature(s)")
        return 1 if seen and file_issues(list(seen.values()), unfiled) else 0
    target, art = argv[0], Path(argv[1])

    def opt(name, default=None):
        return argv[argv.index(name) + 1] if name in argv else default
    out = Path(opt("--out", art / "triaged"))
    out.mkdir(parents=True, exist_ok=True)
    if target == "perf":
        return rank_worst(art, out, int(opt("--minimise-secs", 120)))
    findings = triage(target, art, out, int(opt("--minimise-secs", 120)))
    for f in findings:
        print(f"triage: {f['sig']} {f['kind']} x{f['count']} {f['error']} :: {' > '.join(f['frames'])}")
    (out / "findings.json").write_text(json.dumps(findings, indent=1))
    if not findings:
        print(f"triage: {target}: no findings")
        return 0
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
