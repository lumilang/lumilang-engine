#pragma once
/* A node's soft shadow or glow outside its box: a rounded rectangle, a disc, a line's capsule or a polygon's hull drawn
 * from the shape's own distance, straight into the layer's buffer beneath what the node paints. A part of lumilang.c.
 * @req UI-137 @lumilang-cap shadow if LUMILANG_SHADOW */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* What this image draws of it: 1 the shadow (a glow is a shadow with no offset), 0 none, and a document stating any
 * shadow key is refused whole (adopt_doc()). PANEL_SHADOW sets it per image (lumilang/ports/esp-idf); a host and the
 * browser build 1. */
#ifndef LUMILANG_SHADOW
#define LUMILANG_SHADOW 1
#endif
#if !LUMILANG_SHADOW
#define SHADOW_REFUSED 1
#endif

/* A polygon's hull is cast only by a `line` or `polygon`: an image without lines leaves its rows out (UI-208). */
#define SHADOW_POLYGONS LUMILANG_LINES

/* What a node that states a shadow keeps: 10 B and one event record on a 32-bit target. */
LUMILANG_UNPADDED_BEGIN
typedef struct {
    int16_t offset_x, offset_y;   /* px */
    int8_t spread;                /* px */
    uint8_t blur;                 /* px */
    uint8_t opacity;              /* 0..255 */
    lv_color_t color;
} shadow_t;
LUMILANG_UNPADDED_END

#if LUMILANG_SHADOW
#include "lumilang_shadow_math.h"

#define SHADOW_CHUNK 128   /* pixels a row kernel fills before they are blended */
#define SHADOW_FLAT_MIN 16   /* a level row's run of one alpha from which a span costs less than its pixels */
#define SHADOW_OPACITY_DEFAULT 102   /* 40 %: what a shadow states no `shadow-opacity` for */
_Static_assert(LUMIK_SHADOW_OPACITY == LUMIK_SHADOW_X + 5, "a shadow's keys are the schema's six after fill-blur, in a row");
/* hazard: past these sides, px, the kernel's 32-bit units can wrap: a box's or a capsule's area, and an outline's node, whose edges are squared */
#define SHADOW_SIDE_MAX 11000
#define SHADOW_OUTLINE_SIDE_MAX 4096

/* How far past its box a shadow reaches: the offset, the spread and the blur, and an edge pixel. */
static int32_t shadow_reach(const shadow_t *shadow)
{
    int32_t offset = LV_MAX(shadow_absolute(shadow->offset_x), shadow_absolute(shadow->offset_y));
    return offset + LV_MAX(shadow->spread, 0) + shadow->blur + 1;
}

/* The box a shadow is not drawn under: what its pixels hide, less a pixel all round for the box's own soft edge. */
typedef struct { lv_area_t box; int32_t radius; } shadow_knock_t;

/* The columns on row `y` the box hides, [*from, *to]; false on the box's edge rows, outside it, or with nothing left. */
/* @cost O(1) per call; as box_round_inset */
static bool shadow_knock_span(const shadow_knock_t *knock, int32_t y, int32_t *from, int32_t *to)
{
    const lv_area_t *box = &knock->box;
    if (y <= box->y1 || y >= box->y2) return false;
    int32_t inset = 0, edge = y - box->y1 < box->y2 - y ? y - box->y1 : box->y2 - y;   /* rows in from the nearer edge */
    if (edge < knock->radius) inset = box_round_inset(knock->radius, 2 * (knock->radius - edge) - 1);
    *from = box->x1 + inset + 1;
    *to = box->x2 - inset - 1;
    return *from <= *to;
}

/* shadow_blend565() in one byte order: a row pixel by pixel; rows below it down each column, where a pixel like the one
 * above takes its mix. */
/* @cost O(count x rows) per call; count <= SHADOW_CHUNK, rows <= a band's lines */
static inline __attribute__((always_inline)) void shadow_blend_rows(uint8_t *top, int32_t stride, int32_t rows, int32_t count,
                                                                   const uint8_t *alpha, uint32_t spread, bool swapped)
{
    uint16_t *pixels = (uint16_t *) top;
    if (rows == 1) {
        for (int32_t index = 0; index < count; index++) {
            const uint32_t weight = ((uint32_t) alpha[index] + 4) >> 3;
            if (weight) pixels[index] = color_fill_mix_stored(spread, pixels[index], weight, swapped);
        }
        return;
    }
    for (int32_t index = 0; index < count; index++) {
        const uint32_t weight = ((uint32_t) alpha[index] + 4) >> 3;
        if (!weight) continue;
        uint16_t *pixel = pixels + index, ground = (uint16_t) ~*pixel, mixed = 0;   /* the first pixel misses */
        for (int32_t row = 0; row < rows; row++, pixel = (uint16_t *) ((uint8_t *) pixel + stride)) {
            if (*pixel != ground) {
                ground = *pixel;
                mixed = color_fill_mix_stored(spread, ground, weight, swapped);
            }
            *pixel = mixed;
        }
    }
}

/* `count` pixels of an RGB565 layer, either byte order, from (x, y) and on the `rows` rows below, mixed with the target's colour
 * at `alpha` each, the same alpha a column on every row: the mix a span makes (color_fill_mix_stored()), the colour spread
 * once (a weight of 0 leaves the pixel, alpha under 4; 32 sets the colour). */
/* @cost O(count x rows) per call; count <= SHADOW_CHUNK */
static void shadow_blend565(const rast_target_t *target, int32_t x, int32_t y, int32_t rows, int32_t count, const uint8_t *alpha)
{
    _Static_assert((LV_OPA_MAX + 4) / 8 == 32 && (LV_OPA_MIN + 1 + 4) / 8 == 0, "a span's shortcuts are the weights 0 and 32");
    PIXEL_METER_PX(LUMILANG_PX_KERNEL, count * rows);
    uint8_t *top = target->base + (size_t) (y - target->clip.y1) * (size_t) target->stride + (size_t) (x - target->clip.x1) * 2;
    const uint32_t spread = rast_spread(target->c16);
    if (target->cf == LV_COLOR_FORMAT_RGB565) shadow_blend_rows(top, target->stride, rows, count, alpha, spread, false);
    else shadow_blend_rows(top, target->stride, rows, count, alpha, spread, true);
}

/* `count` pixels from (x, y) and on the `rows` rows below mixed with the target's colour at `alpha` each. */
/* @cost O(count x rows) per call; count <= SHADOW_CHUNK; bounded: the run scan and rast_span cover each pixel once */
static void shadow_blend(const rast_target_t *target, int32_t x, int32_t y, int32_t rows, int32_t count, const uint8_t *alpha)
{
    if (target->bpp == 2 && !target->mask && !target->whole) {
        shadow_blend565(target, x, y, rows, count, alpha);
        return;
    }
    for (int32_t row = y; row < y + rows; row++)
        for (int32_t index = 0, end; index < count; index = end) {   /* any other format: runs of one alpha, as a polygon fills */
            uint8_t level = alpha[index];
            end = index + 1;
            if (target->whole) level = level > PAINT_BAYER[((row & 3) << 2) + ((x + index) & 3)] * 16 + 8 ? LV_OPA_COVER : 0;
            else while (end < count && alpha[end] == level) end++;
            if (level) rast_span(target, x + index, row, end - index, level);
        }
}

/* What a sweep over a shadow's rows reads: its shape, and for an axis-aligned rounded rectangle its columns. */
typedef struct {
    const void *shape;   /* a shadow_round_t, or with `polygon` a shadow_polygon_t */
    bool polygon, level;
    int32_t row;         /* level: the row's alpha (shadow_level_row()) */
    shadow_level_t columns;
} shadow_sweep_t;

/* Columns [from, to] of `rows` rows from `y`, SHADOW_CHUNK at a time: the alpha of row `y`, which a level band's rows
 * share, then the blend of each row. */
/* @cost O((to - from) x rows) per call; a row of the layer, w <= 800; bounded: rast_span fills the run just read, each pixel once */
static void shadow_run(rast_target_t *target, const shadow_sweep_t *sweep, int32_t y, int32_t rows, int32_t from, int32_t to)
{
    uint8_t alpha[SHADOW_CHUNK];
    for (int32_t at = from; at <= to; at += SHADOW_CHUNK) {
        int32_t count = to - at + 1 < SHADOW_CHUNK ? to - at + 1 : SHADOW_CHUNK;
        if (sweep->level) shadow_level_pixels(sweep->shape, &sweep->columns, y, sweep->row, at, count, alpha);
        else if (SHADOW_POLYGONS && sweep->polygon) shadow_polygon_row(sweep->shape, at, y, count, alpha);
        else shadow_round_row(sweep->shape, at, y, count, alpha);
        shadow_blend(target, at, y, rows, count, alpha);
    }
}

/* Columns [from, to] of `rows` level rows from `y`: those in [flat_from, flat_to] one span of the row's alpha a row, the
 * rest pixel by pixel. */
/* @cost O((to - from) x rows) per call; as shadow_run; bounded: the rows loop spans each row's flat run once */
static void shadow_level_piece(rast_target_t *target, const shadow_sweep_t *sweep, int32_t y, int32_t rows, int32_t from, int32_t to,
                               int32_t flat_from, int32_t flat_to)
{
    if (from > to) return;
    flat_from = LV_MAX(flat_from, from);
    flat_to = LV_MIN(flat_to, to);
    if (flat_to - flat_from + 1 < SHADOW_FLAT_MIN || target->whole) {   /* a 1-bit panel thresholds each pixel by its place */
        shadow_run(target, sweep, y, rows, from, to);
        return;
    }
    shadow_run(target, sweep, y, rows, from, flat_from - 1);
    for (int32_t row = y; row < y + rows; row++) rast_span(target, flat_from, row, flat_to - flat_from + 1, (lv_opa_t) sweep->row);
    shadow_run(target, sweep, y, rows, flat_to + 1, to);
}

/* Which columns a band of rows draws: the shadow's, its flat run and the span its box hides (hidden_from > to: none). */
typedef struct { int32_t from, to, flat_from, flat_to, hidden_from, hidden_to; } shadow_cut_t;

static inline bool shadow_cut_same(const shadow_cut_t *one, const shadow_cut_t *other)
{
    return one->from == other->from && one->to == other->to && one->flat_from == other->flat_from && one->flat_to == other->flat_to
           && one->hidden_from == other->hidden_from && one->hidden_to == other->hidden_to;
}

/* `rows` rows from `y` cut alike: before the hidden span, then after it. */
/* @cost O(w x rows) per call; as shadow_level_piece */
static void shadow_cut_draw(rast_target_t *target, const shadow_sweep_t *sweep, int32_t y, int32_t rows, const shadow_cut_t *cut)
{
    shadow_level_piece(target, sweep, y, rows, cut->from, LV_MIN(cut->to, cut->hidden_from - 1), cut->flat_from, cut->flat_to);
    if (cut->hidden_from <= cut->to)
        shadow_level_piece(target, sweep, y, rows, LV_MAX(cut->from, cut->hidden_to + 1), cut->to, cut->flat_from, cut->flat_to);
}

/* Level rows of the straight band that share one alpha and one cut, waiting to be drawn as one block. */
typedef struct { shadow_cut_t cut; int32_t y, rows, alpha; } shadow_block_t;

/* Whether a band row of `alpha` and `cut` is the block's last row again: then the block holds it. */
static inline bool shadow_block_joins(shadow_block_t *block, const shadow_cut_t *cut, int32_t alpha)
{
    if (!block->rows || alpha != block->alpha || !shadow_cut_same(cut, &block->cut)) return false;
    block->rows++;
    return true;
}

/* The sweep of `shape` and the columns [*low, *high] of `clip` it can reach, an axis-aligned rectangle's from its level
 * columns; empty (*low > *high) when none. */
/* @cost O(SHADOW_RAMP_MAX) per draw; as shadow_level_make */
static inline void shadow_sweep_open(shadow_sweep_t *sweep, const void *shape, bool polygon, const lv_area_t *clip, int32_t *low,
                                     int32_t *high)
{
    const shadow_round_t *round = shape;
    sweep->shape = shape;
    sweep->polygon = polygon;
    sweep->row = 0;
    sweep->level = !polygon && shadow_level_holds(round);
    *low = clip->x1;
    *high = clip->x2;
    if (!sweep->level) return;
    if (!shadow_level_make(round, &sweep->columns)) {
        *high = *low - 1;
        return;
    }
    *low = LV_MAX(*low, sweep->columns.left);
    *high = LV_MIN(*high, sweep->columns.right);
}

/* The block drawn, if it holds rows, under its own alpha; then empty. */
/* @cost O(w x rows) per call; as shadow_cut_draw */
static void shadow_block_flush(rast_target_t *target, shadow_sweep_t *sweep, shadow_block_t *block)
{
    if (!block->rows) return;
    const int32_t row_was = sweep->row;
    sweep->row = block->alpha;
    shadow_cut_draw(target, sweep, block->y, block->rows, &block->cut);
    sweep->row = row_was;
    block->rows = 0;
}

/* Row `y`'s cut into `*cut` and whether it lies on the straight band; false when the row is done: outside a turned shape's
 * reach, or drawn here whole (a turned capsule or a hull has no flat run and hides nothing). */
/* @cost O(w) per row; a turned row's pixels, as shadow_run */
static inline bool shadow_row_cut(rast_target_t *target, shadow_sweep_t *sweep, const shadow_knock_t *knock, int32_t y, int32_t low,
                                  int32_t high, shadow_cut_t *cut, bool *banded)
{
    *cut = (shadow_cut_t) { low, high, 1, 0, high + 1, high };
    *banded = false;
    if (sweep->level) {
        sweep->row = shadow_level_row(sweep->shape, &sweep->columns, y, &cut->flat_from, &cut->flat_to);
        *banded = shadow_level_past(sweep->shape, y) <= 0;
    } else {
        int32_t first = 0, last = -1, width = target->clip.x2 - target->clip.x1 + 1;
        if (!(SHADOW_POLYGONS && sweep->polygon ? shadow_polygon_span(sweep->shape, target->clip.x1, y, width, &first, &last)
                             : shadow_round_span(sweep->shape, target->clip.x1, y, width, &first, &last)))
            return false;
        cut->from = target->clip.x1 + first;
        cut->to = target->clip.x1 + last;
        if (!knock) {
            shadow_run(target, sweep, y, 1, cut->from, cut->to);
            return false;
        }
    }
    if (knock && !shadow_knock_span(knock, y, &cut->hidden_from, &cut->hidden_to)) cut->hidden_from = cut->to + 1;
    return true;
}

#if LUMILANG_FRAME_LIST
_Static_assert(SHADOW_UNIT == 8 && SHADOW_TURN_ONE == 16384, "lumilang_frame_list.c shadow_item() and its shader read a shadow in these units");

/* Whether the host's frame list took a hull's shadow, its edges as shadow_polygon_make() made them. @req CAP-15 */
static bool shadow_hull_listed(lv_layer_t *layer, const shadow_t *shadow, const lv_area_t *area, const shadow_polygon_t *polygon)
{
    _Static_assert(SHADOW_POINTS_MAX == FRAME_HULL_EDGES && sizeof(shadow_edge_t) == FRAME_HULL_EDGE_WORDS * sizeof(int32_t), "lumilang_frame_hull_t carries shadow_edge_t's fields");
    lumilang_frame_hull_t hull = { polygon->count, polygon->fall.half, polygon->fall.reach, polygon->fall.opacity, { { 0 } } };
    memcpy(hull.edge, polygon->edge, (size_t) polygon->count * sizeof(shadow_edge_t));
    return lumilang_frame_hull(layer, area, &hull, lv_color_to_u32(shadow->color) & 0xFFFFFF);
}

/* Whether the host's frame list took the shadow of a rounded rectangle (`shape`): the rows below then draw nothing. @req CAP-15 */
static bool shadow_listed(lv_layer_t *layer, const shadow_t *shadow, const lv_area_t *area, const shadow_round_t *shape, const shadow_knock_t *knock)
{
    const lumilang_frame_shadow_t listed = { shape->centre_x, shape->centre_y, shape->straight_x, shape->straight_y, shape->radius,
                                          shape->cosine, shape->sine, shape->fall.half, shape->fall.reach, shape->fall.opacity };
    return lumilang_frame_shadow(layer, area, &listed, knock ? &knock->box : NULL, lv_color_to_u32(shadow->color) & 0xFFFFFF);
}
#endif

/* The shadow of `shape` (a shadow_round_t, or with `polygon` a shadow_polygon_t) over `area` in the layer's band, row by row;
 * `knock` the box it is not drawn under, or NULL. Level rows of the straight band that take one alpha and one cut are
 * drawn as one block: their pixels are the same row's. */
/* @cost O(w x h) per draw; the area's pixels in this band, w <= 800, h <= 40; bounded: a block's rows are drawn once, by the rows it holds */
static void shadow_rows(lv_layer_t *layer, const shadow_t *shadow, const lv_area_t *area, const void *shape, bool polygon,
                        const shadow_knock_t *knock)
{
#if LUMILANG_FRAME_LIST
    if (polygon ? shadow_hull_listed(layer, shadow, area, shape) : shadow_listed(layer, shadow, area, shape, knock)) return;
#endif
    rast_target_t target;
    struct rast_pend pending = { 0 };
    if (!rast_target(layer, area, shadow->color, LV_OPA_COVER, NULL, &target)) return;
    PIXEL_METER_CALL(LUMILANG_PX_KERNEL);
    PIXEL_METER_KIND(LUMILANG_PX_KERNEL);   /* the spans below are the shadow's, not a polygon's */
    target.pend = &pending;
    shadow_sweep_t sweep;
    int32_t low, high;
    shadow_sweep_open(&sweep, shape, polygon, &target.clip, &low, &high);
    shadow_block_t block = { 0 };
    for (int32_t y = target.clip.y1; y <= target.clip.y2 && low <= high; y++) {
        shadow_cut_t cut;
        bool banded;
        if (!shadow_row_cut(&target, &sweep, knock, y, low, high, &cut, &banded)) continue;
        if (banded && shadow_block_joins(&block, &cut, sweep.row)) continue;
        shadow_block_flush(&target, &sweep, &block);
        if (sweep.level && !sweep.row) continue;   /* no pixel of a row is over its row's alpha */
        if (banded) block = (shadow_block_t) { cut, y, 1, sweep.row };   /* a band row starts a block the next rows may join */
        else shadow_cut_draw(&target, &sweep, y, 1, &cut);
    }
    shadow_block_flush(&target, &sweep, &block);
    if (!target.bpp) rast_pend_flush(&target);
    PIXEL_METER_KIND(LUMILANG_PX_POLY);
}

/* Whether the shadow over `area` is drawn: the clip meets it, so no pixel lies far from the shape, and it is in the kernel's
 * range: a box's or capsule's by `area`, an outline's by its node's box, `outline`. */
/* @cost O(1) per draw */
static bool shadow_held(const lv_layer_t *layer, const lv_area_t *area, const lv_area_t *outline)
{
    static bool told;
    if (!lv_area_is_on(area, &layer->_clip_area)) return false;
    const lv_area_t *sized = outline ? outline : area;
    int32_t side_max = outline ? SHADOW_OUTLINE_SIDE_MAX : SHADOW_SIDE_MAX;
    if (lv_area_get_width(sized) <= side_max && lv_area_get_height(sized) <= side_max) return true;
    if (!told) LUMILOG(W, 231, "shadow: a node past %d px a side casts none", (int) side_max);
    told = true;
    return false;
}

/* A box's shadow: its rounded rectangle (`radius` px, held to half the shorter side) moved by the offset, under the box's own
 * pixels. */
/* @cost O(w x h) per draw; as shadow_rows */
static void shadow_draw_box(lv_layer_t *layer, const shadow_t *shadow, const lv_area_t *box, int32_t radius)
{
    int32_t width = lv_area_get_width(box), height = lv_area_get_height(box);
    radius = LV_MAX(LV_MIN(box_radius_drawn(radius, width, height), 4096), 0);
    lv_area_t area = *box;
    lv_area_move(&area, shadow->offset_x, shadow->offset_y);
    int32_t grow = LV_MAX(shadow->spread, 0) + shadow->blur + 1;
    lv_area_increase(&area, grow, grow);
    if (!shadow_held(layer, &area, NULL)) return;
    shadow_fall_t fall;
    shadow_fall_make(&fall, shadow->blur, shadow->spread, LV_OPA_MIX2(layer->opa, shadow->opacity));
    shadow_round_t shape;
    shadow_round_make(&shape, (box->x1 + box->x2 + 1) * (SHADOW_UNIT / 2) + shadow->offset_x * SHADOW_UNIT,
                      (box->y1 + box->y2 + 1) * (SHADOW_UNIT / 2) + shadow->offset_y * SHADOW_UNIT, width * (SHADOW_UNIT / 2),
                      height * (SHADOW_UNIT / 2), radius * SHADOW_UNIT, SHADOW_TURN_ONE, 0, &fall);
    shadow_knock_t knock = { *box, radius };
    shadow_rows(layer, shadow, &area, &shape, false, &knock);
}

/* `drawn`, and the room a shadow takes round it moved by its offset, as one area: what a shape that casts one repaints.
 * `stroke`: half the line's width a capsule's edge reaches past its points. */
static void shadow_area(int32_t offset_x, int32_t offset_y, int32_t grow, lv_area_t *drawn, int32_t stroke)
{
    lv_area_t shifted = *drawn;
    lv_area_move(&shifted, offset_x, offset_y);
    lv_area_increase(&shifted, grow + stroke, grow + stroke);
    area_join(drawn, &shifted);
}

/* The units of an integer point in the layer, a pixel's corner at 8 units each. */
static inline shadow_point_t shadow_point_at(const lv_area_t *box, lv_point_precise_t point, const shadow_t *shadow)
{
    return (shadow_point_t) { (box->x1 + (int32_t) point.x + shadow->offset_x) * SHADOW_UNIT,
                              (box->y1 + (int32_t) point.y + shadow->offset_y) * SHADOW_UNIT };
}

/* A line's shadow: the capsule its two points and its width draw, or a closed outline's convex hull; a polyline of more
 * points and an outline of more than SHADOW_POINTS_MAX are named and left unshadowed. */
/* @cost O(w x h + pts^2) per draw; the shadow's pixels in this band, pts <= SHADOW_POINTS_MAX */
static void shadow_draw_line(lv_layer_t *layer, const shadow_t *shadow, const lv_area_t *box, const line_draw_t *line)
{
    static bool told;
    bool capsule = !line->closed;
    if (line->n < 2 || (capsule && line->n > 2) || line->n > SHADOW_POINTS_MAX) {
        if (!told && line->n >= 2) LUMILOG(W, 181, "shadow: a line or outline of %d points draws none; a line casts from 2 points, a polygon from 16 at most", (int) line->n);
        told |= line->n >= 2;
        return;
    }
    lv_area_t area;
    shadow_fall_t fall;
    shadow_fall_make(&fall, shadow->blur, shadow->spread, LV_OPA_MIX2(layer->opa, shadow->opacity));
    shadow_point_t points[SHADOW_POINTS_MAX];
    area = (lv_area_t) { INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN };
    for (unsigned at = 0; at < line->n; at++) {
        points[at] = shadow_point_at(box, line->pt[at], shadow);
        area.x1 = LV_MIN(area.x1, points[at].x);
        area.y1 = LV_MIN(area.y1, points[at].y);
        area.x2 = LV_MAX(area.x2, points[at].x);
        area.y2 = LV_MAX(area.y2, points[at].y);
    }
    int32_t half_width = capsule ? line->width * (SHADOW_UNIT / 2) : 0;
    int32_t grow = (LV_MAX(shadow->spread, 0) + shadow->blur + 1) * SHADOW_UNIT + half_width;
    area = (lv_area_t) { (area.x1 - grow) / SHADOW_UNIT - 1, (area.y1 - grow) / SHADOW_UNIT - 1,
                         (area.x2 + grow) / SHADOW_UNIT + 1, (area.y2 + grow) / SHADOW_UNIT + 1 };
    if (!shadow_held(layer, &area, capsule ? NULL : box)) return;
    if (capsule) {
        int32_t across = points[1].x - points[0].x, down = points[1].y - points[0].y;
        int32_t length = (int32_t) lumim_isqrt(shadow_square_sum(across, down));
        shadow_round_t shape;
        shadow_round_make(&shape, (points[0].x + points[1].x) / 2, (points[0].y + points[1].y) / 2, length / 2 + half_width, half_width,
                          half_width, length ? across * SHADOW_TURN_ONE / length : SHADOW_TURN_ONE, length ? down * SHADOW_TURN_ONE / length : 0, &fall);
        shadow_rows(layer, shadow, &area, &shape, false, NULL);
        return;
    }
    shadow_polygon_t polygon;
    if (shadow_polygon_make(&polygon, points, line->n, &fall)) shadow_rows(layer, shadow, &area, &polygon, true, NULL);
}

/* A key's length in px held to its range; one past it is named, not taken quietly. */
/* @cost O(program) per call; a length may be a value string, one program of <= 64 instructions */
static int32_t shadow_number(ctx_t *context, lumiv_t value, int key, int32_t fallback, int32_t low, int32_t high)
{
    if (!lumiv_ok(value)) return fallback;
    int32_t number = length_of(context, value, key, "style", fallback);
    if (number >= low && number <= high) return number;
    LUMILOG(W, 180, "shadow: '%s' is held to %d..%d px", lumilang_key_name(key) ? lumilang_key_name(key) : "?", (int) low, (int) high);
    context->rep->ignored_props++;
    return number < low ? low : high;
}

/* A shadow nothing is stated of: 40 % black, no offset, no blur; out of line, cheaper than inlined into a shape. */
static __attribute__((noinline)) void shadow_default(shadow_t *shadow)
{
    *shadow = (shadow_t) { .opacity = SHADOW_OPACITY_DEFAULT, .color = lv_color_black() };
}

/* A class's shadow keys onto `shadow`, a later class's over an earlier one's. */
/* @cost O(1) per class; bounded: six keys read */
static void apply_shadow_keys(ctx_t *c, lumiv_t st, lumiv_t when, shadow_t *shadow)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    lumiv_t value;
    shadow->offset_x = (int16_t) shadow_number(c, patched_in(c, st, when, LUMIK_SHADOW_X), LUMIK_SHADOW_X, shadow->offset_x, -SHADOW_OFFSET_MAX, SHADOW_OFFSET_MAX);
    shadow->offset_y = (int16_t) shadow_number(c, patched_in(c, st, when, LUMIK_SHADOW_Y), LUMIK_SHADOW_Y, shadow->offset_y, -SHADOW_OFFSET_MAX, SHADOW_OFFSET_MAX);
    shadow->blur = (uint8_t) shadow_number(c, patched_in(c, st, when, LUMIK_SHADOW_BLUR), LUMIK_SHADOW_BLUR, shadow->blur, 0, SHADOW_BLUR_MAX);
    shadow->spread = (int8_t) shadow_number(c, patched_in(c, st, when, LUMIK_SHADOW_SPREAD), LUMIK_SHADOW_SPREAD, shadow->spread, -SHADOW_SPREAD_MAX, SHADOW_SPREAD_MAX);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_SHADOW_COLOR))) shadow->color = color_of(c, value);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_SHADOW_OPACITY))) shadow->opacity = lumim_percent_opa(lumiv_int(value, 40));
}

/* A node's shadow under `box`: `line`'s capsule or hull, or with no line the box's rounded rectangle of `radius`. */
/* @cost O(w x h) per draw; as shadow_rows, and line_settle() per patch */
static void shadow_draw(lv_layer_t *layer, const shadow_t *shadow, const lv_area_t *box, line_draw_t *line, int32_t radius)
{
    if (!shadow->opacity) return;
    if (line) line_settle(line);   /* the points are laid out by the first draw, which comes after this */
    if (line) shadow_draw_line(layer, shadow, box, line);
    else shadow_draw_box(layer, shadow, box, radius);
}

/* The room round its box a node asks for its shadow: the reach, past a turned line's own room; 0 at no opacity. */
/* @cost O(trees x hosts) per call; as line_ext_draw */
static int32_t shadow_room(const shadow_t *shadow, const line_draw_t *line)
{
    if (!shadow->opacity) return 0;
    return shadow_reach(shadow) + (line ? LV_MAX(line->width / 2, line_ext_draw(line)) : 0);
}

/* What a line keeps of its shadow: how far it reaches past its points and stroke, which its repaint takes (line_paint_box()). */
static void shadow_line_reach(const shadow_t *shadow, line_draw_t *line)
{
    line->shadow_reach = (uint8_t) LV_MIN(255, shadow->opacity ? shadow_reach(shadow) + line->width / 2 : 0);
}

#else   /* no shadow code: an image built without refuses the document first; the mock leaves the shadow out, counted */
static void shadow_default(shadow_t *shadow) { (void) shadow; }
static void apply_shadow_keys(ctx_t *c, lumiv_t st, lumiv_t when, shadow_t *shadow)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    (void) st; (void) when; (void) shadow;
    c->rep->ignored_props++;
}
#endif

/* What a shape in a group keeps of its shadow: the offset and the room round the shape the blur, the spread and an edge pixel
 * ask for; zeros where there is none. */
static void shadow_reach_of(const shadow_t *shadow, bool held, int8_t *offset_x, int8_t *offset_y, uint8_t *grow)
{
    *offset_x = held ? (int8_t) shadow->offset_x : 0;
    *offset_y = held ? (int8_t) shadow->offset_y : 0;
    *grow = held ? (uint8_t) (LV_MAX(shadow->spread, 0) + shadow->blur + 1) : 0;
}

/* Whether a class body states any of the shadow's keys. */
/* @cost O(keys) per call; keys <= 48 a style */
static bool shadow_stated(lumiv_t body)
{
    LUMIV_FOREACH(value, body) {
        int key = lumiv_key(value);
        if (key >= LUMIK_SHADOW_X && key <= LUMIK_SHADOW_OPACITY) return true;
    }
    return false;
}

/* Whether a class, or any size class's patch of it, states a shadow key: the node then draws one. */
/* @cost O(keys) per class; keys <= 48, six patches */
static bool shadow_states(lumiv_t style)
{
    lumiv_t when = lumiv_none();
    LUMIV_FOREACH(value, style) {
        int key = lumiv_key(value);
        if (key >= LUMIK_SHADOW_X && key <= LUMIK_SHADOW_OPACITY) return true;
        if (key == LUMIK_WHEN) when = value;
    }
    for (int size_class = 0; lumiv_ok(when) && size_class < N_CLASSES; size_class++)
        if (shadow_stated(lumiv_get(when, LUMIK_CLASS_FIRST + size_class))) return true;
    return false;
}

#ifdef SHADOW_REFUSED
/* The members of `doc` that state a shadow key, wherever they sit: a class, a style, a shape or a component. */
/* @cost O(nodes) per document; one pass over the parsed nodes */
static unsigned shadow_keys_in(const luminode_doc_t *doc)
{
    unsigned found = 0;
    for (uint16_t handle = 1; handle < doc->n; handle = luminode_step(doc, handle)) {
        int key = luminode_key(doc, handle);
        found += key >= LUMIK_SHADOW_X && key <= LUMIK_SHADOW_OPACITY;
    }
    return found;
}
#endif
