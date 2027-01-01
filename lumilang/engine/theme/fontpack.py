"""Packs the glyph bitmaps of the 4 bpp faces lv_font_conv wrote: an rANS stream per glyph that lumilang_glyph.c reads.

    python3 lumilang/engine/theme/fontpack.py        # every plain 4 bpp face here, and lumilang_glyph_tables.h

Each pixel's odds depend on its left, upper and upper left neighbour, each empty, full or between: 27 contexts, whose
tables all the faces share. Run on lv_font_conv's own output; a packed face is left alone (its plain form is in git).
"""

from __future__ import annotations

from collections import Counter
from pathlib import Path
import re

HERE = Path(__file__).resolve().parent
FACES = ["hearth_display_62", "hearth_numeral_44", "hearth_title_22", "hearth_body_17", "hearth_label_14", "hearth_caption_12",
         "icons_regular_24", "icons_fill_24", "symbols_14"]  # fmt: skip
TOTAL = 4096  # the odds of one context add up to it, and a state holds at least as much
BITMAP = re.compile(r"(glyph_bitmap\[\] = \{)(.*?)(\n\};)", re.S)
GLYPH = re.compile(r"\.bitmap_index = (\d+), \.adv_w = (\d+), \.box_w = (\d+), \.box_h = (\d+)")


def level(pixel: int) -> int:
    return 0 if pixel == 0 else 2 if pixel == 15 else 1


def contexts(pixels: list[int], width: int):
    for at, pixel in enumerate(pixels):
        left = pixels[at - 1] if at % width else 0
        up = pixels[at - width] if at >= width else 0
        corner = pixels[at - width - 1] if at >= width and at % width else 0
        yield level(left) + 3 * level(up) + 9 * level(corner), pixel


def glyphs(text: str) -> list[tuple[int, list[int]]]:
    """Width and pixels of each glyph of a plain face, the reserved one first."""
    data = [int(byte, 0) for byte in re.findall(r"0x[0-9a-f]+", re.sub(r"/\*.*?\*/", "", BITMAP.search(text)[2], flags=re.S))]
    out = []
    for index, _, width, height in (map(int, row) for row in GLYPH.findall(text)):
        nibbles = [half for byte in data[index : index + (width * height + 1) // 2] for half in (byte >> 4, byte & 15)]
        out.append((width, nibbles[: width * height]))
    return out


def odds(faces: list[list[tuple[int, list[int]]]]) -> list[list[tuple[int, int]]]:
    """(share of TOTAL, pixel) per context, the likeliest first: the reader tries them in order."""
    counts = [Counter() for _ in range(27)]
    for face in faces:
        for width, pixels in face:
            for context, pixel in contexts(pixels, width):
                counts[context][pixel] += 1
    tables = []
    for count in counts:
        ranked = count.most_common() or [(0, 1)]
        if len(ranked) == 1:
            ranked.append(((ranked[0][0] + 1) % 16, 0))  # a share is at most TOTAL - 1
        whole = sum(n for _, n in ranked)
        shares = [max(1, n * TOTAL // whole) for _, n in ranked]
        shares[0] += TOTAL - sum(shares)
        tables.append([(share, pixel) for share, (pixel, _) in zip(shares, ranked, strict=True)])
    return tables


def pack(width: int, pixels: list[int], tables: list[list[tuple[int, int]]]) -> bytes:
    """The shortest stream over the states it may end in: the reader never looks at that one."""
    steps = []
    for context, pixel in contexts(pixels, width):
        base = 0
        for share, value in tables[context]:
            if value == pixel:
                steps.append((share, base))
                break
            base += share
    best = None
    for start in range(TOTAL, 2 * TOTAL, 64):
        state, out = start, bytearray()
        for share, base in reversed(steps):
            while state >= share << 8:
                out.append(state & 255)
                state >>= 8
            state = (state // share) * TOTAL + state % share + base
        while state:
            out.append(state & 255)
            state >>= 8
        if best is None or len(out) < len(best):
            best = out
    return bytes(reversed(best)) if pixels else b""


def packed(text: str, tables: list[list[tuple[int, int]]]) -> str:
    data, starts = bytearray(), []
    for width, pixels in glyphs(text):
        starts.append(len(data))
        data += pack(width, pixels, tables)
    rows = "".join("\n    " + ", ".join(f"0x{byte:x}" for byte in data[at : at + 16]) + "," for at in range(0, len(data), 16))
    text = BITMAP.sub(lambda m: m[1] + rows + m[3], text)
    index = iter(starts)
    text = GLYPH.sub(lambda m: m[0].replace(f".bitmap_index = {m[1]},", f".bitmap_index = {next(index)},", 1), text)
    return text.replace("lv_font_get_bitmap_fmt_txt,", "lumilang_glyph_bitmap,").replace(
        ".bitmap_format = 0,", ".bitmap_format = LUMILANG_GLYPH_PACKED,"
    ).replace("static LV_ATTRIBUTE_LARGE_CONST const uint8_t", '#include "lumilang_glyph.h"   /* packed by fontpack.py */\nstatic LV_ATTRIBUTE_LARGE_CONST const uint8_t', 1)


def main() -> None:
    texts = {face: (HERE / f"{face}.c").read_text() for face in FACES}
    if any("lumilang_glyph_bitmap" in text for text in texts.values()):
        raise SystemExit("a face is packed already: restore lv_font_conv's output of all of them first")
    tables = odds([glyphs(text) for text in texts.values()])
    for face, text in texts.items():
        (HERE / f"{face}.c").write_text(packed(text, tables))
    starts, rows, first = [], [], []
    for table in tables:
        starts.append(len(rows))
        base, bases = 0, []
        for share, pixel in table:
            rows.append(base << 4 | pixel)
            bases.append(base)
            base += share
        rows.append(0)
        first += [sum(base <= at << 8 for base in bases) - 1 for at in range(16)]

    def lines(numbers: list[int]) -> str:
        return "".join("\n    " + ", ".join(map(str, numbers[at : at + 20])) + "," for at in range(0, len(numbers), 20))

    (HERE / "lumilang_glyph_tables.h").write_text(
        "/* Generated by fontpack.py: do not edit. */\n"
        "/* A context's pixels, the likeliest first: where its odds start << 4 | pixel; a 0 ends them. */\n"
        f"static const uint16_t GLYPH_ODDS[] = {{{lines(rows)}\n}};\n"
        f"static const uint16_t GLYPH_CONTEXT[27] = {{ {', '.join(map(str, starts))} }};\n"
        "/* The entry of a context a state's low 12 bits / 256 start at. */\n"
        f"static const uint8_t GLYPH_FIRST[27 * 16] = {{{lines(first)}\n}};\n"
    )


if __name__ == "__main__":
    main()
