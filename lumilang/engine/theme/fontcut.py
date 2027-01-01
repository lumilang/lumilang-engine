"""Copies of the faces with ASCII and the letters asked for alone, for a build that names its letters.

    python3 fontcut.py <folder to write> "ä ö 20ac f015"        # letters, or their numbers in hex
"""

from __future__ import annotations

from pathlib import Path
import re
import sys

HERE = Path(__file__).resolve().parent
FACES = ["hearth_display_62", "hearth_numeral_44", "hearth_title_22", "hearth_body_17", "hearth_label_14", "hearth_caption_12",
         "icons_regular_24", "icons_fill_24", "symbols_14"]  # fmt: skip
BITMAP = re.compile(r"(glyph_bitmap\[\] = \{)(.*?)(\n\};)", re.S)
GLYPH = re.compile(r"\.bitmap_index = (\d+), \.adv_w = (\d+), \.box_w = (\d+), \.box_h = (\d+)")

CMAP = re.compile(r"\.range_start = (\d+), \.range_length = (\d+), \.glyph_id_start = (\d+),\s*\.unicode_list = (\w+)")
CLASSES = re.compile(r"(const uint8_t \w+_k[lr]c\[\]\s*=\s*\{)(.*?)(\n\};)", re.S)


def rows(numbers, width=16) -> str:
    numbers = [str(number) for number in numbers]
    return "".join("\n    " + ", ".join(numbers[at : at + width]) + "," for at in range(0, len(numbers), width))


def codes(text: str) -> list[int]:
    """The codepoint of each glyph after the reserved one. One icon face lists its codes for both."""
    found = []
    for start, length, _, listed in CMAP.findall(text):
        offsets = range(int(length))
        if listed != "NULL":
            whole = (HERE / f"{listed[: listed.index('_unicode')]}.c").read_text()
            table = re.search(rf"{listed}\[\d*\]\s*=\s*\{{(.*?)\}};", whole, re.S)[1]
            offsets = [int(offset, 16) for offset in re.findall(r"0x[0-9a-f]+", table)]
        found += [int(start) + offset for offset in offsets]
    return found


def cut(text: str, letters: set[int]) -> str:
    known = codes(text)
    kept = [0] + [index for index, code in enumerate(known, 1) if code <= 0x7E or code in letters]
    glyph = list(GLYPH.finditer(text))
    data = re.findall(r"0x[0-9a-f]+", re.sub(r"/\*.*?\*/", "", BITMAP.search(text)[2], flags=re.S))
    bitmap, described = [], []
    for index in kept:
        line = text[text.rindex("{", 0, glyph[index].start()) : text.index("}", glyph[index].end()) + 1]
        described.append(re.sub(r"\.bitmap_index = \d+", f".bitmap_index = {len(bitmap)}", line))
        start, _, width, height = map(int, glyph[index].groups())
        bitmap += data[start : start + (width * height + 1) // 2]   # 4 bpp; a glyph may share another's bytes
    first, last = glyph[0], glyph[-1]
    before, after = text.rindex("{", 0, first.start()), text.index("}", last.end()) + 1
    text = text[:before] + ",\n    ".join(described) + text[after:]
    text = BITMAP.sub(lambda m: m[1] + rows(bitmap or ["0"]) + m[3], text)
    text = CLASSES.sub(lambda m: m[1] + rows([re.findall(r"\d+", m[2])[index] for index in kept]) + m[3], text)
    mine = [known[index - 1] for index in kept[1:]] or [32]  # an icon face with no icon keeps a list no code is in
    text = re.sub(r"static const uint16_t \w+_unicode_\w+\[\] = \{.*?\};\n", "", text, flags=re.S)  # the whole face's lists
    start = text.rindex("static const lv_font_fmt_txt_cmap_t")
    end = text.index("};", start) + 2
    table = re.search(r"(\w+)_cmaps\[\]", text[start:end])[1]
    listed = f"static const uint16_t {table}_unicode_kept[] = {{{rows(hex(code - mine[0]) for code in mine)}\n}};\n"
    text = (
        text[:start] + listed + f"static const lv_font_fmt_txt_cmap_t {table}_cmaps[] = {{{{\n    .range_start = {mine[0]}, "
        f".range_length = {mine[-1] - mine[0] + 1}, .glyph_id_start = {1 if len(kept) > 1 else 0}, .unicode_list = {table}_unicode_kept, .glyph_id_ofs_list = NULL,\n"
        f"    .list_length = {len(mine)}, .type = LV_FONT_FMT_TXT_CMAP_SPARSE_TINY\n}}}};" + text[end:]
    )
    return re.sub(r"\.cmap_num = \d+", ".cmap_num = 1", text)


def main() -> None:
    out, letters = Path(sys.argv[1]), {ord(word) if len(word) == 1 else int(word, 16) for word in sys.argv[2].split()}
    out.mkdir(parents=True, exist_ok=True)
    for face in FACES:
        text = cut((HERE / f"{face}.c").read_text(), letters)
        path = out / f"{face}.c"
        if not path.exists() or path.read_text() != text:
            path.write_text(text)


if __name__ == "__main__":
    main()
