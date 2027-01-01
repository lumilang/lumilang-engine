#!/usr/bin/env python3
# @req UI-134
"""The paint kernel's transient blocks may be refused: a horizontal ramp's four rows (width x 8 B, made once a draw and kept for the rows of its
dither passes) and a grain's noise plane with the colours of its tails (3 << bits B, bits = 9 to 11 by the box's width).

    python3 lumilang/test_paint_alloc.py [--keep DIR]

Builds render_harness-lvfail (lumilang/render_harness/lvfail.c linked with --wrap=lv_malloc,--wrap=lv_free), then at 480x480 and
1280x720 renders a horizontal ramp whose height a state array steps through 32 values, in 4-line bands (thousands of draws):
FAIL_REFUSED the block's size is refused every time: the final picture is the PNG of the normal run (the exact
per-pixel path), and the number refused equals the number of blocks the normal run asked for; FREED every block asked for is
given back by the end (live 0), and the run asked for at least 1000 (the plane's run, 100).
BAR a bar's or slider's fill that its track's round end cuts is the same picture when the pool holds only a few of its rows at a
time, and is drawn, without the cut, when the pool holds none. When the room ends within a fill, the rows drawn by then are the cut
fill's and the rest the uncut one's, none drawn twice.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).absolute().parent
sys.path.insert(0, str(HERE / "render_harness"))
import build  # noqa: E402
import pngread  # noqa: E402

EXE = HERE / "render_harness" / "build" / "render_harness-lvfail"
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


def make():
    link = build.harness.link
    build.harness.link = lambda objects, exe, extra=(): link(objects, exe, extra=list(extra) + ["-Wl,--wrap=lv_malloc,--wrap=lv_free,--wrap=lv_mem_monitor"])
    build.main(variant="-lvfail", extra_srcs=[HERE / "render_harness" / "lvfail.c"])
    build.harness.link = link


def document(path):
    box = {"type": "box", "at": [50, 50], "width": "100%", "height": "{(40 + v)*1%}",
           "style": {"background-color": "#102040", "gradient-to": "#a0c0ff", "gradient-direction": "to-right", "fill-dither": True}}
    path.write_text(json.dumps({"lumilang": 1, "id": "alloc", "root": {"type": "box", "width": "fill", "height": "fill",
                                "style": {"background-color": "#04060b"}, "children": [box]}}))


def grain_document(path):
    """A flat fill and a radial fill with grain, both as wide as the page: each draw of a band takes a plane."""
    flat = {"type": "box", "at": [0, 0], "width": "100%", "height": "{(20 + v)*1%}",
            "style": {"background-color": "#102040", "fill-grain": 3, "fill-dither": True, "fill-seed": 5}}
    radial = {"type": "box", "at": [0, "{(40 + v)*1%}"], "width": "100%", "height": "{(30 + v)*1%}",
              "style": {"background-color": "#40a060", "gradient-to": "#04060b", "gradient-shape": "radial", "fill-grain": 2, "fill-dither": True, "fill-seed": 7}}
    path.write_text(json.dumps({"lumilang": 1, "id": "alloc-grain", "root": {"type": "box", "width": "fill", "height": "fill",
                                "style": {"background-color": "#04060b"}, "children": [flat, radial]}}))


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


def check_grain(size, dpi, keep):
    width = int(size.split("x")[0])
    block = 3 << (9 if width <= 512 else 10 if width <= 1024 else 11)   # the plane and its tails: 1 + 2 bytes an entry
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        doc, state = scratch / "g.lumi.json", scratch / "s.json"
        grain_document(doc)
        state.write_text(json.dumps([{"v": step} for step in range(0, 32, 2)]))
        normal, refused = scratch / "normal.png", scratch / "refused.png"
        counted = run(doc, state, size, dpi, normal, {"LUMILANG_TEST_LV_WATCH_SIZE": str(block)})
        refusing = run(doc, state, size, dpi, refused, {"LUMILANG_TEST_LV_FAIL_SIZE": str(block)})
        print(f"{size}: grain planes of {block} B: normal asked {counted.get('asked')} given back all: live {counted.get('live')}; refused run failed {refusing.get('failed')}")
        if not counted.get("asked", 0) >= 100:
            fail(f"{size}: the run asked for {counted.get('asked')} planes of {block} B, under 100")
        if counted.get("live") != 0:
            fail(f"{size}: {counted.get('live')} planes of {block} B still held at exit")
        if refusing.get("failed") != counted.get("asked"):
            fail(f"{size}: {refusing.get('failed')} refused against {counted.get('asked')} asked")
        if not normal.exists() or not refused.exists() or normal.read_bytes() != refused.read_bytes():
            fail(f"{size}: the picture with the planes refused is not the normal picture (the computed grain is the plane's)")
        if keep:
            (Path(keep) / f"alloc-grain-{size}.png").write_bytes(refused.read_bytes())


def bar_document(path, kind, ramp):
    style = {"border-radius": 200, **({"gradient-to": "#20ff40"} if ramp else {})}
    bar = {"type": kind, "id": "b", "at": [50, 50], "width": "80%", "height": "40%", "value": 30, "style": style}
    path.write_text(json.dumps({"lumilang": 1, "id": "bar", "root": {"type": "box", "width": "fill", "height": "fill", "children": [bar]}}))


def differing(one, other):
    """How many pixels of two PNGs of one size differ."""
    (width, _, a), (_, _, b) = pngread.decode_png(one.read_bytes()), pngread.decode_png(other.read_bytes())
    a, b = b"".join(map(bytes, a)), b"".join(map(bytes, b))
    return sum(a[at:at + 3] != b[at:at + 3] for at in range(0, len(a), 3))


def check_bar(keep):
    """The fill of a large bar with all of the pool, with room for a few rows, for none, and for a few rows only once."""
    with tempfile.TemporaryDirectory() as scratch:
        scratch = Path(scratch)
        doc, state = scratch / "b.lumi.json", scratch / "s.json"
        state.write_text("{}")
        for kind, ramp in (("bar", False), ("bar", True), ("slider", False), ("slider", True)):
            bar_document(doc, kind, ramp)
            shown = {}
            for name, leave in (("all", None), ("few", "14000"), ("none", "5000"), ("once", "14000,5000")):
                shown[name] = scratch / f"{name}.png"
                counts = run(doc, state, "480x480", 150, shown[name], {"LUMILANG_TEST_LV_LEAVE": leave} if leave else {})
                if leave and counts.get("held") != len(leave.split(",")):
                    fail(f"{kind}: the fill was drawn without asking how much the pool has left")
                if keep:
                    (Path(keep) / f"bar-{kind}-{'ramp' if ramp else 'flat'}-{name}.png").write_bytes(shown[name].read_bytes())
            empty = scratch / "empty.png"
            doc.write_text(doc.read_text().replace('"value": 30', '"value": 0'))
            run(doc, state, "480x480", 150, empty, {})
            fill, few, none = differing(shown["all"], empty), differing(shown["all"], shown["few"]), differing(shown["none"], empty)
            print(f"{kind}{' ramp' if ramp else ''}: fill {fill} px; with a few rows' room {few} px differ; with none {none} px drawn")
            if few:
                fail(f"{kind}: {few} px differ when the fill is drawn a few rows at a time")
            whole, uncut, once = (pngread.decode_png(shown[name].read_bytes())[2] for name in ("all", "none", "once"))
            cut = next((y for y, row in enumerate(once) if row != whole[y]), len(once))
            if whole == once or once[cut:] != uncut[cut:]:
                fail(f"{kind}: the room ended within the fill, and from row {cut} on it is not the uncut fill")
            if none < fill * 9 // 10:
                fail(f"{kind}: {none} px of a fill of {fill} are drawn when there is no room for its layer")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--keep")
    ap.add_argument("--no-build", action="store_true")
    args = ap.parse_args()
    if not args.no_build:
        make()
    check("480x480", 150, args.keep)
    check("1280x720", 294, args.keep)
    check_grain("480x480", 150, args.keep)
    check_grain("1280x720", 294, args.keep)
    check_bar(args.keep)
    print("test_paint_alloc:", "FAIL" if FAILS else "ok")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
