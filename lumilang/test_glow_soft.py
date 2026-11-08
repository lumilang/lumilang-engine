#!/usr/bin/env python3
# @req UI-134
"""`fill-glow` is the soft-light kernel: its coverage, its mix and its two-ink stipple equal an integer oracle, and a glow
is never its own opaque ground.

    python3 lumilang/test_glow_soft.py [--keep DIR]

COVER: lumilang_paint_math.h's paint_glow_row(), host-compiled and LVGL-free, equals the oracle's soft profile on every
pixel of nine boxes at four glows, drawn whole and from another column. Tolerance: none.
FRAME: a flat glow rendered on a plain ground equals the oracle's dithered mix (tolerance: one level a channel on at most
0.5 % of the frame); on a two-ink panel it is the ink where the alpha passes the 4x4 threshold, with no hairline.
INKS: on two inks a glow under a `background-opacity` writes only the ink and the ground, and a glow stated in a size
class's patch draws as one stated in the class (no hairline).
CACHE: a glow that is its own `cache` surface draws as it does uncached over a plain ground; over a ramp its copy is
refused and named. Needs `python3 lumilang/render_harness/build.py`.
"""
from pathlib import Path
import argparse
import json
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
HARNESS = HERE / "render_harness" / "build" / "render_harness"
sys.path.insert(0, str(HERE.parent / "plugin" / "host" / "render"))
from render_test_util import png_rgb  # noqa: E402

BAYER = (0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5)
SIZE = (320, 240)
FAILS = []


def fail(message):
    FAILS.append(message)
    print(f"FAIL  {message}")


# ------------------------------------------------------------ the oracle ---

def oracle_cover(width, height, glow, column, row):
    """The soft profile as the emulation wrote it, with a division a pixel: 255 - (255 - soft(4096 - q)) * glow / 100."""
    shorter = min(width, height)
    across, down = 2 * column - (width - 1), 2 * row - (height - 1)
    q = min(4096, 4096 * (across * across + down * down) // (shorter * shorter))
    soft = min(255, ((4096 - q) ** 2 + 32768) >> 16)
    return 255 - (255 - soft) * glow // 100


def oracle_mix(fg, bg, alpha, x, y):
    """rast_mix565 with the ordered threshold of panel pixel (x, y) folded into its rounding."""
    if alpha >= 253:
        return fg
    if fg == bg:
        return fg
    m, t = (alpha + 4) >> 3, BAYER[(y & 3) * 4 + (x & 3)] * 2 + 1
    f, b = (fg | fg << 16) & 0x07E0F81F, (bg | bg << 16) & 0x07E0F81F
    res = (((((f - b) * m + t * 0x200801) & 0xFFFFFFFF) >> 5) + b) & 0x07E0F81F
    return ((res >> 16) | res) & 0xFFFF


# ----------------------------------------------------------------- cover ---

KERNEL_C = r"""
#include <stdio.h>
#include "engine/lumilang_paint_math.h"
int main(void)
{
    static const int BOXES[][2] = { { 1, 1 }, { 2, 3 }, { 7, 5 }, { 40, 40 }, { 41, 40 }, { 120, 37 }, { 37, 120 }, { 195, 195 }, { 480, 320 } };
    static const int GLOWS[] = { 1, 60, 99, 100 };
    static uint8_t whole[480], cut[480];
    static uint16_t colour[1];
    for (unsigned b = 0; b < sizeof BOXES / sizeof BOXES[0]; b++)
        for (unsigned g = 0; g < sizeof GLOWS / sizeof GLOWS[0]; g++) {
            paint_recipe_t recipe = { .stops = 1, .glow = (uint8_t) GLOWS[g] };
            const uint16_t stop[3] = { 0, 0, 0 };
            paint_frame_t frame;
            int width = BOXES[b][0], height = BOXES[b][1];
            paint_frame_make(&frame, &recipe, stop, 0, width, height);
            paint_row(&frame, 0, 0, 1, colour);   /* the flat path: the near stop */
            if (colour[0] != stop[0]) return 1;
            for (int row = 0; row < height; row++) {
                int from = (row * 37 + 11) % width;
                paint_glow_row(&frame, 0, row, width, whole);
                paint_glow_row(&frame, from, row, width - from, cut + from);
                paint_glow_row(&frame, 0, row, from, cut);
                printf("%d %d %d %d", width, height, GLOWS[g], row);
                for (int column = 0; column < width; column++) printf(" %d %d", whole[column], cut[column]);
                printf("\n");
            }
        }
    return 0;
}
"""


def cover(scratch):
    source, executable = scratch / "glow_kernel.c", scratch / "glow_kernel"
    source.write_text(KERNEL_C)
    built = subprocess.run(["cc", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(HERE), "-I", str(HERE / "engine"), "-I", str(HERE / "include"),
                            str(source), "-o", str(executable)], capture_output=True, text=True)
    if built.returncode:
        return fail(f"the glow kernel does not compile:\n{built.stderr[-600:]}")
    rows = subprocess.run([str(executable)], capture_output=True, text=True, check=True).stdout.splitlines()
    wrong = values = 0
    for line in rows:
        numbers = [int(word) for word in line.split()]
        width, height, glow, row = numbers[:4]
        for column in range(width):
            want = oracle_cover(width, height, glow, column, row)
            for got in numbers[4 + 2 * column:6 + 2 * column]:
                values += 1
                if got != want:
                    wrong += 1
                    if wrong <= 3:
                        fail(f"cover {width}x{height} glow {glow} at ({column}, {row}): {got}, the oracle {want}")
    if wrong:
        fail(f"cover: {wrong} of {values} values differ from the oracle")
    else:
        print(f"ok    cover: {values} values equal the oracle")


# ----------------------------------------------------------------- frame ---

def draw(scratch, doc, name, *extra):
    src, out = scratch / f"{name}.lumi.json", scratch / f"{name}.png"
    src.write_text(json.dumps(doc))
    run = subprocess.run([str(HARNESS), "--doc", str(src), "--size", f"{SIZE[0]}x{SIZE[1]}", "--dpi", "150", "--out", str(out), *extra],
                         capture_output=True, text=True)
    if run.returncode:
        fail(f"{name}: render_harness exit {run.returncode}: {run.stderr[-300:]}")
        return None, run.stderr
    rgb = png_rgb(out, *SIZE)
    return [((rgb[i] >> 3) << 11) | ((rgb[i + 1] >> 2) << 5) | (rgb[i + 2] >> 3) for i in range(0, len(rgb), 3)], run.stderr


def page(halo, ground=None, cached=False):
    kid = {"type": "box", "class": "halo", "width": 151, "height": 97, "at": [40, 55], **({"cache": True} if cached else {})}
    return {"lumilang": 1, "id": "glow", "classes": {"page": ground or {"background-color": "bg"}, "halo": halo},
            "root": {"type": "box", "class": "page", "width": "fill", "height": "fill", "padding": 0, "children": [kid]}}


def box_of(pixels, colour):
    at = [i for i, p in enumerate(pixels) if p == colour]
    xs, ys = [i % SIZE[0] for i in at], [i // SIZE[0] for i in at]
    return min(xs), min(ys), max(xs), max(ys)


def oracle_frame(box, glow, ink, ground, two_inks):
    """The oracle's picture: `box` (x1, y1, x2, y2) glowing in `ink` over `ground`."""
    x1, y1, x2, y2 = box
    want = [ground] * (SIZE[0] * SIZE[1])
    for y in range(y1, y2 + 1):
        for x in range(x1, x2 + 1):
            alpha = (oracle_cover(x2 - x1 + 1, y2 - y1 + 1, glow, x - x1, y - y1) * 254) >> 8
            if two_inks:
                want[y * SIZE[0] + x] = ink if alpha > BAYER[(y & 3) * 4 + (x & 3)] * 16 + 8 else ground
            elif alpha > 2:
                want[y * SIZE[0] + x] = oracle_mix(ink, ground, alpha, x, y)
    return want


def frame(scratch, look, extra):
    flat, _ = draw(scratch, page({"background-color": "accent"}), f"flat-{look}", *extra)
    if flat is None:
        return
    ground = flat[0]
    centre = flat[int(SIZE[1] * 0.55) * SIZE[0] + int(SIZE[0] * 0.40)]
    x1, y1, x2, y2 = box_of(flat, centre)
    width, height = x2 - x1 + 1, y2 - y1 + 1
    for glow in (100, 60):
        got, _ = draw(scratch, page({"background-color": "accent", "fill-glow": glow}), f"glow{glow}-{look}", *extra)
        if got is None:
            continue
        off = far = 0
        for have, want in zip(got, oracle_frame((x1, y1, x2, y2), glow, centre, ground, look == "mono")):
            if have != want:
                off += 1
                step = max(abs(((have >> s) & m) - ((want >> s) & m)) for s, m in ((11, 31), (5, 63), (0, 31)))
                far += step > 1
        allowed = SIZE[0] * SIZE[1] * 5 // 1000
        print(f"{'ok  ' if not far and off <= allowed else 'FAIL'}  frame {look} glow {glow} ({width}x{height} box): {off} px differ from the oracle, {far} by more than a level")
        if far or off > allowed:
            fail(f"frame {look} glow {glow}: {off} px differ ({far} by more than a level), {allowed} allowed")


def inks(scratch):
    mono = ["--theme-display", "mono"]
    flat, _ = draw(scratch, page({"background-color": "accent"}), "inks-flat", *mono)
    whole, _ = draw(scratch, page({"background-color": "accent", "fill-glow": 100}), "inks-whole", *mono)
    patch = {size: {"fill-glow": 100} for size in ("round", "compact", "regular", "wide", "portrait", "landscape")}
    patched, _ = draw(scratch, page({"background-color": "accent", "when": patch}), "inks-when", *mono)
    half, _ = draw(scratch, page({"background-color": "accent", "fill-glow": 100, "background-opacity": 50}), "inks-half", *mono)
    if None in (flat, whole, patched, half):
        return
    ground, ink = flat[0], flat[int(SIZE[1] * 0.55) * SIZE[0] + int(SIZE[0] * 0.40)]
    greys = sorted({f"{p:04x}" for p in half} - {f"{ground:04x}", f"{ink:04x}"})
    if greys or ink not in half:
        fail(f"inks: a glow at background-opacity 50 writes {greys or 'no ink'}, not only the ink and the ground")
    else:
        print("ok    inks: a glow under its opacity is the ink or the ground")
    if patched != whole:
        fail(f"inks: a glow stated in a size class's patch draws {sum(a != b for a, b in zip(patched, whole))} px unlike one stated in the class")
    else:
        print("ok    inks: a glow in a size class's patch draws as one in the class")


def cache(scratch):
    ramp = {"background-color": "bg", "gradient-to": "surface-1"}
    halo = {"background-color": "accent", "fill-glow": 100}
    for name, ground in (("plain", None), ("ramp", ramp)):
        direct, _ = draw(scratch, page(halo, ground), f"direct-{name}")
        copied, log = draw(scratch, page(halo, ground, cached=True), f"cached-{name}")
        if direct is None or copied is None:
            continue
        bad = len(FAILS)
        if direct != copied:
            fail(f"a glow that is its own cache surface on a {name} ground draws {sum(a != b for a, b in zip(direct, copied))} px unlike itself uncached")
        if name == "ramp" and "neither opaque nor over one plain colour" not in log:
            fail("a cached glow on a ramp is not named as drawn directly")
        if len(FAILS) == bad:
            print(f"ok    cache: a cached glow on a {name} ground draws as uncached")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--keep", type=Path)
    args = parser.parse_args()
    if not HARNESS.exists():
        sys.exit(f"{HARNESS} is not built: python3 lumilang/render_harness/build.py")
    scratch = args.keep or Path(tempfile.mkdtemp(prefix="glow-"))
    scratch.mkdir(parents=True, exist_ok=True)
    cover(scratch)
    frame(scratch, "colour", [])
    frame(scratch, "mono", ["--theme-display", "mono"])
    inks(scratch)
    cache(scratch)
    if FAILS:
        sys.exit(f"test_glow_soft: {len(FAILS)} failure(s)")
    print("test_glow_soft: ok")


if __name__ == "__main__":
    main()
