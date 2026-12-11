#!/usr/bin/env python3
# @req CI-32 @req CI-57
"""`triage.py file` when the runner cannot resolve GitHub: retried, then every finding kept with its input, and red.
And the perf target's crashes reach that filer rather than the corpus ranking, and a triage replays its inputs side by
side and stops at its deadline red, counting what it never reached.

    python3 lumilang/fuzz/test_triage_file.py            urlopen mocked, no network, no fuzz build
    python3 lumilang/fuzz/test_triage_file.py selftest   the same checks against four mutants (no retry; a filer that
                                                      drops what it could not file; replays one at a time; no
                                                      deadline): each must fail them

The DNS failure is the 2026-10-20 one: socket.gaierror -3 inside urllib's URLError.
"""
import concurrent.futures
import contextlib
import io
import json
import os
import socket
import sys
import tempfile
import time
import urllib.error
from pathlib import Path
from unittest import mock

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import sanitizer_report  # noqa: E402
import triage  # noqa: E402

SIGNATURES = ("a3456c8a9baa", "0123456789ab")


def dns_failure():
    return urllib.error.URLError(socket.gaierror(-3, "Temporary failure in name resolution"))


class Response(io.BytesIO):
    def __enter__(self):
        return self

    def __exit__(self, *_):
        return False


class GitHub:
    """urlopen's stand-in: the first `failures` calls fail as DNS did, then known signatures and new issues."""

    def __init__(self, failures):
        self.failures, self.calls, self.filed = failures, 0, []

    def __call__(self, request, timeout=None):
        self.calls += 1
        if self.calls <= self.failures:
            raise dns_failure()
        if "/search/issues" in request.full_url:
            return Response(json.dumps({"total_count": 0}).encode())
        if request.full_url.endswith("/issues"):
            self.filed.append(json.loads(request.data)["body"])
            return Response(json.dumps({"number": 9000 + len(self.filed)}).encode())
        return Response(b"{}")   # a label created


def found_tree(root):
    """A downloaded artifact as the file job sees it: two findings, each with its input and trace."""
    triaged = root / "found" / "lumilang-fuzz-doc-1" / "triaged" / "doc"
    findings = []
    for signature in SIGNATURES:
        (triaged / signature).mkdir(parents=True)
        (triaged / signature / "input").write_text(f'{{"case": "{signature}"}}')
        (triaged / signature / "trace.txt").write_text("ERROR: AddressSanitizer: heap-buffer-overflow\n")
        findings.append({"kind": "crash", "target": "doc", "error": "heap-buffer-overflow", "frames": ["f"],
                         "count": 1, "bytes": 20, "sig": signature, "key": signature})
    (triaged / "findings.json").write_text(json.dumps(findings))
    return root / "found"


def run_file(github, directories, unfiled):
    """triage.py file's exit code and output, with `github` as urlopen and no real wait."""
    output = io.StringIO()
    with mock.patch("urllib.request.urlopen", github), mock.patch.object(sanitizer_report.time, "sleep"), \
            mock.patch.dict(os.environ, {"GITHUB_TOKEN": "test", "GITHUB_REPOSITORY": "owner/repository"}), \
            contextlib.redirect_stdout(output):
        code = triage.main(["file", *map(str, directories), "--unfiled", str(unfiled)])
    return code, output.getvalue()


def check_unreachable(root):
    """GitHub never answers: each finding kept with its input, one line naming them, red, and filable later."""
    github = GitHub(failures=10 ** 6)
    code, output = run_file(github, [found_tree(root)], root / "unfiled")
    problems = []
    kept = root / "unfiled" / "findings.json"
    listed = {finding["sig"] for finding in json.loads(kept.read_text())} if kept.exists() else set()
    if code != 1:
        problems.append(f"exit {code} with GitHub unreachable, want 1")
    if listed != set(SIGNATURES):
        problems.append(f"unfiled/findings.json lists {sorted(listed)}, want {sorted(SIGNATURES)}")
    for signature in SIGNATURES:
        if not (root / "unfiled" / signature / "input").is_file():
            problems.append(f"{signature}'s reproducer not kept")
        if signature not in output:
            problems.append(f"{signature} not named in the output")
    if github.calls != sanitizer_report.ATTEMPTS:
        problems.append(f"{github.calls} requests, want {sanitizer_report.ATTEMPTS}: retried, then given up once")
    code, _ = run_file(GitHub(failures=0), [root / "unfiled"], root / "unfiled")   # the next try, GitHub back
    if code != 1 or not (root / "unfiled" / SIGNATURES[0] / "input").is_file():
        problems.append(f"filing the kept findings again: exit {code}, want 1 with the kept tree untouched")
    return problems


def check_transient(root):
    """Two DNS failures, then GitHub answers: both findings filed, nothing kept."""
    github = GitHub(failures=2)
    code, _ = run_file(github, [found_tree(root)], root / "unfiled")
    problems = []
    if code != 1 or len(github.filed) != len(SIGNATURES):
        problems.append(f"exit {code}, {len(github.filed)} filed after a passing DNS failure, want 1 and "
                        f"{len(SIGNATURES)}")
    if (root / "unfiled").exists():
        problems.append("findings kept as unfiled though GitHub took them")
    return problems


def check_crash_routing(root):
    """The perf target's crash inputs are triaged like any target's; only `worst` ranks a corpus (CI-57)."""
    problems = []
    for command, crash_calls, ranking_calls in (("perf", 1, 0), ("worst", 0, 1)):
        with mock.patch.object(triage, "triage", return_value=([], 0)) as crashes, \
                mock.patch.object(triage, "rank_worst", return_value=0) as ranking, \
                contextlib.redirect_stdout(io.StringIO()):
            triage.main([command, str(root), "--out", str(root / "out")])
        if (crashes.call_count, ranking.call_count) != (crash_calls, ranking_calls):
            problems.append(f"`triage.py {command}`: triaged {crashes.call_count}, ranked {ranking.call_count}")
    return problems


REPLAY_SECONDS = 0.2


def run_triage(root, inputs, *deadline):
    """triage.py TARGET on `inputs` crash files, each replay REPLAY_SECONDS and passing: exit code and seconds taken."""
    art = root / "art"
    art.mkdir()
    for number in range(inputs):
        (art / f"crash-{number:04d}").write_text("{}")

    def replay(binary, path):
        time.sleep(REPLAY_SECONDS)
        return "exit 0\n"
    started = time.monotonic()
    with mock.patch.object(triage.fuzz_lumilang, "build", return_value={"doc": "fuzz_doc"}), \
            mock.patch.object(triage, "replay", replay), mock.patch.object(triage, "cpu_quota", return_value=3), \
            contextlib.redirect_stdout(io.StringIO()):
        code = triage.main(["doc", str(art), "--out", str(root / "out"), *deadline])
    return code, time.monotonic() - started


def check_side_by_side(root):
    """Six inputs on three CPUs replay in about two replays' time, and all are triaged."""
    code, seconds = run_triage(root, 6)
    problems = []
    if code != 0 or (root / "out" / "unfinished.json").exists():
        problems.append(f"exit {code} with every input replayed, want 0 and no unfinished.json")
    if seconds > 4 * REPLAY_SECONDS:
        problems.append(f"6 replays took {seconds:.2f} s on 3 CPUs, want under {4 * REPLAY_SECONDS:.1f}: one at a time")
    return problems


def check_deadline(root):
    """A deadline before the last input: red (exit 2), and unfinished.json counts the inputs never triaged."""
    code, seconds = run_triage(root, 30, "--deadline-secs", str(2.5 * REPLAY_SECONDS))
    unfinished = root / "out" / "unfinished.json"
    untriaged = json.loads(unfinished.read_text())["untriaged"] if unfinished.exists() else 0
    problems = []
    if code != 2 or not 0 < untriaged < 30:
        problems.append(f"exit {code}, {untriaged} untriaged past the deadline, want 2 and some of 30")
    if not (root / "out" / "findings.json").exists():
        problems.append("what it reached before the deadline was not written")
    if seconds > 2.5 * REPLAY_SECONDS + 2 * REPLAY_SECONDS:
        problems.append(f"it ran {seconds:.2f} s past a {2.5 * REPLAY_SECONDS:.1f} s deadline")
    return problems


def run_checks():
    problems = []
    for check in (check_unreachable, check_transient, check_crash_routing, check_side_by_side, check_deadline):
        with tempfile.TemporaryDirectory() as scratch:
            problems += [f"{check.__name__}: {problem}" for problem in check(Path(scratch))]
    return problems


def selftest():
    """Each mutant must fail the checks: the test sees a dropped finding and a missing retry."""
    whole, pool = triage.triage, concurrent.futures.ThreadPoolExecutor
    mutants = {"a filer that drops what it could not file": mock.patch.object(triage, "keep_unfiled"),
               "no retry": mock.patch.object(sanitizer_report, "ATTEMPTS", 1),
               "replays one at a time": mock.patch.object(concurrent.futures, "ThreadPoolExecutor",
                                                          lambda workers: pool(1)),
               "no deadline": mock.patch.object(triage, "triage",
                                                lambda target, art, out, seconds, deadline=None:
                                                whole(target, art, out, seconds))}
    survived = []
    for name, mutant in mutants.items():
        with mutant:
            try:
                caught = run_checks()
            except Exception as error:   # a mutant may break the run outright: caught as well
                caught = [repr(error)]
        print(f"{'caught  ' if caught else 'SURVIVED'} {name}" + (f": {caught[0]}" if caught else ""))
        if not caught:
            survived.append(name)
    return 1 if survived else 0


def main(argv):
    if argv[:1] in (["-h"], ["--help"]):
        print(__doc__)
        return 0
    if argv[:1] == ["selftest"]:
        return selftest()
    problems = run_checks()
    print("\n".join(problems) or "triage.py triages perf's crashes side by side, stops red at its deadline; file keeps "
          "what GitHub could not take, and retries")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
