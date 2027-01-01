#pragma once
/* The packed 4 bpp faces' glyphs (fontpack.py), unpacked one at a time. */
#include "lvgl.h"

#define LUMILANG_GLYPH_PACKED 3   /* lv_font_fmt_txt_dsc_t's bitmap_format, beside LVGL's own three */

/* A packed glyph's coverage, 0..255 a byte, its rows `stride` bytes apart. */
void lumilang_glyph_unpack(const lv_font_glyph_dsc_t *glyph, uint8_t *out, uint32_t stride);
/* A packed face's get_glyph_bitmap. */
const void *lumilang_glyph_bitmap(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *draw_buf);
