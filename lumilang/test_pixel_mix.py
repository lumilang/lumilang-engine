#!/usr/bin/env python3
# @req APP-28
"""A 32-bit layer's vector mix equals its one-pixel specification, so the Android build draws the pixels its scalar path drew.

    python3 lumilang/test_pixel_mix.py [--keep DIR]

lumilang/engine/lumilang_mix_math.h, host-compiled and LVGL-free. pixel_mix_word() is the specification (the formula the 32-bit
span and paint row mixed by, one pixel at a time); an oracle in this file, each channel divided out on its own, holds it.
SPAN: pixel_mix_span() over every channel value under every colour channel at every opacity (256^3 pixels, each in all four
places of a vector step and in the scalar tail), at 23 lengths from every start within a step. Tolerance: none.
ROW: pixel_mix_row() over every coverage under every opacity with random pixels, every RGB565 colour, a flat colour and a
row of colours, with and without coverage, at every length to 40 from every start to 8. Tolerance: none.
WHOLE: a whole coverage at a whole opacity leaves nothing of the old pixel. Tolerance: none.
KEPT: neither writes a byte before or past its pixels, and each keeps the alpha byte.
BROKEN: the same checks fail on a row body with one rounding changed, so they can fail.
"""
from pathlib import Path
import argparse
import platform
import subprocess
import sys
import tempfile

HERE = Path(__file__).absolute().parent

KERNEL_SOURCE = r"""
#include <stdio.h>
#include <stdlib.h>
#ifdef BROKEN
#define pixel_mix_four pixel_mix_four_right
#endif
#include "lumilang_mix_math.h"
#ifdef BROKEN   /* the vector step with the low lanes rounded up: every check below must see it */
#undef pixel_mix_four
static inline void pixel_mix_four(uint8_t *cursor, pixel_lanes_t rest_low, pixel_lanes_t add_low, pixel_lanes_t rest_high, pixel_lanes_t add_high)
{
    pixel_mix_four_right(cursor, rest_low, add_low + 255, rest_high, add_high);
}
#define pixel_mix_few broken_few
#define pixel_mix_long broken_long
#define pixel_mix_span broken_span
#define pixel_mix_row broken_row
#include "broken_bodies.h"
#endif

static uint32_t state = 0x2545f491u;
static uint32_t random_word(void) { state ^= state << 13; state ^= state >> 17; state ^= state << 5; return state; }

/* The oracle: each channel on its own, no packing. */
static uint32_t oracle(uint32_t under, uint32_t colour, uint32_t opacity)
{
    const uint32_t weight = opacity >= 253 ? 256 : opacity + opacity / 128;   /* LV_OPA_MAX and up: the colour alone */
    uint32_t mixed = under & 0xff000000u;
    for (int shift = 0; shift < 24; shift += 8)
        mixed |= ((((under >> shift) & 0xff) * (256 - weight) + ((colour >> shift) & 0xff) * weight) / 256) << shift;
    return mixed;
}

static uint32_t oracle_colour(uint32_t pixel)
{
    const uint32_t red = pixel >> 11, green = (pixel >> 5) & 63, blue = pixel & 31;
    return (red * 8 + red / 4) << 16 | (green * 4 + green / 16) << 8 | (blue * 8 + blue / 4);
}

static uint32_t oracle_alpha(uint32_t cover, uint32_t opacity)
{
    const uint32_t alpha = cover * opacity / 256;
    return alpha > 2 ? alpha : 0;
}

static long wrong, checked;
enum { ROOM = 64, GUARD = 16 };

static void expect(uint32_t got, uint32_t want, const char *what, long a, long b, long c)
{
    checked++;
    if (got == want) return;
    if (wrong++ < 5) printf("FAIL %s (%ld, %ld, %ld): %08x, the oracle %08x\n", what, a, b, c, got, want);
}

static uint32_t word_at(const uint8_t *bytes) { uint32_t word; memcpy(&word, bytes, sizeof word); return word; }

/* One call of the span or the row on `count` pixels from byte `start` of a guarded buffer, each pixel against the oracle. */
static void run(int start, int count, uint32_t colour, const uint16_t *colours, const uint8_t *cover, uint32_t opacity, int with_span, const char *what)
{
    uint8_t buffer[GUARD + ROOM * 4 + GUARD + 8], before[sizeof buffer];
    for (size_t at = 0; at < sizeof buffer; at++) buffer[at] = (uint8_t) random_word();
    memcpy(before, buffer, sizeof buffer);
    uint8_t *pixels = buffer + GUARD + start;
    if (with_span) pixel_mix_span(pixels, count, colour, opacity);
    else pixel_mix_row(pixels, count, colour, colours, cover, opacity);
    for (int index = 0; index < count; index++) {
        const uint32_t level = with_span ? opacity : cover ? oracle_alpha(cover[index], opacity) : opacity > 2 ? opacity : 0;
        expect(word_at(pixels + index * 4), oracle(word_at(before + GUARD + start + index * 4), colours ? oracle_colour(colours[index]) : colour, level), what, index, count, opacity);
    }
    memcpy(before + GUARD + start, pixels, (size_t) count * 4);
    expect(memcmp(before, buffer, sizeof buffer) != 0, 0, "a byte outside the pixels", start, count, 0);
}

int main(void)
{
    /* SPAN: every under x colour x opacity, the same value in B, G and R with a random alpha byte, 16 pixels a call: a step's four places twice and, from the odd lengths, the tail */
    for (uint32_t opacity = 0; opacity < 256; opacity++)
        for (uint32_t colour = 0; colour < 256; colour++) {
            uint8_t pixels[256 * 4], before[256 * 4];
            for (uint32_t under = 0; under < 256; under++) {
                const uint32_t word = (random_word() & 0xff000000u) | under * 0x010101u;
                memcpy(pixels + under * 4, &word, sizeof word);
            }
            memcpy(before, pixels, sizeof pixels);
            pixel_mix_span(pixels, 253, colour * 0x010101u, opacity);
            pixel_mix_span(pixels + 253 * 4, 3, colour * 0x010101u, opacity);
            for (uint32_t under = 0; under < 256; under++)
                expect(word_at(pixels + under * 4), oracle(word_at(before + under * 4), colour * 0x010101u, opacity), "span", under, colour, opacity);
        }
    for (int start = 0; start < 16; start++)
        for (int count = 0; count <= 22; count++)
            for (int round = 0; round < 64; round++) run(start, count, random_word() & 0xffffffu, NULL, NULL, random_word() & 0xff, 1, "span at a length");
    /* the specification itself against the oracle */
    for (int round = 0; round < 1 << 20; round++) {
        const uint32_t under = random_word(), colour = random_word() & 0xffffffu, opacity = random_word() & 0xff;
        expect(pixel_mix_word(under, colour, opacity), oracle(under, colour, opacity), "word", under, colour, opacity);
    }
    for (uint32_t under = 0; under < 256; under++) expect(pixel_mix_word(under * 0x010101u, 0x0010ff80u, pixel_mix_alpha(255, 255)), 0x0010ff80u, "whole coverage at a whole opacity", under, 0, 0);
    for (uint32_t pixel = 0; pixel < 65536; pixel++) expect(pixel_colour_of((uint16_t) pixel), oracle_colour(pixel), "colour", pixel, 0, 0);
    /* ROW: every coverage under every opacity, 32 pixels a call so each lands in a vector step; flat and by colours */
    for (uint32_t opacity = 0; opacity < 256; opacity++)
        for (uint32_t cover_from = 0; cover_from < 256; cover_from += 32) {
            uint8_t cover[32];
            uint16_t colours[32];
            for (int index = 0; index < 32; index++) cover[index] = (uint8_t) (cover_from + index), colours[index] = (uint16_t) random_word();
            run(0, 32, random_word() & 0xffffffu, NULL, cover, opacity, 0, "row, flat under coverage");
            run(0, 32, 0, colours, cover, opacity, 0, "row, colours under coverage");
            run(0, 32, 0, colours, NULL, opacity, 0, "row, colours");
            run(0, 32, random_word() & 0xffffffu, NULL, NULL, opacity, 0, "row, flat");
        }
    for (uint32_t pixel = 0; pixel < 65536; pixel += 32) {
        uint16_t colours[32];
        for (int index = 0; index < 32; index++) colours[index] = (uint16_t) (pixel + index);
        run(0, 32, 0, colours, NULL, 3 + (random_word() & 0xff) % 253, 0, "row, every colour");
    }
    for (int start = 0; start < 8; start++)
        for (int count = 0; count <= 40; count++)
            for (int round = 0; round < 16; round++) {
                uint8_t cover[40];
                uint16_t colours[40];
                for (int index = 0; index < 40; index++) cover[index] = (uint8_t) random_word(), colours[index] = (uint16_t) random_word();
                run(start, count, random_word() & 0xffffffu, round & 1 ? colours : NULL, round & 2 ? cover : NULL, random_word() & 0xff, 0, "row at a length");
            }
    printf("%s %ld %ld\n", wrong ? "wrong" : "equal", wrong, checked);
    return 0;
}
"""


def built(scratch, name, flags=()):
    source, executable = scratch / "pixel_mix.c", scratch / name
    source.write_text(KERNEL_SOURCE)
    done = subprocess.run(["cc", "-O2", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(scratch), "-I", str(HERE / "engine"), str(source), "-o", str(executable)],
                          capture_output=True, text=True)
    if done.returncode:
        sys.exit(f"test_pixel_mix: the kernel does not compile ({name}):\n{done.stderr[-1200:]}")
    return subprocess.run([str(executable)], capture_output=True, text=True, check=True).stdout.splitlines()


def broken_bodies():
    """The header's two row bodies alone, to be compiled again over the changed vector step."""
    text = (HERE / "engine" / "lumilang_mix_math.h").read_text()
    return text[text.index("/* `count` pixels at `pixels` with `colour` mixed in at `opacity`, one at a time"):]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--keep", help="keep the built files in this directory")
    arguments = parser.parse_args()
    with tempfile.TemporaryDirectory() as temporary:
        scratch = Path(arguments.keep or temporary)
        scratch.mkdir(parents=True, exist_ok=True)
        (scratch / "broken_bodies.h").write_text(broken_bodies())
        failures = 0
        no_avx = ("-mno-avx",) if platform.machine() in ("x86_64", "AMD64", "i686") else ()   # an x86 compiler's flag alone
        for name, flags in (("pixel_mix", ()), ("pixel_mix_scalar", ("-fno-tree-vectorize", *no_avx, "-O1"))):
            lines = built(scratch, name, flags)
            verdict, wrong, checked = lines[-1].split()
            if verdict != "equal" or int(checked) < 256 ** 3:
                failures += 1
                print("\n".join(lines[:6]))
                print(f"FAIL  {name}: {wrong} of {checked} pixels differ from the oracle")
            else:
                print(f"ok    {name}: {checked} pixels equal the oracle")
        lines = built(scratch, "pixel_mix_broken", ("-DBROKEN", "-Wno-unused-function"))
        verdict, wrong, checked = lines[-1].split()
        if verdict != "wrong" or not any("span" in line for line in lines) or int(wrong) < 1000:
            failures += 1
            print(f"FAIL  a changed rounding in the vector step passes ({wrong} of {checked} differ)")
        else:
            print(f"ok    broken: a changed rounding fails {wrong} of {checked} pixels")
    if failures:
        sys.exit(f"test_pixel_mix: {failures} failure(s)")
    print("test_pixel_mix: ok")


if __name__ == "__main__":
    main()
