/* @req CAP-15 See frame_list_file.h. A file is the 20 words of lumilang_frame_list_frame() (webgl/frame_list_wasm.c), each address an
 * offset into the file, then the arrays: the browser's painter reads it as it reads the wasm module's memory. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lumilang_frame_list.h"

#include "frame_list_file.h"

enum { FRAME_WORDS = 20, ALIGNMENT = 16 };

static const char *s_directory;
static int s_every;
static unsigned s_glyphs_dropped;   /* letters a full glyph store dropped, over every frame */

/* `bytes` of `from` at the next aligned place of `file`; its offset, 0 for none. */
static uint32_t put(FILE *file, const void *from, size_t bytes)
{
    static const uint8_t padding[ALIGNMENT];
    if (!from || !bytes) return 0;
    const long at = ftell(file);
    fwrite(padding, 1, (size_t) (-at & (ALIGNMENT - 1)), file);
    const uint32_t offset = (uint32_t) ftell(file);
    fwrite(from, 1, bytes, file);
    return offset;
}

static void frame_written(const frame_list_frame_t *frame, const char *name)
{
    char path[1024];
    snprintf(path, sizeof path, "%s/%s.list", s_directory, name);
    FILE *file = fopen(path, "wb");
    if (!file) { fprintf(stderr, "frame_list_file: cannot write %s\n", path); exit(1); }
    uint32_t words[FRAME_WORDS] = { 0 };
    fwrite(words, sizeof words, 1, file);
    const size_t pixels = (size_t) frame->width * (size_t) frame->height * 4;
    const uint32_t now[FRAME_WORDS] = { put(file, frame->records, (size_t) frame->record_texels * 16), frame->record_texels, put(file, frame->slots, (size_t) frame->slot_count * 4),
                                        put(file, frame->slot_items, (size_t) frame->slot_count * 4), frame->slot_count, put(file, frame->clips, (size_t) frame->clip_count * 8), frame->clip_count,
                                        put(file, frame->pixels, pixels), frame->solid, (uint32_t) frame->width, (uint32_t) frame->height,
                                        put(file, frame->pieces, (size_t) frame->width * (size_t) frame->piece_rows * 4), (uint32_t) frame->piece_rows,
                                        put(file, frame->glyphs, (size_t) FRAME_GLYPH_ATLAS * FRAME_GLYPH_ATLAS), (uint32_t) frame->glyph_rows, frame->glyph_stamp, frame->number,
                                        frame->lost, put(file, frame->hulls, (size_t) frame->hull_rows * FRAME_HULL_TEXELS * 16), (uint32_t) frame->hull_rows };
    fseek(file, 0, SEEK_SET);
    fwrite(now, sizeof now, 1, file);
    if (fclose(file)) { fprintf(stderr, "frame_list_file: could not write %s\n", path); exit(1); }
}

void frame_list_present(const frame_list_frame_t *frame)
{
    char name[16];
    s_glyphs_dropped += frame_list_counts()->glyphs_dropped;
    if (!s_directory || !s_every || frame->number % (uint32_t) s_every) return;
    snprintf(name, sizeof name, "%05u", (unsigned) frame->number);
    frame_written(frame, name);
}

static int number_in(const char *name, int otherwise) { const char *text = getenv(name); return text ? atoi(text) : otherwise; }

/* The last frame, and what every frame's draws came to: the arrays live until the next one ends. */
static void run_ended(void)
{
    const frame_list_frame_t *frame = frame_list_last();
    const frame_list_counts_t *counts = frame_list_counts();
    if (frame->number) frame_written(frame, "last");
    printf("@@FRAMELIST {\"frames\": %u, \"slots\": %u, \"polygons\": %u, \"paints\": %u, \"tasks\": %u, \"fills\": %u, \"glyphs\": %u, \"pieces\": %u, \"sealed\": %u, \"piece_pixels\": %u, \"overflows\": %u, \"lost\": %u, \"glyphs_dropped\": %u, \"left\": [",
           (unsigned) frame->number, (unsigned) frame->slot_count, (unsigned) counts->items[0], (unsigned) counts->items[1], (unsigned) counts->items[2], (unsigned) counts->fills,
           (unsigned) counts->glyphs, (unsigned) counts->pieces, (unsigned) counts->pieces_sealed, (unsigned) counts->left_area, (unsigned) counts->overflows, (unsigned) counts->lost, s_glyphs_dropped);
    for (int reason = 0; reason < FRAME_LEFT_REASONS; reason++) printf("%s%u", reason ? ", " : "", (unsigned) counts->left[reason]);
    printf("], \"cpu_tasks\": [");
    for (int type = 0; type < 16; type++) printf("%s%u", type ? ", " : "", (unsigned) counts->cpu_tasks[type]);
    printf("]}\n");
}

void frame_list_recorded(void)
{
    enum { MODE_PRESENT = 2 };
    s_directory = getenv("FRAME_LIST_OUT");
    if (!s_directory) return;
    s_every = number_in("FRAME_LIST_EVERY", 0);
    frame_list_glyph_rows(number_in("FRAME_LIST_GLYPH_ROWS", FRAME_GLYPH_ATLAS));
    if (!frame_list_start(MODE_PRESENT, number_in("FRAME_LIST_TAKE", FRAME_TAKE_ALL))) exit(1);
    atexit(run_ended);
}
