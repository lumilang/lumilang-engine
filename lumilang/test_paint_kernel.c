/* The fill kernel's pixels, host-compiled and LVGL-free: each case at three sizes drawn whole and in two cuts, hashed.
 * @req UI-134 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine/lumilang_paint_math.h"

static void glow_row(const paint_frame_t *frame, int from, int row, int count, uint8_t *out)   /* the span the kernel leaves clear is 0 */
{
    int32_t first, last;
    memset(out, 0, (size_t) count);
    paint_glow_row(frame, from, row, count, out, &first, &last);
}

typedef struct { const char *name; paint_recipe_t recipe; uint16_t stop[3]; uint16_t ink; } kernel_case_t;

/* The radial table (a draw's own scratch) and the four rows of a horizontal ramp made in one sweep draw the pixels of the plain
 * rows `whole`: bands of 40 rows over the width and over a stripe, in the pass order the draw uses; returns the differing pixels. */
static long band_differs(const paint_frame_t *plain, const kernel_case_t *recipe, int width, int x1, int x2, int y0, int y2, const uint16_t *whole,
                         uint16_t *row, uint16_t *rows)
{
    const int count = x2 - x1 + 1;
    const bool inks = PAINT_WITH_INKS && (recipe->recipe.flags & PAINT_INKS);
    long differing = 0;
    paint_frame_t frame = *plain;
    void *scratch = NULL;
    int32_t lo, roots = recipe->recipe.ramp == PAINT_RAMP_RADIAL && !inks ? paint_radial_roots(&frame, x1, y0, x2, y2, &lo) : 0;
    if (roots) {
        scratch = malloc(paint_radial_bytes(&frame, roots));
        paint_radial_open(&frame, scratch, lo, roots, x1, y0, x2, y2);
    }
    if (recipe->recipe.ramp == PAINT_RAMP_LINEAR_X && !recipe->recipe.mark && !recipe->recipe.grain && !inks) {
        paint_linear_rows(&frame, x1, count, rows);
        for (int y = y0; y <= y2; y++) differing += memcmp(rows + (y & 3) * count, whole + y * width + x1, (size_t) count * 2) != 0;
    }
    for (int pass = 0; pass < 4; pass++)
        for (int y = y0 + pass; y <= y2; y += 4) {
            paint_row(&frame, x1, y, count, row);
            for (int x = 0; x < count; x++) differing += row[x] != whole[y * width + x1 + x];
        }
    free(scratch);
    return differing;
}

static long table_rows(const paint_frame_t *plain, const kernel_case_t *recipe, int width, int height, const uint16_t *whole)
{
    long differing = 0;
    uint16_t *row = malloc((size_t) width * 2), *rows = malloc((size_t) width * 8);
    for (int stripe = 0; stripe < 2; stripe++)
        for (int y0 = 0; y0 < height; y0 += 40)
            differing += band_differs(plain, recipe, width, stripe ? width / 5 : 0, stripe ? width - 1 - width / 7 : width - 1, y0,
                                      y0 + 39 < height ? y0 + 39 : height - 1, whole, row, rows);
    free(row);
    free(rows);
    return differing;
}

#define rgb565(red, green, blue) ((uint16_t) (((red) >> 3) << 11 | ((green) >> 2) << 5 | ((blue) >> 3)))

#define DITHER PAINT_DITHER
static const kernel_case_t CASES[] = {
    /* ramp mark stops flags | grain seed level pitch | angle jitter alpha count | via_at | light (glow, at) | blur */
    { "linear",   { PAINT_RAMP_LINEAR_Y, 0, 2, DITHER, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(20, 24, 40), 0, rgb565(120, 140, 180) }, 0 },
    { "linear_bands", { PAINT_RAMP_LINEAR_Y, 0, 2, 0, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(20, 24, 40), 0, rgb565(120, 140, 180) }, 0 },
    { "linear_x", { PAINT_RAMP_LINEAR_X, 0, 2, DITHER, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(20, 24, 40), 0, rgb565(120, 140, 180) }, 0 },
    { "radial",   { PAINT_RAMP_RADIAL, 0, 2, DITHER, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(250, 220, 120), 0, rgb565(30, 20, 40) }, 0 },
    { "conic3",   { PAINT_RAMP_CONIC, 0, 3, DITHER, 0, 0, 25, 6, 1, 0, 100, 16, 30, { 0, 0 }, 0 }, { rgb565(220, 40, 40), rgb565(240, 220, 60), rgb565(40, 60, 220) }, 0 },
    { "grain",    { PAINT_RAMP_FLAT, 0, 1, 0, 12, 5, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(90, 90, 100), 0, rgb565(90, 90, 100) }, 0 },
    { "lines",    { PAINT_RAMP_FLAT, PAINT_MARK_LINES, 1, 0, 0, 3, 25, 8, 1, 30, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(40, 40, 50), 0, rgb565(40, 40, 50) }, rgb565(200, 200, 210) },
    { "lines_ramp", { PAINT_RAMP_LINEAR_Y, PAINT_MARK_LINES, 2, DITHER, 0, 3, 25, 8, 1, 30, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(20, 24, 40), 0, rgb565(120, 140, 180) }, rgb565(200, 200, 210) },
    { "dots_ramp", { PAINT_RAMP_LINEAR_Y, PAINT_MARK_DOTS, 2, DITHER, 0, 0, 40, 8, 0, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(30, 60, 50), 0, rgb565(200, 230, 210) }, rgb565(250, 230, 120) },
    { "dither_ramp", { PAINT_RAMP_LINEAR_Y, PAINT_MARK_DITHER, 3, DITHER, 0, 0, 50, 6, 0, 0, 60, 16, 40, { 0, 0 }, 0 }, { rgb565(20, 20, 60), rgb565(90, 20, 20), rgb565(230, 230, 100) }, rgb565(230, 230, 230) },
    { "lines_h",  { PAINT_RAMP_FLAT, PAINT_MARK_LINES, 1, 0, 0, 0, 40, 5, 0, 0, 50, 16, 50, { 0, 0 }, 0 }, { rgb565(40, 40, 50), 0, rgb565(40, 40, 50) }, rgb565(200, 200, 210) },
    { "lines_back", { PAINT_RAMP_FLAT, PAINT_MARK_LINES, 1, 0, 0, 3, 25, 8, 3, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(40, 40, 50), 0, rgb565(40, 40, 50) }, rgb565(200, 200, 210) },
    { "grid",     { PAINT_RAMP_FLAT, PAINT_MARK_GRID, 1, 0, 0, 3, 15, 10, 0, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(40, 40, 50), 0, rgb565(40, 40, 50) }, rgb565(200, 200, 210) },
    { "streaks",  { PAINT_RAMP_LINEAR_X, PAINT_MARK_STREAKS, 2, DITHER, 0, 9, 60, 2, 0, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(110, 115, 120), 0, rgb565(170, 175, 180) }, rgb565(255, 255, 255) },
    { "streaks_v", { PAINT_RAMP_LINEAR_Y, PAINT_MARK_STREAKS, 2, DITHER, 0, 9, 60, 1, 2, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(110, 115, 120), 0, rgb565(170, 175, 180) }, rgb565(255, 255, 255) },
    { "radial_grain", { PAINT_RAMP_RADIAL, 0, 3, DITHER, 4, 5, 25, 6, 1, 0, 100, 16, 40, { 0, 0 }, 0 }, { rgb565(250, 220, 120), rgb565(200, 40, 40), rgb565(30, 20, 40) }, 0 },
    { "radial_plain", { PAINT_RAMP_RADIAL, 0, 2, 0, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(250, 220, 120), 0, rgb565(30, 20, 40) }, 0 },
    { "radial_ends", { PAINT_RAMP_RADIAL, 0, 2, DITHER, 20, 9, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(255, 255, 255), 0, rgb565(0, 0, 0) }, 0 },
    { "linear_x3", { PAINT_RAMP_LINEAR_X, 0, 3, DITHER, 0, 0, 25, 6, 1, 0, 100, 16, 70, { 0, 0 }, 0 }, { rgb565(20, 24, 40), rgb565(250, 20, 20), rgb565(120, 140, 180) }, 0 },
    { "rings",    { PAINT_RAMP_RADIAL, PAINT_MARK_RINGS, 2, DITHER, 0, 4, 20, 7, 0, 20, 60, 16, 50, { 0, 0 }, 0 }, { rgb565(60, 60, 70), 0, rgb565(20, 20, 30) }, rgb565(230, 230, 240) },
    { "spokes",   { PAINT_RAMP_FLAT, PAINT_MARK_SPOKES, 1, 0, 0, 4, 30, 6, 0, 10, 100, 24, 50, { 0, 0 }, 0 }, { rgb565(30, 30, 40), 0, rgb565(30, 30, 40) }, rgb565(240, 200, 80) },
    { "dots",     { PAINT_RAMP_FLAT, PAINT_MARK_DOTS, 1, 0, 0, 0, 40, 8, 0, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(30, 60, 50), 0, rgb565(30, 60, 50) }, rgb565(200, 230, 210) },
    { "dither",   { PAINT_RAMP_FLAT, PAINT_MARK_DITHER, 1, 0, 0, 0, 50, 6, 0, 0, 100, 16, 50, { 0, 0 }, 0 }, { rgb565(20, 20, 20), 0, rgb565(20, 20, 20) }, rgb565(230, 230, 230) },
    { "mono_ramp", { PAINT_RAMP_LINEAR_X, 0, 2, DITHER | PAINT_INKS, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { 0x0000, 0, 0xffff }, 0xffff },
    { "mono_lines", { PAINT_RAMP_FLAT, PAINT_MARK_LINES, 1, PAINT_INKS, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { 0xffff, 0, 0xffff }, 0x0000 },
    { "mono_grain", { PAINT_RAMP_FLAT, 0, 1, PAINT_INKS, 10, 2, 25, 6, 1, 0, 100, 16, 50, { 0, 0 }, 0 }, { 0xffff, 0, 0xffff }, 0x0000 },
    /* fill-glow and fill-blur (UI-134's spike): glow is a radial alpha, read regardless of `recipe`; blur softens
     * lines/grid/rings/spokes' shared edge function. Both default 0, proven a no-op by every case above still
     * hashing unchanged; these four exercise the new code paths themselves. */
    { "glow_flat", { PAINT_RAMP_FLAT, 0, 1, 0, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 60, 0 }, 0 }, { rgb565(250, 180, 60), 0, rgb565(250, 180, 60) }, 0 },
    { "glow_radial", { PAINT_RAMP_RADIAL, 0, 2, DITHER, 0, 0, 25, 6, 1, 0, 100, 16, 50, { 100, 0 }, 0 }, { rgb565(250, 220, 120), 0, rgb565(30, 20, 40) }, 0 },
    { "blur_lines", { PAINT_RAMP_FLAT, PAINT_MARK_LINES, 1, 0, 0, 3, 25, 8, 1, 30, 100, 16, 50, { 0, 0 }, 80 }, { rgb565(40, 40, 50), 0, rgb565(40, 40, 50) }, rgb565(200, 200, 210) },
    { "blur_rings", { PAINT_RAMP_RADIAL, PAINT_MARK_RINGS, 2, DITHER, 0, 4, 20, 7, 0, 20, 60, 16, 50, { 0, 0 }, 50 }, { rgb565(60, 60, 70), 0, rgb565(20, 20, 30) }, rgb565(230, 230, 240) },
};
static const int SIZES[][2] = { { 240, 240 }, { 466, 466 }, { 320, 240 } };

int main(void)
{
    int bad = 0;
    for (unsigned size = 0; size < sizeof SIZES / sizeof SIZES[0]; size++) {
        int width = SIZES[size][0], height = SIZES[size][1];
        uint16_t *whole = malloc((size_t) width * height * 2), *cut = malloc((size_t) width * height * 2);
        uint8_t *glow_whole = malloc((size_t) width * height), *glow_cut = malloc((size_t) width * height);
        for (unsigned index = 0; index < sizeof CASES / sizeof CASES[0]; index++) {
            const kernel_case_t *recipe = &CASES[index];
            paint_frame_t frame;
            paint_frame_make(&frame, &recipe->recipe, recipe->stop, recipe->ink, width, height);
            for (int y = 0; y < height; y++) paint_row(&frame, 0, y, width, whole + y * width);
            for (int y = 0; y < height; y++) glow_row(&frame, 0, y, width, glow_whole + y * width);
            for (int y = 0; y < height; y++) {   /* each row drawn from a different column: a clip stripe's left edge */
                int from = (y * 37 + 11) % width;
                paint_row(&frame, from, y, width - from, cut + y * width + from);
                paint_row(&frame, 0, y, from, cut + y * width);
                glow_row(&frame, from, y, width - from, glow_cut + y * width + from);
                glow_row(&frame, 0, y, from, glow_cut + y * width);
            }
            bool same = !memcmp(whole, cut, (size_t) width * height * 2) && !memcmp(glow_whole, glow_cut, (size_t) width * height);
            const long table_differs = table_rows(&frame, recipe, width, height, whole);
            if (table_differs) { fprintf(stderr, "FAIL %s %dx%d: the table rows differ from the plain rows in %ld pixels\n", recipe->name, width, height, table_differs); bad++; }
            uint32_t hash = 2166136261u;
            for (int pixel = 0; pixel < width * height; pixel++) {
                hash = (hash ^ (whole[pixel] & 255u)) * 16777619u;
                hash = (hash ^ (whole[pixel] >> 8)) * 16777619u;
                hash = (hash ^ glow_whole[pixel]) * 16777619u;
            }
            printf("%s %dx%d %08x\n", recipe->name, width, height, hash);
            if (!same) { fprintf(stderr, "FAIL %s %dx%d: a row drawn from another column differs\n", recipe->name, width, height); bad++; }
        }
        free(whole);
        free(cut);
        free(glow_whole);
        free(glow_cut);
    }
    return bad != 0;
}
