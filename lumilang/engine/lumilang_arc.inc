/* An `arc`: a plain object that draws its track, its swept part and its knob itself (lv_draw_arc), and turns by a
 * finger on its ring (LumiLang's drag polar part) or a key (lumilang_focus.inc). A part of lumilang.c. @req UI-124 @req UI-26 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_drag_math.h"

enum { ARC_NORMAL, ARC_SYMMETRICAL, ARC_REVERSE };   /* lv_arc_mode_t's order */
#define ARC_UNSET INT16_MIN   /* lv_arc's VALUE_UNSET: until a value, the swept part is 135 to 270 */

#ifndef LUMILANG_LVGL_MOCK   /* lvmock has no object classes: there an arc is the mock's, which keeps its numbers */

typedef struct {
    lv_obj_t base;
    int32_t min, max, value;
    int16_t start, end, rotation;   /* the track, degrees clockwise from three o'clock, and the turn of all of it */
    int16_t width;                  /* the track's and the swept part's stroke */
    uint8_t mode;                   /* ARC_NORMAL, ARC_REVERSE or ARC_SYMMETRICAL */
    bool knob;
} lumilang_arc_t;

/* The one ring a finger turns: its value running past an end it must come back across, and its last angle. */
static struct { lv_obj_t *object; float run, angle; } s_arc_turn;

/* As lv_arc keeps an angle: in 0..360, where 360 stays 360. */
static int32_t arc_angle_norm(int32_t angle)
{
    return angle > 0 ? (angle - 1) % 360 + 1 : (angle % 360 + 360) % 360;
}

/* The swept part's ends as lv_arc's value_update() places them, before the rotation. */
static void arc_sweep_of(const lumilang_arc_t *arc, int32_t *from, int32_t *to)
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
        int32_t angle = low ? lv_map(arc->value, arc->min, value_middle, arc->start, middle)
                            : lv_map(arc->value, value_middle, arc->max, middle, end);
        *from = low ? angle : middle;
        *to = low ? middle : angle;
    } else if (arc->mode == ARC_REVERSE) {
        *from = lv_map(arc->value, arc->min, arc->max, end, arc->start);
        *to = arc->end;
    } else {
        *from = arc->start;
        *to = lv_map(arc->value, arc->min, arc->max, arc->start, end);
    }
    *from = arc_angle_norm(*from);
    *to = arc_angle_norm(*to);
}

/* lv_arc's get_angle(): where the knob sits, rotation included. */
static int32_t arc_knob_angle(const lumilang_arc_t *arc, int32_t from, int32_t to)
{
    if (arc->mode == ARC_NORMAL) return arc->rotation + to;
    if (arc->mode == ARC_REVERSE) return arc->rotation + from;
    int32_t end = arc->end < arc->start ? arc->end + 360 : arc->end, to_unwrapped = to < from ? to + 360 : to;
    int32_t middle = (arc->start + end) / 2;
    return arc->rotation + (from < middle ? from : to_unwrapped > middle ? to : middle);
}

/* The ring's centre and outer radius: lv_arc's get_center(), the content box's top-left square. */
static int32_t arc_centre(lv_obj_t *object, lv_point_t *centre)
{
    int32_t left = lv_obj_get_style_pad_left(object, LV_PART_MAIN), top = lv_obj_get_style_pad_top(object, LV_PART_MAIN);
    int32_t radius = LV_MIN(lv_obj_get_width(object) - left - lv_obj_get_style_pad_right(object, LV_PART_MAIN),
                            lv_obj_get_height(object) - top - lv_obj_get_style_pad_bottom(object, LV_PART_MAIN)) / 2;
    centre->x = object->coords.x1 + radius + left;
    centre->y = object->coords.y1 + radius + top;
    return radius;
}

/* The knob's box at `angle`: a disc as wide as the stroke on its middle, as lv_arc's get_knob_area() puts it. */
static lv_area_t arc_knob_area(const lumilang_arc_t *arc, lv_point_t centre, int32_t radius, int32_t angle)
{
    int32_t half = arc->width / 2, middle = radius - half;
    int32_t x = centre.x + ((middle * lv_trigo_sin((int16_t) (angle + 90))) >> LV_TRIGO_SHIFT);
    int32_t y = centre.y + ((middle * lv_trigo_sin((int16_t) angle)) >> LV_TRIGO_SHIFT);
    return (lv_area_t) { x - half, y - half, x + half, y + half };
}

/* One stroke of the ring, `start` to `end` degrees, in `part`'s colour and opacity. */
static void arc_stroke(lv_obj_t *object, lv_layer_t *layer, lv_part_t part, lv_point_t centre, int32_t radius,
                       int32_t start, int32_t end)
{
    lv_draw_arc_dsc_t stroke;
    lv_draw_arc_dsc_init(&stroke);
    stroke.base.layer = layer;
    stroke.color = lv_obj_get_style_arc_color_filtered(object, part);
    stroke.opa = lv_obj_get_style_arc_opa(object, part);
    lv_opa_t layered = lv_obj_get_style_opa_recursive(object, part);
    if (layered < LV_OPA_MAX) stroke.opa = LV_OPA_MIX2(stroke.opa, layered);
    stroke.width = ((const lumilang_arc_t *) object)->width;
    stroke.rounded = 1;
    stroke.center = centre;
    stroke.radius = radius;
    stroke.start_angle = start;
    stroke.end_angle = end;
    lv_draw_arc(layer, &stroke);
}

static void arc_draw(lv_obj_t *object, lv_layer_t *layer)
{
    const lumilang_arc_t *arc = (const lumilang_arc_t *) object;
    lv_point_t centre;
    int32_t radius = arc_centre(object, &centre), from, to;
    if (radius <= 0) return;
    arc_stroke(object, layer, LV_PART_MAIN, centre, radius, arc->start + arc->rotation, arc->end + arc->rotation);
    arc_sweep_of(arc, &from, &to);
    arc_stroke(object, layer, LV_PART_INDICATOR, centre, radius, from + arc->rotation, to + arc->rotation);
    if (!arc->knob) return;
    lv_area_t knob = arc_knob_area(arc, centre, radius, arc_knob_angle(arc, from, to));
    lv_draw_rect_dsc_t disc;
    lv_draw_rect_dsc_init(&disc);
    disc.base.layer = layer;
    disc.bg_color = lumilang_token("fg");
    disc.bg_opa = lv_obj_get_style_opa_recursive(object, LV_PART_KNOB);
    disc.radius = LV_RADIUS_CIRCLE;
    lv_draw_rect(layer, &disc, &knob);
}

/* Degrees from `from` clockwise to `to`, 0..359. */
static int32_t arc_spread(int32_t from, int32_t to)
{
    return ((to - from) % 360 + 360) % 360;
}

/* What a moved value repaints: each moved end's sweep and the knob where it was and is, as lv_arc_set_angles(). */
static void arc_repaint(lv_obj_t *object, int32_t was_from, int32_t was_to)
{
    lumilang_arc_t *arc = (lumilang_arc_t *) object;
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
    lv_area_t was = arc_knob_area(arc, centre, radius, arc_knob_angle(arc, was_from, was_to));
    lv_area_t now = arc_knob_area(arc, centre, radius, arc_knob_angle(arc, from, to));
    lv_obj_invalidate_area(object, &was);
    lv_obj_invalidate_area(object, &now);
}

/* The gesture range of the ring's turn: the track, rotation included; reversed where the value runs back. */
static drag_axis_t arc_axis(const lumilang_arc_t *arc)
{
    drag_axis_t axis = { .min = (float) arc->min, .max = (float) arc->max, .reverse = arc->mode == ARC_REVERSE,
                         .kind = DRAG_ANGLE };
    axis.min_angle = drag_wrap360((float) (arc->start + arc->rotation));
    axis.max_angle = drag_wrap360((float) (arc->end + arc->rotation));
    return axis;
}

/* `value` kept in the range, the swept part repainted where it moved (an unset value is set to an end). */
static void arc_value_put(lv_obj_t *object, int32_t value)
{
    lumilang_arc_t *arc = (lumilang_arc_t *) object;
    int32_t was_from, was_to;
    arc_sweep_of(arc, &was_from, &was_to);
    arc->value = LV_CLAMP(arc->min, value, arc->max);
    arc_repaint(object, was_from, was_to);
}

/* A finger on the ring: past lv_arc's dead centre it lands on its angle, then turns by each move; an end holds. */
static void arc_turn(lv_obj_t *object)
{
    lumilang_arc_t *arc = (lumilang_arc_t *) object;
    lv_indev_t *pointer = lv_indev_active();
    if (!pointer || lv_indev_get_type(pointer) != LV_INDEV_TYPE_POINTER) return;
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
    float angle = drag_wrap360(fx_atan2_f((float) dy, (float) dx));
    drag_axis_t axis = arc_axis(arc);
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
    lumilang_arc_t *arc = (lumilang_arc_t *) object;
    arc->min = 0;
    arc->max = 100;
    arc->value = ARC_UNSET;
    arc->start = 135;
    arc->end = 45;
    arc->width = (int16_t) lv_dpx(15);   /* lv_theme_default's arc_indic width */
    arc->knob = true;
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

static void arc_event(const lv_obj_class_t *object_class, lv_event_t *event)
{
    if (lv_obj_event_base(object_class, event) != LV_RESULT_OK) return;
    lv_event_code_t code = lv_event_get_code(event);
    lv_obj_t *object = lv_event_get_current_target(event);
    if (code == LV_EVENT_PRESSING) {
        arc_turn(object);
    } else if (code == LV_EVENT_PRESSED || code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST) {
        if (s_arc_turn.object == object) s_arc_turn.object = NULL;
    } else if (code == LV_EVENT_REFR_EXT_DRAW_SIZE) {   /* the knob's edge blend, as lv_arc reserves it */
        int32_t *size = lv_event_get_param(event);
        int32_t pad = LV_MAX(LV_MAX(lv_obj_get_style_pad_left(object, LV_PART_MAIN), lv_obj_get_style_pad_right(object, LV_PART_MAIN)),
                             LV_MAX(lv_obj_get_style_pad_top(object, LV_PART_MAIN), lv_obj_get_style_pad_bottom(object, LV_PART_MAIN)));
        *size = LV_MAX(*size, 2 - pad);
    } else if (code == LV_EVENT_DRAW_MAIN) {
        arc_draw(object, lv_event_get_layer(event));
    }
}

static const lv_obj_class_t lumilang_arc_class = {
    .base_class = &lv_obj_class,
    .constructor_cb = arc_init,
    .destructor_cb = arc_release,
    .event_cb = arc_event,
    .instance_size = sizeof(lumilang_arc_t),
    .editable = LV_OBJ_CLASS_EDITABLE_TRUE,
    .name = "lumilang_arc",
};

/* ---- the arc API the renderer calls ---- */

static bool arc_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lumilang_arc_class); }

static lv_obj_t *arc_create(lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_class_create_obj(&lumilang_arc_class, parent);
    lv_obj_class_init_obj(object);
    return object;
}

static int32_t arc_value(lv_obj_t *object) { return ((lumilang_arc_t *) object)->value; }
static int32_t arc_min(lv_obj_t *object) { return ((lumilang_arc_t *) object)->min; }
static int32_t arc_max(lv_obj_t *object) { return ((lumilang_arc_t *) object)->max; }
static int32_t arc_track_start(lv_obj_t *object) { return ((lumilang_arc_t *) object)->start; }
static int32_t arc_track_end(lv_obj_t *object) { return ((lumilang_arc_t *) object)->end; }

static void arc_value_set(lv_obj_t *object, int32_t value)
{
    if (((lumilang_arc_t *) object)->value != value) arc_value_put(object, value);
}

static void arc_range_set(lv_obj_t *object, int32_t min, int32_t max)
{
    lumilang_arc_t *arc = (lumilang_arc_t *) object;
    if (arc->min == min && arc->max == max) return;
    arc->min = min;
    arc->max = max;
    if (arc->value < min || arc->value > max) arc->value = arc->value < min ? min : max;
    lv_obj_invalidate(object);
}

/* The track, `start` to `end`; 0 to 360 is the whole ring. */
static void arc_track_set(lv_obj_t *object, int32_t start, int32_t end)
{
    lumilang_arc_t *arc = (lumilang_arc_t *) object;
    arc->start = (int16_t) arc_angle_norm(start);
    arc->end = (int16_t) arc_angle_norm(end);
    lv_obj_invalidate(object);
}

static void arc_rotation_set(lv_obj_t *object, int32_t rotation)
{
    ((lumilang_arc_t *) object)->rotation = (int16_t) (((rotation % 360) + 360) % 360);
    lv_obj_invalidate(object);
}

/* As lv_arc_set_mode(): the value is set again, so an unset one takes the low end. */
static void arc_mode_set(lv_obj_t *object, int mode)
{
    lumilang_arc_t *arc = (lumilang_arc_t *) object;
    arc->mode = (uint8_t) mode;
    arc->value = LV_CLAMP(arc->min, arc->value, arc->max);
    lv_obj_invalidate(object);
}

static void arc_width_set(lv_obj_t *object, int32_t width)
{
    ((lumilang_arc_t *) object)->width = (int16_t) LV_CLAMP(0, width, INT16_MAX);
    lv_obj_refresh_ext_draw_size(object);
    lv_obj_invalidate(object);
}

static void arc_knob_set(lv_obj_t *object, bool shown)
{
    ((lumilang_arc_t *) object)->knob = shown;
    lv_obj_invalidate(object);
}

bool lumilang_arc_is(lv_obj_t *object) { return arc_is(object); }

#else

static bool arc_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lv_arc_class); }
static lv_obj_t *arc_create(lv_obj_t *parent) { return lv_arc_create(parent); }
static int32_t arc_value(lv_obj_t *object) { return lv_arc_get_value(object); }
static int32_t arc_min(lv_obj_t *object) { return lv_arc_get_min_value(object); }
static int32_t arc_max(lv_obj_t *object) { return lv_arc_get_max_value(object); }
static int32_t arc_track_start(lv_obj_t *object) { return lv_arc_get_bg_angle_start(object); }
static int32_t arc_track_end(lv_obj_t *object) { return lv_arc_get_bg_angle_end(object); }
static void arc_value_set(lv_obj_t *object, int32_t value) { lv_arc_set_value(object, value); }
static void arc_range_set(lv_obj_t *object, int32_t min, int32_t max) { lv_arc_set_range(object, min, max); }
static void arc_track_set(lv_obj_t *object, int32_t start, int32_t end) { lv_arc_set_bg_angles(object, start, end); }
static void arc_rotation_set(lv_obj_t *object, int32_t rotation) { lv_arc_set_rotation(object, rotation); }
static void arc_mode_set(lv_obj_t *object, int mode) { lv_arc_set_mode(object, (lv_arc_mode_t) mode); }
static void arc_width_set(lv_obj_t *object, int32_t width) { (void) object; (void) width; }
static void arc_knob_set(lv_obj_t *object, bool shown) { (void) object; (void) shown; }
bool lumilang_arc_is(lv_obj_t *object) { return arc_is(object); }

#endif

/* ---- what a document says of an arc ---- */

/* ONE SWEEP, not two independent ends: `from` == `to` is the whole ring, a 0..360 track turned to where the document
 * said it starts. The other end is read back off the arc, so one class can state `from` and a later one `to`. @req UI-26 */
static void apply_arc_sweep(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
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

/* GUARDED ON THE KIND: apply_styles() runs the same class over the label an `arc` carrying `text` centres. @req UI-26 */
static void apply_arc_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    if (!arc_is(o)) return;
    lumiv_t v;
    /* arc_color/track_color: apply_paint_in(), which states share. */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_WIDTH))) arc_width_set(o, length_of(c, v, LUMIK_ARC_WIDTH, "style", 0));
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_KNOB)) && !lumiv_is_true(v)) arc_knob_set(o, false);
    apply_arc_sweep(c, o, st, when);
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_MODE))) {
        int m = lumiv_vocab(v);
        arc_mode_set(o, m == LUMIVV_REVERSE ? ARC_REVERSE : m == LUMIVV_SYMMETRICAL ? ARC_SYMMETRICAL : ARC_NORMAL);
    }
}

/* An arc's min and the span its value wraps over, read at both ends of an animation. */
static void arc_range(lv_obj_t *obj, int32_t *min, int32_t *range)
{
    *min = arc_min(obj);
    *range = arc_max(obj) - *min;
}

/* A ring (apply_arc_sweep()'s 0..360): only a ring wraps, a partial arc's short way round crosses its gap. */
static bool arc_is_full_circle(lv_obj_t *obj)
{
    return arc_track_end(obj) - arc_track_start(obj) == 360;
}
