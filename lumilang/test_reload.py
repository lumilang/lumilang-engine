#!/usr/bin/env python3
# @req MEA-4
"""Replacing, refusing and clearing a document returns its memory: LVGL's pool and the C heap
hold the same bytes after cycle 100 as after cycle 2, and LeakSanitizer finds no block lost
after drawn documents are loaded, swapped and cleared at both screen sizes.

    python3 lumilang/test_reload.py

`render_harness --cycle N` keeps one display up, loads each document in turn (examples, one the
panel refuses as too big, one cut off mid-text), then deletes the screen; `@@MEM` follows each step.
glibc's tcache counts as in use, so it is switched off for an exact C-heap reading.
Needs `python3 lumilang/render_harness/build.py` and `build.py --sanitize`.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
BIN = HERE / "render_harness" / "build" / "render_harness"
LEAK_CHECKED_BINARY = BIN.with_name("render_harness-san")
EX = HERE / "examples"
LV_SLACK = 128    # LVGL's pool wobbles by one style or free-list header between cycles, never grows
CYCLES = (2, 100)


def series(docs, n):
    env = {**os.environ, "GLIBC_TUNABLES": "glibc.malloc.tcache_count=0:glibc.malloc.mxfast=0"}
    out = subprocess.run([str(BIN), "--cycle", str(n), "--cycle-draw", "--doc", ",".join(map(str, docs)), "--size", "320x240"],
                         capture_output=True, text=True, env=env, check=True, timeout=300).stdout
    rows = {}
    for m in re.finditer(r"@@MEM cycle=(\d+) stage=(\S+) lv_used=(\d+) \S+ \S+ libc_used=(\d+)", out):
        rows[(int(m[1]), m[2].split("-")[0])] = (int(m[3]), int(m[4]))
    return rows


def lost_blocks(docs):
    """Failures of a drawn load, swap and clear under ASan: a lost block's report, or a run that did not end clean."""
    if not LEAK_CHECKED_BINARY.is_file():
        return [f"{LEAK_CHECKED_BINARY} is missing: run build.py --sanitize"]
    env = {**os.environ, "ASAN_OPTIONS": "detect_leaks=1:malloc_context_size=12"}
    failures = []
    for size in ("480x480", "320x240"):
        done = subprocess.run([str(LEAK_CHECKED_BINARY), "--cycle", "2", "--cycle-draw", "--doc", ",".join(map(str, docs + docs[:1])), "--size", size],
                              capture_output=True, text=True, env=env, timeout=300)
        if done.returncode or "Sanitizer" in done.stderr:
            failures.append(f"{size}: exit {done.returncode}\n{done.stderr[-3000:]}")
    return failures


def main():
    tmp = Path(tempfile.mkdtemp())
    sonos = json.loads((EX / "sonos_mixer" / "sonos_mixer.lumi.json").read_text())
    big = json.loads(json.dumps(sonos))
    big["root"]["children"] *= 3   # 436 nodes: over the panel's 246
    (tmp / "big.json").write_text(json.dumps(big))
    (tmp / "cut.json").write_text((EX / "sonos_mixer" / "sonos_mixer.lumi.json").read_text()[:9000])
    docs = [EX / "room_scene" / "room_scene.lumi.json", EX / "audio_mixer" / "audio_mixer.lumi.json",
            EX / "sonos_mixer" / "sonos_mixer.lumi.json", tmp / "big.json", tmp / "cut.json"]
    rows = series(docs, CYCLES[1])
    fails = 0
    for stage in ("doc0", "doc1", "doc2", "doc3", "doc4", "clear"):
        a, b = rows.get((CYCLES[0], stage)), rows.get((CYCLES[1], stage))
        if not a or not b:
            print(f"FAIL {stage}: no @@MEM line at cycles {CYCLES}")
            fails += 1
            continue
        ok = abs(b[0] - a[0]) <= LV_SLACK and b[1] == a[1]
        print(f"{'ok  ' if ok else 'FAIL'} {stage}: cycle {CYCLES[0]} lv_used={a[0]} libc={a[1]}; "
              f"cycle {CYCLES[1]} lv_used={b[0]} libc={b[1]}")
        fails += not ok
    for failure in lost_blocks(docs):
        print(f"FAIL lost under LeakSanitizer {failure}")
        fails += 1
    if not fails:
        print("ok   no block lost under LeakSanitizer at 480x480 and 320x240")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
