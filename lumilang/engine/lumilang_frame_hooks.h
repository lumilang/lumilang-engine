/* @req CAP-15 What the engine's drawing hands the frame list (lumilang_frame_list.c) instead of rasterising it. Under
 * LUMILANG_FRAME_LIST only; no firmware build defines it. */
#ifndef LUMILANG_FRAME_HOOKS_INCLUDED
#define LUMILANG_FRAME_HOOKS_INCLUDED

#include <stdbool.h>
#include <stdint.h>

#include "lvgl.h"

#include "lumilang_frame_mesh.h"

enum { FRAME_MARK_LAST = 7, FRAME_PAINT_INKS = 2, FRAME_RAMP_LAST = 4 };   /* PAINT_MARK_DITHER, PAINT_INKS, PAINT_RAMP_CONIC (lumilang_paint.inc asserts them) */

/* A kernel paint as paint_draw_kernel() reads it. */
typedef struct {
    uint8_t ramp, mark, stops, flags, grain, glow, glow_at, via_at, blur;
    uint8_t seed, level, pitch, angle_step, jitter, alpha, count;   /* the mark's, as paint_recipe_t holds them */
    uint8_t opacity;       /* the fill's, the layer's already mixed in */
    uint32_t stop[3];      /* 0xRRGGBB: near, middle, far */
    uint32_t ink;          /* 0xRRGGBB: the mark's */
} lumilang_frame_paint_t;

/* A soft shadow's rounded rectangle as lumilang_shadow_math.h's shadow_round_t and shadow_fall_t hold it, in 1/8 px units. */
typedef struct {
    int32_t centre_x, centre_y, straight_x, straight_y, radius, cosine, sine;
    int32_t half, reach, opacity;
} lumilang_frame_shadow_t;

/* A soft shadow's convex hull as lumilang_shadow_math.h's shadow_polygon_t holds it: its fall, then each edge's fields in shadow_edge_t's order. */
enum { FRAME_HULL_EDGES = 16, FRAME_HULL_EDGE_WORDS = 9 };
typedef struct {
    int32_t count, half, reach, opacity;
    int32_t edge[FRAME_HULL_EDGES][FRAME_HULL_EDGE_WORDS];   /* normal x, y, offset, middle x, y, edge x, y, before, past */
} lumilang_frame_hull_t;

/* Each returns true when the list took the draw: the CPU then draws nothing. */
bool lumilang_frame_polygon(lv_layer_t *layer, const int32_t *points, int count, uint32_t colour, uint8_t opacity, bool masked);
bool lumilang_frame_paint(lv_layer_t *layer, const lumilang_frame_paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, int32_t radius);
/* Whether the list takes a fill over `box` in `colour` at `opacity`: then lumilang_frame_fill() hands its triangles. */
bool lumilang_frame_fill_begin(lv_layer_t *layer, const lv_area_t *box, uint32_t colour, uint8_t opacity);
/* The fill's triangles, each point at (map[0] x + map[1] y + map[2], map[3] x + map[4] y + map[5]) layer pixels; false when the list is full. */
bool lumilang_frame_fill(const lumilang_frame_mesh_t *mesh, const float map[6]);
/* shadow_rows(): `shadow` over `area` in `colour` (0xRRGGBB), not under `knock` (NULL: none), the box whose pixels hide it. */
bool lumilang_frame_shadow(lv_layer_t *layer, const lv_area_t *area, const lumilang_frame_shadow_t *shadow, const lv_area_t *knock, uint32_t colour);
/* shadow_rows() of a hull: `hull` over `area` in `colour` (0xRRGGBB). */
bool lumilang_frame_hull(lv_layer_t *layer, const lv_area_t *area, const lumilang_frame_hull_t *hull, uint32_t colour);
/* A refresh's start on an alpha frame: true when the list cleared the CPU's frame itself, only where the CPU drew last frame. */
bool lumilang_frame_cleared(lv_layer_t *layer);
/* rast_target(): the CPU is about to write `clip` itself; the list notes the box as a piece of the CPU's picture. */
void lumilang_frame_left(lv_layer_t *layer, const lv_area_t *clip);

#endif
