/* An `arc`: a plain object that draws its track, its swept part and its knob itself (lv_draw_arc), and turns by a
 * finger on its ring (LumiLang's drag polar part) or a key (lumilang_focus.inc). A part of lumilang.c. @req UI-124 @req UI-26 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_drag_math.h"

enum { ARC_NORMAL, ARC_SYMMETRICAL, ARC_REVERSE };   /* lv_arc_mode_t's order */
#define ARC_UNSET INT32_MIN   /* lv_arc's VALUE_UNSET: until a value, the swept part is 135 to 270 */

/* The ring without its object: its value and range, its track and its look. */
typedef struct {
    int32_t value, min, max;        /* in steps of 2^-shift of the document's unit (lumilang_layout.inc) */
    uint8_t shift;                  /* where lumilang_bar_t keeps it: native_shift() reads either */
    int16_t start, end, rotation;   /* the track, degrees clockwise from three o'clock, and the turn of all of it */
    int16_t width;                  /* the track's and the swept part's stroke */
    uint8_t mode;                   /* ARC_NORMAL, ARC_REVERSE or ARC_SYMMETRICAL */
    bool knob;
} arc_shape_t;

typedef struct {
    lv_obj_t base;
    arc_shape_t arc;
} lumilang_arc_t;

static arc_shape_t *arc_of(lv_obj_t *object) { return &((lumilang_arc_t *) object)->arc; }

/* lv_arc's defaults: 0..100 with no value yet, a track from 135 to 45, lv_theme_default's arc_indic width, a knob. */
static void arc_shape_init(arc_shape_t *arc)
{
    arc->min = 0;
    arc->max = 100;
    arc->value = ARC_UNSET;
    arc->start = 135;
    arc->end = 45;
    arc->width = (int16_t) lv_dpx(15);
    arc->knob = true;
}

/* The one ring a finger turns: its value running past an end it must come back across, and its last angle. */
static struct { lv_obj_t *object; float run, angle; } s_arc_turn;

/* As lv_arc keeps an angle: in 0..360, where 360 stays 360. */
static int32_t arc_angle_norm(int32_t angle)
{
    return angle > 0 ? (angle - 1) % 360 + 1 : (angle % 360 + 360) % 360;
}

/* The swept part's ends as lv_arc's value_update() places them, before the rotation. */
static void arc_sweep_of(const arc_shape_t *arc, int32_t *from, int32_t *to)
{
    if (arc->value == ARC_UNSET) {
        *from = 135;
        *to = 270;
        return;
    }
    int32_t end = arc->end < arc->start ? arc->end + 360 : arc->end;
    if (arc->mode == ARC_SYMMETRICAL) {
        int32_t middle = (arc->start + end) / 2, value_middle = (arc->min + arc->max) / 2;
        bool low = arc->value < value_middle;
        int32_t angle = low ? native_value_map(arc->value, arc->min, value_middle, arc->start, middle)
                            : native_value_map(arc->value, value_middle, arc->max, middle, end);
        *from = low ? angle : middle;
        *to = low ? middle : angle;
    } else if (arc->mode == ARC_REVERSE) {
        *from = native_value_map(arc->value, arc->min, arc->max, end, arc->start);
        *to = arc->end;
    } else {
        *from = arc->start;
        *to = native_value_map(arc->value, arc->min, arc->max, arc->start, end);
    }
    *from = arc_angle_norm(*from);
    *to = arc_angle_norm(*to);
}

/* lv_arc's get_angle(): where the knob sits, rotation included. */
static int32_t arc_knob_angle(const arc_shape_t *arc, int32_t from, int32_t to)
{
    if (arc->mode == ARC_NORMAL) return arc->rotation + to;
    if (arc->mode == ARC_REVERSE) return arc->rotation + from;
    int32_t end = arc->end < arc->start ? arc->end + 360 : arc->end, to_unwrapped = to < from ? to + 360 : to;
    int32_t middle = (arc->start + end) / 2;
    return arc->rotation + (from < middle ? from : to_unwrapped > middle ? to : middle);
}

/* The ring's centre and outer radius in `box` inside its padding: lv_arc's get_center(), the content box's top-left square. */
static int32_t arc_centre_in(const lv_area_t *box, int32_t left, int32_t right, int32_t top, int32_t bottom, lv_point_t *centre)
{
    int32_t radius = LV_MIN(lv_area_get_width(box) - left - right, lv_area_get_height(box) - top - bottom) / 2;
    centre->x = box->x1 + radius + left;
    centre->y = box->y1 + radius + top;
    return radius;
}

static int32_t arc_centre(lv_obj_t *object, lv_point_t *centre)
{
    return arc_centre_in(&object->coords, lv_obj_get_style_pad_left(object, LV_PART_MAIN), lv_obj_get_style_pad_right(object, LV_PART_MAIN),
                         lv_obj_get_style_pad_top(object, LV_PART_MAIN), lv_obj_get_style_pad_bottom(object, LV_PART_MAIN), centre);
}

/* The knob's box at `angle`: a disc as wide as the stroke on its middle, as lv_arc's get_knob_area() puts it. */
static lv_area_t arc_knob_area(const arc_shape_t *arc, lv_point_t centre, int32_t radius, int32_t angle)
{
    int32_t half = arc->width / 2, middle = radius - half;
    int32_t x = centre.x + ((middle * lv_trigo_sin((int16_t) (angle + 90))) >> LV_TRIGO_SHIFT);
    int32_t y = centre.y + ((middle * lv_trigo_sin((int16_t) angle)) >> LV_TRIGO_SHIFT);
    return (lv_area_t) { x - half, y - half, x + half, y + half };
}

/* One stroke of the ring, `start` to `end` degrees, `width` wide. */
static void arc_stroke(lv_layer_t *layer, lv_point_t centre, int32_t radius, int32_t width, lv_color_t color, lv_opa_t opacity,
                       int32_t start, int32_t end)
{
    lv_draw_arc_dsc_t stroke;
    lv_draw_arc_dsc_init(&stroke);
    stroke.base.layer = layer;
    stroke.color = color;
    stroke.opa = opacity;
    stroke.width = width;
    stroke.rounded = 1;
    stroke.center = centre;
    stroke.radius = radius;
    stroke.start_angle = start;
    stroke.end_angle = end;
    lv_draw_arc(layer, &stroke);
}

enum { ARC_TRACK, ARC_SWEEP, ARC_KNOB };   /* the parts of a ring, in the order its colours and opacities are given */

/* The ring into `layer` about `centre`: its track, its swept part and its knob; `radius` above 0 is the caller's test. */
static void arc_draw_in(const arc_shape_t *arc, lv_layer_t *layer, lv_point_t centre, int32_t radius, const lv_color_t color[3],
                        const lv_opa_t opacity[3])
{
    int32_t from, to;
    arc_stroke(layer, centre, radius, arc->width, color[ARC_TRACK], opacity[ARC_TRACK], arc->start + arc->rotation, arc->end + arc->rotation);
    arc_sweep_of(arc, &from, &to);
    arc_stroke(layer, centre, radius, arc->width, color[ARC_SWEEP], opacity[ARC_SWEEP], from + arc->rotation, to + arc->rotation);
    if (!arc->knob) return;
    lv_area_t knob = arc_knob_area(arc, centre, radius, arc_knob_angle(arc, from, to));
    lv_draw_rect_dsc_t disc;
    lv_draw_rect_dsc_init(&disc);
    disc.base.layer = layer;
    disc.bg_color = color[ARC_KNOB];
    disc.bg_opa = opacity[ARC_KNOB];
    disc.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &disc, &knob);
}

/* `part`'s opacity: its arc opacity under its own and its ancestors' `opacity`. */
static lv_opa_t arc_part_opacity(lv_obj_t *object, lv_part_t part)
{
    lv_opa_t stroke = lv_obj_get_style_arc_opa(object, part), layered = lv_obj_get_style_opa_recursive(object, part);
    return layered < LV_OPA_MAX ? LV_OPA_MIX2(stroke, layered) : stroke;
}

static void arc_draw(lv_obj_t *object, lv_layer_t *layer)
{
    const arc_shape_t *arc = arc_of(object);
    lv_point_t centre;
    int32_t radius = arc_centre(object, &centre);
    if (radius <= 0) return;
    lv_color_t color[3] = { lv_obj_get_style_arc_color_filtered(object, LV_PART_MAIN),
                            lv_obj_get_style_arc_color_filtered(object, LV_PART_INDICATOR) };
    lv_opa_t opacity[3] = { arc_part_opacity(object, LV_PART_MAIN), arc_part_opacity(object, LV_PART_INDICATOR) };
    if (arc->knob) {
        color[ARC_KNOB] = token_by_id(LUMIVV_FG);
        opacity[ARC_KNOB] = lv_obj_get_style_opa_recursive(object, LV_PART_KNOB);
    }
    arc_draw_in(arc, layer, centre, radius, color, opacity);
}

/* Degrees from `from` clockwise to `to`, 0..359. */
static int32_t arc_spread(int32_t from, int32_t to)
{
    return ((to - from) % 360 + 360) % 360;
}

/* What a moved value repaints: each moved end's sweep and the knob where it was and is, as lv_arc_set_angles(). */
static void arc_repaint(lv_obj_t *object, int32_t was_from, int32_t was_to)
{
    const arc_shape_t *arc = arc_of(object);
    int32_t from, to;
    arc_sweep_of(arc, &from, &to);
    if (from == was_from && to == was_to) return;
    lv_point_t centre;
    int32_t radius = arc_centre(object, &centre);
    /* Each end's travel measured from the other end, as lv_arc_set_angles(): a raw compare breaks where an end wraps past 0. */
    int32_t travel[2][2] = { { arc_spread(was_from, to), arc_spread(from, to) },
                             { arc_spread(was_from, was_to), arc_spread(was_from, to) } };
    int32_t ends[2][2] = { { was_from, from }, { was_to, to } };
    for (int end = 0; end < 2; end++) {
        int32_t before = travel[end][0], after = travel[end][1];
        if (before == after) continue;
        if (radius <= arc->width || LV_ABS(after - before) > 180) {
            lv_obj_invalidate(object);
            return;
        }
        bool forward = end == 0 ? after < before : after > before;
        int32_t low = forward ? ends[end][0] : ends[end][1], high = forward ? ends[end][1] : ends[end][0];
        lv_area_t swept;
        lv_draw_arc_get_area(centre.x, centre.y, (uint16_t) radius, (low + arc->rotation + 360) % 360,
                             (high + arc->rotation + 360) % 360, arc->width, true, &swept);
        lv_obj_invalidate_area(object, &swept);
    }
    if (!arc->knob) return;
    native_repaint(object, arc_knob_area(arc, centre, radius, arc_knob_angle(arc, was_from, was_to)),
                   arc_knob_area(arc, centre, radius, arc_knob_angle(arc, from, to)), 0);
}

/* The ring's track on `axis`: its angles, rotation included; reversed where the value runs back. */
static void arc_track(const lumilang_arc_t *ring, drag_axis_t *axis)
{
    const arc_shape_t *arc = &ring->arc;
    axis->reverse = arc->mode == ARC_REVERSE;
    axis->min_angle = drag_wrap360((float) (arc->start + arc->rotation));
    axis->max_angle = drag_wrap360((float) (arc->end + arc->rotation));
}

/* The gesture range of the ring's turn: its track over the arc's range. */
static drag_axis_t arc_axis(const lumilang_arc_t *ring)
{
    drag_axis_t axis = { .min = (float) ring->arc.min, .max = (float) ring->arc.max, .kind = DRAG_ANGLE };
    arc_track(ring, &axis);
    return axis;
}

/* `value` kept in the range, the swept part repainted where it moved (an unset value is set to an end). */
static void arc_value_put(lv_obj_t *object, int32_t value)
{
    arc_shape_t *arc = arc_of(object);
    int32_t was_from, was_to;
    arc_sweep_of(arc, &was_from, &was_to);
#if LUMILANG_RECORDS
    arc->value = LV_CLAMP(LV_MIN(arc->min, arc->max), value, LV_MAX(arc->min, arc->max));   /* a range given high to low holds too */
#else
    arc->value = LV_CLAMP(arc->min, value, arc->max);
#endif
    arc_repaint(object, was_from, was_to);
}

/* A finger on the ring: past lv_arc's dead centre it lands on its angle, then turns by each move; an end holds. */
static void arc_turn(lv_obj_t *object)
{
    const arc_shape_t *arc = arc_of(object);
    lv_indev_t *pointer = lv_indev_active();
    if (!pointer || lv_indev_get_type(pointer) != LV_INDEV_TYPE_POINTER) return;
    if (lv_obj_has_flag(object, LV_OBJ_FLAG_USER_1)) return;   /* `bind`: the drag has the finger */
    lv_point_t at, centre;
    lv_indev_get_point(pointer, &at);
    int32_t radius = arc_centre(object, &centre), dx = at.x - centre.x, dy = at.y - centre.y;
    bool landing = s_arc_turn.object != object;
    if (landing) {
        int32_t dead = radius - arc->width;
        dead = LV_MAX(dead - LV_MAX(dead / 4, arc->width), 1);
        if (dx * dx + dy * dy <= dead * dead) return;
        s_arc_turn.object = object;
    }
    if (dx == 0 && dy == 0) return;
    float angle = drag_angle(dx, dy);
    drag_axis_t axis = arc_axis((const lumilang_arc_t *) object);
    s_arc_turn.run = landing ? drag_land(&axis, angle)
                             : drag_step(&axis, s_arc_turn.run, drag_frac(&axis, drag_turn(s_arc_turn.angle, angle)));
    s_arc_turn.angle = angle;
    int32_t value = (int32_t) lroundf(drag_written(&axis, false, s_arc_turn.run));
    if (value == arc->value) return;
    arc_value_put(object, value);
    lv_obj_send_event(object, LV_EVENT_VALUE_CHANGED, NULL);
}

static void arc_init(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    arc_shape_init(arc_of(object));
    lv_obj_set_clickable(object, true);
    lv_obj_set_scroll_chain(object, false);
    lv_obj_set_scrollable(object, false);
    lv_obj_set_ext_click_area(object, LV_DPI_DEF / 10);
}

static void arc_release(const lv_obj_class_t *object_class, lv_obj_t *object)
{
    (void) object_class;
    if (s_arc_turn.object == object) s_arc_turn.object = NULL;
}

static void arc_event(lv_obj_t *object, lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_PRESSING) {
        arc_turn(object);
    } else if (code == LV_EVENT_PRESSED || code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (s_arc_turn.object == object) s_arc_turn.object = NULL;
    } else if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {   /* the knob's edge blend, as lv_arc reserves it */
        int32_t *size = lv_event_get_param(event);
        int32_t pad = LV_MAX(LV_MAX(lv_obj_get_style_pad_left(object, LV_PART_MAIN), lv_obj_get_style_pad_right(object, LV_PART_MAIN)),
                             LV_MAX(lv_obj_get_style_pad_top(object, LV_PART_MAIN), lv_obj_get_style_pad_bottom(object, LV_PART_MAIN)));
        *size = LV_MAX(*size, 2 - pad);
    }
}

/* ---- the arc API the renderer calls ---- */

static int32_t arc_value(lv_obj_t *object) { return arc_of(object)->value; }
static int32_t arc_min(lv_obj_t *object) { return arc_of(object)->min; }
static int32_t arc_max(lv_obj_t *object) { return arc_of(object)->max; }
static int32_t arc_track_start(lv_obj_t *object) { return arc_of(object)->start; }
static int32_t arc_track_end(lv_obj_t *object) { return arc_of(object)->end; }

static void arc_value_set(lv_obj_t *object, int32_t value)
{
    if (arc_of(object)->value != value) arc_value_put(object, value);
}

static void arc_bounds(lv_obj_t *object, int32_t *min, int32_t *max)
{
    *min = arc_min(object);
    *max = arc_max(object);
}

static void arc_range_set(lv_obj_t *object, bound_range_t range)
{
    arc_shape_t *arc = arc_of(object);
    if (arc->min == range.min && arc->max == range.max && arc->shift == range.shift) return;
    arc->min = range.min;
    arc->max = range.max;
    arc->shift = range.shift;
    if (arc->value < range.min || arc->value > range.max) arc->value = arc->value < range.min ? range.min : range.max;
    lv_obj_invalidate(object);
}

static const native_kind_t lumilang_arc_kind = {
    .object_class = {
        .base_class = &lv_obj_class,
        .constructor_cb = arc_init,
        .destructor_cb = arc_release,
        .event_cb = native_event,
        .instance_size = sizeof(lumilang_arc_t),
        .editable = LV_OBJ_CLASS_EDITABLE_TRUE,
        .name = "arc",
    },
    .draw = arc_draw,
    .event = arc_event,
    .value = arc_value,
    .value_set = arc_value_set,
    .range = arc_bounds,
    .range_set = arc_range_set,
};

static bool arc_is(const lv_obj_t *object) { return native_is(object, &lumilang_arc_kind); }
static lv_obj_t *arc_create(lv_obj_t *parent) { return native_create(&lumilang_arc_kind, parent); }

/* The track, `start` to `end`; 0 to 360 is the whole ring. */
#if LUMILANG_RECORDS
static void arc_shape_track(arc_shape_t *arc, int32_t start, int32_t end)
#else
static void arc_track_set(lv_obj_t *object, int32_t start, int32_t end)
#endif
{
    arc_shape_t *arc = arc_of(object);
    arc->start = (int16_t) arc_angle_norm(start);
    arc->end = (int16_t) arc_angle_norm(end);
#if !LUMILANG_RECORDS
    lv_obj_invalidate(object);
#endif
}

#if LUMILANG_RECORDS
static void arc_shape_rotation(arc_shape_t *arc, int32_t rotation)
#else
static void arc_rotation_set(lv_obj_t *object, int32_t rotation)
#endif
{
    arc_of(object)->rotation = (int16_t) (((rotation % 360) + 360) % 360);
    lv_obj_invalidate(object);
}

/* As lv_arc_set_mode(): the value is set again, so an unset one takes the low end. */
#if LUMILANG_RECORDS
static void arc_shape_mode(arc_shape_t *arc, int mode)
#else
static void arc_mode_set(lv_obj_t *object, int mode)
#endif
{
    arc_shape_t *arc = arc_of(object);
    arc->mode = (uint8_t) mode;
    arc->value = LV_CLAMP(arc->min, arc->value, arc->max);
    lv_obj_invalidate(object);
}

static void arc_width_set(lv_obj_t *object, int32_t width)
{
    arc_of(object)->width = (int16_t) LV_CLAMP(0, width, INT16_MAX);
    lv_obj_refresh_ext_draw_size(object);
    lv_obj_invalidate(object);
}

static void arc_knob_set(lv_obj_t *object, bool shown)
{
    arc_of(object)->knob = shown;
    lv_obj_invalidate(object);
}

/* ---- what a document says of an arc ---- */

/* ONE SWEEP, not two independent ends: `from` == `to` is the whole ring, a 0..360 track turned to where the document
 * said it starts. The other end is read back off the arc, so one class can state `from` and a later one `to`. @req UI-26 */
#if LUMILANG_RECORDS
static void apply_arc_sweep(ctx_t *c, arc_shape_t *arc, lumiv_t st, lumiv_t when)
#else
static void apply_arc_sweep(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
#endif
#if LUMILANG_RECORDS
{
    lumiv_t from = patched_in(c, st, when, LUMIK_FROM);
    lumiv_t to   = patched_in(c, st, when, LUMIK_TO);
    if (!lumiv_ok(from) && !lumiv_ok(to)) return;
    int start = lumiv_is_num(from) ? lumiv_int(from, 0) : (int) arc->start;
    int end   = lumiv_is_num(to)   ? lumiv_int(to, 0)   : (int) arc->end;
    if (start == end) {
        arc_shape_track(arc, 0, 360);
        arc_shape_rotation(arc, start);
    } else {
        arc_shape_track(arc, start, end);
    }
}

/* One class's arc keys onto the ring: its stroke width, its knob, its sweep and its mode. arc-color and track-color are
 * apply_paint_in()'s, which states share; a record reads them off its classes (lumilang_tree_shapes.inc). */
static void apply_arc_style_in(ctx_t *c, arc_shape_t *arc, lumiv_t st, lumiv_t when)
{
    lumiv_t v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_WIDTH))) arc->width = (int16_t) LV_CLAMP(0, length_of(c, v, LUMIK_ARC_WIDTH, "style", 0), INT16_MAX);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_KNOB))) arc->knob = lumiv_is_true(v);
    apply_arc_sweep(c, arc, st, when);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_MODE))) {
        int m = lumiv_vocab(v);
        arc_shape_mode(arc, m == LUMIVV_REVERSE ? ARC_REVERSE : m == LUMIVV_SYMMETRICAL ? ARC_SYMMETRICAL : ARC_NORMAL);
    }
}
#else
{
    lumiv_t from = patched_in(c, st, when, LUMIK_FROM);
    lumiv_t to   = patched_in(c, st, when, LUMIK_TO);
    if (!lumiv_ok(from) && !lumiv_ok(to)) return;
    int start = lumiv_is_num(from) ? lumiv_int(from, 0) : (int) arc_track_start(o);
    int end   = lumiv_is_num(to)   ? lumiv_int(to, 0)   : (int) arc_track_end(o);
    if (start == end) {
        arc_track_set(o, 0, 360);
        arc_rotation_set(o, start);
    } else {
        arc_track_set(o, start, end);
    }
}
#endif

/* GUARDED ON THE KIND: apply_styles() runs the same class over the label an `arc` carrying `text` centres. @req UI-26 */
static void apply_arc_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    if (!arc_is(o)) return;
#if LUMILANG_RECORDS
    arc_shape_t *arc = arc_of(o);
    apply_arc_style_in(c, arc, st, when);   /* lumilang/test_lumilang.py follows the paint path by this call's shape */
    lv_obj_refresh_ext_draw_size(o);   /* the width may have moved */
    lv_obj_invalidate(o);
#else
    lumiv_t v;
    /* arc-color/track-color: apply_paint_in(), which states share. */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_WIDTH))) arc_width_set(o, length_of(c, v, LUMIK_ARC_WIDTH, "style", 0));
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_KNOB))) arc_knob_set(o, lumiv_is_true(v));
    apply_arc_sweep(c, o, st, when);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_MODE))) {
        int m = lumiv_vocab(v);
        arc_mode_set(o, m == LUMIVV_REVERSE ? ARC_REVERSE : m == LUMIVV_SYMMETRICAL ? ARC_SYMMETRICAL : ARC_NORMAL);
    }
#endif
}

/* An arc's min and the span its value wraps over, read at both ends of an animation. */
static void arc_range(lv_obj_t *object, int32_t *min, int32_t *range)
{
    *min = arc_min(object);
    *range = arc_max(object) - *min;
}

/* A ring (apply_arc_sweep()'s 0..360): only a ring wraps, a partial arc's short way round crosses its gap. */
static bool arc_is_full_circle(lv_obj_t *object)
{
    return arc_track_end(object) - arc_track_start(object) == 360;
}
