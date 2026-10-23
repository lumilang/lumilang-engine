#pragma once
/* Arcs, scales and needles: a sweep between two angles, its wrap, and tick and
 * needle placement. A part of lumilang.c. */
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
        int32_t aw = length_of(c, v, LUMIK_ARC_WIDTH, "style", 0);
        lv_obj_set_style_arc_width(o, aw, LV_PART_MAIN);
        lv_obj_set_style_arc_width(o, aw, LV_PART_INDICATOR);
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
        int32_t w = length_of(c, v, LUMIK_SCALE_WIDTH, "style", 0);
        lv_obj_set_style_arc_width(o, w, LV_PART_MAIN);
        lv_obj_set_style_line_width(o, w, LV_PART_MAIN);
        lv_obj_set_style_line_width(o, w, LV_PART_INDICATOR);
        lv_obj_set_style_line_width(o, w, LV_PART_ITEMS);
    }
    /* Minor ticks at three fifths of the major length - a fixed ratio, not a
     * second document property, so the parameter set the budget prices stays
     * closed (SPEC.md's scale section). */
    if (lumiv_ok(v = patched_in(c, st, when, LUMIK_SCALE_TICK_LENGTH))) {
        int32_t len = length_of(c, v, LUMIK_SCALE_TICK_LENGTH, "style", 0);
        lv_obj_set_style_length(o, len, LV_PART_INDICATOR);
        lv_obj_set_style_length(o, len * 3 / 5, LV_PART_ITEMS);
    }
}

/* The one placement for a needle's tip and a tick's ends: degrees clockwise from
 * three o'clock, radius as % of half the box's shorter side, centre-relative. @req UI-32 */
static void line_polar_point(int32_t w, int32_t h, int32_t theta_deg,
                             int32_t radius_pct, lv_point_precise_t *out)
{
    /* libm's double, and it is free: lumilang_theme.c's OKLab/APCA derivation already links
     * double sin/cos/atan2/hypot/pow for byte-parity with lumilang/theme.py (UI-45), at the same
     * cost whether this calls them or not. Measured for #3227: libm's float (sinf/cosf) does
     * NOT remove that chain - theme.c still needs it - so it only adds a second, float-precision
     * trig implementation beside the double one (+4.8 KB, esp32c3-4mb ship); lumilang_math.h's own
     * table reuses already-linked code (-42 B) but, at this radius, moves a tick/hand pixel in a
     * real document (recede.lumi.json). Double here costs nothing extra and moves nothing. */
    double theta = theta_deg * (3.14159265358979323846 / 180.0);
    int32_t r_px = (box_short_side(w, h) / 2) * radius_pct / 100;
    out->x = (lv_value_precise_t) (w / 2 + (int32_t) (r_px * cos(theta)));
    out->y = (lv_value_precise_t) (h / 2 + (int32_t) (r_px * sin(theta)));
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
