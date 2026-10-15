#pragma once
/* A grab area's arithmetic, LVGL-free; boxes are px, inclusive. @req UI-64 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/* A grab pad in px on each axis. @req HW-95 */
typedef struct { int32_t x, y; } zone_pad_t;

/* The pads that grow a width x height px box's side shorter in mm to a floor that is `floor_x` px across and `floor_y` down. */
static inline zone_pad_t zone_pad_axes(int32_t width, int32_t height, int32_t floor_x, int32_t floor_y)
{
    bool across = (int64_t) width * floor_y < (int64_t) height * floor_x;
    int64_t gap = across ? (int64_t) floor_x - width : (int64_t) floor_y - height, own = across ? floor_x : floor_y;
    if (gap <= 0 || own <= 0) return (zone_pad_t) { 0, 0 };
    int64_t beside = gap * (across ? floor_y : floor_x);   /* whole numbers, as a board has no double unit */
    int32_t along = (int32_t) ((gap + 1) / 2), other = (int32_t) (beside / (2 * own) + (beside % (2 * own) > 0));
    return across ? (zone_pad_t) { along, other } : (zone_pad_t) { other, along };
}

/* A drawn box in px, inclusive, as LVGL's areas are. */
typedef struct { int32_t x1, y1, x2, y2; } zone_box_t;

/* Whether the box grown by `pad` on each axis holds (x, y). */
static inline bool zone_holds(zone_box_t b, zone_pad_t pad, int32_t x, int32_t y)
{
    return x >= b.x1 - pad.x && x <= b.x2 + pad.x && y >= b.y1 - pad.y && y <= b.y2 + pad.y;
}

/* The part two boxes share in *out; false when they share none. */
static inline bool zone_meet(zone_box_t a, zone_box_t b, zone_box_t *out)
{
    *out = (zone_box_t) { a.x1 > b.x1 ? a.x1 : b.x1, a.y1 > b.y1 ? a.y1 : b.y1, a.x2 < b.x2 ? a.x2 : b.x2, a.y2 < b.y2 ? a.y2 : b.y2 };
    return out->x1 <= out->x2 && out->y1 <= out->y2;
}

/* Four times the squared distance from (x, y) to the box's centre: whole numbers, compared only. */
static inline int64_t zone_d2(zone_box_t b, int32_t x, int32_t y)
{
    int64_t dx = 2 * (int64_t) x - b.x1 - b.x2, dy = 2 * (int64_t) y - b.y1 - b.y2;
    return dx * dx + dy * dy;
}

/* (x, y) moved into the box by the least distance. */
static inline void zone_clamp(zone_box_t b, int32_t *x, int32_t *y)
{
    *x = *x < b.x1 ? b.x1 : *x > b.x2 ? b.x2 : *x;
    *y = *y < b.y1 ? b.y1 : *y > b.y2 ? b.y2 : *y;
}
