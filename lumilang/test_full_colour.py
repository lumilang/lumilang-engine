#!/usr/bin/env python3
# @req CAP-11
"""A 24-bit and a 32-bit frame draw what the 16-bit frame draws, so LVGL's RGB888 blend code and LumiLang's kernels are not lost while no shipped image is 24-bit.

    python3 lumilang/test_full_colour.py [--set band,probe,all] [--depths 24,32] [--jobs 2] [--only TEXT] [--update] [--report]
    python3 lumilang/test_full_colour.py selftest
    python3 lumilang/test_full_colour.py paths

Builds nothing: run `python3 lumilang/render_harness/build.py` and `... build.py --depth 24` (and `--depth 32`) first.
Each document of the set is drawn at 480x480 by the 16-bit harness and by each full-colour twin; per document and depth:
the tree dump equals the 16-bit one, the frame quantised to RGB565 (truncating, as LVGL's own conversion does) is within
TOLERANCE_CODES of it (STACKED_CODES for a document named there), and the frame's hash equals lumilang/full_colour_golden.json's. A document the 16-bit harness refuses must be
refused at every depth. The set must also draw a pixel off the RGB565 lattice at each depth, which a frame drawn without the
depth switch never does.
`--set` names sets joined by commas: `band` is lvbase's fixed band (EMPTY left out), `probe` the documents the golden names under
`probe`, `all` every tracked document; `--update` rewrites the golden from this run (a reviewer reads the diff); `--report` prints each deviation.
`paths` prints the path prefixes whose change moves a golden hash (each golden document's stem, its state file included, and
lumilang/lib/), for CI's ci_when.py; a document outside the golden has no hash to move.
"""
import argparse
import concurrent.futures
import hashlib
import importlib.util
import json
import subprocess
import sys
import struct
import tempfile
import zlib
from pathlib import Path

ROOT = Path(__file__).absolute().parent.parent
sys.path.insert(0, str(ROOT / "lumilang"))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "host" / "render"))   # the engine's, also through the link
import libdoc  # noqa: E402  a `use` of lumilang/lib/ inlined, as every renderer caller does (FMT-5)
from render_test_util import png_rgb  # noqa: E402

BUILD = ROOT / "lumilang" / "render_harness" / "build"
GOLDEN = ROOT / "lumilang" / "full_colour_golden.json"
SIZE = (480, 480)
FIXED = ["--dpi", "150", "--band", "51"]
TOLERANCE_CODES = 5   # RGB565 codes a quantised channel may sit from the 16-bit frame's: the RGB565 fill floors each translucent mix, up to a code a layer, and parking_tennis's ball stacks five
STACKED_CODES = {"panel/test/hostile_corpus/s_wide.lumi.json": 12}   # 4,000 labels on one spot: the same floor, once a label
CODE_SHIFT = (3, 2, 3)   # a channel's RGB565 code is its 8-bit value shifted right by this
ON_LATTICE5 = bytes(value in {(code << 3) | (code >> 2) for code in range(32)} for value in range(256))   # 5 and 6 bits widened by repeating their top bits
ON_LATTICE6 = bytes(value in {(code << 2) | (code >> 4) for code in range(64)} for value in range(256))


def load_module(path):
    specification = importlib.util.spec_from_file_location(path.stem, path)
    module = importlib.util.module_from_spec(specification)
    specification.loader.exec_module(module)
    return module


def binary_of(depth):
    return BUILD / ("render_harness" if depth == 16 else f"render_harness_{depth}")


def documents():
    """The tracked documents corpus_parity draws, as lvbase's fixed band samples them: (all, band without EMPTY)."""
    tools = ROOT / "tools"
    parity, base = load_module(tools / "corpus_parity.py"), load_module(tools / "lvbase.py")
    every = parity.documents(ROOT, None)
    return every, [name for name in base.band_documents(every)[0] if name != "EMPTY"]


def draw(binary, name, resolved, directory):
    """(frame RGB bytes, dump rows, None) of one render, or (None, None, why) when the harness refused it."""
    stem = Path(directory) / Path(binary).name / name.replace("/", "__").removesuffix(".lumi.json")
    stem.parent.mkdir(parents=True, exist_ok=True)
    picture, dump = Path(f"{stem}.png"), Path(f"{stem}.json")   # not with_suffix: a document name holds dots
    command = [str(binary), "--doc", str(resolved), "--size", "x".join(map(str, SIZE)), "--shape", "rect", *FIXED,
               "--out", str(picture), "--dump", str(dump)]
    state = (ROOT / name).with_name(Path(name).name.replace(".lumi.json", ".state.json"))
    if state.is_file():
        command += ["--state", str(state)]
    ran = subprocess.run(command, capture_output=True, text=True, timeout=120, cwd=ROOT)
    if ran.returncode or not picture.is_file():
        return None, None, f"exit {ran.returncode}: {(ran.stdout + ran.stderr)[-160:].strip()}"
    try:
        nodes = json.loads(dump.read_text()).get("nodes")
    except ValueError:   # a document whose dump is not one JSON value, as corpus_parity reads it: no rows
        nodes = None
    try:
        return png_rgb(picture, *SIZE), nodes, None
    except (zlib.error, AssertionError, struct.error, SystemExit) as why:   # a picture of another size, or cut short
        return None, None, f"unreadable picture: {why}"


def codes(frame):
    """The three channels of an RGB frame as RGB565 codes, one bytes object each."""
    return [bytes(frame[channel::3]).translate(bytes(value >> shift for value in range(256)))
            for channel, shift in enumerate(CODE_SHIFT)]


def distance(frame, reference):
    """(share of pixels whose quantised colour differs from reference's, the largest code difference of a channel)."""
    ours, theirs = codes(frame), codes(reference)
    if ours == theirs:
        return 0.0, 0
    differing, largest = 0, 0
    for pixel, other in zip(zip(*ours), zip(*theirs)):
        gaps = [abs(left - right) for left, right in zip(pixel, other)]
        differing += any(gaps)
        largest = max(largest, *gaps)
    return differing / (len(frame) // 3), largest


def off_lattice(frame):
    """How many pixels of the frame are not an RGB565 colour widened to 8 bits: a 16-bit draw has none."""
    return sum(1 for red, green, blue in zip(frame[0::3], frame[1::3], frame[2::3])
               if not (ON_LATTICE5[red] and ON_LATTICE6[green] and ON_LATTICE5[blue]))


def check_document(name, depths, directory, binaries):
    """{depth: row} for one document: how it drew at 16 bits and at each depth in `depths`."""
    resolved_directory = Path(directory) / "resolved" / name.replace("/", "__")
    resolved_directory.mkdir(parents=True, exist_ok=True)
    resolved = libdoc.resolved_path(ROOT / name, resolved_directory)
    reference = draw(binaries[16], name, resolved, directory)
    rows = {}
    for depth in depths:
        frame, nodes, why = draw(binaries[depth], name, resolved, directory)
        row = {"drew": why is None}
        if reference[2] and why:
            row["drew"] = None   # refused alike: the document, not the depth
        elif why or reference[2]:
            row["why"] = why or "refused at 16 bits only"
        else:
            share, largest = distance(frame, reference[0])
            row.update(hash=hashlib.sha256(frame).hexdigest()[:16], share=round(share, 5), largest=largest,
                       tree=nodes == reference[1], off=off_lattice(frame))
        rows[depth] = row
    return rows


def verdict(row, golden_hash, tolerance=TOLERANCE_CODES):
    """The problems of one document at one depth: [] when it draws as the golden holds it."""
    if row["drew"] is None:
        return []
    if not row["drew"] or "why" in row:
        return [row.get("why", "did not draw")]
    problems = [] if row["tree"] else ["tree dump differs from the 16-bit one"]
    if row["largest"] > tolerance:
        problems.append(f"{row['share']:.2%} of pixels off by up to {row['largest']} code(s), over {tolerance}")
    if golden_hash and golden_hash != row["hash"]:
        problems.append(f"frame hash {row['hash']} is not the golden's {golden_hash}")
    return problems


def run(documents_named, depths, jobs, binaries, golden):
    """(problems [(document, depth, text)], rows {document: {depth: row}}, pixels off the lattice per depth)."""
    with tempfile.TemporaryDirectory() as directory:
        with concurrent.futures.ThreadPoolExecutor(jobs) as pool:
            done = list(pool.map(lambda name: check_document(name, depths, directory, binaries), documents_named))
    rows = dict(zip(documents_named, done))
    problems = [(name, depth, text) for name, by_depth in rows.items() for depth, row in by_depth.items()
                for text in verdict(row, golden["documents"].get(name, {}).get(str(depth)), STACKED_CODES.get(name, TOLERANCE_CODES))]
    return problems, rows, {depth: sum(by_depth[depth].get("off", 0) for by_depth in rows.values()) for depth in depths}


def check(arguments, binaries=None, names=None):
    golden = json.loads(GOLDEN.read_text()) if GOLDEN.is_file() else {"documents": {}, "probe": []}
    every, band = documents()
    sets = {"band": band, "probe": golden["probe"], "all": every}
    chosen = names or [name for kind in arguments.set.split(",") for name in sets[kind] if not arguments.only or arguments.only in name]
    chosen = list(dict.fromkeys(chosen))
    binaries = binaries or {depth: binary_of(depth) for depth in (16, *arguments.depths)}
    missing = [str(path) for path in binaries.values() if not Path(path).is_file()]
    if missing:
        sys.exit("test_full_colour: not built: " + ", ".join(missing) + "\n  python3 lumilang/render_harness/build.py --depth 24")
    problems, rows, off = run(chosen, arguments.depths, arguments.jobs, binaries, golden)
    problems += [("(set)", depth, "no pixel off the RGB565 lattice: this is not a full-colour frame") for depth, count in off.items() if not count]
    if arguments.update:
        update(golden, rows)
    return problems, rows, off


def update(golden, rows):
    """The golden with this run's frame hashes, one document a line so two changes merge clean."""
    for name, by_depth in rows.items():
        hashes = {str(depth): row["hash"] for depth, row in by_depth.items() if "hash" in row}
        golden["documents"].pop(name, None)
        if hashes:
            golden["documents"][name] = hashes
    lines = [f"  {json.dumps(name)}: {json.dumps(golden['documents'][name])}" for name in sorted(golden["documents"])]
    probe = [f"  {json.dumps(name)}" for name in golden["probe"]]
    GOLDEN.write_text('{\n "documents": {\n' + ",\n".join(lines) + '\n },\n "probe": [\n' + ",\n".join(probe) + "\n ]\n}\n")


def selftest():
    """The wrong frame must fail: the 16-bit harness standing in for the 24-bit one is drawn without the depth switch."""
    golden = json.loads(GOLDEN.read_text())
    names = sorted(golden["documents"])[:12]
    arguments = argparse.Namespace(set="band", depths=[24], jobs=2, only=None, update=False)
    wrong = {16: binary_of(16), 24: binary_of(16)}
    problems, _, off = check(arguments, wrong, names)
    caught = {text.split(" ")[0] for _, _, text in problems}
    cases = [("a 24-bit frame drawn without the switch has no pixel off the lattice", off[24] == 0 and "no" in caught),
             ("...and its hash is not the golden's", "frame" in caught)]
    bad = [name for name, ok in cases if not ok]
    for name in bad:
        print(f"BAD {name}")
    print(f"test_full_colour selftest: {len(cases) - len(bad)}/{len(cases)} ok")
    return 1 if bad else 0


def golden_paths():
    """The path prefixes a golden hash reads besides the renderer: each document's stem and lumilang/lib/."""
    golden = json.loads(GOLDEN.read_text())
    return ["lumilang/lib/"] + sorted(name.removesuffix(".lumi.json") + "." for name in golden["documents"])


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("command", nargs="?", choices=("selftest", "paths"))
    parser.add_argument("--set", default="band,probe")
    parser.add_argument("--depths", type=lambda text: [int(depth) for depth in text.split(",")], default=[24, 32])
    parser.add_argument("--jobs", type=int, default=2)
    parser.add_argument("--only", help="draw only the documents with this text in their path")
    parser.add_argument("--update", action="store_true")
    parser.add_argument("--report", action="store_true")
    arguments = parser.parse_args()
    if arguments.command == "selftest":
        return selftest()
    if arguments.command == "paths":
        print(" ".join(golden_paths()))
        return 0
    problems, rows, off = check(arguments)
    if arguments.report:
        for name, by_depth in rows.items():
            print(name, json.dumps(by_depth))
    for name, depth, text in problems:
        print(f"FAIL {name} at {depth} bits: {text}")
    print(f"test_full_colour: {'FAIL' if problems else 'ok'}: {len(rows)} documents at {arguments.depths} bits, "
          f"pixels off the RGB565 lattice {off}")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
