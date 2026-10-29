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

/* One run of columns [at, at + count) of row `y`, the way the draw loop reads it. */
static void draw_run(const shape_case_t *shape, const shadow_round_t *round, const shadow_polygon_t *polygon, const uint8_t *profile, bool level,
                     int at, int y, int count, uint8_t *alpha)
{
    if (level) {
        if (shadow_round_axis(round, profile + at, at, y, count, alpha)) for (int index = 1; index < count; index++) alpha[index] = alpha[0];
    } else if (shape->kind == POLYGON) {
        shadow_polygon_row(polygon, at, y, count, alpha);
    } else {
        shadow_round_row(round, at, y, count, alpha);
    }
}

/* The alpha plane of `shape` over a width x height layer, drawn in runs of `chunk` pixels from the column `skew`, the
 * way the draw loop reads it. */
static void draw_case(const shape_case_t *shape, int width, int height, int chunk, int skew, int general, uint8_t *plane)
{
    shadow_fall_t fall;
    shadow_fall_make(&fall, shape->blur, shape->spread, shape->opacity);
    shadow_round_t round = { 0 };
    shadow_polygon_t polygon = { 0 };
    bool convex = shape->kind == POLYGON;
    if (convex) make_polygon(&polygon, shape, width, height, &fall);
    else make_round(&round, shape, width, height, &fall);
    memset(plane, 0, (size_t) width * height);
    uint8_t profile[SHADOW_PROFILE_MAX], alpha[SHADOW_PROFILE_MAX];
    bool level = !convex && round.sine == 0 && !general && width <= SHADOW_PROFILE_MAX;
    if (level) shadow_round_profile(&round, 0, width, profile);
    for (int y = 0; y < height; y++) {
        int first, last;
        if (!(convex ? shadow_polygon_span(&polygon, 0, y, width, &first, &last) : shadow_round_span(&round, 0, y, width, &first, &last))) continue;
        for (int at = first; at <= last;) {
            int count = chunk - (at + skew) % chunk;
            count = count > last - at + 1 ? last - at + 1 : count;
            draw_run(shape, &round, &polygon, profile, level, at, y, count, alpha);
            memcpy(plane + (size_t) y * width + at, alpha, (size_t) count);
            at += count;
        }
    }
}

/* Every case at one size: whole, from another column and by the level path; returns the failures. */
static int check_size(int width, int height)
{
    int bad = 0;
    size_t bytes = (size_t) width * height;
    uint8_t *whole = malloc(bytes), *cut = malloc(bytes), *general = malloc(bytes);
    for (unsigned index = 0; index < sizeof CASES / sizeof CASES[0]; index++) {
        const shape_case_t *shape = &CASES[index];
        draw_case(shape, width, height, 1 << 20, 0, 0, whole);
        draw_case(shape, width, height, 37, 11, 0, cut);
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
        if (worst > 2) { fprintf(stderr, "FAIL %s %dx%d: the level path is %d off the general one\n", shape->name, width, height, worst); bad++; }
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
    /* the quick root and the bit-by-bit one agree within a unit over every offset a corner reaches */
    int widest = 0;
    for (int across = 0; across <= 400; across += 3)
        for (int down = 0; down <= 400; down += 3) {
            int square = across * across + down * down, exact = (int) lround(sqrt((double) square)), quick = shadow_root_pair(across, down, square);
            if (abs(quick - exact) > widest) widest = abs(quick - exact);
        }
    if (widest > 1) { fprintf(stderr, "FAIL the quick root is %d units off\n", widest); bad++; }
    return bad != 0;
}
