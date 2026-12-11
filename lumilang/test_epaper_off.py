#!/usr/bin/env python3
# @req UI-96
"""An image built for colour glass alone (LUMILANG_EPAPER 0, PANEL_EPAPER=0) links nothing only e-paper draws and draws colour as
the full image does.

    python3 lumilang/test_epaper_off.py [--keep DIR]

LINK: render_harness-epaper0 builds and links no 1-bit face and none of the grey, mono or palette derivation, which the full
render_harness carries. SAME: the representative examples render to the same bytes in both. COLOUR: a grey, mono or palette
display asked of it derives colour, the same bytes as no display asked. Needs `python3 lumilang/render_harness/build.py`.
"""
import argparse
import json
import re
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
BUILD = HERE / "render_harness" / "build"
FULL = BUILD / "render_harness"
OFF = BUILD / "render_harness-epaper0"
EXAMPLES = HERE / "examples"
# Linked by the full image; none of them by one without e-paper.
FACES = [f"mono_d_{face}" for face in ("display_64", "numeral_32", "title_22", "body_18", "label_14", "caption_12")]
DERIVATION = ["derive_grey", "derive_mono", "derive_palette", "snap_grey4", "snap_mono", "snap_palette"]
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def symbols(binary):
    run = subprocess.run(["nm", "--defined-only", str(binary)], capture_output=True, text=True, check=True)
    return {line.split()[-1] for line in run.stdout.splitlines() if line.strip()}


def link():
    full, off = symbols(FULL), symbols(OFF)
    for name in FACES:
        if name not in full:
            fail(f"the full render_harness does not link {name}: this check no longer looks at what it names")
    linked = sorted(name for name in FACES + DERIVATION if name in off)
    if linked:
        fail(f"render_harness-epaper0 links e-paper parts: {', '.join(linked)}")


def size_of(example):
    renders = EXAMPLES / example / "renders.conf"
    found = re.search(r"#\s*size\s+(\d+x\d+)", renders.read_text()) if renders.exists() else None
    return found.group(1) if found else "320x240"


def render(binary, doc, size, out, display=None):
    theme = ["--theme-display", display] if display else []
    run = subprocess.run([str(binary), "--doc", str(doc), "--size", size, "--dpi", "150", "--out", str(out), *theme],
                         capture_output=True, text=True)
    if run.returncode:
        fail(f"{out.stem}: {binary.name} exit {run.returncode}: {run.stderr[-300:]}")
        return b""
    return out.read_bytes()


def same(scratch):
    examples = json.loads((EXAMPLES / "representative.json").read_text())["examples"]
    for example in examples:
        doc, size = EXAMPLES / example / f"{example}.lumi.json", size_of(example)
        full = render(FULL, doc, size, scratch / f"{example}-full.png")
        off = render(OFF, doc, size, scratch / f"{example}-off.png")
        if full != off:
            fail(f"{example}: render_harness-epaper0 draws it differently from the full image")
    doc, size = EXAMPLES / examples[0] / f"{examples[0]}.lumi.json", size_of(examples[0])
    colour = render(OFF, doc, size, scratch / "colour.png")
    for display in ("grey", "mono", "palette"):
        if render(FULL, doc, size, scratch / f"full-{display}.png", display) == colour:
            fail(f"the full image draws {display} as colour: this check no longer looks at a display class")
        if render(OFF, doc, size, scratch / f"off-{display}.png", display) != colour:
            fail(f"render_harness-epaper0 draws a {display} display other than as colour")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--keep")
    args = parser.parse_args()
    if not FULL.exists():
        sys.exit(f"{FULL} is not built: python3 lumilang/render_harness/build.py")
    built = subprocess.run([sys.executable, str(HERE / "render_harness" / "build.py"), "--epaper", "0"], capture_output=True, text=True)
    if built.returncode or not OFF.exists():
        fail(f"render_harness --epaper 0 does not build:\n{built.stderr[-400:]}")
    else:
        link()
        with tempfile.TemporaryDirectory() as scratch:
            scratch = Path(args.keep or scratch)
            scratch.mkdir(exist_ok=True)
            same(scratch)
    print("test_epaper_off:", "FAILED" if FAILS else "ok")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
