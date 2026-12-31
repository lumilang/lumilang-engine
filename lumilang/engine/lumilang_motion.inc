#pragma once
/* Eased bindings and animated values: the sweep a patched value takes. A part
 * of lumilang.c. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* Where `s` stands, in steps x 2^-shift. */
static int32_t ease_now(const ease_slot_t *s)
{
    return fixed_sweep(s->from, s->to, s->p);
}

/* Where `s` stands as a value number. */
/* @cost O(bits) per call; as number_of_steps */
static float ease_float(const ease_slot_t *s)
{
    return number_of_steps(ease_now(s), s->shift);
}

/* The curve a `timing-function` value names, else `fallback`. */
static uint8_t curve_named(lumiv_t name, uint8_t fallback)
{
    char text[16];
    lumilang_curve_t curve = (lumilang_curve_t) fallback;
    if (lumiv_is_str(name)) lumilang_curve_from(lumiv_text(name, text, sizeof text), &curve);
    return (uint8_t) curve;
}

/* An `ease` object's curve, the value role's when it names none. */
static lumilang_curve_t ease_curve_of(lumiv_t spec)
{
    return (lumilang_curve_t) curve_named(lumiv_get(spec, LUMIK_TIMING_FUNCTION), LUMILANG_ROLE_VALUE_CURVE);
}

/* An `ease` object's motion: its timing-function and duration, the value role's where it names none. */
static lumilang_motion_t ease_object_motion(lumiv_t spec)
{
    int32_t ms = lumiv_int(lumiv_get(spec, LUMIK_DURATION), LUMILANG_ROLE_VALUE_MS);
    return lumilang_motion_eased(lumilang_theme_cfg()->display, ease_curve_of(spec), ms > 0 ? (uint32_t) ms : 0);
}

/* `"follow"` is the follow role; an object as ease_object_motion() reads it. */
static lumilang_motion_t ease_motion_of(lumiv_t spec, uint32_t *last_ms, uint16_t *interval_ms)
{
    uint32_t period = follow_step(last_ms, interval_ms);
    if (lumiv_is_str(spec)) return lumilang_motion_for(LUMILANG_MOTION_FOLLOW, lumilang_theme_cfg()->display, period);
    return ease_object_motion(spec);
}

/* @cost O(eases) per retarget; as ease_tick */
static lumilang_motion_t ease_motion(ease_slot_t *s)
{
    lumiv_t b = lumiv_at_scope(s_doc_owned, s->binding, (uint16_t) ((s->inst & ~EASE_NAME) >> 4));   /* the slot's scope */
    uint32_t now = ease_tick(), last = now - ((now - s->last_ms) & EASE_TICKS);
    lumilang_motion_t m = ease_motion_of(lumiv_get(b, LUMIK_EASE), &last, &s->interval_ms);
    s->last_ms = last & EASE_TICKS;
    return m;
}

/* `s` toward `to` from `from`, both steps x 2^-`shift`: from where the value is now, not where the last sweep was headed;
 * a finger's write lands at once, past the ease, and so does a value of a new screen being built: nothing of it has been
 * drawn to sweep from, and its document is not yet the one ease_motion() reads. A screen built again for a state is. */
/* @cost O(eases) per retarget; as ease_tick */
static void ease_go(ease_slot_t *s, int32_t from, int32_t to, int shift)
{
    lv_anim_delete(s, s_patch_hooks.ease_frame);
    lumilang_motion_t m = s_local_finger || (s_doc_building && s_doc_building != s_doc_owned) ? (lumilang_motion_t) { 0 } : ease_motion(s);
    s->shift = (int8_t) shift;
    s->from = from;
    s->to = to;
    s->p = m.ms ? 0 : EASE_SPAN;
    if (m.ms) anim_run(s, s_patch_hooks.ease_frame, 0, EASE_SPAN, m, 0);
}

/* A value number on slot `s`: a target that moved starts a sweep from where the value stands, at the finest shift both
 * keep; where it stands, the target once it rests. */
/* @cost O(bits) per call; as ease_float */
static float ease_value(ease_slot_t *s, float target)
{
    if (number_scaled(target, 1, s->shift) != s->to) {   /* a target past the slot's 2^29 steps reads 2^29 + 64 or more */
        float now = ease_float(s);
        int shift = LV_MIN(fixed_sweep_shift(target), fixed_sweep_shift(now));
        ease_go(s, number_scaled(now, 1, shift), number_scaled(target, 1, shift), shift);
    }
    return s->p == EASE_SPAN ? target : ease_float(s);   /* at rest: the target itself, off the sweep's grid too */
}

/* A reader in double on its ease (ease_value()). */
/* @cost O(eases) per eased value; as ease_find */
static double ease_live(uint16_t binding, int32_t inst, double raw)
{
    ease_slot_t *s = s_ease_mode == EASE_OFF ? NULL : ease_find(binding, inst);
    return s ? number_to_double(ease_value(s, number_of_double(raw))) : raw;
}

/* A whole-number reader on its ease (a reading on its own grid, a size in px or hundredths): where it stands. */
/* @cost O(eases) per eased value; as ease_find */
static int32_t ease_whole(uint16_t binding, int32_t inst, int32_t raw)
{
    ease_slot_t *s = s_ease_mode == EASE_OFF ? NULL : ease_find(binding, inst);
    if (!s) return raw;
    if (raw != s->to) ease_go(s, ease_now(s), raw, 0);   /* hazard: its slot is kept at shift 0 (ease_keep() from an int32) */
    return ease_now(s);
}

/* A bound reading on its ease: where its slot stands, a reading that moved its new target (ease_live()). An object's
 * patch entry (bound_value()) and a record's kept reading (lumilang_tree_kinds.inc) both read through here. */
/* @cost O(eases) per eased value; as ease_live */
static int32_t ease_reading(lumiv_t value, int32_t raw)
{
    return ease_whole(value.h, ease_of(value, 0), raw);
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
    return ease_now(&s_ease[ease - 1]);
}

/* An eased frame runs between patches, so the slot's target is `el` already. */
/* @cost O(eases) per eased name; as ease_find */
__attribute__((noinline)) static float ease_name(uint16_t entry, int32_t inst, lumiv_t el)
{
    if (!LUMILANG_EASE) return lumiv_number(el);   /* the part is left out */
    ease_slot_t *s = s_ease_mode == EASE_OFF ? NULL : ease_find(entry, inst);
    float target = lumiv_number(el);
    if (s) return ease_value(s, target);
    if (s_ease_mode == EASE_TRACK) ease_track(entry, inst, number_to_double(target), true);   /* a slot kept now rests on it */
    return target;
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
