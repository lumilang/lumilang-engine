/* The motion model: timing and curve by role and display class. Pure over its
 * inputs - no LVGL here, so it compiles anywhere a compiler does.
 * lumilang-tools/packages/lumilangcheck/motion.json is the numbers; SPEC.md 9 is the
 * model. */
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "lumilang_theme.h"

#include "theme/lumilang_motion_data.h"   /* lumilang_motion_role_t and lumilang_curve_t, from motion.json */

#define LUMILANG_CURVE_STEP LUMILANG_CURVE_STEP_END   /* the name the engine's parts use */

typedef struct {
    uint16_t ms;                /* 0: snap */
    lumilang_curve_t curve;
} lumilang_motion_t;

/* `period_ms` matters for FOLLOW only: the observed retarget period, 0 when
 * none has been established (then the value role answers). */
lumilang_motion_t lumilang_motion_for(lumilang_motion_role_t role, lumilang_display_t display,
                                uint32_t period_ms);

uint32_t lumilang_motion_follow_period(uint32_t a_ms, uint32_t b_ms);

/* A binding's own `ease`: `curve` for `ms`, capped, where the class animates. @req UI-49 */
lumilang_motion_t lumilang_motion_eased(lumilang_display_t display, lumilang_curve_t curve, uint32_t ms);

bool lumilang_motion_draws(lumilang_display_t display, const char *kind);
int lumilang_motion_kinds(lumilang_display_t display, const char *const **kinds);

/* `magnitude_x1000` is a bound value normalised to 0..1000; 0 draws still. */
uint32_t lumilang_motion_flow_loop_ms(lumilang_display_t display, uint32_t magnitude_x1000);

/* The most a document's `transition.ms` or a `while` entry's `min` may ask for. */
uint32_t lumilang_motion_cap_ms(void);

/* The most a binding's `ease` or a `while` look's `duration` may ask for: motion.json's ease_cap_ms. */
uint32_t lumilang_motion_ease_cap_ms(void);

/* One stagger step per sibling; 0 on a class that does not animate. */
uint32_t lumilang_motion_reveal_delay_ms(lumilang_display_t display, uint32_t index);

bool lumilang_motion_role_from(const char *s, lumilang_motion_role_t *out);
const char *lumilang_curve_name(lumilang_curve_t curve);
bool lumilang_curve_from(const char *s, lumilang_curve_t *out);
/* Here, not lumilang_theme.c's, so this file links alone. */
bool lumilang_motion_display_from(const char *s, lumilang_display_t *out);
