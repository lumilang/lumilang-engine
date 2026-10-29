#pragma once
/* Scales and needles: a sweep between two angles, its wrap, and tick and needle
 * placement; an arc's own parts are lumilang_arc.inc. A part of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* A `scale` is a plain object of its own class: what its document says, and the `shapes` group of repeats its ticks
 * and numbers are written as (lumilang_scale.inc). Its parts carry its look as lv_scale's did: MAIN the ring or line,
 * INDICATOR the major ticks and numbers, ITEMS the minor ticks. @req UI-31 @req UI-124 */
enum { SCALE_ROUND_INNER, SCALE_ROUND_OUTER, SCALE_HORIZONTAL_TOP, SCALE_HORIZONTAL_BOTTOM, SCALE_VERTICAL_LEFT,
       SCALE_VERTICAL_RIGHT };

typedef struct {
    bound_range_t bounds;  /* the numbers' range, in steps of 2^-bounds.shift (lumilang_layout.inc) */
    uint8_t decimals;      /* the decimals every major number is written with: the fewest that write each exactly, else two figures to the step */
    int16_t rotation;      /* a dial's tick 0, degrees clockwise from three o'clock, 0..359 */
    uint16_t range;        /* a dial's degrees from tick 0 to the last, 1..360 */
    uint8_t ticks;         /* 2..LUMILANG_SCALE_MAX_TICKS */
    uint8_t major_every;   /* 1..255: past the last tick only tick 0 is major, as any larger number */
    uint8_t mode;          /* SCALE_* */
    bool labels;
} scale_params_t;

static bool scale_round(uint8_t mode) { return mode == SCALE_ROUND_INNER || mode == SCALE_ROUND_OUTER; }

#ifndef LUMILANG_LVGL_MOCK   /* lvmock's lv_obj_t is opaque: no class of LumiLang's own */
typedef struct lumilang_scale_object {
    lv_obj_t base;
    scale_params_t params;
    struct shapes_s *group;        /* its ticks and numbers, written for its box and look */
    lumilang_fragment_t *fragment;    /* the document the group reads, written by scale_write(), shared with any scale
                                    * that wrote the same */
    uint32_t look;                 /* the look the group was written in (scale_look_key()) */
    struct lumilang_scale_object *next;    /* scales whose look moved, written again at the next refresh's start */
    int16_t label_width, label_height;   /* its widest and tallest number */
    bool pending;                  /* on that list */
} lumilang_scale_t;

static const lv_obj_class_t lumilang_scale_class = {
    .base_class = &lv_obj_class,
    .instance_size = sizeof(lumilang_scale_t),
    .name = "scale",
};

static bool scale_is(const lv_obj_t *object) { return object && lv_obj_check_type(object, &lumilang_scale_class); }

/* lv_theme_default's scale look, which an object of LumiLang's own class does not get from the theme: a 2 dp line and arc
 * and 6 dp ticks on every part, at this display's dpi and density. One style shared by every scale. */
static struct { lv_style_t look; int32_t key; } s_scale_look;

static lv_style_t *scale_look(void)
{
    int32_t key = lv_dpx(100) * lumilang_density();
    if (s_scale_look.key == key) return &s_scale_look.look;
    if (s_scale_look.key) lv_style_reset(&s_scale_look.look);
    s_scale_look.key = key;
    lv_style_init(&s_scale_look.look);
    lv_style_set_line_width(&s_scale_look.look, LUMILANG_PX(lv_dpx(2)));
    lv_style_set_arc_width(&s_scale_look.look, LUMILANG_PX(lv_dpx(2)));
    lv_style_set_length(&s_scale_look.look, LUMILANG_PX(lv_dpx(6)));
    return &s_scale_look.look;
}

static lv_obj_t *scale_create(lv_obj_t *parent)
{
    lv_obj_t *object = lv_obj_class_create_obj(&lumilang_scale_class, parent);
    lv_obj_class_init_obj(object);
    lv_style_t *look = scale_look();
    lv_obj_add_style(object, look, LV_PART_MAIN);
    lv_obj_add_style(object, look, LV_PART_INDICATOR);
    lv_obj_add_style(object, look, LV_PART_ITEMS);
    object->scrollable = 0;   /* never drawn yet: no scrollbar to repaint, which lv_obj_remove_flag() would measure */
    return object;
}
#else
static bool scale_is(const lv_obj_t *object) { (void) object; return false; }
static lv_obj_t *scale_create(lv_obj_t *parent) { return lv_obj_create(parent); }   /* lvmock: no classes, no draw */
#endif

/* A scale has no lit/unlit split the way an arc does - it draws ticks, not a
 * swept fill - so one colour and one weight cover the ring and every tick.
 * LV_PART_MAIN reads `stroke_color`/`line_width` in a linear mode and
 * `arc_color`/`arc_width` in a round one, as lv_scale's did; both are set so the property means the same
 * thing whichever `scale_mode` the node picked. @req UI-31 */
static void apply_scale_style(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)
{
    if (!scale_is(o)) return;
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
    /* lumilang_math.h's whole-degree table, as the evaluator's trig: exact, truncated toward zero; no libm. */
    int32_t degrees = theta_deg % 360, r_px = (box_short_side(w, h) / 2) * radius_pct / 100;
    if (degrees < 0) degrees += 360;
    out->x = (lv_value_precise_t) (w / 2 + fixed_sine_offset(r_px, degrees < 270 ? degrees + 90 : degrees - 270));
    out->y = (lv_value_precise_t) (h / 2 + fixed_sine_offset(r_px, degrees));
}

/* `from`/`to` wrap the same way arc's own `from`/`to` do (SPEC.md):
 * a 12-o'clock hand states `from`==`to`==270, not a value past 360, the
 * identical case `apply_arc_sweep()` (lumilang_arc.inc) special-cases for arc. One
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
        angle = (int32_t) ((int64_t) angle_range * (v - min) / range);   /* 360 x a range of 2^30 is past int32 */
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
    *pivot = (lv_point_precise_t) { (lv_value_precise_t) (w / 2), (lv_value_precise_t) (h / 2) };   /* r = 0 */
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

/* @req UI-30 - a `line` needle's closed loop: `from`==`to`, the convention
 * line_sweep_angle()'s comment documents. requirements/UI-30.md's 2026-09-10
 * addendum has the bug a needle without this gate produced. */
static bool line_needle_is_full_circle(const line_draw_t *ld)
{
    return ld->x->n_from == ld->x->n_to;
}
