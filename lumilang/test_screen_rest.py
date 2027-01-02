#!/usr/bin/env python3
# @req MEA-4
"""A screen that gives up its records under a layer that covers the glass (lumilang_screen_rest()) comes back as it was.

    python3 lumilang/test_screen_rest.py [--only NAME ...]

Every example is loaded, scrolled and tapped, covered by an opaque layer, given another state and uncovered, once with its
records kept and once with `layer-rest`: both runs end on the same picture. While something else holds the memory its last
picture stays and it comes back once there is room; when there never is, the glass says so and the next document loads.
Needs `python3 lumilang/render_harness/build.py`.
"""
import json
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from test_reload import BIN, EX, GLIBC_EXACT, compact_states, finger_steps

SIZE = (320, 240)
COVER = {"lumilang": 1, "id": "cover", "root": {"type": "col", "width": "fill", "height": "fill", "style": {"background-color": "bg"},
                                                "children": [{"type": "label", "text": "Settings"}]}}
# Moves by its own clock, whose phase a build starts anew: the picture is compared for the rest.
MOVING = ("animations", "aquarium", "room_pixel", "sprinklers", "turntable_house_3d")
HEAP = re.compile(r"stage=s\d+\.(\S+) .*?libc_used=(\d+)")


def run(document, folder, rests, patched):
    line = lambda state: json.dumps(state, separators=(",", ":"))   # noqa: E731
    states = [state for state in compact_states(document) if len(line(state)) < 3900]
    name = f"{document.name}.{rests:d}{patched:d}"
    shot, script = folder / f"{name}.png", folder / f"{name}.script"
    touches = [step for step in finger_steps(*SIZE) if not step.startswith("key")]   # a build shows no ring until the next key
    steps = [f"load {document}" + (f" {line(states[0])}" if states else "")] + touches + ["wait 3000", "mem shown"]
    steps += [f"{'layer-rest' if rests else 'layer'} leak {folder / 'cover.json'}", "wait 200", "mem covered"]
    steps += [f"patch {line(states[-1])}"] if states and patched else []
    steps += ["layer-close leak", "wait 3000", f"shot {shot}", "mem back"]
    script.write_text("\n".join(steps) + "\n")
    done = subprocess.run([str(BIN), "--cycle", "1", "--script", str(script), "--size", "%dx%d" % SIZE],
                          capture_output=True, text=True, env=GLIBC_EXACT, timeout=300)
    return done.returncode, shot, {stage: int(live) for stage, live in HEAP.findall(done.stdout)}


def check(document, folder):
    bad, kept = [], None
    for patched in (False, True):
        (code, whole, heap), (rest_code, back, rest_heap) = (run(document, folder, rests, patched) for rests in (False, True))
        if code or rest_code or not whole.exists() or not back.exists():
            bad.append(f"exit {code} and {rest_code}")
        elif document.parent.name not in MOVING and whole.read_bytes() != back.read_bytes():
            bad.append("another picture" + (" after a new state" if patched else ""))
        kept = kept or (heap.get("covered", 0), rest_heap.get("covered", 0))
    return document, bad, kept


def on_the_glass(folder):
    """What the frames themselves draw, no redraw asked for: with no room for the records the cover's picture stays, then the
    screen or the reason, then a load; and a layer that no longer covers shows the screen as if it had never rested."""
    document = EX / "thermostat" / "thermostat.lumi.json"
    strip = folder / "strip.json"
    strip.write_text(json.dumps({**COVER, "root": {**COVER["root"], "height": 40}}))
    names = ("whole", "cover", "waits", "back", "said", "again", "plain", "strip")
    shots = {name: folder / f"glass-{name}.png" for name in names}
    shot = lambda name: f"glass {shots[name]}"   # noqa: E731
    cover = [f"layer-rest leak {folder / 'cover.json'}", "wait 100"]
    small = [f"layer leak {strip}", "wait 1500"]
    steps = [f"load {document}", "wait 1000", shot("whole"), *small, shot("plain"), *cover, shot("cover"), *small, shot("strip"),
             *cover, "room 1", "layer-close leak", "wait 2000", shot("waits"), "room 9000000", "wait 1000", shot("back"),
             *cover, "room 1", "layer-close leak", "wait 15000", shot("said"), "room 9000000", f"load {document}", "wait 1000", shot("again")]
    script = folder / "glass.script"
    script.write_text("\n".join(steps) + "\n")
    done = subprocess.run([str(BIN), "--cycle", "1", "--script", str(script), "--size", "%dx%d" % SIZE], capture_output=True, text=True, timeout=300)
    if done.returncode:
        return [f"exit {done.returncode}: {done.stderr[-300:]}"]
    seen = {name: path.read_bytes() for name, path in shots.items()}
    return [text for wrong, text in (
        (seen["strip"] != seen["plain"], "a layer that no longer covers leaves the screen away"),
        (seen["waits"] != seen["cover"], "with no room the glass does not keep its last picture"),
        (seen["back"] != seen["whole"], "with room again the screen does not come back"),
        (seen["said"] in (seen["cover"], seen["whole"]), "with no room for long the glass says nothing"),
        (seen["again"] != seen["whole"], "the next load does not show")) if wrong]


def main():
    only = sys.argv[2:] if sys.argv[1:2] == ["--only"] else None
    documents = [path for path in sorted(EX.glob("*/*.lumi.json")) if not only or path.parent.name in only]
    with tempfile.TemporaryDirectory() as name, ThreadPoolExecutor() as pool:
        folder = Path(name)
        (folder / "cover.json").write_text(json.dumps(COVER))
        glass = on_the_glass(folder)
        results = list(pool.map(lambda document: check(document, folder), documents))
    failed = [(document, bad) for document, bad, _ in results if bad]
    for text in glass:
        print(f"FAIL on the glass: {text}")
    for document, bad in failed:
        print(f"FAIL {document.name}: {'; '.join(bad)}")
    less = sorted(before - after for _, _, (before, after) in results)
    print(f"{len(results) - len(failed)} of {len(results)} documents come back as they were; covered, they hold "
          f"{less[0]} to {less[-1]} B less, {less[len(less) // 2]} B in the middle")
    return bool(failed or glass) or less[len(less) // 2] <= 0


if __name__ == "__main__":
    sys.exit(main())
