#pragma once
/* A grab area's arithmetic, LVGL-free; boxes are px, inclusive. @req UI-64 */
#include <stdbool.h>
#include <stdint.h>

/* TOUCH.md rule 1's floor in thousandths of a mm, a grab area's default size; test_uicheck.py holds it to touch.json's min_target_mm. */
#define ZONE_FLOOR_MILLI_MM 6500

/* TOUCH.md rule 3: how far from a hit area's edge a press in a gap still goes to it; touch.json's edge_reach_mm. */
#define ZONE_EDGE_REACH_MILLI_MM 1000

/* The pad that grows a w x h box's shorter side to `floor`, all three px. */
static inline int32_t zone_pad_auto(int32_t w, int32_t h, int32_t floor)
{
    int32_t side = w < h ? w : h;
    return side < floor ? (floor - side + 1) / 2 : 0;
}

/* A drawn box in px, inclusive, as LVGL's areas are. */
typedef struct { int32_t x1, y1, x2, y2; } zone_box_t;

/* Whether the box grown by `pad` on every side holds (x, y). */
static inline bool zone_holds(zone_box_t b, int32_t pad, int32_t x, int32_t y)
{
    return x >= b.x1 - pad && x <= b.x2 + pad && y >= b.y1 - pad && y <= b.y2 + pad;
}

/* `v` held within +-INT16_MAX, so two squares of it sum in 32 bits. */
static inline int32_t zone_cap(int32_t v)
{
    return v > INT16_MAX ? INT16_MAX : v < -INT16_MAX ? -INT16_MAX : v;
}

/* Four times the squared distance from (x, y) to the box's centre, compared only; past 16,383 px on an axis all tie. */
static inline int32_t zone_d2(zone_box_t b, int32_t x, int32_t y)
{
    int32_t dx = zone_cap(2 * x - b.x1 - b.x2), dy = zone_cap(2 * y - b.y1 - b.y2);
    return dx * dx + dy * dy;
}

/* (x, y) moved into the box by the least distance. */
static inline void zone_clamp(zone_box_t b, int32_t *x, int32_t *y)
{
    *x = *x < b.x1 ? b.x1 : *x > b.x2 ? b.x2 : *x;
    *y = *y < b.y1 ? b.y1 : *y > b.y2 ? b.y2 : *y;
}

/* The squared distance from (x, y) to the nearest edge of the box grown by `pad`; 0 inside it. */
static inline int32_t zone_edge_d2(zone_box_t b, int32_t pad, int32_t x, int32_t y)
{
    int32_t near_x = x, near_y = y;
    zone_clamp((zone_box_t) { b.x1 - pad, b.y1 - pad, b.x2 + pad, b.y2 + pad }, &near_x, &near_y);
    int32_t dx = zone_cap(x - near_x), dy = zone_cap(y - near_y);
    return dx * dx + dy * dy;
}
