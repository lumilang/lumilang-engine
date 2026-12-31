#!/usr/bin/env python3
# @req MEA-4
"""Replacing, refusing and clearing a document returns its memory: LVGL's pool and the C heap
hold the same bytes after cycle 100 as after cycle 2, LeakSanitizer finds no block lost after
drawn documents are loaded, swapped and cleared at both screen sizes, and every example and
fixture hands back what each way of living on the glass took.

    python3 lumilang/test_reload.py [--only NAME ...]

`render_harness --cycle N` keeps one display up, loads each document in turn (examples, one the
panel refuses as too big, one cut off mid-text), then deletes the screen; `@@MEM` follows each step.
glibc's tcache counts as in use, so it is switched off for an exact C-heap reading.

`render_harness --cycle N --script FILE` runs each example and fixture through one script a cycle:
loaded with its first state, patched through the others with every array shrunk to 0, 1 and 2 items
and grown to 24, a theme and a dpi change, a turn, taps, drags and keys, an overlay and a layer
opened and closed, and a second load with a finger down and both still up, then unloaded. At each
unload LumiLang's counted heap, LVGL's pool, its timers and its animations may rise once (a cache that
fills, a timer made on first use) but never in both of two windows: what rises in both leaks.
Needs `python3 lumilang/render_harness/build.py` and `build.py --sanitize`.
"""
import json
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HERE = Path(__file__).absolute().parent
BIN = HERE / "render_harness" / "build" / "render_harness"
LEAK_CHECKED_BINARY = BIN.with_name("render_harness-san")
EX = HERE / "examples"
LV_SLACK = 128    # LVGL's pool wobbles by one style or free-list header between cycles, never grows
CYCLES = (2, 100)
CHECKPOINTS = (5, 7, 9)   # odd and two apart: a value that alternates cycle by cycle reads the same at each
GLIBC_EXACT = {**os.environ, "GLIBC_TUNABLES": "glibc.malloc.tcache_count=0:glibc.malloc.mxfast=0"}
MEMORY_LINE = re.compile(r"@@MEM cycle=(\d+) stage=(\S+) lv_used=(\d+) \S+ \S+ libc_used=\d+ heap_live=(\d+) "
                      r"timers=(\d+) anims=(\d+)")


def series(docs, n):
    out = subprocess.run([str(BIN), "--cycle", str(n), "--cycle-draw", "--doc", ",".join(map(str, docs)), "--size", "320x240"],
                         capture_output=True, text=True, env=GLIBC_EXACT, check=True, timeout=300).stdout
    rows = {}
    for m in re.finditer(r"@@MEM cycle=(\d+) stage=(\S+) lv_used=(\d+) \S+ \S+ libc_used=(\d+)", out):
        rows[(int(m[1]), m[2].split("-")[0])] = (int(m[3]), int(m[4]))
    return rows


def compact_states(document):
    """The document's own state files, each as one line of JSON, the default state first."""
    base = document.name[:-len(".lumi.json")]
    states = []
    for path in sorted(document.parent.glob(base + "*.state.json"), key=lambda path: (path.name != base + ".state.json", path.name)):
        try:
            state = json.loads(path.read_text())
        except ValueError:
            continue
        if isinstance(state, dict):
            states.append(state)
    return states


def state_steps(states, line):
    """Patches through the document's states, then its arrays shrunk to 0, 1 and 2 items and grown to 24."""
    steps = [f"patch {line(state)}" for state in states[1:4] + states[:1]]
    arrays = [key for key, value in (states[0] if states else {}).items() if isinstance(value, list)]
    for size in (0, 24, 2, 24, 1) if arrays else ():
        shaped = dict(states[0], **{key: (states[0][key] * (size // max(1, len(states[0][key])) + 1))[:size] for key in arrays})
        if len(line(shaped)) < 3900:
            steps += [f"patch {line(shaped)}", "wait 100"]
    return steps


def finger_steps(width, height):
    """Taps on a 3 x 3 grid, a swipe up and one right, and the keys next, act and back."""
    steps = []
    for row in (1, 3, 5):
        for column in (1, 3, 5):
            steps += [f"tap {width * column // 6}:{height * row // 6}", "wait 300"]
    for x_from, y_from, x_to, y_to in ((3, 4, 3, 1), (1, 3, 4, 3)):   # in fifths of the glass
        steps.append(f"down {width * x_from // 5}:{height * y_from // 5}")
        steps += [f"move {width * (x_from * 8 + (x_to - x_from) * step) // 40}:{height * (y_from * 8 + (y_to - y_from) * step) // 40}"
                  for step in range(1, 9)]
        steps += [f"up {width * x_to // 5}:{height * y_to // 5}", "wait 500"]
    return steps + ["key next", "key act", "wait 200", "key back", "wait 200"]


def lifecycle_script(document, width, height, lists_only=False):
    """One cycle of every way a document lives on the glass, as `render_harness --script` steps; `lists_only`: its
    loads, patches and lists, then the unload."""
    line = lambda state: json.dumps(state, separators=(",", ":"))   # noqa: E731
    states = [state for state in compact_states(document) if len(line(state)) < 3900]
    first = f" {line(states[0])}" if states else ""
    steps = [f"load {document}{first}"] + state_steps(states, line)
    if lists_only:
        return "\n".join(steps + ["unload", "mem settled"]) + "\n"
    steps += ["theme lumen-light", "theme lumen-dark", "dpi 200", "dpi 150", "turn", "wait 100", "turn", "wait 100"]
    steps += finger_steps(width, height)
    steps += [f"overlay {document}{first}", "overlay-close", "wait 100", f"layer leak {document}", "layer-close leak", "wait 100"]
    steps += [f"layer-rest leak {document}", f"patch {line(states[-1])}" if states else "wait 1", "layer-close leak", "wait 100"]
    steps += [f"layer-rest leak {document}", "unload", "layer-close leak", f"load {document}{first}"]
    steps += [f"down {width // 2}:{height // 2}", f"move {width // 2}:{height // 3}", f"layer leak {document}",
              f"overlay {document}{first}", f"load {document}{first}", f"move {width // 3}:{height // 3}", "unload",
              f"up {width // 3}:{height // 3}", "layer-close leak", "overlay-close", "wait 300", "mem settled"]
    return "\n".join(steps) + "\n"


def lifecycle_rows(document, folder, cycles, size="320x240", lists_only=False):
    """`@@MEM`'s settled readings of `document`'s lifecycle script, by cycle: (pool, heap, timers, animations)."""
    width, height = map(int, size.split("x"))
    script = folder / (document.name + (".lists" if lists_only else "") + ".script")
    script.write_text(lifecycle_script(document, width, height, lists_only))
    run = subprocess.run([str(BIN), "--cycle", str(cycles), "--script", str(script), "--size", size],
                         capture_output=True, text=True, env=GLIBC_EXACT, timeout=600)
    if run.returncode:   # no rows: rising() names the document
        print(f"render_harness --script {script.name} exited {run.returncode}: {run.stderr[-300:]}")
        return {}
    return {int(match[1]): tuple(map(int, match.group(3, 4, 5, 6)))
            for match in MEMORY_LINE.finditer(run.stdout) if match[2].endswith(".settled")}


def rising(rows, checkpoints=CHECKPOINTS):
    """The readings that rise in both windows between the checkpoints, by name; none when they level off."""
    early, middle, late = (rows.get(cycle) for cycle in checkpoints)
    if not (early and middle and late):
        return ["no settled @@MEM line at cycles %s" % (checkpoints,)]
    slack = (LV_SLACK, 0, 0, 0)
    names = ("LVGL pool", "LumiLang heap", "LVGL timers", "LVGL animations")
    return [f"{name} {first} -> {second} -> {third}" for name, first, second, third, allowed
            in zip(names, early, middle, late, slack) if second - first > allowed and third - second > allowed]


def lifecycle_control(folder):
    """The positive control: a reading that rises for four cycles and stops is seen rising, then passed as level."""
    control = lifecycle_rows(EX / "turntable_house" / "turntable_house.lumi.json", folder, 5, lists_only=True)
    seen = rising(control, (1, 2, 3))
    control_ok = any(item.startswith("LumiLang heap") for item in seen) and not rising(control, (3, 4, 5))
    print(f"{'ok  ' if control_ok else 'FAIL'} control: turntable_house's class index cache fills a slot a cycle and "
          f"stops at its fourth ({' -> '.join(str(control.get(cycle, (0, 0))[1]) for cycle in range(1, 6))} B "
          f"of LumiLang heap at unload); the check sees the rise and lets the level pass")
    return control_ok


def lifecycle(only):
    """Every example and fixture through its lifecycle script; the positive control first."""
    folder = Path(tempfile.mkdtemp())
    control_ok = lifecycle_control(folder)
    documents = sorted(EX.glob("*/*.lumi.json")) + sorted((HERE / "fixtures").glob("*.lumi.json"))
    if only:
        documents = [document for document in documents if any(name in document.name for name in only)]
    with ThreadPoolExecutor(min(4, os.cpu_count() or 1)) as pool:
        results = list(pool.map(lambda document: (document, rising(lifecycle_rows(document, folder, CHECKPOINTS[-1]))), documents))
    fails = [(document, found) for document, found in results if found]
    for document, found in fails:
        print(f"FAIL {document.relative_to(HERE)}: {'; '.join(found)}")
    print(f"{'ok  ' if not fails else 'FAIL'} lifecycle: {len(documents) - len(fails)} of {len(documents)} documents level off by "
          f"cycle {CHECKPOINTS[0]} at unload (LumiLang heap exact, LVGL pool within {LV_SLACK} B, timers, animations)")
    lost = [] if only else lifecycle_lost(folder, ("room_scene", "sonos_mixer", "text-entry"))
    for failure in lost:
        print(f"FAIL lost under LeakSanitizer through the lifecycle {failure}")
    return len(fails) + (not control_ok) + len(lost)


def lifecycle_lost(folder, names):
    """The lifecycle scripts of the examples `names`, two cycles under ASan: failures, as lost_blocks() gives them."""
    if not LEAK_CHECKED_BINARY.is_file():
        return [f"{LEAK_CHECKED_BINARY} is missing: run build.py --sanitize"]
    env = {**os.environ, "ASAN_OPTIONS": "detect_leaks=1:malloc_context_size=12"}
    failures = []
    for name in names:
        script = folder / f"{name}.lumi.json.script"   # written by lifecycle_rows()
        done = subprocess.run([str(LEAK_CHECKED_BINARY), "--cycle", "2", "--script", str(script), "--size", "320x240"],
                              capture_output=True, text=True, env=env, timeout=300)
        if done.returncode or "Sanitizer" in done.stderr:
            failures.append(f"{name}: exit {done.returncode}\n{done.stderr[-3000:]}")
    if not failures:
        print(f"ok   no block lost under LeakSanitizer through the lifecycle of {', '.join(names)}")
    return failures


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
    only = sys.argv[sys.argv.index("--only") + 1:] if "--only" in sys.argv else []
    if only:
        return 1 if lifecycle(only) else 0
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
    fails += lifecycle(only)
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
