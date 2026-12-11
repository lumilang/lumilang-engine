#!/usr/bin/env python3
# @req CAP-1
"""A `%` size LVGL cannot hold (fractional or an expression's) and `at` are charged at least the pool they take: each
case built beside the same document without it, the charge's difference never below the pool's, at one copy and at
sixteen. With a 32 KB pool and 16 KB of LumiLang's heap, where a records build keeps its rows, rows of them are refused,
never halted in LV_ASSERT_MALLOC, and fractional rows fit as many as whole ones. 64-bit render_harness: a row takes
128 B of heap, so 16 KB of room binds at 126 rows, under the 200 the walk stops at; esp32c3's figures are
benchmarks/object-record.yml.
Needs lumilang/render_harness/build/render_harness (build.py)."""
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path
sys.path.insert(0, str(Path(__file__).absolute().parents[1] / "tools"))
from lumilangvalues import calc  # noqa: E402

HERE = Path(__file__).absolute().parent
HARNESS = HERE / "render_harness" / "build" / "render_harness"
POOL = "32768"
ROOM = "16384"   # --heap: LumiLang's heap above its reserve, where the records are
REFUSED = 3   # ESP_ERR_NO_MEM, render_harness's exit for a refused document
KINDS = ("box", "row", "label", "button", "toggle", "input")
WHOLE = {"width": "50%", "height": "50%"}
PLACED = {"width": 20, "height": 20}
FEATURES = {   # name: (with it, the same without it)
    "one fractional axis": ({"width": "50.5%", "height": "50%"}, WHOLE),
    "two fractional axes": ({"width": "50.5%", "height": "50.5%"}, WHOLE),
    "a bound percent": ({"width": calc("50.5%"), "height": "50%"}, WHOLE),
    "two bound percents": ({"width": calc("50.5%"), "height": calc("50%")}, WHOLE),
    "at": (dict(PLACED, at=[25, 75]), PLACED),
}


def widget(kind, keys, index):
    node = {"type": kind, "id": f"w{index}", **keys}
    return dict(node, text="x") if kind == "label" else node


def document(children, holder="box", **top):
    """`children` in one box that does not hug them, beside `top`."""
    box = {"type": holder, "id": "holder", "width": "fill", "height": "fill", "children": children}
    return {"lumilang": 1, "id": "held_budget", **top, "root": {"type": "col", "width": "fill", "height": "fill", "children": [box]}}


def copies(kind, keys, count):
    return [widget(kind, keys, index) for index in range(count)]


def run(doc, folder, *flags):
    path = Path(folder) / "doc.json"
    path.write_text(json.dumps(doc))
    return subprocess.run([str(HARNESS), "--doc", str(path), "--size", "320x240", "--dpi", "160", "--shape", "rect",
                           *flags, "--out", str(Path(folder) / "out.png")], capture_output=True, text=True, timeout=120)


def pool(doc, folder):
    """The pool the build keeps, before a draw, and what the budget charged it."""
    result = run(doc, folder, "--counters")
    line = next((line for line in result.stderr.splitlines() if line.startswith("@@COUNTERS ")), None)
    built = run(doc, folder, "--cycle", "1")
    kept = re.search(r"cycle=1 stage=doc0 lv_used=(\d+)", built.stdout)
    if result.returncode or not line or built.returncode or not kept:
        sys.exit(f"FAIL exit {result.returncode}/{built.returncode}, no counters or no build:\n{result.stderr[-600:]}")
    return int(kept.group(1)), json.loads(line[len("@@COUNTERS "):])["pool_estimate"]


def cases():
    """(name, document with it, document without it) for every kind and feature, then each way a size reaches a node."""
    for name, (with_it, without) in FEATURES.items():
        for kind in KINDS:
            for count in (1, 16):
                yield f"{kind} x{count}, {name}", document(copies(kind, with_it, count)), document(copies(kind, without, count))
    held, whole = FEATURES["two fractional axes"]
    cell = {"cell": {"root": {"type": "box", "children": [{"type": "box", "id": "inner", "width": "fill"}]}}}
    placed_component = {"dot": {"root": {"type": "box", **PLACED, "at": [25, 75]}}}
    for count in (1, 16):
        yield f"repeat x{count}", document(repeated(held, count)), document(repeated(whole, count))
        yield f"class x{count}", document(copies("box", {"class": "share"}, count), classes={"share": held}), \
            document(copies("box", {"class": "share"}, count), classes={"share": whole})
        yield f"when x{count}", document(copies("box", dict(whole, when={"compact": held}), count)), document(copies("box", whole, count))
        yield f"component x{count}", document(instances(held, count), components=cell), document(instances(whole, count), components=cell)
        yield f"placed instance x{count}", document(instances(dict(PLACED, at=[25, 75]), count), components=cell), \
            document(instances(PLACED, count), components=cell)
        yield f"hugging row x{count}", document(copies("box", held, count), holder="row"), document(copies("box", whole, count), holder="row")
        yield f"placed component x{count}", document([{"type": "dot", "id": f"d{index}"} for index in range(count)], components=placed_component), \
            document(copies("box", PLACED, count))


def repeated(keys, count):
    return [{"type": "repeat", "count": count, "children": [{"type": "box", **keys}]}]


def instances(keys, count):
    return [{"type": "cell", "id": f"c{index}", **keys} for index in range(count)]


def charged_enough(folder):
    """Every case: what the budget adds for the feature is at least what the pool keeps for it."""
    under = []
    for name, with_it, without in cases():
        (built, charged), (built_before, charged_before) = pool(with_it, folder), pool(without, folder)
        if charged - charged_before < built - built_before:
            under.append(f"{name}: pool +{built - built_before} B, charged +{charged - charged_before} B")
    if under:
        sys.exit("FAIL under-charged, a board would halt in LV_ASSERT_MALLOC:\n  " + "\n  ".join(under))


def built(doc, folder):
    """True for a build, False for a refusal; anything else, an assert above all, stops the test."""
    result = run(doc, folder, "--pool", POOL, "--heap", ROOM, "--verdict")
    if result.returncode not in (0, REFUSED):
        sys.exit(f"FAIL exit {result.returncode}, neither a build nor a refusal:\n{result.stderr[-600:]}")
    return result.returncode == 0


def limit(keys, folder, **top):
    """The most rows that build, walking up one at a time past the point the pool must refuse."""
    count = 1
    while built(document([{"type": "row", "id": f"r{index}", **keys} for index in range(count + 1)], **top), folder):
        count += 1
        if count > 200:
            sys.exit("FAIL 200 rows built: neither the pool held by --pool nor the heap held by --heap bound")
    return count


def cycled(folder):
    """Rebuilt many times, a document's records are reused, not stacked: the heap settles."""
    result = run(document(copies("row", FEATURES["two fractional axes"][0], 40)), folder, "--cycle", "40")
    used = dict(re.findall(r"cycle=(\d+) stage=clear .*libc_used=(\d+)", result.stdout + result.stderr))
    if result.returncode or not used or used.get("20") != used.get("40"):
        sys.exit(f"FAIL cycled {result.returncode}: heap at cycle 20 {used.get('20')}, at cycle 40 {used.get('40')}\n{result.stderr[-400:]}")


def main():
    with tempfile.TemporaryDirectory() as folder:
        charged_enough(folder)
        whole = limit(WHOLE, folder)
        fractional = limit(FEATURES["two fractional axes"][0], folder)
        print(f"rows at a {POOL} B pool and {ROOM} B of heap: whole percents {whole}, fractional {fractional}")
        if fractional < whole - 1:
            sys.exit("FAIL fractional rows are refused before whole ones: charged for pool they do not take")
        limit(FEATURES["two bound percents"][0], folder)   # refused, not asserting
        limit(FEATURES["at"][0], folder)
        cycled(folder)
    print("held sizes and at budget: ok")


if __name__ == "__main__":
    main()
