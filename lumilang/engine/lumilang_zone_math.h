#pragma once
/* A grab area's arithmetic, LVGL-free; boxes are px, inclusive. @req UI-64 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/* A grab pad in px on each axis. @req HW-95 */
typedef struct { int32_t x, y; } zone_pad_t;

/* The pads that grow a width x height px box's side shorter in mm to a floor that is `floor_x` px across and `floor_y` down. */
static inline zone_pad_t zone_pad_axes(double width, double height, double floor_x, double floor_y)
{
    bool across = width * floor_y < height * floor_x;
    double half = (across ? floor_x - width : floor_y - height) / 2.0;
    if (half <= 0) return (zone_pad_t) { 0, 0 };
    return (zone_pad_t) { (int32_t) ceil(across ? half : half * floor_x / floor_y), (int32_t) ceil(across ? half * floor_y / floor_x : half) };
}

/* A drawn box in px, inclusive, as LVGL's areas are. */
typedef struct { int32_t x1, y1, x2, y2; } zone_box_t;

/* Whether the box grown by `pad` on each axis holds (x, y). */
static inline bool zone_holds(zone_box_t b, zone_pad_t pad, int32_t x, int32_t y)
{
    return x >= b.x1 - pad.x && x <= b.x2 + pad.x && y >= b.y1 - pad.y && y <= b.y2 + pad.y;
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
