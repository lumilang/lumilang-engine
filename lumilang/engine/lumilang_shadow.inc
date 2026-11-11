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
#ifdef LUMILANG_LVGL_MOCK
#undef LUMILANG_SHADOW
#define LUMILANG_SHADOW 0   /* the mock has no draw events: lumilang.c's decisions are tested without a shadow */
#endif

/* What a node that states a shadow keeps: 10 B and one event record on a 32-bit target. */
typedef struct {
    int16_t offset_x, offset_y;   /* px */
    int8_t spread;                /* px */
    uint8_t blur;                 /* px */
    uint8_t opacity;              /* 0..255 */
    lv_color_t color;
} shadow_t;

#if LUMILANG_SHADOW
#include "lumilang_shadow_math.h"

#define SHADOW_CHUNK 128   /* pixels a row kernel fills before they are blended */
#define SHADOW_OPACITY_DEFAULT 102   /* 40 %: what a shadow states no `shadow-opacity` for */
_Static_assert(LUMIK_SHADOW_OPACITY == LUMIK_SHADOW_X + 5, "a shadow's keys are the schema's six after fill-blur, in a row");

/* How far past its box a shadow reaches: the offset, the spread and the blur, and an edge pixel. */
static int32_t shadow_reach(const shadow_t *shadow)
{
    int32_t offset = LV_MAX(shadow_absolute(shadow->offset_x), shadow_absolute(shadow->offset_y));
    return offset + LV_MAX(shadow->spread, 0) + shadow->blur + 1;
}

/* The box a shadow is not drawn under: what its pixels hide, less a pixel all round for the box's own soft edge. */
typedef struct { lv_area_t box; int32_t radius; } shadow_knock_t;

/* The columns on row `y` the box hides, [*from, *to]; false on the box's edge rows, outside it, or with nothing left. */
/* @cost O(1) per call; one integer root */
static bool shadow_knock_span(const shadow_knock_t *knock, int32_t y, int32_t *from, int32_t *to)
{
    const lv_area_t *box = &knock->box;
    if (y <= box->y1 || y >= box->y2) return false;
    int32_t inset = 0, edge = y - box->y1 < box->y2 - y ? y - box->y1 : box->y2 - y;   /* rows in from the nearer edge */
    if (edge < knock->radius) {
        int32_t radius = knock->radius * SHADOW_UNIT, up = radius - (edge * SHADOW_UNIT + SHADOW_UNIT / 2);
        int32_t root = (int32_t) lumim_isqrt((uint32_t) (radius * radius - up * up));
        inset = (radius - root + SHADOW_UNIT - 1) / SHADOW_UNIT;
    }
    *from = box->x1 + inset + 1;
    *to = box->x2 - inset - 1;
    return *from <= *to;
}

/* `count` pixels of an RGB565 layer, either byte order, from (x, y) mixed with the target's colour at `alpha` each. */
/* @cost O(count) per call; count <= SHADOW_CHUNK */
static void shadow_blend565(const rast_target_t *target, int32_t x, int32_t y, int32_t count, const uint8_t *alpha)
{
    PIXEL_METER_PX(LUMILANG_PX_KERNEL, count);
    uint16_t *pixels = (uint16_t *) (target->base + (size_t) (y - target->clip.y1) * (size_t) target->stride
                                     + (size_t) (x - target->clip.x1) * 2);
    const uint16_t color = target->c16;
    if (target->cf == LV_COLOR_FORMAT_RGB565) {
        for (int32_t index = 0; index < count; index++) {
            uint8_t level = alpha[index];
            if (level) pixels[index] = level >= LV_OPA_MAX ? color : rast_mix565(color, pixels[index], level);
        }
        return;
    }
    for (int32_t index = 0; index < count; index++) {
        uint8_t level = alpha[index];
        if (!level) continue;
        uint16_t under = (uint16_t) ((pixels[index] >> 8) | (pixels[index] << 8));
        uint16_t mixed = level >= LV_OPA_MAX ? color : rast_mix565(color, under, level);
        pixels[index] = (uint16_t) ((mixed >> 8) | (mixed << 8));
    }
}

/* `count` pixels from (x, y) mixed with the target's colour at `alpha` each. */
/* @cost O(count) per call; count <= SHADOW_CHUNK; bounded: the run scan and rast_span cover each pixel once */
static void shadow_blend(const rast_target_t *target, int32_t x, int32_t y, int32_t count, const uint8_t *alpha)
{
    if (target->bpp == 2 && !target->mask && !target->whole) {
        shadow_blend565(target, x, y, count, alpha);
        return;
    }
    for (int32_t index = 0, end; index < count; index = end) {   /* any other format: runs of one alpha, as a polygon fills */
        uint8_t level = alpha[index];
        end = index + 1;
        if (target->whole) level = level > PAINT_BAYER[((y & 3) << 2) + ((x + index) & 3)] * 16 + 8 ? LV_OPA_COVER : 0;
        else while (end < count && alpha[end] == level) end++;
        if (level) rast_span(target, x + index, y, end - index, level);
    }
}

/* What a sweep over a shadow's rows reads: its shape, and for a box or a level disc the one alpha a column has along the straight runs. */
typedef struct {
    const void *shape;   /* a shadow_round_t, or with `polygon` a shadow_polygon_t */
    bool polygon, level;
    uint8_t profile[SHADOW_PROFILE_MAX];
} shadow_sweep_t;

/* Columns [from, to] of row `y`, SHADOW_CHUNK at a time: the alpha, then the blend. */
/* @cost O(to - from) per call; a row of the layer, w <= 800; bounded: rast_span fills the run just read, each pixel once */
static void shadow_run(rast_target_t *target, const shadow_sweep_t *sweep, int32_t y, int32_t from, int32_t to)
{
    uint8_t alpha[SHADOW_CHUNK];
    for (int32_t at = from; at <= to; at += SHADOW_CHUNK) {
        int32_t count = to - at + 1 < SHADOW_CHUNK ? to - at + 1 : SHADOW_CHUNK;
        bool flat = false;
        if (sweep->level) flat = shadow_round_axis(sweep->shape, sweep->profile + (at - target->clip.x1), at, y, count, alpha);
        else if (sweep->polygon) shadow_polygon_row(sweep->shape, at, y, count, alpha);
        else shadow_round_row(sweep->shape, at, y, count, alpha);
        if (flat && !target->whole) {   /* one alpha all along: a span, which a vector blend takes whole */
            if (alpha[0]) rast_span(target, at, y, count, alpha[0]);
        } else {
            shadow_blend(target, at, y, count, alpha);
        }
    }
}

/* The shadow of `shape` (a shadow_round_t, or with `polygon` a shadow_polygon_t) over `area` in the layer's band, row by row;
 * `knock` the box it is not drawn under, or NULL. */
/* @cost O(w x h) per draw; the area's pixels in this band, w <= 800, h <= 40 */
static void shadow_rows(lv_layer_t *layer, const shadow_t *shadow, const lv_area_t *area, const void *shape, bool polygon,
                        const shadow_knock_t *knock)
{
    rast_target_t target;
    struct rast_pend pending = { 0 };
    if (!rast_target(layer, area, shadow->color, LV_OPA_COVER, NULL, &target)) return;
    PIXEL_METER_CALL(LUMILANG_PX_KERNEL);
    PIXEL_METER_KIND(LUMILANG_PX_KERNEL);   /* the spans below are the shadow's, not a polygon's */
    target.pend = &pending;
    shadow_sweep_t sweep = { .shape = shape, .polygon = polygon };
    const int32_t width = target.clip.x2 - target.clip.x1 + 1;
    sweep.level = !polygon && ((const shadow_round_t *) shape)->sine == 0 && width <= SHADOW_PROFILE_MAX;
    if (sweep.level) shadow_round_profile(shape, target.clip.x1, width, sweep.profile);
    for (int32_t y = target.clip.y1; y <= target.clip.y2; y++) {
        int32_t first = 0, last = -1, hidden_from = 1, hidden_to = 0;
        if (!(polygon ? shadow_polygon_span(shape, target.clip.x1, y, width, &first, &last)
                      : shadow_round_span(shape, target.clip.x1, y, width, &first, &last)))
            continue;
        const int32_t from = target.clip.x1 + first, to = target.clip.x1 + last;
        if (!knock || !shadow_knock_span(knock, y, &hidden_from, &hidden_to)) {
            shadow_run(&target, &sweep, y, from, to);
            continue;
        }
        shadow_run(&target, &sweep, y, from, LV_MIN(to, hidden_from - 1));   /* the columns before the hidden span, then after it */
        shadow_run(&target, &sweep, y, LV_MAX(from, hidden_to + 1), to);
    }
    if (!target.bpp) rast_pend_flush(&target);
    PIXEL_METER_KIND(LUMILANG_PX_POLY);
}

/* A box's shadow: its rounded rectangle (`radius` px, held to half the shorter side) moved by the offset, under the box's own
 * pixels. */
/* @cost O(w x h) per draw; as shadow_rows */
static void shadow_draw_box(lv_layer_t *layer, const shadow_t *shadow, const lv_area_t *box, int32_t radius)
{
    int32_t width = lv_area_get_width(box), height = lv_area_get_height(box);
    radius = LV_MAX(LV_MIN(LV_MIN(radius, 4096), LV_MIN(width, height) / 2), 0);
    shadow_fall_t fall;
    shadow_fall_make(&fall, shadow->blur, shadow->spread, LV_OPA_MIX2(layer->opa, shadow->opacity));
    shadow_round_t shape;
    shadow_round_make(&shape, (box->x1 + box->x2 + 1) * (SHADOW_UNIT / 2) + shadow->offset_x * SHADOW_UNIT,
                      (box->y1 + box->y2 + 1) * (SHADOW_UNIT / 2) + shadow->offset_y * SHADOW_UNIT, width * (SHADOW_UNIT / 2),
                      height * (SHADOW_UNIT / 2), radius * SHADOW_UNIT, SHADOW_TURN_ONE, 0, &fall);
    lv_area_t area = *box;
    lv_area_move(&area, shadow->offset_x, shadow->offset_y);
    int32_t grow = LV_MAX(shadow->spread, 0) + shadow->blur + 1;
    lv_area_increase(&area, grow, grow);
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
        if (!told && line->n >= 2) LUMILOG(W, 181, "shadow: a line or outline of %d points draws none; use two points or a polygon", (int) line->n);
        told |= line->n >= 2;
        return;
    }
    lv_area_t area;
    shadow_fall_t fall;
    shadow_fall_make(&fall, shadow->blur, shadow->spread, LV_OPA_MIX2(layer->opa, shadow->opacity));
    shadow_point_t points[SHADOW_POINTS_MAX];
    area = (lv_area_t) { INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN };
    for (uint8_t at = 0; at < line->n; at++) {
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

/* A shadow nothing is stated of: 40 % black, no offset, no blur. */
static void shadow_default(shadow_t *shadow)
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
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_SHADOW_COLOR))) shadow->color = token_of(value);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_SHADOW_OPACITY))) {
        int32_t percent = lumiv_int(value, 40);
        shadow->opacity = (uint8_t) ((LV_CLAMP(0, percent, 100) * 255 + 50) / 100);
    }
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
/* @cost O(trees x hosts) per call; as line_ext_draw, whose walk runs only for a record's line; O(1) with an object */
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

/* The widget's one callback, for every event: the shadow before the class's own handler and every other callback (so
 * under the node's fill, border and children), the room it asks for round the box, and its free. */
/* @cost O(w x h) per draw; as shadow_draw */
static void shadow_event(lv_event_t *event)
{
    shadow_t *shadow = lv_event_get_user_data(event);
    switch (lv_event_get_code(event)) {
    case LV_EVENT_DRAW_MAIN_BEGIN: {
        lv_obj_t *widget = lv_event_get_target_obj(event);
        line_draw_t *line = line_draw_of(widget);
        if (!shadow->opacity) break;   /* shadow_draw() tests it too: here before the box, the layer and the radius are read */
        lv_area_t box;
        lv_obj_get_coords(widget, &box);
        shadow_draw(lv_event_get_layer(event), shadow, &box, line, line ? 0 : lv_obj_get_style_radius(widget, LV_PART_MAIN));
        break;
    }
    case LV_EVENT_REFR_EXT_DRAW_SIZE: {
        int32_t *size = lv_event_get_param(event);
        int32_t room = shadow_room(shadow, line_draw_of(lv_event_get_target_obj(event)));
        *size = LV_MAX(*size, room);
        break;
    }
    case LV_EVENT_DELETE:
        free(shadow);
        break;
    default:
        break;
    }
}

static shadow_t *shadow_of(lv_obj_t *widget) { return event_user_data(widget, shadow_event); }

static shadow_t *shadow_make(lv_obj_t *widget)
{
    shadow_t *shadow = shadow_of(widget);
    if (shadow) return shadow;
    shadow = lumilang_calloc(1, sizeof *shadow);
    if (!shadow) return NULL;
    shadow_default(shadow);
    lv_obj_add_event_cb(widget, shadow_event, (lv_event_code_t) ((unsigned) LV_EVENT_ALL | (unsigned) LV_EVENT_PREPROCESS), shadow);
    return shadow;
}

/* A widget's class: its shadow keys onto the node's shadow. */
static void apply_shadow(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    shadow_t *shadow = shadow_make(o);
    if (shadow) apply_shadow_keys(c, st, when, shadow);
}

/* After every class: the room the shadow asks for round the box, and what was drawn there repainted. */
static void shadow_settle(lv_obj_t *widget)
{
    shadow_t *shadow = shadow_of(widget);
    line_draw_t *line = line_draw_of(widget);
    if (!shadow) return;
    if (line) shadow_line_reach(shadow, line);
    lv_obj_refresh_ext_draw_size(widget);
    lv_obj_invalidate(widget);
}

#else   /* no shadow code: an image built without refuses the document first; the mock leaves the shadow out, counted */
static void shadow_default(shadow_t *shadow) { (void) shadow; }
static void apply_shadow_keys(ctx_t *c, lumiv_t st, lumiv_t when, shadow_t *shadow)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    (void) st; (void) when; (void) shadow;
    c->rep->ignored_props++;
}
static void apply_shadow(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when) { (void) o; apply_shadow_keys(c, st, when, NULL); }   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
static void shadow_settle(lv_obj_t *widget) { (void) widget; }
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
