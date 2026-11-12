#pragma once
/* Eased bindings and animated values: the sweep a patched value takes. A part
 * of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

static double ease_now(const ease_slot_t *s)
{
    return s->from + (double) (s->to - s->from) * s->p / EASE_SPAN;
}

/* An `ease` object's curve, the value role's when it names none. */
static lumilang_curve_t ease_curve_of(lumiv_t spec)
{
    lumilang_curve_t curve = LUMILANG_ROLE_VALUE_CURVE;
    char name[16];
    lumilang_curve_from(lumiv_text(lumiv_get(spec, LUMIK_TIMING_FUNCTION), name, sizeof name), &curve);
    return curve;
}

/* `"follow"` is the follow role; an object's timing-function and duration default to the value role's. */
static lumilang_motion_t ease_motion_of(lumiv_t spec, uint32_t *last_ms, uint16_t *interval_ms)
{
    lumilang_display_t d = lumilang_theme_cfg()->display;
    uint32_t period = follow_step(last_ms, interval_ms);
    if (lumiv_is_str(spec)) return lumilang_motion_for(LUMILANG_MOTION_FOLLOW, d, period);
    int32_t ms = lumiv_int(lumiv_get(spec, LUMIK_DURATION), LUMILANG_ROLE_VALUE_MS);
    return lumilang_motion_eased(d, ease_curve_of(spec), ms > 0 ? (uint32_t) ms : 0);
}

static lumilang_motion_t ease_motion(ease_slot_t *s)
{
    lumiv_t b = lumiv_at_scope(s_doc_owned, s->binding, (uint16_t) ((s->inst & ~EASE_NAME) >> 4));   /* the slot's scope */
    return ease_motion_of(lumiv_get(b, LUMIK_EASE), &s->last_ms, &s->interval_ms);
}

/* From where the value is now, not where the last sweep was headed. */
static void ease_retarget(ease_slot_t *s, double to)
{
    double from = ease_now(s);
    lumilang_motion_t m = ease_motion(s);
    lv_anim_delete(s, s_patch_hooks.ease_frame);
    s->from = (float) from;
    s->to = (float) to;
    s->p = m.ms ? 0 : EASE_SPAN;
    if (m.ms) anim_run(s, s_patch_hooks.ease_frame, 0, EASE_SPAN, m, 0);
}

/* @cost O(eases) per eased value; as ease_find */
static double ease_live(uint16_t binding, int32_t inst, double raw)
{
    ease_slot_t *s = s_ease_mode == EASE_OFF ? NULL : ease_find(binding, inst);
    if (s && (float) raw != s->to && s_local_finger) {
        lv_anim_delete(s, s_patch_hooks.ease_frame);
        s->from = s->to = (float) raw;
        s->p = EASE_SPAN;
    } else if (s && (float) raw != s->to) ease_retarget(s, raw);
    return s ? ease_now(s) : raw;
}

#if LUMILANG_RECORDS
/* A bound reading on its ease: where its slot stands, a reading that moved its new target (ease_live()). An object's
 * patch entry (bound_value()) and a record's kept reading (lumilang_tree_kinds.inc) both read through here. */
/* @cost O(eases) per eased value; as ease_live */
static int32_t ease_reading(lumiv_t value, int32_t raw)
{
    return (int32_t) lround(ease_live(value.h, ease_of(value, 0), raw));
}

/* The slot a bound value's reading sweeps on, as 1 + its place among the slots; 0: none holds it and it snaps. */
/* @cost O(eases) per eased value; as ease_find */
static uint8_t ease_slot_of(lumiv_t value)
{
    const ease_slot_t *slot = ease_find(value.h, ease_of(value, 0));
    return slot ? (uint8_t) (1 + (slot - s_ease)) : 0;
}

/* Where slot `ease - 1` stands as a reading: what one of its frames hands a record. */
static int32_t ease_slot_reading(uint8_t ease)
{
    return (int32_t) lround(ease_now(&s_ease[ease - 1]));
}
#endif

/* An eased frame runs between patches, so the slot's target is `el` already. */
/* @cost O(eases) per eased name; as ease_find */
__attribute__((noinline)) static double ease_name(uint16_t entry, int32_t inst, lumiv_t el)   /* FMT-30: its double stays here */
{
    if (s_ease_mode == EASE_FRAME) {
        const ease_slot_t *s = ease_find(entry, inst);
        if (s) return ease_now(s);
    }
    double raw = lumiv_dbl(el);
    if (s_ease_mode == EASE_TRACK) ease_track(entry, inst, raw, true);
    return ease_live(entry, inst, raw);
}

/* @req UI-28 - an arc has no animated setter, so a sweep is our own lv_anim; a
 * retarget starts from where the widget is. A frame that rounds to the angle on
 * screen is skipped (4.2x fewer redraws, research/arc-glow-options.md 5). */

/* @req UI-28 @req UI-30 @req UI-31 - the one bridge every animated value
 * crosses. `var` is the lumip_entry_t, so one exec_cb serves every kind and a
 * retarget on the same entry replaces the sweep in flight (lv_anim_start()'s
 * own early_apply); the loop a kind wraps on is data, not a second copy of
 * the wrap. Three copies of this once disagreed - UI-30's needle shipped
 * without the wraparound UI-28's arc had. */
static line_draw_t *entry_line(const lumip_entry_t *e)
{
    return e->kind == LUMIP_VALUE_LINE_NEEDLE || e->kind == LUMIP_VALUE_LINE_FLOW
           ? line_draw_of(e->obj) : NULL;
}

static int32_t entry_loop(const lumip_entry_t *e, int32_t *min)
{
    int32_t range = 0, m = 0;
    switch (e->kind) {
    case LUMIP_VALUE_ARC:
        if (arc_is_full_circle(e->obj)) arc_range(e->obj, &m, &range);
        break;
    case LUMIP_VALUE_LINE_NEEDLE: {
        const line_draw_t *ld = entry_line(e);
        if (ld && line_needle_is_full_circle(ld)) {
            m = ld->x->n_min;
            range = ld->x->n_max - ld->x->n_min;
        }
        break;
    }
    default:
        break;
    }
    if (min) *min = m;
    return range;
}

static int32_t entry_wrap(const lumip_entry_t *e, int32_t v)
{
    int32_t min;
    int32_t range = entry_loop(e, &min);
    return range > 0 ? wrap_into_range(v, min, range) : v;
}

static void anim_exec_cb(void *var, int32_t v);

/* Where the widget visibly is: a sweep in flight answers from LVGL's own
 * running animation, a settled widget from its getter, and a line needle -
 * a plain lv_obj with no getter of its own - from the value it last drew. */
static int32_t entry_live(const lumip_entry_t *e)
{
    lv_anim_t *a = lv_anim_get((void *) e, anim_exec_cb);
    if (a) return a->current_value;
    switch (e->kind) {
    case LUMIP_VALUE_ARC: case LUMIP_VALUE_BAR: case LUMIP_VALUE_SLIDER:
        return native_value(e->obj);
    case LUMIP_VALUE_LINE_NEEDLE: {
        const line_draw_t *ld = entry_line(e);
        return ld ? ld->x->cur_value : e->anim_target;
    }
    default:              return e->anim_target;
    }
}

/* @cost O(ptx x instr) per frame; as line_layout */
static void anim_apply(lumip_entry_t *e, int32_t v)
{
    int32_t out = entry_wrap(e, v);
    switch (e->kind) {
    case LUMIP_VALUE_ARC: case LUMIP_VALUE_BAR: case LUMIP_VALUE_SLIDER:
        native_value_set(e->obj, out);   /* holds an equal value: most frames of a slow sweep round to it (research/arc-glow-options.md 5) */
        break;
    case LUMIP_VALUE_LINE_NEEDLE: {
        line_draw_t *ld = entry_line(e);
#if LUMILANG_RECORDS
        if (ld) line_needle_set(ld, out);
#else
        if (!ld || !ld->has_needle) return;
        ld->x->cur_value = out;
        line_layout(ld);
        line_needle_point(ld->lay_w, ld->lay_h, ld->x->n_min, ld->x->n_max, ld->x->n_from,
                          ld->x->n_to, ld->x->n_length, out, &ld->pt[0], &ld->pt[1]);
        lv_obj_invalidate(ld->self);
#endif
        break;
    }
    default:
        break;
    }
}

/* @cost O(ptx x instr) per frame; as anim_apply */
static void anim_exec_cb(void *var, int32_t v)
{
    anim_apply((lumip_entry_t *) var, v);
}

/* @req UI-35 `follow` - a value retargeted at a steady period (a seconds
 * ring) sweeps for exactly that period. Two intervals of history per
 * value, kept for the few values on a screen that ever retarget, not per
 * entry: the entry stays twelve bytes. A third such value gets the value
 * role, which is a shorter sweep and not a wrong one. */
#define LUMILANG_FOLLOW_SLOTS 2
static struct { const lumip_entry_t *e; uint16_t interval_ms; uint32_t last_ms; }
    s_follow[LUMILANG_FOLLOW_SLOTS];

static uint32_t follow_period_of(const void *e)   /* an object's entry, or a record's arc (lumilang_tree_kinds.inc) */
{
    uint32_t now = lv_tick_get();
    int slot = -1;
    for (int i = 0; i < LUMILANG_FOLLOW_SLOTS; i++) {
        if (s_follow[i].e == e) { slot = i; break; }
        if (!s_follow[i].e && slot < 0) slot = i;
    }
    if (slot < 0) return 0;
    if (!s_follow[slot].e) {
        s_follow[slot].e = e;
        s_follow[slot].interval_ms = 0;
        s_follow[slot].last_ms = now;
        return 0;
    }
    return follow_step(&s_follow[slot].last_ms, &s_follow[slot].interval_ms);
}

/* @cost O(ptx x instr) per patch; as anim_apply, one lv_anim_delete */
static void anim_retarget(lumip_entry_t *e, int32_t v)
{
    int32_t old = entry_wrap(e, entry_live(e));
    int32_t target = shortest_target(old, v, entry_loop(e, NULL));
    bool snap = (e->flags & LUMIP_SNAP) || s_local_pass;
    lumilang_motion_t m = snap ? (lumilang_motion_t) {0, LUMILANG_CURVE_STEP}
                            : lumilang_motion_for(LUMILANG_MOTION_FOLLOW, lumilang_theme_cfg()->display, follow_period_of(e));
    if (m.ms == 0) {
        lv_anim_delete(e, anim_exec_cb);
        anim_apply(e, target);
        return;
    }
    anim_run(e, anim_exec_cb, old, target, m, 0);
}

/* The var is the entry, not the widget, so LVGL does not stop these when a
 * widget goes: stop them before a rebuild can free what a frame would touch.
 * Every gate under `t` goes too; its widgets are the caller's. */
/* @cost O(fp) per drop; fp <= 256 (LUMILANG_FAST_ENTRIES, every gate's counted); one lv_anim_delete an entry, over the few running animations */
static void lumip_drop(lumip_entry_t *t, int n)
{
    for (int at = 0; at < n; at++) {   /* indexed: `t` is NULL when there are none */
        lumip_entry_t *e = &t[at];
        lv_anim_delete(e, anim_exec_cb);
        s_lumip_live--;
        if (!lumip_gated(e)) continue;
        lumip_drop(e->gate->e, e->gate->n);
        free(e->gate);
    }
}

/* The built screen keeps what it recorded and no slack; a refused recording keeps nothing. */
/* @cost O(fp) per call; fp = patch entries (one per bound property) */
static void lumip_fit(void)
{
    if (s_lumip_unpatchable) {
        lumip_drop(s_fp, s_n_fp);
        s_n_fp = 0;
    }
    if (s_n_fp == s_cap_fp) return;
    lumip_entry_t *fit = s_n_fp ? lumilang_trim(s_fp, (size_t) s_n_fp * sizeof *fit) : NULL;
    if (s_n_fp && !fit) return;
    if (!s_n_fp) free(s_fp);
    s_fp = fit;
    s_cap_fp = s_n_fp;
    uint16_t *sc = s_n_fp && s_lumip_scope ? lumilang_trim(s_lumip_scope, (size_t) s_n_fp * sizeof *sc) : NULL;
    if (!s_n_fp) {
        free(s_lumip_scope);
        s_lumip_scope = NULL;
    } else if (sc) {
        s_lumip_scope = sc;
    }
}

/* @cost O(fp + eases) per document; as lumip_drop, eases <= 16 (LUMILANG_EASE_SLOTS) */
static void lumip_anims_stop(void)
{
    lumip_drop(s_fp, s_n_fp);
    free(s_fp);
    free(s_lumip_scope);
    s_fp = NULL;
    s_lumip_scope = NULL;
    s_n_fp = s_cap_fp = s_n_cond = s_lumip_live = 0;
    s_park_short = false;
    for (int ease_index = 0; ease_index < s_n_ease; ease_index++) lv_anim_delete(&s_ease[ease_index], s_patch_hooks.ease_frame);
    free(s_ease);
    s_ease = NULL;
    s_n_ease = 0;
    memset(s_follow, 0, sizeof s_follow);
}
