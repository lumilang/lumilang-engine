#!/usr/bin/env python3
# @req UI-27 @req WEB-17
"""A render is in its board's colour format: RGB565 unless `--color` names another.

    python3 lumilang/test_colour_format.py

A soft gradient with a translucent card and text, drawn by render_harness and
by the host renderer (render.wasm's sources). Default and `--color rgb565`
are the same bytes, every channel on the RGB565 lattice (5/6 bits widened by
replicating their high bits, as panel_display.c's glass shows them); `i1`,
the e-paper board's format, holds only black and white and draws FULL
whatever `--partial` asks; `l8` is grey. The two renderers agree on each. The `l8` and `epd` frames (the e-paper board's L8
draw, epd_frame.h) also hash to epaper_l8_golden.json's, so an image that loses LVGL's L8 blenders fails here (CAP-12);
`--update` rewrites the golden from this run.
"""
import hashlib
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
# Hazard: the plugin harness is the firmware's, found by walking up from the lumilang link.
FIRMWARE = next((p for p in Path(__file__).absolute().parents if (p / "plugin" / "host").is_dir()), ROOT)
sys.path.insert(0, str(ROOT / "host" / "render"))
from render_test_util import png_rgb, render_binary, render_raw  # noqa: E402

HARNESS = ROOT / "lumilang" / "render_harness" / "build" / "render_harness"
GOLDEN = ROOT / "lumilang" / "epaper_l8_golden.json"
W, H = 320, 240
DOC = {
    "lumilang": 1, "id": "colour_format",
    "classes": {
        "wall": {"background-color": "#101a2e", "gradient-to": "#2a3f63", "gradient-direction": "to-bottom"},
        "card": {"background-color": "#e8eefc", "background-opacity": 14, "border-radius": "3mm",
                 "border-color": "#e8eefc", "border-width": 1},
        "big": {"font": "title", "color": "#f2f5ff"},
    },
    "root": {"type": "box", "class": "wall", "width": "fill", "height": "fill", "padding": "4mm", "children": [
        {"type": "col", "class": "card", "width": "70%", "height": "45%", "padding": "3mm",
         "children": [{"type": "label", "class": "big", "text": "Living room"}]}]},
}
FAILS = []
LATTICE5 = {(v << 3) | (v >> 2) for v in range(32)}
LATTICE6 = {(v << 2) | (v >> 4) for v in range(64)}


def harness(doc, tmp, name, *args):
    """render_harness's frame as RGB888, read back from its PNG (it has no --raw)."""
    out = Path(tmp) / f"{name}.png"
    r = subprocess.run([str(HARNESS), "--doc", str(doc), "--size", f"{W}x{H}", "--out", str(out), *args],
                       capture_output=True, text=True)
    if r.returncode:
        sys.exit(f"render_harness {args}: {r.returncode}\n{r.stderr}")
    return png_rgb(out, W, H)


def colours(frame):
    return {frame[i:i + 3] for i in range(0, len(frame), 3)}


def expect(ok, msg):
    if not ok:
        FAILS.append(msg)


def check_formats(host, doc, tmp):
    """Each format through both renderers; the RGB565 frame's colours."""
    frames = {}
    for c in ("", "rgb565", "i1", "l8"):
        args = ["--color", c] if c else []
        frames[c] = (render_raw(host, tmp, f"r{c}", doc, W, H, args + ["--partial"]),
                     harness(doc, tmp, f"h{c}", *args, "--partial"))
        expect(frames[c][0] == frames[c][1], f"--color {c or '(none)'}: the two renderers differ")
    expect(frames[""] == frames["rgb565"], "the default is not --color rgb565")
    seen = colours(frames[""][0])
    off = [c for c in seen if c[0] not in LATTICE5 or c[1] not in LATTICE6 or c[2] not in LATTICE5]
    expect(not off, f"rgb565: {len(off)} colours off the RGB565 lattice, e.g. {off[:3]}")
    expect(len(seen) > 20, f"rgb565: a gradient of {len(seen)} colours")
    mono = colours(frames["i1"][0])
    expect(mono == {b"\0\0\0", b"\xff\xff\xff"}, f"i1: {sorted(mono)[:4]}, not black and white")
    full = render_raw(host, tmp, "rfull", doc, W, H, ["--color", "i1"])
    expect(full == frames["i1"][0], "i1: --partial changed the frame (the e-paper board draws FULL)")
    grey = colours(frames["l8"][0])
    expect(all(c[0] == c[1] == c[2] for c in grey) and len(grey) > 20, f"l8: {len(grey)} levels, or not grey")
    return seen


def check_epaper_golden(host, doc, scratch, update):
    """@req CAP-12. The e-paper frame, drawn through LVGL's L8 blenders, is the golden's; e-paper is supported, so this must not go."""
    frames = {color: hashlib.sha256(render_raw(host, scratch, f"g{color}", doc, W, H, ["--color", color])).hexdigest() for color in ("l8", "epd")}
    if update:
        GOLDEN.write_text(json.dumps(frames, indent=1) + "\n")
    golden = json.loads(GOLDEN.read_text())
    for color, digest in frames.items():
        expect(digest == golden.get(color), f"--color {color}: the e-paper L8 frame is not the golden's. E-paper is supported and "
               "draws through LVGL's L8 blenders; the owner ruled only the small test image may drop them (display-fleet PR 4414). "
               "--update only after a reviewed drawing change")


def check_refused(host, doc, tmp):
    for exe, out in ((host, "--raw"), (HARNESS, "--out")):
        r = subprocess.run([str(exe), "--doc", str(doc), "--size", f"{W}x{H}", "--color", "rgb888", out, str(Path(tmp) / "bad")],
                           capture_output=True, text=True)
        expect(r.returncode == 2 and "--color" in r.stderr, f"{exe.name}: --color rgb888 not refused")


def main():
    update = "--update" in sys.argv[1:]
    if not HARNESS.exists():
        sys.exit(f"{HARNESS} is not built: python3 lumilang/render_harness/build.py")
    host = render_binary(FIRMWARE, "clock-faces", f"{W}x{H}")
    with tempfile.TemporaryDirectory() as tmp:
        doc = Path(tmp) / "doc.json"
        doc.write_text(json.dumps(DOC))
        seen = check_formats(host, doc, tmp)
        check_refused(host, doc, tmp)
        check_epaper_golden(host, doc, tmp, update)
    for f in FAILS:
        print("FAIL", f)
    print(f"test_colour_format: {'FAIL' if FAILS else 'ok'} ({len(seen)} RGB565 colours, all on the lattice)")
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
