#include "lumilang_glyph.h"
#include "lumilang_glyph_tables.h"

/* A covered neighbour's part of the context: empty, between or full. */
static inline uint32_t level_of(uint8_t coverage) { return (coverage != 0) + (coverage == 255); }

/* An rANS reader: a state of 12 to 20 bits, whose low 12 pick the pixel by the odds of its three neighbours. */
/* @cost O(w x h) per glyph */
void lumilang_glyph_unpack(const lv_font_glyph_dsc_t *glyph, uint8_t *out, uint32_t stride)
{
    const lv_font_fmt_txt_dsc_t *face = glyph->resolved_font->dsc;
    const uint8_t *in = face->glyph_bitmap + face->glyph_dsc[glyph->gid.index].bitmap_index;
    const uint32_t width = glyph->box_w;
    uint32_t state = 0;
    for (uint32_t y = 0; y < glyph->box_h; y++, out += stride) {
        const uint8_t *above = y ? out - stride : NULL;
        uint32_t left = 0, corner = 0;
        for (uint32_t x = 0; x < width; x++) {
            uint32_t up = above ? level_of(above[x]) : 0, context = left + 3 * (up + 3 * corner);
            while (state < 4096) state = state << 8 | *in++;
            uint32_t at = state & 4095, next;
            const uint16_t *odds = &GLYPH_ODDS[GLYPH_CONTEXT[context] + GLYPH_FIRST[16 * context + (at >> 8)]];
            while (at > (next = odds[1] >> 4) - 1u) odds++;   /* next 0, past the last: never */
            uint32_t start = *odds >> 4;
            state = ((next - start) & 4095) * (state >> 12) + at - start;
            out[x] = (uint8_t) ((*odds & 15) * 17);
            left = level_of(out[x]);
            corner = up;
        }
    }
}

const void *lumilang_glyph_bitmap(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *draw_buf)
{
    if (!glyph->gid.index || !glyph->box_w || !glyph->box_h || glyph->req_raw_bitmap) return NULL;
    lumilang_glyph_unpack(glyph, draw_buf->data, lv_draw_buf_width_to_stride(glyph->box_w, LV_COLOR_FORMAT_A8));
    lv_draw_buf_flush_cache(draw_buf, NULL);
    return draw_buf;
}
