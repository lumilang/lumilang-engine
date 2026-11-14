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

/* @req UI-35 `follow` - a value retargeted at a steady period (a seconds
 * ring) sweeps for exactly that period. Two intervals of history, kept for
 * the few values on a screen that ever retarget; a third such value gets the
 * value role, which is a shorter sweep and not a wrong one. */
#define LUMILANG_FOLLOW_SLOTS 2
static struct { const void *e; uint16_t interval_ms; uint32_t last_ms; }
    s_follow[LUMILANG_FOLLOW_SLOTS];

static uint32_t follow_period_of(const void *e)   /* a record's arc (lumilang_tree_kinds.inc) */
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

/* @cost O(eases) per document; eases <= 16 (LUMILANG_EASE_SLOTS) */
static void eases_stop(void)
{
    for (int ease_index = 0; ease_index < s_n_ease; ease_index++) lv_anim_delete(&s_ease[ease_index], s_patch_hooks.ease_frame);
    free(s_ease);
    s_ease = NULL;
    s_n_ease = 0;
    memset(s_follow, 0, sizeof s_follow);
}
