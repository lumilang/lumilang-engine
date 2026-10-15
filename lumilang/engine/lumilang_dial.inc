#pragma once
/* Arcs, scales and needles: a sweep between two angles, its wrap, tick and needle
 * placement, and a widget's round parts on its millimetre ellipse where pixels are
 * not square. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ONE SWEEP, not two independent ends, and `from` == `to` is the whole
 * circle. LVGL cannot say that as a pair of background angles - it reads an
 * equal pair as a zero-length arc and draws nothing - so the full ring, the
 * shape v1 could not express at all, is spelled here as a 0..360 sweep
 * rotated to where the document said it starts. Reading the other end back
 * off the widget is what lets one class state `from` and a later one
 * `to`. @req UI-26 */
static void apply_arc_sweep(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    lumiv_t from = patched_in(c, st, when, LUMIK_FROM);
    lumiv_t to   = patched_in(c, st, when, LUMIK_TO);
    if (!lumiv_ok(from) && !lumiv_ok(to)) return;
    int a = lumiv_is_num(from) ? lumiv_int(from, 0)
                            : (int) lv_arc_get_bg_angle_start(o);
    int b = lumiv_is_num(to)   ? lumiv_int(to, 0)
                            : (int) lv_arc_get_bg_angle_end(o);
    if (a == b) {
        lv_arc_set_bg_angles(o, 0, 360);
        lv_arc_set_rotation(o, a);
    } else {
        lv_arc_set_bg_angles(o, a, b);
    }
}

/* An arc's stroke is not its background: LVGL paints the track into
 * LV_PART_MAIN and the swept part into LV_PART_INDICATOR, and
 * lv_theme_default reaches both directly - which is why build() has to seed
 * them and why a class could not reach them at all until now.
 *
 * GUARDED ON THE CLASS, not skipped when absent: apply_styles() runs the SAME
 * class over the label build() centres inside an `arc` carrying `text`, and
 * an arc property written onto that label would paint nothing and still cost
 * the pool a style property. @req UI-26 */
static void apply_arc_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    if (!lv_obj_check_type(o, &lv_arc_class)) return;
    lumiv_t v;
    /* arc_color/track_color: apply_paint_in(), which states share. */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_WIDTH))) {
        int32_t arc_width = length_of(c, v, LUMIK_ARC_WIDTH, "style", 0, LENGTH_MEAN);
        lv_obj_set_style_arc_width(o, arc_width, LV_PART_MAIN);
        lv_obj_set_style_arc_width(o, arc_width, LV_PART_INDICATOR);
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_KNOB)) && !lumiv_is_true(v))
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_KNOB);

    apply_arc_sweep(c, o, st, when);

    /* After the angles: lv_arc_set_mode() recomputes the indicator off the
     * background sweep it finds, so a mode set first would be set against the
     * old one. */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_ARC_MODE))) {
        int m = lumiv_vocab(v);
        lv_arc_set_mode(o, m == LUMIVV_REVERSE     ? LV_ARC_MODE_REVERSE
                         : m == LUMIVV_SYMMETRICAL ? LV_ARC_MODE_SYMMETRICAL
                                                : LV_ARC_MODE_NORMAL);
    }
}

/* A scale has no lit/unlit split the way an arc does - it draws ticks, not a
 * swept fill - so one colour and one weight cover the ring and every tick.
 * LV_PART_MAIN reads `stroke_color`/`line_width` in a linear mode and
 * `arc_color`/`arc_width` in a round one (lv_scale.c's own draw code, read
 * at the vendored commit); both are set so the property means the same
 * thing whichever `scale_mode` the node picked. @req UI-31 */
static void apply_scale_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    if (!lv_obj_check_type(o, &lv_scale_class)) return;
    lumiv_t v;
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_SCALE_COLOR))) {
        lv_color_t col = token_of(v);
        lv_obj_set_style_line_color(o, col, LV_PART_MAIN);
        lv_obj_set_style_arc_color(o, col, LV_PART_MAIN);
        lv_obj_set_style_line_color(o, col, LV_PART_INDICATOR);
        lv_obj_set_style_line_color(o, col, LV_PART_ITEMS);
    }
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_SCALE_WIDTH))) {
        int32_t scale_width = length_of(c, v, LUMIK_SCALE_WIDTH, "style", 0, LENGTH_MEAN);
        lv_obj_set_style_arc_width(o, scale_width, LV_PART_MAIN);
        lv_obj_set_style_line_width(o, scale_width, LV_PART_MAIN);
        lv_obj_set_style_line_width(o, scale_width, LV_PART_INDICATOR);
        lv_obj_set_style_line_width(o, scale_width, LV_PART_ITEMS);
    }
    /* Minor ticks at three fifths of the major length - a fixed ratio, not a
     * second document property, so the parameter set the budget prices stays
     * closed (SPEC.md's scale section). */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_SCALE_TICK_LENGTH))) {
        int32_t tick_length = length_of(c, v, LUMIK_SCALE_TICK_LENGTH, "style", 0, LENGTH_MEAN);
        lv_obj_set_style_length(o, tick_length, LV_PART_INDICATOR);
        lv_obj_set_style_length(o, tick_length * 3 / 5, LV_PART_ITEMS);
    }
}

/* The one placement for a needle's tip and a tick's ends: degrees clockwise from
 * three o'clock, radius as % of half the box's shorter side in mm, centre-relative. @req UI-32 @req HW-95 */
static void line_polar_point(int32_t w, int32_t h, int32_t theta_deg,
                             int32_t radius_pct, lv_point_precise_t *out)
{
    /* libm's double, not lumilang_math.h's table: a tick's end truncates to a pixel, and the table's 1e-6 moves some. */
    double theta = theta_deg * (3.14159265358979323846 / 180.0);
    float aspect = s_pixel_aspect;
    int32_t short_x = box_short_side(w, (int32_t) lroundf((float) h * aspect));   /* in x pixels */
    int32_t short_y = (int32_t) lroundf((float) short_x / aspect);
    int32_t radius_x = (short_x / 2) * radius_pct / 100, radius_y = (short_y / 2) * radius_pct / 100;
    out->x = (lv_value_precise_t) (w / 2 + (int32_t) (radius_x * cos(theta)));
    out->y = (lv_value_precise_t) (h / 2 + (int32_t) (radius_y * sin(theta)));
}

/* `from`/`to` wrap the same way arc's own `from`/`to` do (SPEC.md):
 * a 12-o'clock hand states `from`==`to`==270, not a value past 360, the
 * identical case `apply_arc_sweep()` already special-cases for arc. One
 * mod-360 expression covers both a zero-difference full circle and an
 * ordinary wrap (315 to 45 is 90 degrees across the top) at once. Returns
 * the raw, unmodded degree - line_polar_point() takes cos/sin of it either
 * way. @req UI-30 */
static int32_t line_sweep_angle(int32_t min, int32_t max, int32_t from,
                                int32_t to, int32_t v)
{
    int32_t range = max - min;
    int32_t diff = ((to - from) % 360 + 360) % 360;
    int32_t angle_range = diff == 0 ? 360 : diff;
    int32_t angle = 0;
    if (range != 0) {
        angle = angle_range * (v - min) / range;
        if (angle < 0) angle = 0;
        if (angle > angle_range) angle = angle_range;
    }
    return from + angle;
}

/* lv_scale_set_line_needle_value()'s shape: pivot at the box centre, the value's
 * min..max onto from..to degrees, tip at `length`% of half the shorter side. @req UI-30 */
static void line_needle_point(int32_t w, int32_t h, int32_t min, int32_t max,
                              int32_t from, int32_t to, int32_t length_pct,
                              int32_t v, lv_point_precise_t *pivot,
                              lv_point_precise_t *tip)
{
    line_polar_point(w, h, 0, 0, pivot);
    line_polar_point(w, h, line_sweep_angle(min, max, from, to, v),
                     length_pct, tip);
}

/* Evenly spaces `count` ticks across `from`..`to`, the same wraparound
 * convention line_sweep_angle() reads: a zero difference (from == to) is
 * the full circle, spaced with no seam (step = range/count, no endpoint
 * shared between the last tick and the first); any other span includes
 * both endpoints (step = range/(count-1), a speedometer dial's first and
 * last marks sit exactly at `from` and `to`). Called once at build time,
 * placing every tick. @req UI-32 */
static int32_t line_tick_angle(int32_t from, int32_t to, int32_t count,
                               int32_t i)
{
    int32_t diff = ((to - from) % 360 + 360) % 360;
    int32_t range = diff == 0 ? 360 : diff;
    int32_t step = (diff == 0) ? range / count
                               : (count > 1 ? range / (count - 1) : 0);
    return from + step * i;
}

/* `ticks`' segments, from its closed set, in a `width` x `height` box. @req UI-32 */
static void line_ticks_place(line_draw_t *ld, int32_t w, int32_t h)
{
    int32_t count = ld->n / 2;
    for (int32_t i = 0; i < count; i++) {
        int32_t angle = line_tick_angle(ld->x->n_from, ld->x->n_to, count, i);
        line_polar_point(w, h, angle, ld->x->n_min, &ld->pt[2 * i]);
        line_polar_point(w, h, angle, ld->x->n_max, &ld->pt[2 * i + 1]);
    }
}

/* The two closed-loop-sweep questions every widget that can wrap asks -
 * arc's and a line needle's. Shared rather than duplicated per widget kind:
 * a fix to either belongs in one place, not found and reapplied in as many
 * kinds as bind a value onto a loop. @req UI-28 @req UI-30 */

/* Where a value sits once wrapped into [min, min+range) - the exec_cb's
 * per-frame question. */
static int32_t wrap_into_range(int32_t v, int32_t min, int32_t range)
{
    return range > 0 ? ((v - min) % range + range) % range + min : min;
}

/* Which of the two directions around the loop from `old` to `v` is
 * shorter - the retarget's own question, asked once per animation start. */
static int32_t shortest_target(int32_t old, int32_t v, int32_t range)
{
    if (range <= 0) return v;
    int32_t fwd = ((v - old) % range + range) % range;
    int32_t bwd = range - fwd;
    return (fwd <= bwd) ? old + fwd : old - bwd;
}

/* Two getter calls, needed at both ends of the animation - the sweep's
 * shorter-direction choice and the exec_cb's per-frame wrap. One place. */
static void arc_range(lv_obj_t *obj, int32_t *min, int32_t *range)
{
    *min = lv_arc_get_min_value(obj);
    *range = lv_arc_get_max_value(obj) - *min;
}

/* A ring (arc_from == arc_to, apply_arc_sweep()), read off the widget: only a
 * ring wraps, a partial arc's short way round crosses its undrawn gap. */
static bool arc_is_full_circle(lv_obj_t *obj)
{
    return (int32_t) lv_arc_get_bg_angle_end(obj)
         - (int32_t) lv_arc_get_bg_angle_start(obj) == 360;
}

/* @req UI-30 - a `line` needle's closed loop: `from`==`to`, the convention
 * line_sweep_angle()'s comment documents. requirements/UI-30.md's 2026-09-10
 * addendum has the bug a needle without this gate produced. */
static bool line_needle_is_full_circle(const line_draw_t *ld)
{
    return ld->x->n_from == ld->x->n_to;
}

/* lv_arc_set_value(), the whole arc repainted where pixels are not square: LVGL marks only its circle's changed part. @req UI-26 */
static void arc_value_set(lv_obj_t *arc, int32_t value)
{
    lv_arc_set_value(arc, value);
    if (s_pixel_aspect != 1.0f) lv_obj_invalidate(arc);
}

#ifndef LUMILANG_LVGL_MOCK   /* lvmock queues no draw tasks */
/* An arc's or round scale's circle as LVGL places it (its centre off the content's top-left square) and the millimetre
 * circle it stands for: that one's centre, and the stretch from one to the other on each axis. @req HW-95 */
typedef struct { float lvgl_x, lvgl_y, centre_x, centre_y, stretch_x, stretch_y; } dial_frame_t;

static bool dial_frame_of(lv_obj_t *widget, dial_frame_t *frame)
{
    bool scale = lv_obj_check_type(widget, &lv_scale_class);
    if (!scale && !lv_obj_check_type(widget, &lv_arc_class)) return false;
    lv_scale_mode_t mode = scale ? lv_scale_get_mode(widget) : LV_SCALE_MODE_ROUND_INNER;
    if (mode != LV_SCALE_MODE_ROUND_INNER && mode != LV_SCALE_MODE_ROUND_OUTER) return false;
    int32_t left = lv_obj_get_style_pad_left(widget, LV_PART_MAIN), top = lv_obj_get_style_pad_top(widget, LV_PART_MAIN);
    int32_t width = lv_obj_get_width(widget) - left - lv_obj_get_style_pad_right(widget, LV_PART_MAIN);
    int32_t height = lv_obj_get_height(widget) - top - lv_obj_get_style_pad_bottom(widget, LV_PART_MAIN);
    int32_t radius = LV_MIN(width, height) / 2;   /* lv_arc.c's and lv_scale.c's get_center() */
    if (radius <= 0) return false;
    float aspect = s_pixel_aspect, radius_x = LV_MIN((float) width, (float) height * aspect) / 2, radius_y = radius_x / aspect;
    float x = (float) (widget->coords.x1 + left), y = (float) (widget->coords.y1 + top);
    *frame = (dial_frame_t) { x + (float) radius, y + (float) radius, x + radius_x, y + radius_y, radius_x / (float) radius,
                              radius_y / (float) radius };
    return true;
}

static float_point_t dial_map(const dial_frame_t *frame, float x, float y)
{
    return (float_point_t) { frame->centre_x + (x - frame->lvgl_x) * frame->stretch_x,
                             frame->centre_y + (y - frame->lvgl_y) * frame->stretch_y };
}

/* After `task`'s pixels were drawn here, straight into its layer (tasks before it have run): LVGL's own draws nothing. */
static void round_task_done(bool drawn, lv_opa_t *opacity)
{
    if (drawn) *opacity = LV_OPA_TRANSP;
    s_skipped_task = NULL;
    rast_release();
}

/* An arc's track or indicator on its millimetre ellipse. */
/* @cost O(rows x (pts + w)) per task; as ellipse_arc_fill */
static void round_arc(lv_draw_task_t *task, const dial_frame_t *frame)
{
    lv_draw_arc_dsc_t *arc = task->draw_dsc;
    float sweep = (float) (arc->end_angle - arc->start_angle);
    if (arc->img_src || sweep == 0.0f) return;
    sweep = fabsf(sweep) >= 360.0f ? 360.0f : fmodf(sweep + 360.0f, 360.0f);
    float width = (float) LV_MIN(arc->width, (int32_t) arc->radius);
    float_point_t radius = { arc->radius * frame->stretch_x, arc->radius * frame->stretch_y };
    float_point_t band = { width * (float) (s_dpi_x / s_dpi_mean), width * (float) (s_dpi_y / s_dpi_mean) };
    s_skipped_task = task;
    bool drawn = ellipse_arc_fill(task->target_layer, dial_map(frame, (float) arc->center.x, (float) arc->center.y), radius,
                                  band, (float) arc->start_angle, sweep, arc->rounded, arc->color, arc->opa);
    round_task_done(drawn, &arc->opa);
}

/* A scale's tick, from its millimetre circle, stroked as a `line`'s is. */
/* @cost O(rows x (pts + w)) per task; as rast_stroke */
static void dial_tick(lv_draw_task_t *task, const dial_frame_t *frame)
{
    lv_draw_line_dsc_t *line = task->draw_dsc;
    if (line->points || line->dash_width) return;
    float_point_t from = dial_map(frame, (float) line->p1.x, (float) line->p1.y);
    float_point_t to = dial_map(frame, (float) line->p2.x, (float) line->p2.y);
    s_skipped_task = task;
    bool drawn = rast_stroke(task->target_layer, (lv_point_precise_t) { (lv_value_precise_t) from.x, (lv_value_precise_t) from.y },
                             (lv_point_precise_t) { (lv_value_precise_t) to.x, (lv_value_precise_t) to.y }, line->width,
                             line->color, line->opa, line->round_start || line->round_end, NULL);
    round_task_done(drawn, &line->opa);
}

/* A scale's label or an arc's knob moved to where its millimetre circle puts its centre; a knob, round on the mean,
 * also takes its size per axis. */
static void dial_move(lv_draw_task_t *task, const dial_frame_t *frame, bool knob)
{
    lv_area_t *area = &task->area;
    float width = (float) lv_area_get_width(area), height = (float) lv_area_get_height(area);
    float_point_t centre = dial_map(frame, (float) area->x1 + width / 2, (float) area->y1 + height / 2);
    if (knob) {
        width *= (float) (s_dpi_x / s_dpi_mean);
        height *= (float) (s_dpi_y / s_dpi_mean);
    }
    area->x1 = (int32_t) lroundf(centre.x - width / 2);
    area->y1 = (int32_t) lroundf(centre.y - height / 2);
    area->x2 = area->x1 + (int32_t) lroundf(width) - 1;
    area->y2 = area->y1 + (int32_t) lroundf(height) - 1;
    task->_real_area = *area;
}

/* A fill or border with a corner wide enough to show one radius, as millimetre ellipses. */
/* @cost O(rows x (pts + w)) per task; as ellipse_box_fill */
static void round_box(lv_draw_task_t *task)
{
    int32_t half = LV_MIN(lv_area_get_width(&task->area), lv_area_get_height(&task->area)) / 2, border = 0, radius;
    lv_color_t color;
    lv_opa_t *opacity;
    if (task->type == LV_DRAW_TASK_TYPE_FILL) {
        lv_draw_fill_dsc_t *fill = task->draw_dsc;
        if (fill->grad.dir != LV_GRAD_DIR_NONE) return;
        radius = fill->radius, color = fill->color, opacity = &fill->opa;
    } else {
        lv_draw_border_dsc_t *edge = task->draw_dsc;
        if (edge->side != LV_BORDER_SIDE_FULL) return;
        radius = edge->radius, color = edge->color, opacity = &edge->opa, border = edge->width;
    }
    if (!corner_too_wide(LV_MIN(radius, half))) return;
    s_skipped_task = task;
    round_task_done(ellipse_box_fill(task->target_layer, &task->area, radius, border, color, *opacity), opacity);
}

/* A task LVGL queued for a widget while pixels are not square: a dial's parts onto its millimetre circle, and a ring, an
 * arc or a corner one radius cannot draw drawn here as polygons, LVGL's own task left empty. @req HW-95 @req UI-26 */
/* @cost O(rows x (pts + w)) per task; as ellipse_outline_fill */
static void round_task_added(lv_event_t *event)
{
    lv_draw_task_t *task = lv_event_get_draw_task(event);
    const lv_draw_dsc_base_t *base = task->draw_dsc;
    dial_frame_t frame;
    bool dial = dial_frame_of(lv_event_get_current_target(event), &frame);
    switch (task->type) {
    case LV_DRAW_TASK_TYPE_ARC:
        if (dial) round_arc(task, &frame);
        break;
    case LV_DRAW_TASK_TYPE_LINE:
        if (dial) dial_tick(task, &frame);
        break;
    case LV_DRAW_TASK_TYPE_LABEL:
        if (dial) dial_move(task, &frame, false);
        break;
    case LV_DRAW_TASK_TYPE_FILL:
        if (dial && base->part == LV_PART_KNOB) dial_move(task, &frame, true);
        round_box(task);
        break;
    case LV_DRAW_TASK_TYPE_BORDER:
        round_box(task);
        break;
    default:
        break;
    }
}

/* A finger's turn of an arc, which LVGL marks as lv_arc_set_value() does. */
static void arc_value_changed(lv_event_t *event)
{
    lv_obj_invalidate(lv_event_get_current_target(event));
}
#endif

/* Where pixels are not square, a widget one radius would draw wrong takes round_task_added(): a dial, a toggle, a
 * slider, a bar, or anything whose own corner is wide enough to show it. @req HW-95 */
static void round_hook(lv_obj_t *widget)
{
#ifdef LUMILANG_LVGL_MOCK
    (void) widget;
#else
    if (s_pixel_aspect == 1.0f) return;
    bool arc = lv_obj_check_type(widget, &lv_arc_class);
    if (!arc && !lv_obj_check_type(widget, &lv_scale_class) && !lv_obj_check_type(widget, &lv_switch_class)
        && !lv_obj_check_type(widget, &lv_slider_class) && !lv_obj_check_type(widget, &lv_bar_class)
        && !corner_too_wide(lv_obj_get_style_radius(widget, LV_PART_MAIN)))
        return;
    lv_obj_set_send_draw_task_events(widget, true);
    lv_obj_add_event_cb(widget, round_task_added, LV_EVENT_DRAW_TASK_ADDED, NULL);
    if (arc) lv_obj_add_event_cb(widget, arc_value_changed, LV_EVENT_VALUE_CHANGED, NULL);
#endif
}
