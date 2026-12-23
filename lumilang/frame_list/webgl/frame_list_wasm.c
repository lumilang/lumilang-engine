/* @req CAP-15 The frame list's doors for a page (frame_list_painter.js): the page starts the list, reads each finished frame out
 * of the module's memory and draws it with WebGL2. Words of lumilang_frame_list_frame(), in order: records, record texels, slots,
 * slot items, slot count, clips, clip count, the CPU's pixels (0 none), solid, width, height, pieces, piece
 * rows, glyphs, glyph rows, glyph stamp, frame number, draws lost for good, hull table, hull rows. */
#include "lumilang_frame_list.h"

enum { FRAME_WORDS = 20, COUNT_WORDS = 12 + FRAME_LEFT_REASONS + 16 };

__attribute__((export_name("lumilang_frame_list_start"))) void lumilang_frame_list_start(int mode, int take) { frame_list_start(mode, take); }

__attribute__((export_name("lumilang_frame_list_glyph_rows"))) void lumilang_frame_list_glyph_rows(int rows) { frame_list_glyph_rows(rows); }

__attribute__((export_name("lumilang_frame_list_frame"))) const uint32_t *lumilang_frame_list_frame(void)
{
    static uint32_t words[FRAME_WORDS];
    const frame_list_frame_t *frame = frame_list_last();
    const uint32_t now[FRAME_WORDS] = { (uint32_t) (uintptr_t) frame->records, frame->record_texels, (uint32_t) (uintptr_t) frame->slots,
                                        (uint32_t) (uintptr_t) frame->slot_items, frame->slot_count, (uint32_t) (uintptr_t) frame->clips, frame->clip_count, (uint32_t) (uintptr_t) frame->pixels,
                                        frame->solid, (uint32_t) frame->width, (uint32_t) frame->height, (uint32_t) (uintptr_t) frame->pieces, (uint32_t) frame->piece_rows,
                                        (uint32_t) (uintptr_t) frame->glyphs, (uint32_t) frame->glyph_rows, frame->glyph_stamp, frame->number,
                                        frame->lost, (uint32_t) (uintptr_t) frame->hulls, (uint32_t) frame->hull_rows };
    for (int word = 0; word < FRAME_WORDS; word++) words[word] = now[word];
    return words;
}

/* What the last frame held: polygons, kernel paints, tasks taken; each kind left to the CPU; fills cut into triangles, glyphs, pieces, sealed pieces, their pixels, overflows;
 * then the pieces by reason (FRAME_LEFT_*), then the tasks left to the CPU by LVGL's task type. */
__attribute__((export_name("lumilang_frame_list_counts"))) const uint32_t *lumilang_frame_list_counts(void)
{
    static uint32_t words[COUNT_WORDS];
    const frame_list_counts_t *counts = frame_list_counts();
    const uint32_t now[12] = { counts->items[0], counts->items[1], counts->items[2], counts->kept_on_cpu[0], counts->kept_on_cpu[1], counts->kept_on_cpu[2],
                                        counts->fills, counts->glyphs, counts->pieces, counts->pieces_sealed, (uint32_t) counts->left_area, counts->overflows };
    for (int word = 0; word < 12; word++) words[word] = now[word];
    for (int reason = 0; reason < FRAME_LEFT_REASONS; reason++) words[12 + reason] = counts->left[reason];
    for (int type = 0; type < 16; type++) words[12 + FRAME_LEFT_REASONS + type] = counts->cpu_tasks[type];
    return words;
}

void frame_list_present(const frame_list_frame_t *frame) { (void) frame; }   /* the page draws */
