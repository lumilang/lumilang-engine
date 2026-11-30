#pragma once
/* A soft shadow's alpha as a function of the place and of the shape alone, in 32-bit integers and LVGL-free: a rounded
 * rectangle (a box, a disc, a capsule: a line and its width) or a convex polygon, grown by `spread`, softened over
 * `blur`. Every row is its own sweep, no pixel reads another, so a band, a cut or a whole draw give the same pixels.
 * @req UI-137 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "lumilang_imath.h"
#include "lumilang_math.h"

#define SHADOW_UNIT 8                 /* a pixel is 8 units: places and distances are 1/8 px, a pixel's centre 8x + 4 */
#define SHADOW_BLUR_MAX 64            /* px */
#define SHADOW_SPREAD_MAX 32          /* px, either way */
#define SHADOW_OFFSET_MAX 64          /* px, either way */
#define SHADOW_POINTS_MAX 16          /* a polygon's vertices (its hull's) */
#define SHADOW_TURN_ONE 16384         /* sine and cosine in Q14 */

/* The soft band: alpha climbs from 0 to `opacity` over 2 x `half` units, the distance from the grown shape's edge, as the
 * smoothstep that a Gaussian blur of an edge is within a few percent (CSS's blur radius is its two sigma). */
typedef struct {
    int32_t half;       /* half the band's width, units: the blur, never under half a pixel (an edge is not a step) */
    int32_t reach;      /* the distance past which the alpha is 0: `half` plus the spread */
    int32_t scale;      /* the band's width as 256 over it, Q12 */
    int32_t opacity;    /* 0..255 */
} shadow_fall_t;

/* @cost O(1) per call */
LUMIM_FN void shadow_fall_make(shadow_fall_t *fall, int32_t blur, int32_t spread, int32_t opacity)
{
    if (blur > SHADOW_BLUR_MAX) blur = SHADOW_BLUR_MAX;   /* a level ramp holds SHADOW_RAMP_MAX columns of the band */
    fall->half = blur * SHADOW_UNIT < SHADOW_UNIT / 2 ? SHADOW_UNIT / 2 : blur * SHADOW_UNIT;
    fall->reach = fall->half + spread * SHADOW_UNIT;
    fall->scale = (256 << 12) / (2 * fall->half);
    fall->opacity = opacity < 0 ? 0 : opacity > 255 ? 255 : opacity;
}

/* The alpha at `distance` units from the shape's edge, negative inside. */
static inline int32_t shadow_alpha(const shadow_fall_t *fall, int32_t distance)
{
    int32_t across = fall->reach - distance;
    if (across <= 0) return 0;
    if (across >= 2 * fall->half) return fall->opacity;
    int32_t ramp = (across * fall->scale) >> 12;                  /* 0..256 */
    int32_t soft = (ramp * ramp * (768 - 2 * ramp)) >> 16;        /* 3r^2 - 2r^3, 0..256 */
    return (soft * fall->opacity) >> 8;
}

/* The root of dx^2 + dy^2 = `square`: the larger side and a little under half the smaller as a guess (within 6 %), then one
 * Newton step, within 0.2 %. A pure function of the offset, so a row's pixels do not depend on where a draw began it; a
 * bit-by-bit root costs ten times as much. */
static inline int32_t shadow_root_pair(int32_t across, int32_t down, int32_t square)
{
    int32_t first = across < 0 ? -across : across, second = down < 0 ? -down : down;
    int32_t big = first > second ? first : second, small = first > second ? second : first;
    int32_t guess = (big * 31 + small * 13) >> 5;
    return guess ? (guess + square / guess) >> 1 : 0;
}

static inline int32_t shadow_absolute(int32_t value) { return value < 0 ? -value : value; }

/* The square of a vector of units, unsigned: a 4096 px box's diagonal is 2^31 of them, one past a signed int. */
static inline uint32_t shadow_square_sum(int32_t across, int32_t down)
{
    return (uint32_t) across * (uint32_t) across + (uint32_t) down * (uint32_t) down;
}

/* ------------------------------------------------------ a rounded rectangle --- */

/* A rounded rectangle turned by (cosine, sine): a box (turn 0), a disc (no straight run) or a capsule (a line's half
 * width as the radius, its length the straight run). Places are in the layer's units. */
typedef struct {
    int32_t centre_x, centre_y;
    int32_t straight_x, straight_y;   /* the half sides less the radius, where each corner begins */
    int32_t radius;
    int32_t cosine, sine;             /* Q14 */
    int32_t far_square;               /* (radius + reach) squared: past it a corner pixel is 0 */
    shadow_fall_t fall;
} shadow_round_t;

/* @cost O(1) per call */
LUMIM_FN void shadow_round_make(shadow_round_t *shape, int32_t centre_x, int32_t centre_y, int32_t half_x, int32_t half_y,
                              int32_t radius, int32_t cosine, int32_t sine, const shadow_fall_t *fall)
{
    if (radius > half_x) radius = half_x;
    if (radius > half_y) radius = half_y;
    if (radius < 0) radius = 0;
    shape->centre_x = centre_x;
    shape->centre_y = centre_y;
    shape->straight_x = half_x - radius;
    shape->straight_y = half_y - radius;
    shape->radius = radius;
    shape->cosine = cosine;
    shape->sine = sine;
    shape->fall = *fall;
    int32_t far = radius + fall->reach;
    shape->far_square = far > 0 ? far * far : 0;
}

/* The quotient of `value` by `divisor` > 0, rounded down. */
static inline int32_t shadow_floor_divide(int32_t value, int32_t divisor)
{
    return value >= 0 ? value / divisor : -((-value + divisor - 1) / divisor);
}

/* [*low, *high] narrowed to the steps k where -bound <= start + step k <= bound; false when none are left. */
LUMIM_FN bool shadow_steps_within(int32_t start, int32_t step, int32_t bound, int32_t *low, int32_t *high)
{
    if (bound < 0) return false;
    if (step == 0) return start >= -bound && start <= bound;
    int32_t size = shadow_absolute(step), top, bottom;
    if (step > 0) {   /* k >= ceil((-bound - start) / size), k <= floor((bound - start) / size) */
        top = shadow_floor_divide(bound - start, size);
        bottom = -shadow_floor_divide(start + bound, size);
    } else {          /* size k <= start + bound, size k >= start - bound */
        top = shadow_floor_divide(start + bound, size);
        bottom = -shadow_floor_divide(bound - start, size);
    }
    if (bottom > *low) *low = bottom;
    if (top < *high) *high = top;
    return *low <= *high;
}

/* The columns [*first, *last] of the `count` from `x` on row `y` that the shadow can reach: the shape's turned box grown
 * by the band. False when none. */
/* @cost O(1) per call */
LUMIM_FN bool shadow_round_span(const shadow_round_t *shape, int32_t x, int32_t y, int32_t count, int32_t *first, int32_t *last)
{
    int32_t across = x * SHADOW_UNIT + SHADOW_UNIT / 2 - shape->centre_x, down = y * SHADOW_UNIT + SHADOW_UNIT / 2 - shape->centre_y;
    int32_t reach = shape->radius + shape->fall.reach;
    int32_t low = 0, high = count - 1;
    if (!shadow_steps_within(across * shape->cosine + down * shape->sine, SHADOW_UNIT * shape->cosine,
                             (shape->straight_x + reach) * SHADOW_TURN_ONE, &low, &high))
        return false;
    if (!shadow_steps_within(down * shape->cosine - across * shape->sine, -SHADOW_UNIT * shape->sine,
                             (shape->straight_y + reach) * SHADOW_TURN_ONE, &low, &high))
        return false;
    *first = low;
    *last = high;
    return true;
}

/* `count` pixels of row `y` from column `x`: alpha 0..255 into `out`. */
/* @cost O(count) per call; count <= 800 */
LUMIM_FN void shadow_round_row(const shadow_round_t *shape, int32_t x, int32_t y, int32_t count, uint8_t *out)
{
    int32_t across = x * SHADOW_UNIT + SHADOW_UNIT / 2 - shape->centre_x, down = y * SHADOW_UNIT + SHADOW_UNIT / 2 - shape->centre_y;
    int32_t along = across * shape->cosine + down * shape->sine, beside = down * shape->cosine - across * shape->sine;
    const int32_t along_step = SHADOW_UNIT * shape->cosine, beside_step = -SHADOW_UNIT * shape->sine;
    for (int32_t index = 0; index < count; index++, along += along_step, beside += beside_step) {
        int32_t past_x = shadow_absolute(along >> 14) - shape->straight_x, past_y = shadow_absolute(beside >> 14) - shape->straight_y;
        int32_t distance;
        if (past_x > 0 && past_y > 0) {
            uint32_t square = shadow_square_sum(past_x, past_y);   /* hazard: a 4096 px radius' two overshoots pass a signed int */
            if (square >= (uint32_t) shape->far_square) {
                out[index] = 0;
                continue;
            }
            distance = shadow_root_pair(past_x, past_y, (int32_t) square) - shape->radius;
        } else {
            distance = (past_x > past_y ? past_x : past_y) - shape->radius;
        }
        out[index] = (uint8_t) shadow_alpha(&shape->fall, distance);
    }
}

/* An axis-aligned shape (turn 0) reads its pixels by row. Past the corner arcs a pixel's distance is the larger of its two
 * straight overshoots, so its alpha is the lesser of its column's and its row's: a row is one alpha along the columns
 * whose own is the opacity (a span), and a column's own, the same both sides, comes from a ramp written once a draw.
 * Inside a corner's square a pixel takes its root. Every number is the one shadow_round_row() gives the pixel. */

/* hazard: one ramp serves both ends only where the end columns are mirror images, so the centre lies on a half pixel across. */
static inline bool shadow_level_holds(const shadow_round_t *shape)
{
    _Static_assert((SHADOW_UNIT / 2 & (SHADOW_UNIT / 2 - 1)) == 0, "half a pixel is a power of two units: a mask finds a centre off it");
    return !(shape->sine | (shape->centre_x & (SHADOW_UNIT / 2 - 1))) && shadow_absolute(shape->cosine) == SHADOW_TURN_ONE;
}

/* Columns a ramp holds: the band, 2 x half units, is at most 2 x SHADOW_BLUR_MAX px, and one more where it starts. */
#define SHADOW_RAMP_MAX (2 * SHADOW_BLUR_MAX + 2)

typedef struct {
    int32_t left, right;                     /* the columns the shadow reaches, a mirror pair about the centre */
    int32_t straight_left, straight_right;   /* the columns on the straight run across: no corner on any row */
    int32_t ramp_count;                      /* columns in from either end that take `ramp`; past them the opacity */
    uint8_t ramp[SHADOW_RAMP_MAX];           /* a column's own alpha, by how many columns in from its end */
} shadow_level_t;

/* The columns of an axis-aligned `shape`, once a draw; false when it reaches none. */
/* @cost O(SHADOW_RAMP_MAX) per call */
LUMIM_FN bool shadow_level_make(const shadow_round_t *shape, shadow_level_t *level)
{
    const int32_t centre = shape->centre_x - SHADOW_UNIT / 2, bound = shape->straight_x + shape->radius + shape->fall.reach;
    level->left = -shadow_floor_divide(bound - centre, SHADOW_UNIT);   /* 8 x + 4 - centre_x >= -bound */
    level->right = shadow_floor_divide(centre + bound, SHADOW_UNIT);
    level->straight_left = -shadow_floor_divide(shape->straight_x - centre, SHADOW_UNIT);
    level->straight_right = shadow_floor_divide(centre + shape->straight_x, SHADOW_UNIT);
    if (level->left > level->right) return false;
    int32_t across = shadow_absolute(level->left * SHADOW_UNIT - centre), count = 0;
    for (; count < SHADOW_RAMP_MAX; count++, across -= SHADOW_UNIT) {
        int32_t alpha = shadow_alpha(&shape->fall, shadow_absolute(across) - shape->straight_x - shape->radius);
        if (alpha >= shape->fall.opacity) break;
        level->ramp[count] = (uint8_t) alpha;
        if (level->left + count >= level->right - count) {   /* met in the middle: no column is further in */
            count++;
            break;
        }
    }
    level->ramp_count = count;
    return true;
}

/* How far row `y` lies past the straight run down, in units: 0 or less on the straight band, where a row's pixels are its
 * columns' own under its alpha. */
static inline int32_t shadow_level_past(const shadow_round_t *shape, int32_t y)
{
    return shadow_absolute(y * SHADOW_UNIT + SHADOW_UNIT / 2 - shape->centre_y) - shape->straight_y;
}

/* Row `y`'s alpha, and the columns [*flat_from, *flat_to] that take it whole (empty when from > to); 0: the row is clear. */
/* @cost O(1) per call */
LUMIM_FN int32_t shadow_level_row(const shadow_round_t *shape, const shadow_level_t *level, int32_t y, int32_t *flat_from, int32_t *flat_to)
{
    const int32_t past_y = shadow_level_past(shape, y);
    if (past_y > 0) {   /* a corner row: the straight run takes the row's alpha, each corner pixel its root */
        *flat_from = level->straight_left;
        *flat_to = level->straight_right;
    } else {            /* the straight band: the columns past the ramps */
        *flat_from = level->left + level->ramp_count;
        *flat_to = level->right - level->ramp_count;
    }
    return shadow_alpha(&shape->fall, past_y - shape->radius);
}

/* One corner pixel: `past_x` and `past_y` units past the straight runs, both over 0. */
static inline int32_t shadow_corner_alpha(const shadow_round_t *shape, int32_t past_x, int32_t past_y)
{
    uint32_t square = shadow_square_sum(past_x, past_y);
    if (square >= (uint32_t) shape->far_square) return 0;
    return shadow_alpha(&shape->fall, shadow_root_pair(past_x, past_y, (int32_t) square) - shape->radius);
}

/* `count` pixels of row `y` from column `x`, `row` its shadow_level_row(): alpha 0..255 into `out`; on the straight band a
 * column outside [level->left, level->right] reads as the nearest end column. */
/* @cost O(count) per call; count <= 800 */
LUMIM_FN void shadow_level_pixels(const shadow_round_t *shape, const shadow_level_t *level, int32_t y, int32_t row, int32_t x,
                               int32_t count, uint8_t *out)
{
    const int32_t past_y = shadow_level_past(shape, y);
    if (past_y <= 0) {
        for (int32_t index = 0, column = x; index < count; index++, column++) {
            int32_t inward = column - level->left < level->right - column ? column - level->left : level->right - column;
            if (inward < 0) inward = 0;   /* a column outside [left, right] takes the end column's ramp, never ramp[-1] */
            int32_t own = inward < level->ramp_count ? level->ramp[inward] : shape->fall.opacity;
            out[index] = (uint8_t) (own < row ? own : row);
        }
        return;
    }
    int32_t across = x * SHADOW_UNIT + SHADOW_UNIT / 2 - shape->centre_x;
    for (int32_t index = 0; index < count; index++, across += SHADOW_UNIT) {
        int32_t past_x = shadow_absolute(across) - shape->straight_x;
        out[index] = (uint8_t) (past_x > 0 ? shadow_corner_alpha(shape, past_x, past_y) : row);
    }
}

/* -------------------------------------------------------- a convex polygon --- */

typedef struct {
    int32_t normal_x, normal_y;   /* the outward unit normal, Q14 */
    int32_t offset;               /* normal . a vertex, Q14 units */
    int32_t middle_x, middle_y;   /* the edge's first vertex and half the edge (rounded down), units */
    int32_t edge_x, edge_y;       /* from the first vertex to the second */
    int32_t before, past;         /* a pixel's offset from the middle dotted with the edge lies between them when its foot is on the edge */
} shadow_edge_t;

typedef struct {
    int32_t count;
    shadow_fall_t fall;
    shadow_edge_t edge[SHADOW_POINTS_MAX];
} shadow_polygon_t;

typedef struct { int32_t x, y; } shadow_point_t;

/* The sign of the cross product of (second - first) and (third - first): -1, 0 or 1. */
static inline int shadow_cross(shadow_point_t first, shadow_point_t second, shadow_point_t third)
{
    return fixed_cross_sign(second.x - first.x, third.y - first.y, second.y - first.y, third.x - first.x);
}

#define SHADOW_HULL_MAX 32   /* points a hull is taken of: a polygon's, or a 3D shadow's corners (lumilang_scene3d.inc) */

/* Of `count` points (at most SHADOW_HULL_MAX), the indices of their convex hull into `order`, counter-clockwise on a
 * y-up page (clockwise on the screen): Andrew's chain over them sorted by x, then y, equal ones in their order; how many. */
/* @cost O(count^2) per call; count <= SHADOW_HULL_MAX (an insertion sort) */
LUMIM_CALL int32_t shadow_hull_order(const shadow_point_t *points, int32_t count, uint8_t *order)
{
    uint8_t sorted[SHADOW_HULL_MAX], chain[2 * SHADOW_HULL_MAX + 2];
    for (int32_t at = 0; at < count; at++) {
        int32_t slot = at;
        for (; slot > 0 && (points[sorted[slot - 1]].x > points[at].x ||
                            (points[sorted[slot - 1]].x == points[at].x && points[sorted[slot - 1]].y > points[at].y)); slot--)
            sorted[slot] = sorted[slot - 1];
        sorted[slot] = (uint8_t) at;
    }
    int32_t size = 0;
    for (int32_t at = 0; at < count; at++) {
        while (size >= 2 && shadow_cross(points[chain[size - 2]], points[chain[size - 1]], points[sorted[at]]) <= 0) size--;
        chain[size++] = sorted[at];
    }
    for (int32_t at = count - 2, floor_size = size + 1; at >= 0; at--) {
        while (size >= floor_size && shadow_cross(points[chain[size - 2]], points[chain[size - 1]], points[sorted[at]]) <= 0) size--;
        chain[size++] = sorted[at];
    }
    if (size > 1) size--;   /* the first point comes round again */
    memcpy(order, chain, (size_t) size);
    return size;
}

/* The convex hull of `count` points into `hull`, as shadow_hull_order() orders it; the count it has, at most
 * SHADOW_POINTS_MAX, or 0 when the points are a line or fewer. */
/* @cost O(count^2) per call; count <= SHADOW_POINTS_MAX */
LUMIM_FN int32_t shadow_hull(const shadow_point_t *points, int32_t count, shadow_point_t *hull)
{
    if (count < 3 || count > SHADOW_POINTS_MAX) return 0;
    uint8_t order[SHADOW_POINTS_MAX];
    int32_t size = shadow_hull_order(points, count, order);
    if (size < 3) return 0;
    for (int32_t at = 0; at < size; at++) hull[at] = points[order[at]];
    return size;
}

/* A polygon's hull as edges with outward normals; false when it has no area. `points` in units, up to SHADOW_POINTS_MAX of them. The
 * hull is what a shadow follows: a concave outline's shadow is its hull's. */
/* @cost O(count^2) per call; count <= SHADOW_POINTS_MAX */
LUMIM_FN bool shadow_polygon_make(shadow_polygon_t *polygon, shadow_point_t *points, int32_t count, const shadow_fall_t *fall)
{
    shadow_point_t hull[SHADOW_POINTS_MAX];
    int32_t size = shadow_hull(points, count, hull);
    if (!size) return false;
    polygon->count = size;
    polygon->fall = *fall;
    for (int32_t at = 0; at < size; at++) {   /* the chain runs counter-clockwise for a y-up page: on the screen, the outward side is right of the edge */
        shadow_point_t start = hull[at], end = hull[(at + 1) % size];
        int32_t edge_x = end.x - start.x, edge_y = end.y - start.y;
        int32_t length = (int32_t) lumim_isqrt(shadow_square_sum(edge_x, edge_y));
        if (length < 1) return false;
        shadow_edge_t *edge = &polygon->edge[at];
        edge->normal_x = edge_y * SHADOW_TURN_ONE / length;   /* an edge of a 4096 px box is under 2^16 units: the product fits 31 bits */
        edge->normal_y = -edge_x * SHADOW_TURN_ONE / length;
        edge->offset = edge->normal_x * start.x + edge->normal_y * start.y;
        const int32_t half_dot = (edge_x >> 1) * edge_x + (edge_y >> 1) * edge_y;   /* about half the edge's square */
        edge->middle_x = start.x + (edge_x >> 1);
        edge->middle_y = start.y + (edge_y >> 1);
        edge->edge_x = edge_x;
        edge->edge_y = edge_y;
        edge->before = -half_dot;
        edge->past = (int32_t) (shadow_square_sum(edge_x, edge_y) - (uint32_t) half_dot);
    }
    return true;
}

/* The columns [*first, *last] of the `count` from `x` on row `y` where every edge's half plane, moved out by the band,
 * holds: the hull grown by its reach with mitred corners, a superset of where alpha is not 0. */
/* @cost O(edges) per call; edges <= 16 */
LUMIM_FN bool shadow_polygon_span(const shadow_polygon_t *polygon, int32_t x, int32_t y, int32_t count, int32_t *first, int32_t *last)
{
    int32_t low = 0, high = count - 1;
    const int32_t down = y * SHADOW_UNIT + SHADOW_UNIT / 2, base = x * SHADOW_UNIT + SHADOW_UNIT / 2;
    for (int32_t at = 0; at < polygon->count; at++) {
        const shadow_edge_t *edge = &polygon->edge[at];
        /* normal . p - offset <= reach, p's column 8 (x + k) + 4:  step k <= room - normal_x base */
        int32_t room = polygon->fall.reach * SHADOW_TURN_ONE + edge->offset - edge->normal_y * down - edge->normal_x * base;
        int32_t step = SHADOW_UNIT * edge->normal_x;
        if (step == 0) {
            if (room < 0) return false;
        } else if (step > 0) {
            int32_t top = shadow_floor_divide(room, step);
            if (top < high) high = top;
        } else {
            int32_t bottom = -shadow_floor_divide(room, -step);
            if (bottom > low) low = bottom;
        }
    }
    *first = low;
    *last = high;
    return low <= high;
}

/* The distance, in units, from a pixel at (across, down) that lies outside the hull to its edge: the foot of the perpendicular
 * where that falls on an edge that has the pixel on its outer side (no root: the distance is the line's), else the nearest
 * edge end, one root. `held[at]` is the pixel's signed distance to edge `at`'s line, Q14, one pixel on. */
/* @cost O(edges) per pixel; edges <= 16 */
LUMIM_FN int32_t shadow_polygon_outside(const shadow_polygon_t *polygon, int32_t across, int32_t down, const int32_t *held)
{
    int32_t perpendicular = INT32_MAX, end_x = 0, end_y = 0;
    uint32_t end_square = UINT32_MAX;
    for (int32_t at = 0; at < polygon->count; at++) {
        const shadow_edge_t *edge = &polygon->edge[at];
        int32_t side = held[at] - SHADOW_UNIT * edge->normal_x;
        if (side <= 0) continue;
        int32_t from_x = across - edge->middle_x, from_y = down - edge->middle_y;
        int32_t along = from_x * edge->edge_x + from_y * edge->edge_y;   /* from the middle, under 2^31 for the longest edge a 4096 px box holds */
        if (along > edge->before && along < edge->past) {
            if ((side >> 14) < perpendicular) perpendicular = side >> 14;
            continue;
        }
        from_x += edge->edge_x >> 1;
        from_y += edge->edge_y >> 1;
        if (along >= edge->past) {
            from_x -= edge->edge_x;
            from_y -= edge->edge_y;
        }
        uint32_t square = shadow_square_sum(from_x, from_y);
        if (square < end_square) {
            end_square = square;
            end_x = from_x;
            end_y = from_y;
        }
    }
    if (end_square > INT32_MAX) return perpendicular;   /* no vertex, or one 46,000 units off: past any reach, and a negative square for the root */
    int32_t end = shadow_root_pair(end_x, end_y, (int32_t) end_square);
    return end < perpendicular ? end : perpendicular;
}

/* `count` pixels of row `y` from column `x`: alpha 0..255 into `out`. A pixel inside is the depth to the nearest edge's line,
 * which the largest of the edges' signed distances is; outside, the nearest point is on an edge that has the pixel on its
 * outer side: the foot of the perpendicular where that falls on the edge (no root: the distance is the line's), else the
 * edge's end, one root. */
/* @cost O(count x edges) per call; count <= 800, edges <= 16 */
LUMIM_FN void shadow_polygon_row(const shadow_polygon_t *polygon, int32_t x, int32_t y, int32_t count, uint8_t *out)
{
    int32_t held[SHADOW_POINTS_MAX];
    const int32_t edges = polygon->count, down = y * SHADOW_UNIT + SHADOW_UNIT / 2;
    int32_t across = x * SHADOW_UNIT + SHADOW_UNIT / 2;
    for (int32_t at = 0; at < edges; at++) held[at] = polygon->edge[at].normal_x * across + polygon->edge[at].normal_y * down - polygon->edge[at].offset;
    for (int32_t index = 0; index < count; index++, across += SHADOW_UNIT) {
        int32_t most = INT32_MIN;
        for (int32_t at = 0; at < edges; at++) {
            if (held[at] > most) most = held[at];
            held[at] += SHADOW_UNIT * polygon->edge[at].normal_x;   /* the next pixel's; this one's is `held[at]` less that */
        }
        int32_t distance = most >> 14;
        if (most > 0) {
            if (distance >= polygon->fall.reach) {
                out[index] = 0;
                continue;
            }
            distance = shadow_polygon_outside(polygon, across, down, held);
        }
        out[index] = (uint8_t) shadow_alpha(&polygon->fall, distance);
    }
}
