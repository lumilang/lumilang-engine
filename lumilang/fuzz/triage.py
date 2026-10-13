#!/usr/bin/env python3
# @req CI-32
"""Minimise, dedupe and file the findings a lumilang/fuzz run left: one GitHub issue per unique stack.

    python3 lumilang/fuzz/triage.py TARGET ART_DIR [--out DIR] [--minimise-secs 120]
    python3 lumilang/fuzz/triage.py file DIR...     every findings.json under DIR..., deduped, filed as issues

Each crash-/timeout-/oom-/leak- file in ART_DIR is replayed on TARGET's binary (fuzz_lumilang.py builds it),
given a signature: its kind, the sanitizer's error type (its numbers dropped) and the first three frames of
the tree's own code (function names, no line numbers, so an unrelated edit does not make a known bug new).
The first input of each signature is minimised (libFuzzer -minimize_crash); the rest only counted. `--out`
gets one directory per signature: the minimised input, the trace and finding.json.

`file` (GITHUB_TOKEN and GITHUB_REPOSITORY in the environment) looks for an issue, open or closed,
labelled `fuzz` whose body carries `fuzz-signature: <sig>`, and opens one for a signature none carries, with the
target, the trace and the input (as text when it is UTF-8 and small, else base64). Exit 1 when a signature
is new, so the nightly job goes red on a new finding and stays green on known ones. The token is read from
the environment and never printed.
"""
import base64
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE))
import fuzz_lumilang  # noqa: E402

KINDS = ("crash", "timeout", "oom", "leak", "slow-unit")
RUNTIME = re.compile(r"__sanitizer|__asan|__ubsan|__interceptor|fuzzer::|libc\.so|LLVMFuzzerTestOneInput|"
                     r"^_start|__libc_|abort$|raise$|pthread_kill|panel_lv_assert_fail")
FRAME = re.compile(r"^\s*#\d+ 0x[0-9a-f]+ in (\S+) (\S+)")
INLINE_MAX = 30000
NUMBER = re.compile(r"[-+]?(?:\b\d[\w.+-]*|\b(?:nan|inf)\b)", re.I)


def replay(exe, path):
    r = subprocess.run([str(exe), "-timeout=5", "-rss_limit_mb=1024", "-runs=1", str(path)], capture_output=True,
                       text=True, errors="replace", env=fuzz_lumilang.sanitizer_env(), timeout=300)
    return f"exit {r.returncode}\n{r.stdout}{r.stderr}"   # a finding exits nonzero; its report is the data


def error_type(trace):
    for rx in (r"ERROR: AddressSanitizer: ([\w-]+)", r"runtime error: ([^:\n]+?)(?: of| for| at|:|\n|$)",
               r"(LVGL assert) at \S*?([\w.]+):\d+", r"ERROR: libFuzzer: ([\w-]+)", r"ERROR: LeakSanitizer"):
        m = re.search(rx, trace)
        if m:   # a value in the message (4.6e+09, -nan, 1280) is the input's, not the bug's: one stack, one kind
            kind = " ".join(g for g in m.groups() if g) if m.groups() else m.group(0)
            return NUMBER.sub("N", kind)
    return "unknown"


def frames(trace, n=3):
    out = []
    for line in trace.splitlines():
        m = FRAME.match(line)
        if not m or RUNTIME.search(m.group(1)) or "/fuzz/fuzz_lumilang.c" in m.group(2):
            continue
        if m.group(1) not in out:
            out.append(m.group(1))
        if len(out) == n:
            break
    return out


def signature(kind, trace):
    fs = frames(trace)
    key = f"{kind}|{error_type(trace)}|{'>'.join(fs)}"
    return hashlib.sha1(key.encode()).hexdigest()[:12], key


def minimise(exe, path, out, secs):
    """The smallest input libFuzzer finds in `secs` that still fails; the original when it finds none."""
    try:   # -max_total_time binds each child, not the whole minimisation: the deadline is ours
        subprocess.run([str(exe), "-minimize_crash=1", f"-max_total_time={secs}", "-timeout=5", "-rss_limit_mb=1024",
                        f"-exact_artifact_path={out}", str(path)], capture_output=True, env=fuzz_lumilang.sanitizer_env(),
                       timeout=secs, cwd=out.parent)
    except subprocess.TimeoutExpired:
        pass
    if not out.exists() or out.stat().st_size == 0:
        shutil.copyfile(path, out)
    return out


def kind_of(name):
    return next((k for k in KINDS if name.startswith(k + "-")), None)


def triage(target, art, out, secs):
    exe = fuzz_lumilang.build()[target]
    found = {}
    for f in sorted(Path(art).iterdir()):
        kind = kind_of(f.name)
        if not kind:
            continue
        sig, key = signature(kind, replay(exe, f))
        if sig in found:   # deduped on the input as found: only a stack's first input is minimised
            found[sig]["count"] += 1
            continue
        small = minimise(exe, f, out / f"min-{f.name}", secs) if kind in ("crash", "timeout", "oom") else f
        trace = replay(exe, small)
        d = out / sig
        d.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(small, d / "input")
        (d / "trace.txt").write_text(trace[-20000:])
        found[sig] = {"sig": sig, "key": key, "kind": kind, "target": target, "error": error_type(trace),
                      "frames": frames(trace), "dir": str(d), "count": 1, "bytes": small.stat().st_size}
        (d / "finding.json").write_text(json.dumps(found[sig], indent=1))
    for p in out.glob("min-*"):
        p.unlink()
    return list(found.values())


# ------------------------------------------------------------- issues --

def api(method, path, body=None):
    req = urllib.request.Request(f"https://api.github.com{path}", method=method,
                                 data=json.dumps(body).encode() if body is not None else None,
                                 headers={"Authorization": f"Bearer {os.environ['GITHUB_TOKEN']}",
                                          "Accept": "application/vnd.github+json"})
    with urllib.request.urlopen(req, timeout=60) as r:
        return json.loads(r.read() or b"null")


def known(repo, sig):
    q = urllib.parse.quote(f'repo:{repo} label:fuzz in:body "fuzz-signature: {sig}"')
    return api("GET", f"/search/issues?q={q}&per_page=1")["total_count"] > 0


def body_of(f, run_url):
    data = (Path(f["dir"]) / "input").read_bytes()
    trace = (Path(f["dir"]) / "trace.txt").read_text()
    try:
        text = data.decode("utf-8")
        shown = f"```json\n{text}\n```" if len(data) <= INLINE_MAX and "```" not in text else None
    except UnicodeDecodeError:
        shown = None
    if shown is None:
        shown = f"base64 ({len(data)} bytes):\n```\n{base64.b64encode(data[:INLINE_MAX]).decode()}\n```"
    tail = "\n".join(trace.splitlines()[-60:])
    return (f"A nightly lumilang fuzz run found a {f['kind']} in target `{f['target']}`: {f['error']}.\n\n"
            f"fuzz-signature: {f['sig']}\n\nStack (the tree's own frames): `{' > '.join(f['frames']) or '-'}`\n\n"
            f"Input, minimised:\n{shown}\n\nReproduce: save it as `case` and run\n"
            f"`python3 lumilang/fuzz/fuzz_lumilang.py {f['target']} --repro case`\n\n"
            f"Run: {run_url}\n\n<details><summary>Sanitizer output</summary>\n\n```\n{tail}\n```\n</details>\n")


def file_issues(findings):
    repo = os.environ["GITHUB_REPOSITORY"]
    run_url = f"{os.environ.get('GITHUB_SERVER_URL', 'https://github.com')}/{repo}/actions/runs/" \
              f"{os.environ.get('GITHUB_RUN_ID', '')}"
    try:
        api("POST", f"/repos/{repo}/labels", {"name": "fuzz", "color": "b60205", "description": "found by lumilang/fuzz"})
    except urllib.error.HTTPError as e:
        if e.code != 422:   # 422: it exists
            raise
    new = 0
    for f in findings:
        if known(repo, f["sig"]):
            print(f"triage: {f['sig']} {f['target']} {f['error']}: known, not filed again")
            continue
        title = f"fuzz: {f['target']} {f['kind']}, {f['error']} in {(f['frames'] or ['?'])[0]}"[:200]
        r = api("POST", f"/repos/{repo}/issues", {"title": title, "body": body_of(f, run_url), "labels": ["fuzz"]})
        print(f"triage: {f['sig']} NEW, filed #{r['number']}")
        new += 1
    return new


def main(argv):
    if len(argv) < 2 or argv[0] in ("-h", "--help"):
        print(__doc__)
        return 0
    if argv[0] == "file":   # after every target's job: one stack found by two targets is one issue
        seen = {}
        for d in argv[1:]:
            for j in sorted(Path(d).rglob("findings.json")):
                for f in json.loads(j.read_text()):
                    f["dir"] = str(j.parent / f["sig"])
                    seen.setdefault(f["sig"], f)
        print(f"triage: {len(seen)} unique signature(s)")
        return 1 if seen and file_issues(list(seen.values())) else 0
    target, art = argv[0], Path(argv[1])

    def opt(name, default=None):
        return argv[argv.index(name) + 1] if name in argv else default
    out = Path(opt("--out", art / "triaged"))
    out.mkdir(parents=True, exist_ok=True)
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
