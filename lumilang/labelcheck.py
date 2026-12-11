#!/usr/bin/env python3
# @req DES-4
"""Names the labels of a document that a later draw covers, or whose colour is lost against the pixels under them.

    python3 lumilang/labelcheck.py DOC... [--size 480x480] [--near] [--harness PATH]

One line a finding: `covered` (5 % or more of the ink hidden, with the nodes drawn after it that meet the lost pixels) or `contrast` (the tenth-worst
pixel under the glyphs below 3.0:1, WCAG's ratio); `near` adds normal-size text between 3.0 and 4.5. Exit 1 when any covered or contrast finding
stands. Draws with the harness `python3 lumilang/render_harness/build.py --label-check` builds; a harness without the check is an error, never "no findings".
"""
import argparse
import json
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE))
import libdoc  # noqa: E402  a `use` of lumilang/lib/ inlined, as every renderer caller does (FMT-5)

HARNESS = HERE / "render_harness" / "build" / "render_harness-labels"
DPI = 150
FLOOR = 300           # hundredths: the tenth-worst pixel under this is reported
NEAR_FLOOR = 450      # normal-size text between FLOOR and this is counted when asked
LARGE_LINE_MILLIMETRES = 6.0   # a line box this tall at the render's dpi is large text, which has no near band
COVER_PERCENT = 5     # of the ink pixels
MIN_INK = 20          # ink pixels needed before a cover share means anything
ICON_FONTS = ("icon", "icon-fill")


def merge_twins(labels):
    """The same words drawn again within 3 px (an engraving's shadow or highlight) are one text; the copy with the better contrast stands for it."""
    kept = []
    for label in labels:
        twin = next((other for other in kept if other["text"] == label["text"] and abs(other["glyphs"][0] - label["glyphs"][0]) <= 3
                     and abs(other["glyphs"][1] - label["glyphs"][1]) <= 3), None)
        if twin is None:
            kept.append(label)
        elif label["p10"] > twin["p10"]:
            kept[kept.index(twin)] = label
    return kept


def match_row(label, rows):
    """The dump row of the node that drew this text: the largest visible row holding its box, one starting with its words first."""
    left, top, right, bottom = label["box"]
    words = label["text"].rstrip(".")[:8]
    best, best_key = None, None
    for index, row in enumerate(rows):
        if row.get("hidden") or row.get("w", 0) <= 0 or row.get("h", 0) <= 0:
            continue
        if left < row["x"] - 3 or top < row["y"] - 3 or right > row["x"] + row["w"] + 3 or bottom > row["y"] + row["h"] + 3:
            continue
        key = (bool(words) and (row.get("text") or "").startswith(words), -(row["w"] * row["h"]), index)
        if best_key is None or key > best_key:
            best, best_key = index, key
    return best


def covering_nodes(own, label, rows, limit=3):
    """The nodes drawn after row `own` (its own subtree aside) whose boxes meet the pixels the text lost, the largest meeting first."""
    left, top, right, bottom = label["covered_box"]
    found = []
    for row in rows[own + 1:]:
        walker = row.get("parent")
        while walker not in (None, own):
            walker = rows[walker].get("parent")
        if walker == own or row.get("hidden") or not row.get("w") or not row.get("h"):
            continue
        meet = max(0, min(row["x"] + row["w"] - 1, right) - max(row["x"], left) + 1) * max(0, min(row["y"] + row["h"] - 1, bottom) - max(row["y"], top) + 1)
        if meet:
            found.append((-meet, row.get("name") or row.get("type"), row.get("type")))
    return [f"{name} ({kind})" for _, name, kind in sorted(found)[:limit]]


def findings(labels, rows, near=False):
    """One dict a finding: kind, the node's name, its text and box, and what to say about it."""
    found = []
    for label in merge_twins(labels):
        if not label["px"]:
            continue
        own = match_row(label, rows)
        row = rows[own] if own is not None else {}
        entry = {"id": row.get("name") or "", "text": label["text"], "box": label["box"], "ratio": label["p10"], "worst": label["worst"], "fg": label["fg"]}
        if label["ink"] >= MIN_INK and label["covered"] * 100 >= COVER_PERCENT * label["ink"]:
            by = covering_nodes(own, label, rows) if own is not None else []
            found.append(dict(entry, kind="covered", hidden_percent=round(100 * label["covered"] / label["ink"]), by=by))
        elif label["p10"] < FLOOR:
            found.append(dict(entry, kind="contrast"))
        elif near and label["p10"] < NEAR_FLOOR and label["line"] * 25.4 / DPI < LARGE_LINE_MILLIMETRES and row.get("font") not in ICON_FONTS:
            found.append(dict(entry, kind="near"))
    return found


def measure(document, size="480x480", harness=HARNESS):
    """(label lines, dump rows) of one document drawn at `size` (WIDTHxHEIGHT); RuntimeError when the harness cannot run the check."""
    document = Path(document)
    with tempfile.TemporaryDirectory() as scratch:
        picture, dump = Path(scratch, "frame.png"), Path(scratch, "frame.json")
        command = [str(harness), "--doc", str(libdoc.resolved_path(document, scratch)), "--size", size, "--dpi", str(DPI), "--band", "51",
                   "--out", str(picture), "--dump", str(dump), "--label-check"]
        state = document.with_name(document.name.replace(".lumi.json", ".state.json"))
        if state.is_file():
            command += ["--state", str(state)]
        ran = subprocess.run(command, capture_output=True, text=True, timeout=120, check=False)
        labels_file = Path(f"{picture}.labels.json")
        if ran.returncode or not labels_file.is_file():
            raise RuntimeError(f"{harness.name} could not run the label check on {document.name} at {size} (exit {ran.returncode}); build it with `python3 lumilang/render_harness/build.py --label-check`: "
                               + (ran.stderr or ran.stdout)[-200:].strip())
        lines = labels_file.read_text().splitlines()[1:]
        return [json.loads(line) for line in lines], json.loads(dump.read_text())["nodes"]


def check(document, size="480x480", harness=HARNESS, near=False):
    return findings(*measure(document, size, harness), near)


def describe(finding):
    where = f"{finding['id'] or '?'} {finding['text']!r}"
    if finding["kind"] == "covered":
        return f"covered   {where}: {finding['hidden_percent']} % of its ink is hidden by {', '.join(finding['by']) or 'a later draw'}"
    return f"{finding['kind']:9s} {where}: {finding['ratio'] / 100:.2f}:1 at its tenth-worst pixel (text {finding['fg']} over {finding['worst']})"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("documents", nargs="+", help="LumiLang documents")
    parser.add_argument("--size", default="480x480", help="the panel size drawn, WIDTHxHEIGHT (default 480x480)")
    parser.add_argument("--near", action="store_true", help="also name normal-size text between 3.0:1 and 4.5:1")
    parser.add_argument("--harness", default=str(HARNESS), help="a render harness built with --label-check")
    options = parser.parse_args()
    failed = False
    for document in options.documents:
        for finding in check(document, options.size, Path(options.harness), options.near):
            print(f"{document} {options.size} {describe(finding)}")
            failed |= finding["kind"] != "near"
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
