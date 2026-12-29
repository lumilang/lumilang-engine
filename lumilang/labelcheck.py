#!/usr/bin/env python3
# @req DES-4
"""Names the texts of a document that a later draw covers, that lie on another text, that a mark of their own colour runs into, or whose colour is
lost against the pixels under them.

    python3 lumilang/labelcheck.py DOC... [--size 480x480] [--near] [--harness PATH]
    python3 lumilang/labelcheck.py DOC... --variants [--floor 4.5]

`--variants` draws each document at every size its renders.conf names (480x480 when it names none), with each of its state files (the German
ones aside) and in lumen-dark and lumen-light, and reports a label under `--floor` (default 3.0:1) or covered in any of them.

A line `# covers NODE: REASON` in a renders.conf names an overlap the design wants: a label inside NODE that only nodes inside NODE hide (a
tape under its reading), or a label of the page that only the open layer NODE hides (a sheet). Every other label, covered or faint, stays a finding.

One line a finding: `covered` (5 % or more of the ink hidden, with the nodes drawn after it that meet the lost pixels), `overlap` (4 pixels or more
inked by this text and another, named), `contrast` (the tenth-worst pixel under the glyphs below 3.0:1, WCAG's ratio) or `crossed` (2 % or more of
the glyphs on ground that cannot be told from the text, over or under it: a dot or a line of the text's colour); `near` adds normal-size text between
3.0 and 4.5. A label's text and a text drawn in a `shapes` group are judged alike. Exit 1 when any finding but `near` stands. Draws with the harness `python3 lumilang/render_harness/build.py --label-check` builds; a harness without the check is an error, never "no findings".
"""
import argparse
import concurrent.futures
import json
import os
import re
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
MIN_SHARED = 4        # pixels two texts both ink before they lie on each other; less is two antialiased edges meeting
LOST_PERCENT = 2      # of the glyph pixels, on ground of the text's own colour
MIN_LOST = 4          # and at least this many of them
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


def covering_rows(own, label, rows):
    """(-pixels met, row index) of the nodes drawn after row `own` (its own subtree aside) whose boxes meet the pixels the text lost, the largest first."""
    left, top, right, bottom = label["covered_box"]
    found = []
    for index, row in enumerate(rows[own + 1:], own + 1):
        walker = row.get("parent")
        while walker not in (None, own):
            walker = rows[walker].get("parent")
        if walker == own or row.get("hidden") or not row.get("w") or not row.get("h"):
            continue
        meet = max(0, min(row["x"] + row["w"] - 1, right) - max(row["x"], left) + 1) * max(0, min(row["y"] + row["h"] - 1, bottom) - max(row["y"], top) + 1)
        if meet:
            found.append((-meet, index))
    return sorted(found)


def covering_nodes(own, label, rows, limit=3):
    nodes = sorted((meet, rows[index].get("name") or rows[index].get("type"), rows[index].get("type")) for meet, index in covering_rows(own, label, rows))
    return [f"{name} ({kind})" for _, name, kind in nodes[:limit]]


def texts_under(label, labels):
    """The other texts that ink pixels `label` inks too: those whose glyph box meets the box of what it shares."""
    if label.get("shared", 0) < MIN_SHARED:
        return []
    left, top, right, bottom = label["shared_box"]
    return [other for other in labels if other is not label and other.get("shared", 0) >= MIN_SHARED
            and other["glyphs"][0] <= right and left <= other["glyphs"][2] and other["glyphs"][1] <= bottom and top <= other["glyphs"][3]]


def crossed(label):
    lost, mask = label.get("lost", 0), label.get("mask", 0)
    # half a text and more on its own colour is a text that is not there (under a page or a sheet), which `covered` and `contrast` speak for
    return lost >= MIN_LOST and LOST_PERCENT * mask <= 100 * lost < 50 * mask


def inside(index, name, rows):
    """Whether row `index` is the node `name` or in its subtree."""
    while index is not None:
        if rows[index].get("name") == name:
            return True
        index = rows[index].get("parent")
    return False


def wanted_cover(own, label, rows, covers, layers):
    """Whether a `# covers` line speaks for this overlap. A layer is in no dump row, so a page label nothing on its page meets lies under one."""
    if own is None:
        return False
    hiding = [index for _, index in covering_rows(own, label, rows)]
    if not hiding:
        return any(name in layers for name in covers)
    return any(all(inside(index, name, rows) for index in (own, *hiding)) for name in covers)


def findings(labels, rows, near=False, floor=FLOOR, covers=(), layers=()):
    """One dict a finding: kind, the node's name, its text and box, and what to say about it; `covers` and `layers` as wanted_cover() reads them."""
    found, texts, paired = [], merge_twins(labels), []
    for label in texts:
        if not label["px"]:
            continue
        own = match_row(label, rows)
        row = rows[own] if own is not None else {}
        entry = {"id": row.get("name") or "", "text": label["text"], "box": label["box"], "ratio": label["p10"], "worst": label["worst"], "fg": label["fg"]}
        if label["ink"] >= MIN_INK and label["covered"] * 100 >= COVER_PERCENT * label["ink"]:
            if wanted_cover(own, label, rows, covers, layers):
                continue
            by = covering_nodes(own, label, rows) if own is not None else []
            found.append(dict(entry, kind="covered", hidden_percent=round(100 * label["covered"] / label["ink"]), by=by))
            continue
        under = [other for other in texts_under(label, texts) if (id(other), id(label)) not in paired]   # one finding a pair, on the text drawn first
        if under:
            paired += [(id(label), id(other)) for other in under]
            found.append(dict(entry, kind="overlap", others=[other["text"] for other in under], shared=label["shared"]))
        if label["p10"] < floor:
            found.append(dict(entry, kind="contrast"))
        elif crossed(label):
            found.append(dict(entry, kind="crossed", lost_percent=round(100 * label["lost"] / label["mask"])))
        elif near and label["p10"] < NEAR_FLOOR and label["line"] * 25.4 / DPI < LARGE_LINE_MILLIMETRES and row.get("font") not in ICON_FONTS:
            found.append(dict(entry, kind="near"))
    return found


THEMES = ("lumen-dark", "lumen-light")


def declared_covers(document):
    """({node: reason} of the `# covers NODE: REASON` lines in the document's renders.conf, the ids of its layers); a line with no reason or a node the
    document does not have raises, so none outlives its overlap."""
    document = Path(document)
    conf, covers = document.with_name("renders.conf"), {}
    for line in conf.read_text().splitlines() if conf.is_file() else []:
        if line.split()[:2] != ["#", "covers"]:
            continue
        found = re.fullmatch(r"#\s+covers\s+(\S+):\s+(\S.*)", line)
        if not found:
            raise SystemExit(f"{conf}: {line!r} is not `# covers NODE: REASON`")
        covers[found[1]] = found[2]
    if not covers:
        return covers, ()
    tree = json.loads(document.read_text())
    for name in covers:
        # an instance's node is scoped: `f.spd_tape` is the node `spd_tape` of the instance `f`
        if not all(has_node(tree, part) for part in name.split(".")):
            raise SystemExit(f"{conf}: `# covers {name}` names no node of {document.name}")
    return covers, tuple(layer["id"] for layer in tree.get("layers", []) if layer.get("id"))


def has_node(value, name):
    if isinstance(value, dict):
        return value.get("id") == name or any(has_node(item, name) for item in value.values())
    return isinstance(value, list) and any(has_node(item, name) for item in value)


def variants(document):
    """(size, state file or None) for each way `document` is drawn: the sizes of its renders.conf, every state file of its name."""
    document = Path(document)
    name = document.name.replace(".lumi.json", "")
    conf = document.with_name("renders.conf")
    sizes = []
    for line in conf.read_text().splitlines() if conf.is_file() else []:
        words = line.split()
        size = words[2] if words[:2] == ["#", "size"] and len(words) > 2 else words[0] if words else ""   # `# size WxH` or a drawn row
        if re.fullmatch(r"\d+x\d+r?", size) and size not in sizes:
            sizes.append(size)
    states = sorted(path for path in document.parent.glob(f"{name}*.state.json") if not path.name.startswith(f"{name}-de"))
    return [(size, state) for size in sizes or ["480x480"] for state in states or [None]]


def measure(document, size="480x480", harness=HARNESS, state=None, theme=None):
    """(label lines, dump rows) of one document drawn at `size` (WIDTHxHEIGHT), with `state` (its own state file when None) and `theme`;
    RuntimeError when the harness cannot run the check."""
    document = Path(document)
    with tempfile.TemporaryDirectory() as scratch:
        picture, dump = Path(scratch, "frame.png"), Path(scratch, "frame.json")
        command = [str(harness), "--doc", str(libdoc.resolved_path(document, scratch)), "--size", size, "--dpi", str(DPI), "--band", "51",
                   "--out", str(picture), "--dump", str(dump), "--label-check"]
        state = state or document.with_name(document.name.replace(".lumi.json", ".state.json"))
        if Path(state).is_file():
            command += ["--state", str(state)]
        if theme:
            command += ["--theme", theme]
        ran = subprocess.run(command, capture_output=True, text=True, timeout=120, check=False)
        labels_file = Path(f"{picture}.labels.json")
        if ran.returncode or not labels_file.is_file():
            raise RuntimeError(f"{harness.name} could not run the label check on {document.name} at {size} (exit {ran.returncode}); build it with `python3 lumilang/render_harness/build.py --label-check`: "
                               + (ran.stderr or ran.stdout)[-200:].strip())
        lines = labels_file.read_text().splitlines()[1:]
        return [json.loads(line) for line in lines], json.loads(dump.read_text())["nodes"]


def check(document, size="480x480", harness=HARNESS, near=False, state=None, theme=None, floor=FLOOR):
    return findings(*measure(document, size, harness, state, theme), near, floor, *declared_covers(document))


def variant_jobs(documents):
    """(document, size, state, theme) for every way `--variants` draws `documents`."""
    return [(document, size, state, theme) for document in documents for size, state in variants(document) for theme in THEMES]


def sweep(jobs, harness=HARNESS, near=False, floor=FLOOR):
    """(job, its findings) for each of variant_jobs()'s jobs, in their order, drawn on every CPU up to 8."""
    def run(job):
        document, size, state, theme = job
        return job, check(document, size, harness, near, state, theme, floor)
    with concurrent.futures.ThreadPoolExecutor(max(1, min(8, os.cpu_count() or 1))) as pool:
        yield from pool.map(run, jobs)


def describe(finding):
    where = f"{finding['id'] or '?'} {finding['text']!r}"
    if finding["kind"] == "covered":
        return f"covered   {where}: {finding['hidden_percent']} % of its ink is hidden by {', '.join(finding['by']) or 'a later draw'}"
    if finding["kind"] == "overlap":
        return f"overlap   {where}: lies on {', '.join(repr(text) for text in finding['others'])} ({finding['shared']} pixels inked by both)"
    if finding["kind"] == "crossed":
        return f"crossed   {where}: {finding['lost_percent']} % of its glyphs are lost in a mark of its own colour"
    return f"{finding['kind']:9s} {where}: {finding['ratio'] / 100:.2f}:1 at its tenth-worst pixel (text {finding['fg']} over {finding['worst']})"


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("documents", nargs="+", help="LumiLang documents")
    parser.add_argument("--size", default="480x480", help="the panel size drawn, WIDTHxHEIGHT (default 480x480)")
    parser.add_argument("--near", action="store_true", help="also name normal-size text between 3.0:1 and 4.5:1")
    parser.add_argument("--harness", default=str(HARNESS), help="a render harness built with --label-check")
    parser.add_argument("--variants", action="store_true", help="every size of renders.conf, every state file, lumen-dark and lumen-light")
    parser.add_argument("--floor", type=float, default=FLOOR / 100, help="the ratio a label's tenth-worst pixel must reach (default 3.0)")
    options = parser.parse_args()
    floor = round(options.floor * 100)
    jobs = variant_jobs(options.documents) if options.variants else [(document, options.size, None, None) for document in options.documents]
    failed = False
    for (document, size, state, theme), found in sweep(jobs, Path(options.harness), options.near, floor):
        for finding in found:
            where = " ".join(part for part in (size, Path(state).name if state else "", theme or "") if part)
            print(f"{document} {where} {describe(finding)}")
            failed |= finding["kind"] != "near"
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
