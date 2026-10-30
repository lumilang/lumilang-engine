/* The alpha plane of each shadow asked for on stdin, from lumilang_shadow_math.h alone: the reference the overlap test composites its layers from.
 * stdin: `W H N`, then N lines `x1 y1 width height radius blur spread opacity offset_x offset_y` (px, opacity 0..255); stdout: N planes of W x H bytes.
 * @req UI-137 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "engine/lumilang_shadow_math.h"

typedef struct { int x1, y1, width, height, radius, blur, spread, opacity, offset_x, offset_y; } ask_t;

static int clamp_to(int value, int limit) { return value < 0 ? 0 : value > limit ? limit : value; }

/* One row of the sweep: the columns the shape can reach, 128 at a time, by the level profile where there is one. */
static void sweep_row(uint8_t *row, const shadow_round_t *shape, const uint8_t *profile, int low_x, int span_width, int y)
{
    int32_t first, last;
    if (!shadow_round_span(shape, low_x, y, span_width, &first, &last)) return;
    for (int at = low_x + first; at <= low_x + last; at += 128) {
        int count = low_x + last - at + 1 < 128 ? low_x + last - at + 1 : 128;
        if (profile) shadow_round_axis(shape, profile + (at - low_x), at, y, count, row + at);
        else shadow_round_row(shape, at, y, count, row + at);
    }
}

/* The plane of one shadow over a layer of `width` x `height`, as the engine sweeps it: the grown box moved by the offset and held to the layer, a level shape's columns by profile and the rest by row. */
static void fill_plane(uint8_t *plane, int width, int height, ask_t ask)
{
    shadow_fall_t fall;
    shadow_round_t shape;
    shadow_fall_make(&fall, ask.blur, ask.spread, ask.opacity);
    if (ask.radius > ask.width / 2) ask.radius = ask.width / 2;
    if (ask.radius > ask.height / 2) ask.radius = ask.height / 2;
    shadow_round_make(&shape, ask.x1 * SHADOW_UNIT + ask.width * (SHADOW_UNIT / 2) + ask.offset_x * SHADOW_UNIT, ask.y1 * SHADOW_UNIT + ask.height * (SHADOW_UNIT / 2) + ask.offset_y * SHADOW_UNIT,
                      ask.width * (SHADOW_UNIT / 2), ask.height * (SHADOW_UNIT / 2), ask.radius * SHADOW_UNIT, SHADOW_TURN_ONE, 0, &fall);
    memset(plane, 0, (size_t) width * (size_t) height);
    const int grow = (ask.spread > 0 ? ask.spread : 0) + ask.blur + 1;
    const int low_x = clamp_to(ask.x1 + ask.offset_x - grow, width - 1), high_x = clamp_to(ask.x1 + ask.offset_x + ask.width - 1 + grow, width - 1);
    const int low_y = clamp_to(ask.y1 + ask.offset_y - grow, height - 1), high_y = clamp_to(ask.y1 + ask.offset_y + ask.height - 1 + grow, height - 1);
    const int span_width = high_x - low_x + 1;
    uint8_t profile[SHADOW_PROFILE_MAX];
    const int level = span_width <= SHADOW_PROFILE_MAX;
    if (level) shadow_round_profile(&shape, low_x, span_width, profile);
    for (int y = low_y; y <= high_y; y++) sweep_row(plane + (size_t) y * (size_t) width, &shape, level ? profile : NULL, low_x, span_width, y);
}

int main(void)
{
    int width, height, count;
    if (scanf("%d %d %d", &width, &height, &count) != 3 || width <= 0 || height <= 0 || width > 4096 || height > 4096) return 2;
    uint8_t *plane = malloc((size_t) width * (size_t) height);
    if (!plane) return 2;
    for (int each = 0; each < count; each++) {
        ask_t ask;
        if (scanf("%d %d %d %d %d %d %d %d %d %d", &ask.x1, &ask.y1, &ask.width, &ask.height, &ask.radius, &ask.blur, &ask.spread, &ask.opacity, &ask.offset_x, &ask.offset_y) != 10) return 2;
        fill_plane(plane, width, height, ask);
        fwrite(plane, 1, (size_t) width * (size_t) height, stdout);
    }
    free(plane);
    return 0;
}
