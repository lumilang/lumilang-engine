#!/usr/bin/env python3
# @req CI-32
"""What a sanitizer report says - its error, the tree's own top frames - and filing it as a GitHub issue.

Shared by triage.py (crashes) and differential.py (lumilangcheck against the renderer); needs no fuzz build, so a
job that only files or only judges reads nothing else of lumilang/fuzz. Not a command: `--help` says so.
"""
import base64
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request

RUNTIME = re.compile(r"__sanitizer|__asan|__ubsan|__interceptor|fuzzer::|libc\.so|LLVMFuzzerTestOneInput|"
                     r"^_start|__libc_|abort$|raise$|pthread_kill|panel_lv_assert_fail")
FRAME = re.compile(r"^\s*#\d+ 0x[0-9a-f]+ in (\S+) (\S+)")
SOURCE_LINE = re.compile(r":\d+(?::\d+)?$")   # a frame of code built with -g; an interceptor's or libc's has none
INLINE_MAX = 30000
ATTEMPTS = 4
REQUEST_FAILURES = (urllib.error.URLError, TimeoutError, ConnectionError)   # HTTPError is a URLError
NUMBER = re.compile(r"[-+]?(?:\b\d[\w.+-]*|\b(?:nan|inf)\b)", re.I)
ERRORS = (r"ERROR: (lumilang-estimate: \w+)", r"ERROR: (lumilang-seq: [\w-]+)", r"ERROR: (lumilang-patchperf: \S+): ",
          r"ERROR: AddressSanitizer: ([\w-]+)",
          r"runtime error: ([^:\n]+?)(?: of| for| at|:|\n|$)", r"(LVGL assert) at \S*?([\w.]+):\d+",
          r"ERROR: libFuzzer: ([\w-]+)", r"ERROR: LeakSanitizer")


def error_type(trace):
    for pattern in ERRORS:
        match = re.search(pattern, trace)
        if match:   # a value in the message (4.6e+09, -nan, 1280) is the input's, not the bug's: one stack, one kind
            kind = " ".join(group for group in match.groups() if group) if match.groups() else match.group(0)
            return NUMBER.sub("N", kind)
    return "unknown"


def frames(trace, count=3):
    """The first `count` distinct functions of the tree's own code in the report's stack, a harness's left out."""
    found = []
    for line in trace.splitlines():
        match = FRAME.match(line)
        if (not match or RUNTIME.search(match.group(1)) or "/fuzz/fuzz_lumilang.c" in match.group(2)
                or not SOURCE_LINE.search(line.strip())):
            continue
        if match.group(1) not in found:
            found.append(match.group(1))
        if len(found) == count:
            break
    return found


def api(method, path, body=None):
    """GitHub's REST API with GITHUB_TOKEN from the environment, never printed. A network fault (a runner's DNS
    among them) or a 5xx is tried ATTEMPTS times, 2, 4 and 8 s apart; the last one is raised."""
    request = urllib.request.Request(f"https://api.github.com{path}", method=method,
                                     data=json.dumps(body).encode() if body is not None else None,
                                     headers={"Authorization": f"Bearer {os.environ['GITHUB_TOKEN']}",
                                              "Accept": "application/vnd.github+json"})
    for attempt in range(ATTEMPTS):
        try:   # a POST whose answer was lost is sent again: at worst one duplicate issue, never a lost one
            with urllib.request.urlopen(request, timeout=60) as response:
                return json.loads(response.read() or b"null")
        except REQUEST_FAILURES as error:   # a DNS failure arrives as a URLError around socket.gaierror
            if (isinstance(error, urllib.error.HTTPError) and error.code < 500) or attempt == ATTEMPTS - 1:
                raise
            time.sleep(2 ** (attempt + 1))


def ensure_label(repository, label, description="found by lumilang/fuzz"):
    try:
        api("POST", f"/repos/{repository}/labels", {"name": label, "color": "b60205", "description": description})
    except urllib.error.HTTPError as error:
        if error.code != 422:   # 422: it exists
            raise


def shown(data):
    """An input for an issue body: as JSON text when it is small UTF-8 with no NUL (GitHub drops one, and a seq or
    state input's parts are NUL-separated: #3287's text did not reproduce), else base64."""
    try:
        text = data.decode("utf-8")
        if len(data) <= INLINE_MAX and "```" not in text and "\0" not in text:
            return f"```json\n{text}\n```"
    except UnicodeDecodeError:
        pass
    return f"base64 ({len(data)} bytes):\n```\n{base64.b64encode(data[:INLINE_MAX]).decode()}\n```"


if __name__ == "__main__":
    print(__doc__)
    sys.exit(0 if sys.argv[1:] in ([], ["-h"], ["--help"]) else 2)
