#pragma once
/* A grab area's arithmetic, LVGL-free; boxes are px, inclusive. @req UI-64 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

/* The pad that grows a w x h box's shorter side to `floor`, all three in one unit. */
static inline double zone_pad_auto(double w, double h, double floor)
{
    double side = w < h ? w : h;
    return side < floor ? ceil((floor - side) / 2.0) : 0.0;
}

/* A drawn box in px, inclusive, as LVGL's areas are. */
typedef struct { int32_t x1, y1, x2, y2; } zone_box_t;

/* Whether the box grown by `pad` on every side holds (x, y). */
static inline bool zone_holds(zone_box_t b, int32_t pad, int32_t x, int32_t y)
{
    return x >= b.x1 - pad && x <= b.x2 + pad && y >= b.y1 - pad && y <= b.y2 + pad;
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
