/* An `arc`: a ring with no object, its value, range, track and look (arc_shape_t), drawn into a layer by lv_draw_arc
 * and turned by a finger on its ring (LumiLang's drag polar part) or a key; its records are lumilang_tree_kinds.inc's.
 * A part of lumilang.c. @req UI-124 @req UI-26 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_drag_math.h"

enum { ARC_NORMAL, ARC_SYMMETRICAL, ARC_REVERSE };   /* lv_arc_mode_t's order */
#define ARC_UNSET INT32_MIN   /* lv_arc's VALUE_UNSET: until a value, the swept part is 135 to 270 */

/* The ring: its value and range, its track and its look. */
typedef struct {
    int32_t value, min, max;        /* in steps of 2^-shift of the document's unit (lumilang_layout.inc) */
    int16_t start, end, rotation;   /* the track, degrees clockwise from three o'clock, and the turn of all of it */
    int16_t width;                  /* the track's and the swept part's stroke */
    uint8_t mode;                   /* ARC_NORMAL, ARC_REVERSE or ARC_SYMMETRICAL */
    bool knob;
} arc_shape_t;

/* lv_arc's defaults: 0..100 with no value yet, a track from 135 to 45, lv_theme_default's arc_indic width, a knob. */
/* @lv-obj-del FA1 arc_init: lv_obj_set_clickable lv_obj_set_scroll_chain lv_obj_set_scrollable lv_obj_set_ext_click_area -> arc_shape_init */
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
    int32_t low = arc->min, high = arc->max, first = arc->start, last = end, stays = arc->start;
    int32_t *moves = to, *held = from;   /* the end the value moves and the one that stays */
    if (arc->mode == ARC_SYMMETRICAL) {
        int32_t middle = (arc->start + end) / 2, value_middle = (arc->min + arc->max) / 2;
        stays = middle;
        if (arc->value < value_middle) high = value_middle, last = middle, moves = from, held = to;
        else low = value_middle, first = middle;
    } else if (arc->mode == ARC_REVERSE) {
        first = end, last = arc->start, stays = arc->end, moves = from, held = to;
    }
    *held = arc_angle_norm(stays);   /* before the map: only one pointer lives across its call */
    *moves = arc_angle_norm(native_value_map(arc->value, low, high, first, last));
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
/* @lv-obj-del FA1 arc_centre: lv_obj_get_style_pad_left lv_obj_get_style_pad_right lv_obj_get_style_pad_top lv_obj_get_style_pad_bottom -> arc_centre_in */
/* @lv-obj-del FA1 arc_event: lv_obj_get_style_pad_left lv_obj_get_style_pad_right lv_obj_get_style_pad_top lv_obj_get_style_pad_bottom -> arc_centre_in */
static int32_t arc_centre_in(const lv_area_t *box, int32_t left, int32_t right, int32_t top, int32_t bottom, lv_point_t *centre)
{
    int32_t radius = LV_MIN(lv_area_get_width(box) - left - right, lv_area_get_height(box) - top - bottom) / 2;
    centre->x = box->x1 + radius + left;
    centre->y = box->y1 + radius + top;
    return radius;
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
/* @lv-obj-del FA1 arc_part_opacity,arc_draw: lv_obj_get_style_arc_opa lv_obj_get_style_opa_recursive*2 lv_obj_get_style_arc_color_filtered*2 -> arc_draw_in */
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

/* Degrees from `from` clockwise to `to`, 0..359. */
static int32_t arc_spread(int32_t from, int32_t to)
{
    return ((to - from) % 360 + 360) % 360;
}

/* The ring's track on `axis`: its angles, rotation included; reversed where the value runs back. */
static void arc_track_in(const arc_shape_t *arc, drag_axis_t *axis)
{
    axis->reverse = arc->mode == ARC_REVERSE;
    axis->min_angle = drag_wrap360((float) (arc->start + arc->rotation));
    axis->max_angle = drag_wrap360((float) (arc->end + arc->rotation));
}

/* A finger `dx`, `dy` px from the centre of a ring of `radius`: not `landed` yet, it lands on its angle once past
 * lv_arc's dead centre, then turns by each move, an end holding; `*run` and `*angle` keep the value running past an
 * end and the last angle between moves. False: nothing lands or turns; else `*value` is what it asks. */
/* @lv-obj-del FA1 arc_turn: lv_obj_has_flag lv_obj_send_event -> arc_turn_in */
static bool arc_turn_in(const arc_shape_t *arc, int32_t radius, int32_t dx, int32_t dy, bool landed, float *run, float *angle, int32_t *value)
{
    int32_t dead = LV_MAX(radius - arc->width - LV_MAX((radius - arc->width) / 4, arc->width), 1);
    if ((!landed && dx * dx + dy * dy <= dead * dead) || (dx == 0 && dy == 0)) return false;
    float at = drag_angle(dx, dy);
    drag_axis_t axis = { .min = (float) arc->min, .max = (float) arc->max, .kind = DRAG_ANGLE };
    arc_track_in(arc, &axis);
    *run = landed ? drag_step(&axis, *run, drag_frac(&axis, drag_turn(*angle, at))) : drag_land(&axis, at);
    *angle = at;
    *value = (int32_t) lroundf(drag_written(&axis, false, *run));
    return true;
}
