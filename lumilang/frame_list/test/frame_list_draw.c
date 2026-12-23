/* @req CAP-15 Draws list files (frame_list_file.c) with the OpenGL ES host, off screen: `frame_list_draw FILE ...` leaves each
 * file's picture, items and pieces under $FRAME_LIST_OUT by its place in the call, for frame_list_compare.py --host opengl.
 * Every file must be of one size: the host's target is made once. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "lumilang_frame_list.h"

enum { FRAME_WORDS = 20 };

const frame_list_counts_t *frame_list_counts(void)
{
    static const frame_list_counts_t none;
    return &none;
}

/* A file's whole content; the frame's glyph stamp is the file's number, for each has a glyph store of its own. */
static uint8_t *read_whole(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file || fseek(file, 0, SEEK_END)) { fprintf(stderr, "frame_list_draw: cannot read %s\n", path); exit(1); }
    const long size = ftell(file);
    rewind(file);
    uint8_t *content = malloc((size_t) size);
    if (size < FRAME_WORDS * 4 || !content || fread(content, 1, (size_t) size, file) != (size_t) size) { fprintf(stderr, "frame_list_draw: %s is short\n", path); exit(1); }
    fclose(file);
    return content;
}

int main(int count, char **arguments)
{
    for (int file = 1; file < count; file++) {
        uint8_t *content = read_whole(arguments[file]);
        const uint32_t *words = (const uint32_t *) (const void *) content;
        const void *at[FRAME_WORDS];
        for (int word = 0; word < FRAME_WORDS; word++) at[word] = words[word] ? content + words[word] : NULL;   /* the addresses among them */
        const frame_list_frame_t frame = { .records = at[0], .record_texels = words[1], .slots = at[2], .slot_items = at[3], .slot_count = words[4], .clips = at[5], .clip_count = words[6],
                                           .pixels = at[7], .solid = words[8], .width = (int) words[9], .height = (int) words[10], .pieces = at[11], .piece_rows = (int) words[12],
                                           .glyphs = at[13], .glyph_rows = (int) words[14], .glyph_stamp = (uint32_t) file, .number = (uint32_t) file, .lost = words[17], .hulls = at[18],
                                           .hull_rows = (int) words[19] };
        frame_list_present(&frame);
        free(content);
    }
    return 0;
}
