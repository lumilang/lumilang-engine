#!/usr/bin/env python3
# @req UI-237
"""A host's own screen draws a text size as a length: which size each role has, at every dpi where one changes.

    python3 lumilang/test_text_sizes.py

The engine holds a table (lumilang_fonts.c, STEPS); here the rule behind it is worked out anew. A size is meant for 170 dpi.
From there on the four text roles take, of the stored sizes and their doubles, the set nearest in length, never a smaller size
than their own, a weight 100 off counting as 10 % of size. Display and numeral, stored once, double from 251 dpi, where body does. What the
renderer drew is read from its labels: a line's height, and its width against the same face's at 170 dpi. A design, loaded
without `--own`, draws the stored sizes at any dpi. An image without the part (LUMILANG_LARGE_TEXT 0, all but an esp32p4's)
links none of its code and draws the stored sizes everywhere; the test builds that one itself.
Needs `python3 lumilang/render_harness/build.py`.
"""
import itertools
import json
import subprocess
import sys
import tempfile
from pathlib import Path

from displaysim import read_png

HERE = Path(__file__).absolute().parent
BINARY = HERE / "render_harness" / "build" / "render_harness"
MEANT_FOR = 170
ROLES = {"caption": (12, 5), "label": (14, 5), "body": (17, 4), "title": (22, 6)}   # px, and the weight in hundreds
DIGITS = ("numeral", "display")
DIGITS_FROM = 251
OFF = BINARY.with_name("render_harness-large_text0")
LARGE = ("lumilang_type_dpi", "lumilang_digits_twice", "lumilang_face_drawn", "lumilang_twice", "icon_sized", "fonts_steps", "face_twice", "glyph_twice", "bitmap_twice", "STEPS")
TEXT = "1024"
KEY_H = {198: (725, 500, 810, 550), 294: (725, 405, 810, 480)}   # inside the keyboard's `h` key on 1280x720, by dpi
SAME = (120, MEANT_FOR, 188, 198)   # no panel up to here draws anything but the stored sizes


def chosen(dpi):
    """{role: (the role whose face it is drawn with, 1 or 2 times)} at `dpi`."""
    names, own = list(ROLES), list(ROLES.values())
    if dpi <= MEANT_FOR:
        return {name: (name, 1) for name in names}
    held = [(px * times, weight, name, times) for times in (1, 2) for name, (px, weight) in ROLES.items()]

    def off(sizes):
        return sum(2000 * abs(size[0] * MEANT_FOR - px * dpi) / (size[0] * MEANT_FOR + px * dpi) + 100 * abs(size[1] - weight)
                   for size, (px, weight) in zip(sizes, own))
    sets = [sizes for sizes in itertools.combinations(held, 4) if all(size[0] >= px for size, (px, _) in zip(sizes, own))]
    return {name: size[2:] for name, size in zip(names, min(sets, key=off))}


def drawn(folder, dpi, own=True, binary=BINARY):
    """{role: (width, height)} of the label each role drew at `dpi`, on a host's own screen or in a design."""
    document, dump = folder / "sizes.lumi.json", folder / f"{dpi}.json"
    document.write_text(json.dumps({"lumilang": 1, "id": "sizes", "root": {"type": "col", "width": "fill", "height": "fill", "align": "start", "children": [
        {"type": "label", "id": role, "style": {"font": role}, "text": TEXT} for role in (*ROLES, *DIGITS)]}}))
    subprocess.run([str(binary), "--doc", str(document), "--size", "800x800", "--dpi", str(dpi), "--out", str(folder / "sizes.png"), "--dump", str(dump)] + ["--own"] * own,
                   check=True, capture_output=True)
    return {node["name"]: (node["w"], node["h"]) for node in json.loads(dump.read_text())["nodes"] if node["name"] in (*ROLES, *DIGITS)}


def ink_rows(picture, box):
    """The rows from the first to the last with ink in `box` of `picture`, whose first pixel is the ground."""
    left, top, right, bottom = box
    _, height, rows = read_png(picture)

    def grey(x, y):
        red, green, blue = rows[y][3 * x:3 * x + 3]
        return (299 * red + 587 * green + 114 * blue) // 1000
    ground = grey(left, top)
    ink = [y for y in range(top, min(bottom, height)) if any(abs(grey(x, y) - ground) > 60 for x in range(left, right))]
    return ink[-1] + 1 - ink[0] if ink else 0


def layered(folder):
    """The rows of ink at 294 dpi of a design's body text and of the same text in a host's layer over it."""
    for name, top in ("under", 4), ("over", 80):
        (folder / f"{name}.json").write_text(json.dumps({"lumilang": 1, "id": name, "root": {"type": "box", "width": "fill", "height": "fill", "children": [
            {"type": "label", "id": name, "at": [4, top], "style": {"font": "body"}, "text": TEXT}]}}))
    script, picture = folder / "layers.txt", folder / "layers.png"
    script.write_text(f"load {folder / 'under.json'}\nlayer leak {folder / 'over.json'}\npatch {{}}\nshot {picture}\n")
    subprocess.run([str(BINARY), "--cycle", "1", "--script", str(script), "--size", "480x320", "--dpi", "294"],
                   check=True, capture_output=True, stdin=subprocess.DEVNULL, timeout=60)
    return ink_rows(picture, (0, 0, 480, 70)), ink_rows(picture, (0, 70, 480, 320))


def key_height(folder, dpi):
    """The rows of ink in the letter of the keyboard's `h` key, raised over a design at `dpi`."""
    document, picture = folder / "typed.json", folder / f"typed-{dpi}.png"
    document.write_text(json.dumps({"lumilang": 1, "id": "typed", "root": {"type": "col", "width": "fill", "height": "fill", "children": [
        {"type": "input", "id": "field", "width": "fill", "height": 60, "commit": "typed"}]}}))
    subprocess.run([str(BINARY), "--doc", str(document), "--size", "1280x720", "--dpi", str(dpi), "--tap", "field@100", "--tick", "1500", "--out", str(picture)],
                   check=True, capture_output=True)
    return ink_rows(picture, KEY_H[dpi])


def left_out(folder, stored):
    """The faults of an image built without the part."""
    built = subprocess.run([sys.executable, str(HERE / "render_harness" / "build.py"), "--large-text", "0"], capture_output=True, text=True)
    if built.returncode:
        return [f"render_harness --large-text 0 does not build: {built.stderr[-400:]}"]
    names = {binary: {line.split()[-1].split(".")[0] for line in subprocess.run(["nm", "--defined-only", str(binary)], capture_output=True, text=True, check=True).stdout.splitlines() if line.strip()}
             for binary in (BINARY, OFF)}
    faults = [] if "lumilang_twice" in names[BINARY] else ["the full image links no lumilang_twice: this check no longer looks at what it names"]
    faults += [f"an image without larger text links {name}" for name in LARGE if name in names[OFF]]
    return faults + ([] if drawn(folder, 294, binary=OFF) == stored else ["an image without larger text draws a host's screen larger at 294 dpi"])


def main():
    changes = [dpi for dpi in range(MEANT_FOR + 1, 421) if chosen(dpi) != chosen(dpi - 1)]
    dpis = sorted({*SAME, *changes, *(dpi - 1 for dpi in changes), DIGITS_FROM - 1, DIGITS_FROM, 294, 420})
    faults = [] if all(chosen(dpi) == chosen(MEANT_FOR) for dpi in SAME) else ["a panel under 199 dpi would change size"]
    with tempfile.TemporaryDirectory() as folder:
        folder = Path(folder)
        stored = drawn(folder, MEANT_FOR)
        if len({height for _, height in stored.values()}) != len(stored):
            sys.exit(f"test_text_sizes: two roles have one line height, so it does not tell them apart: {stored}")
        faults += [f"{dpi} dpi: a design's text changed size" for dpi in dpis if drawn(folder, dpi, own=False) != stored]
        for dpi in dpis:
            want = {**chosen(dpi), **{role: (role, 2 if dpi >= DIGITS_FROM else 1) for role in DIGITS}}
            for role, (width, height) in drawn(folder, dpi).items():
                face, times = want[role]
                if height != times * stored[face][1] or abs(width - times * stored[face][0]) > (times - 1) * len(TEXT):
                    faults.append(f"{dpi} dpi, {role}: {width}x{height}, not {times} x {face}'s {stored[face][0]}x{stored[face][1]}")
        faults += left_out(folder, stored)
        under, over = layered(folder)
        if not under or abs(over - 2 * under) > 2:
            faults.append(f"294 dpi: a design's text is {under} px high and the same in a layer over it {over}, not twice that")
        small, large = key_height(folder, 198), key_height(folder, 294)
        if not small or abs(large - 2 * small) > 2:
            faults.append(f"the keyboard's h over a design is {small} px high at 198 dpi and {large} at 294, not twice that")
    for fault in faults:
        print("FAIL", fault)
    print(f"test_text_sizes: {len(changes)} changes of size up to 420 dpi, {len(dpis)} dpis drawn, {len(faults)} wrong")
    return 1 if faults else 0


if __name__ == "__main__":
    sys.exit(main())
