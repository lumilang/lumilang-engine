/* The motion model: timing and curve by role and display class.
 *
 * lumilang/motion.json is the numbers; lumilang_motion_data.h is generated from
 * it; lumilang/motion.py answers the same questions on a host and
 * lumilang/test_motion.py holds the two to one answer. Pure over its inputs -
 * no LVGL here, so it compiles anywhere a compiler does. SPEC.md 9. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "theme/lumilang_theme.h"

typedef enum {
    LUMILANG_MOTION_VALUE = 0,     /* a bound scalar moved */
    LUMILANG_MOTION_FOLLOW,        /* value, at a steady retarget period */
    LUMILANG_MOTION_STATE,         /* a conditional style flipped */
    LUMILANG_MOTION_PRESS_DOWN,
    LUMILANG_MOTION_PRESS_UP,
    LUMILANG_MOTION_REVEAL,        /* an element's first appearance */
    LUMILANG_MOTION_HISTORY,       /* a trend line: steps */
    LUMILANG_MOTION_ROLE_COUNT     /* in motion.json's order: the table is indexed by this */
} lumilang_motion_role_t;

typedef enum {
    LUMILANG_CURVE_LINEAR = 0,
    LUMILANG_CURVE_EASE_IN,
    LUMILANG_CURVE_EASE_OUT,
    LUMILANG_CURVE_EASE_IN_OUT,
    LUMILANG_CURVE_STEP,
} lumilang_curve_t;

typedef struct {
    uint16_t ms;                /* 0: snap */
    lumilang_curve_t curve;
} lumilang_motion_t;

/* `period_ms` matters for FOLLOW only: the observed retarget period, 0 when
 * none has been established (then the value role answers). */
lumilang_motion_t lumilang_motion_for(lumilang_motion_role_t role, lumilang_display_t display,
                                uint32_t period_ms);

/* A steady period from two consecutive retarget intervals, or 0. */
uint32_t lumilang_motion_follow_period(uint32_t a_ms, uint32_t b_ms);

/* Whether this display class draws an ambient kind at all. */
bool lumilang_motion_draws(lumilang_display_t display, const char *kind);
/* The kinds a device advertises (`motion_kinds`) for this class; count. */
int lumilang_motion_kinds(lumilang_display_t display, const char *const **kinds);

/* One `flow` loop at a magnitude in 0..1000 (a bound value, normalised); 0
 * means drawn still. */
uint32_t lumilang_motion_flow_loop_ms(lumilang_display_t display, uint32_t magnitude_x1000);

/* The most a document's `transition.ms` may ask for. */
uint32_t lumilang_motion_cap_ms(void);

/* When sibling `index` (layout order) starts its reveal: one stagger step per
 * sibling, held so the whole screen is in by the total. 0 on a class that
 * does not animate. */
uint32_t lumilang_motion_reveal_delay_ms(lumilang_display_t display, uint32_t index);

const char *lumilang_motion_role_name(lumilang_motion_role_t role);
bool lumilang_motion_role_from(const char *s, lumilang_motion_role_t *out);
const char *lumilang_curve_name(lumilang_curve_t curve);
/* The class by its motion.json name; here, not lumilang_theme.c's, so this
 * file links alone (the probe and the host test build only this file). */
bool lumilang_motion_display_from(const char *s, lumilang_display_t *out);
