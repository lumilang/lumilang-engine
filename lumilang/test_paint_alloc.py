#!/usr/bin/env python3
# @req UI-134
"""The paint kernel's one transient block (a horizontal ramp's four rows, width x 8 B, made once a draw and kept for the rows of its dither passes) may be refused.

    python3 lumilang/test_paint_alloc.py [--keep DIR]

Builds render_harness-lvfail (lumilang/render_harness/lvfail.c linked with --wrap=lv_malloc,--wrap=lv_free), then at 480x480 and
1280x720 renders a horizontal ramp whose height a state array steps through 32 values, in 4-line bands (thousands of draws):
FAIL_REFUSED the block's size is refused every time: the final picture is the PNG of the normal run (the exact
per-pixel path), and the number refused equals the number of blocks the normal run asked for; FREED every block asked for is
given back by the end (live 0), and the run asked for at least 1000.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "render_harness"))
import build  # noqa: E402

EXE = HERE / "render_harness" / "build" / "render_harness-lvfail"
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def make():
    link = build.harness.link
    build.harness.link = lambda objects, exe, extra=(): link(objects, exe, extra=list(extra) + ["-Wl,--wrap=lv_malloc,--wrap=lv_free"])
    build.main(variant="-lvfail", extra_srcs=[HERE / "render_harness" / "lvfail.c"])
    build.harness.link = link


def document(path):
    box = {"type": "box", "at": [50, 50], "width": "100%", "height": "{(40 + v)*1%}",
           "style": {"background-color": "#102040", "gradient-to": "#a0c0ff", "gradient-direction": "to-right", "fill-dither": True}}
    path.write_text(json.dumps({"lumilang": 1, "id": "alloc", "root": {"type": "box", "width": "fill", "height": "fill",
                                "style": {"background-color": "#04060b"}, "children": [box]}}))


def run(doc, state, size, dpi, out, env):
    done = subprocess.run([str(EXE), "--doc", str(doc), "--size", size, "--dpi", str(dpi), "--band", "4", "--state", str(state), "--step-ms", "50",
                           "--out", str(out)], capture_output=True, text=True, env={**os.environ, **env, "LUMILANG_THEME": "lumen-dark"})
    if done.returncode:
        fail(f"{size}: render_harness exited {done.returncode}")
    line = [part for part in done.stderr.splitlines() if part.startswith("@@LVFAIL")]
    counts = dict(item.split("=") for item in line[-1].split()[1:]) if line else {}
    return {key: int(value) for key, value in counts.items()}


def check(size, dpi, keep):
    width = int(size.split("x")[0])
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        doc, state = scratch / "d.lumi.json", scratch / "s.json"
        document(doc)
        state.write_text(json.dumps([{"v": step * 2} for step in range(32)]))
        block = width * 8   # four rows of width x 2 B
        normal = scratch / "normal.png"
        refused = scratch / "refused.png"
        a = run(doc, state, size, dpi, normal, {"LUMILANG_TEST_LV_WATCH_SIZE": str(block)})
        b = run(doc, state, size, dpi, refused, {"LUMILANG_TEST_LV_FAIL_SIZE": str(block)})
        print(f"{size}: normal asked {a.get('asked')} given back all: live {a.get('live')}; refused run failed {b.get('failed')}")
        if not a.get("asked", 0) >= 1000:
            fail(f"{size}: the run asked for {a.get('asked')} blocks of {block} B, under 1000")
        if a.get("live") != 0:
            fail(f"{size}: {a.get('live')} blocks of {block} B still held at exit")
        if b.get("failed") != a.get("asked"):
            fail(f"{size}: {b.get('failed')} refused against {a.get('asked')} asked: the refusal did not meet the kernel's block alone")
        if not normal.exists() or not refused.exists() or normal.read_bytes() != refused.read_bytes():
            fail(f"{size}: the picture with the block refused is not the normal picture")
        if keep:
            (Path(keep) / f"alloc-{size}.png").write_bytes(refused.read_bytes())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--keep")
    ap.add_argument("--no-build", action="store_true")
    args = ap.parse_args()
    if not args.no_build:
        make()
    check("480x480", 150, args.keep)
    check("1280x720", 294, args.keep)
    print("test_paint_alloc:", "FAIL" if FAILS else "ok")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
