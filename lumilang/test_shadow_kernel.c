/* The shadow kernel's pixels, host-compiled and LVGL-free: each shape at three sizes drawn whole and in cuts, hashed, and
 * the level path against the general one. @req UI-137 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine/lumilang_shadow_math.h"

typedef enum { BOX, CAPSULE, POLYGON } kind_t;
typedef struct {
    const char *name;
    kind_t kind;
    int blur, spread, opacity;
    /* a box: centre, half sides and radius in px; a capsule: the same with the turn in degrees (half_x its half length less
     * the radius); a polygon: its points as `corner[]` in px, centre-relative */
    double centre_x, centre_y, half_x, half_y, radius, turn;
    int corners;
    double corner[2 * 8];
} shape_case_t;

static const shape_case_t CASES[] = {
    { "box", BOX, 8, 2, 150, 0.5, 0.5, 50, 30, 12, 0, 0, { 0 } },
    { "box_sharp", BOX, 0, 0, 255, 0.5, 0.5, 40, 25, 0, 0, 0, { 0 } },
    { "box_wide", BOX, 20, -4, 200, 0.5, 0.5, 90, 24, 24, 0, 0, { 0 } },
    { "box_small_blur", BOX, 3, 0, 120, 0.5, 0.5, 30, 20, 4, 0, 0, { 0 } },
    { "box_big_blur", BOX, 32, 0, 220, 0.5, 0.5, 60, 40, 10, 0, 0, { 0 } },
    { "disc", BOX, 14, 2, 255, 0, 0, 36, 36, 36, 0, 0, { 0 } },
    { "pill", BOX, 5, 0, 180, 0, 0, 45, 10, 10, 0, 0, { 0 } },
    { "capsule_level", CAPSULE, 6, 0, 200, 0, 0, 44, 4, 4, 0, 0, { 0 } },
    { "capsule_30", CAPSULE, 6, 0, 200, 0, 0, 44, 4, 4, 30, 0, { 0 } },
    { "capsule_105", CAPSULE, 3, 1, 160, 0, 0, 40, 6, 6, 105, 0, { 0 } },
    { "hand_50", POLYGON, 5, 0, 200, 0, 0, 0, 0, 0, 50, 5, { 2.2, 14, 3.4, -4, 0, -38, -3.4, -4, -2.2, 14 } },
    { "hand_210", POLYGON, 5, 0, 200, 0, 0, 0, 0, 0, 210, 5, { 2.2, 14, 3.4, -4, 0, -38, -3.4, -4, -2.2, 14 } },
    { "triangle", POLYGON, 4, 3, 255, 0, 0, 0, 0, 0, 0, 3, { 0, -30, 26, 20, -26, 20 } },
    { "hexagon", POLYGON, 7, 0, 255, 0, 0, 0, 0, 0, 15, 6, { 30, 0, 15, 26, -15, 26, -30, 0, -15, -26, 15, -26 } },
};
static const int SIZES[][2] = { { 240, 240 }, { 466, 466 }, { 320, 240 } };

#define UNITS(value) ((int32_t) lround((value) * SHADOW_UNIT))

/* The case's hull in the layer, centred in it, turned by its `turn`. */
static void make_polygon(shadow_polygon_t *polygon, const shape_case_t *shape, int width, int height, const shadow_fall_t *fall)
{
    shadow_point_t points[8];
    double angle = shape->turn * M_PI / 180, cosine = cos(angle), sine = sin(angle);
    for (int corner = 0; corner < shape->corners; corner++) {
        double across = shape->corner[2 * corner], down = shape->corner[2 * corner + 1];
        points[corner] = (shadow_point_t) { UNITS(width / 2.0 + across * cosine - down * sine), UNITS(height / 2.0 + across * sine + down * cosine) };
    }
    if (!shadow_polygon_make(polygon, points, shape->corners, fall)) {
        fprintf(stderr, "FAIL %s: no hull\n", shape->name);
        exit(1);
    }
}

/* The case's rounded rectangle in the layer: a box, a disc or a capsule turned by its `turn`. */
static void make_round(shadow_round_t *round, const shape_case_t *shape, int width, int height, const shadow_fall_t *fall)
{
    double centre_x = width / 2.0 + shape->centre_x, centre_y = height / 2.0 + shape->centre_y;
    double angle = (shape->kind == CAPSULE ? shape->turn : 0) * M_PI / 180;
    shadow_round_make(round, UNITS(centre_x), UNITS(centre_y), UNITS(shape->half_x), UNITS(shape->half_y), UNITS(shape->radius),
                      (int32_t) lround(cos(angle) * SHADOW_TURN_ONE), (int32_t) lround(sin(angle) * SHADOW_TURN_ONE), fall);
}

/* One run of columns [at, at + count) of row `y`, the way the draw loop reads it: a level row's flat columns at its own
 * alpha, which they must hold, and a row of alpha 0, which the loop skips, clear (*bad counts a pixel off). */
static void draw_run(const shape_case_t *shape, const shadow_round_t *round, const shadow_polygon_t *polygon, const shadow_level_t *columns,
                     bool level, int at, int y, int count, uint8_t *alpha, int *bad)
{
    if (level) {
        int32_t flat_from, flat_to, row = shadow_level_row(round, columns, y, &flat_from, &flat_to);
        shadow_level_pixels(round, columns, y, row, at, count, alpha);
        for (int index = 0; index < count; index++)
            *bad += (at + index >= flat_from && at + index <= flat_to && alpha[index] != row) || (!row && alpha[index]);
    } else if (shape->kind == POLYGON) {
        shadow_polygon_row(polygon, at, y, count, alpha);
    } else {
        shadow_round_row(round, at, y, count, alpha);
    }
}

/* The alpha plane of `shape` over a width x height layer, drawn in runs of `chunk` pixels from the column `skew`, the
 * way the draw loop reads it. */
static int draw_case(const shape_case_t *shape, int width, int height, int chunk, int skew, int general, uint8_t *plane)
{
    shadow_fall_t fall;
    shadow_fall_make(&fall, shape->blur, shape->spread, shape->opacity);
    shadow_round_t round = { 0 };
    shadow_polygon_t polygon = { 0 };
    bool convex = shape->kind == POLYGON;
    if (convex) make_polygon(&polygon, shape, width, height, &fall);
    else make_round(&round, shape, width, height, &fall);
    memset(plane, 0, (size_t) width * height);
    uint8_t alpha[1024];
    shadow_level_t columns = { 0 };
    int bad = 0;
    bool level = !convex && !general && shadow_level_holds(&round) && shadow_level_make(&round, &columns);
    for (int y = 0; y < height; y++) {
        int first = 0, last = -1;
        if (!(convex ? shadow_polygon_span(&polygon, 0, y, width, &first, &last) : shadow_round_span(&round, 0, y, width, &first, &last))) continue;
        if (level && (first != (columns.left > 0 ? columns.left : 0) || last != (columns.right < width - 1 ? columns.right : width - 1))) bad++;   /* the level columns are the span's */
        for (int at = first; at <= last;) {
            int count = chunk - (at + skew) % chunk;
            count = count > last - at + 1 ? last - at + 1 : count;
            draw_run(shape, &round, &polygon, &columns, level, at, y, count, alpha, &bad);
            memcpy(plane + (size_t) y * width + at, alpha, (size_t) count);
            at += count;
        }
    }
    return bad;
}

/* A level row read from columns beyond [left, right] gives the end column's alpha, not a ramp index below 0: returns the failures. */
static int check_range(void)
{
    int bad = 0;
    for (unsigned index = 0; index < sizeof CASES / sizeof CASES[0]; index++) {
        const shape_case_t *shape = &CASES[index];
        if (shape->kind == POLYGON || shape->turn != 0) continue;
        shadow_fall_t fall;
        shadow_fall_make(&fall, shape->blur, shape->spread, shape->opacity);
        shadow_round_t round = { 0 };
        make_round(&round, shape, 466, 466, &fall);
        shadow_level_t columns = { 0 };
        if (!shadow_level_make(&round, &columns)) continue;
        int32_t flat_from, flat_to, y = 233, row = shadow_level_row(&round, &columns, y, &flat_from, &flat_to);
        if (shadow_level_past(&round, y) > 0) continue;
        uint8_t edge[2], out[2 * 8 + 1];
        shadow_level_pixels(&round, &columns, y, row, columns.left, 1, &edge[0]);
        shadow_level_pixels(&round, &columns, y, row, columns.right, 1, &edge[1]);
        if (!edge[0] || !edge[1]) continue;   /* an end column of alpha 0 cannot tell a clamp from ramp[-1] (0) */
        shadow_level_pixels(&round, &columns, y, row, columns.left - 8, 8, out);
        shadow_level_pixels(&round, &columns, y, row, columns.right + 1, 8, out + 8);
        for (int at = 0; at < 8; at++) bad += out[at] != edge[0] || out[8 + at] != edge[1];
        if (bad) fprintf(stderr, "FAIL %s: a column outside the level columns is not the end column's alpha\n", shape->name);
    }
    return bad;
}

/* One shape drawn as the draw loop picks the path: the level path takes it exactly when `level`, and its pixels are the
 * general path's; returns the failures. */
static int check_picked(const shape_case_t *shape, bool level, const char *change)
{
    static uint8_t picked[240 * 240], general[240 * 240];
    shadow_fall_t fall;
    shadow_fall_make(&fall, shape->blur, shape->spread, shape->opacity);
    shadow_round_t round = { 0 };
    make_round(&round, shape, 240, 240, &fall);
    const bool taken = shadow_level_holds(&round);
    draw_case(shape, 240, 240, 1 << 20, 0, 0, picked);
    draw_case(shape, 240, 240, 1 << 20, 0, 1, general);
    if (taken == level && !memcmp(picked, general, sizeof picked)) return 0;
    fprintf(stderr, "FAIL %s %s: %s\n", shape->name, change,
            taken != level ? "the level path takes the wrong shapes" : "its pixels differ from the general path's");
    return 1;
}

/* Level shapes moved across by every eighth of a pixel, and a capsule turned too little to move its cosine: the level path
 * takes the unturned ones centred on a half pixel, no others; returns the failures. */
static int check_centres(void)
{
    int bad = 0;
    for (unsigned index = 0; index < sizeof CASES / sizeof CASES[0]; index++) {
        if (CASES[index].kind == POLYGON || CASES[index].turn != 0) continue;
        for (int eighth = 0; eighth < SHADOW_UNIT; eighth++) {
            shape_case_t moved = CASES[index];
            moved.centre_x += eighth / (double) SHADOW_UNIT;
            char change[32];
            snprintf(change, sizeof change, "moved %d/8 px", eighth);
            bad += check_picked(&moved, eighth % (SHADOW_UNIT / 2) == 0, change);
        }
        if (CASES[index].kind == CAPSULE) {
            shape_case_t tilted = CASES[index];
            tilted.turn = 0.25;   /* its cosine still rounds to SHADOW_TURN_ONE, its sine not to 0 */
            bad += check_picked(&tilted, false, "turned a quarter degree");
        }
    }
    return bad;
}

/* Every case at one size: whole, from another column and by the level path; returns the failures. */
static int check_size(int width, int height)
{
    int bad = 0;
    size_t bytes = (size_t) width * height;
    uint8_t *whole = malloc(bytes), *cut = malloc(bytes), *general = malloc(bytes);
    for (unsigned index = 0; index < sizeof CASES / sizeof CASES[0]; index++) {
        const shape_case_t *shape = &CASES[index];
        int off_flat = draw_case(shape, width, height, 1 << 20, 0, 0, whole) + draw_case(shape, width, height, 37, 11, 0, cut);
        draw_case(shape, width, height, 1 << 20, 0, 1, general);
        int worst = 0, painted = 0;
        uint32_t hash = 2166136261u;
        for (size_t pixel = 0; pixel < bytes; pixel++) {
            hash = (hash ^ whole[pixel]) * 16777619u;
            painted += whole[pixel] != 0;
            int gap = abs((int) whole[pixel] - (int) general[pixel]);
            if (gap > worst) worst = gap;
        }
        printf("%s %dx%d %08x\n", shape->name, width, height, hash);
        if (memcmp(whole, cut, bytes)) { fprintf(stderr, "FAIL %s %dx%d: a row drawn from another column differs\n", shape->name, width, height); bad++; }
        if (worst) { fprintf(stderr, "FAIL %s %dx%d: the level path is %d off the general one\n", shape->name, width, height, worst); bad++; }
        if (off_flat) { fprintf(stderr, "FAIL %s %dx%d: %d level pixels off their flat run, a clear row or the columns\n", shape->name, width, height, off_flat); bad++; }
        if (!painted) { fprintf(stderr, "FAIL %s %dx%d: nothing drawn\n", shape->name, width, height); bad++; }
    }
    free(whole);
    free(cut);
    free(general);
    return bad;
}

int main(void)
{
    int bad = 0;
    for (unsigned size = 0; size < sizeof SIZES / sizeof SIZES[0]; size++) bad += check_size(SIZES[size][0], SIZES[size][1]);
    bad += check_range();
    bad += check_centres();
    /* the quick root and the bit-by-bit one agree within a unit over every offset a corner reaches */
    int widest = 0;
    for (int across = 0; across <= 400; across += 3)
        for (int down = 0; down <= 400; down += 3) {
            int square = across * across + down * down, exact = (int) lround(sqrt((double) square)), quick = shadow_root_pair(across, down, square);
            if (abs(quick - exact) > widest) widest = abs(quick - exact);
        }
    if (widest > 1) { fprintf(stderr, "FAIL the quick root is %d units off\n", widest); bad++; }
    /* a blur past SHADOW_BLUR_MAX is held to it where the band is made: a level ramp holds no more columns */
    shadow_fall_t held, widest_blur;
    shadow_fall_make(&held, 200, 0, 255);
    shadow_fall_make(&widest_blur, SHADOW_BLUR_MAX, 0, 255);
    if (memcmp(&held, &widest_blur, sizeof held)) { fprintf(stderr, "FAIL a blur of 200 px is not held to SHADOW_BLUR_MAX\n"); bad++; }
    return bad != 0;
}
