/* The motion model's derivation over lumilang_motion_data.h; no LVGL. */
#include "theme/lumilang_motion.h"

#include <string.h>

#include "theme/lumilang_motion_data.h"

static const lumilang_motion_t STILL = {0, LUMILANG_CURVE_STEP};

static bool animates(lumilang_display_t display)
{
    unsigned d = (unsigned) display;
    return d < sizeof LUMILANG_CLASS_ANIMATES && LUMILANG_CLASS_ANIMATES[d];
}

uint32_t lumilang_motion_follow_period(uint32_t a_ms, uint32_t b_ms)
{
    if (a_ms == 0 || b_ms == 0) {
        return 0;
    }
    uint32_t hi = a_ms > b_ms ? a_ms : b_ms;
    uint32_t diff = a_ms > b_ms ? a_ms - b_ms : b_ms - a_ms;
    if (diff * 100u > hi * LUMILANG_FOLLOW_TOLERANCE_PCT) {
        return 0;
    }
    uint32_t p = (a_ms + b_ms) / 2;
    return p > LUMILANG_FOLLOW_CAP_MS ? LUMILANG_FOLLOW_CAP_MS : p;
}

lumilang_motion_t lumilang_motion_for(lumilang_motion_role_t role, lumilang_display_t display,
                                uint32_t period_ms)
{
    if ((unsigned) role >= LUMILANG_MOTION_ROLE_COUNT || !animates(display)) {
        return STILL;
    }
    if (role == LUMILANG_MOTION_FOLLOW) {
        if (period_ms == 0) {
            return lumilang_motion_for(LUMILANG_MOTION_VALUE, display, 0);
        }
        lumilang_motion_t m = {
            (uint16_t) (period_ms > LUMILANG_FOLLOW_CAP_MS ? LUMILANG_FOLLOW_CAP_MS : period_ms),
            (lumilang_curve_t) LUMILANG_MOTION_ROLES[LUMILANG_MOTION_FOLLOW].curve,
        };
        return m;
    }
    lumilang_motion_t m = {LUMILANG_MOTION_ROLES[role].ms,
                        (lumilang_curve_t) LUMILANG_MOTION_ROLES[role].curve};
    return m;
}

lumilang_motion_t lumilang_motion_eased(lumilang_display_t display, lumilang_curve_t curve, uint32_t ms)
{
    if (!animates(display) || ms == 0) {
        return STILL;
    }
    lumilang_motion_t m = {(uint16_t) (ms > LUMILANG_EASE_CAP_MS ? LUMILANG_EASE_CAP_MS : ms), curve};
    return m;
}

int lumilang_motion_kinds(lumilang_display_t display, const char *const **kinds)
{
    if (!animates(display)) {
        *kinds = NULL;
        return 0;
    }
    *kinds = LUMILANG_AMBIENT_KINDS;
    return (int) (sizeof LUMILANG_AMBIENT_KINDS / sizeof LUMILANG_AMBIENT_KINDS[0]);
}

bool lumilang_motion_draws(lumilang_display_t display, const char *kind)
{
    const char *const *kinds;
    int n = lumilang_motion_kinds(display, &kinds);
    for (int i = 0; i < n; i++) {
        if (strcmp(kinds[i], kind) == 0) {
            return true;
        }
    }
    return false;
}

uint32_t lumilang_motion_flow_loop_ms(lumilang_display_t display, uint32_t magnitude_x1000)
{
    if (!animates(display)) {
        return 0;
    }
    if (magnitude_x1000 > 1000) {
        magnitude_x1000 = 1000;
    }
    /* Rounded to nearest, so the host's round() and this agree at the ends
     * and in the middle. */
    int32_t span = (int32_t) LUMILANG_FLOW_LOOP_MS_MAX - (int32_t) LUMILANG_FLOW_LOOP_MS_MIN;
    int32_t num = span * (int32_t) magnitude_x1000;
    int32_t delta = (num + (num < 0 ? -500 : 500)) / 1000;
    return (uint32_t) ((int32_t) LUMILANG_FLOW_LOOP_MS_MIN + delta);
}

uint32_t lumilang_motion_cap_ms(void)
{
    return LUMILANG_TRANSITION_CAP_MS;
}

uint32_t lumilang_motion_ease_cap_ms(void)
{
    return LUMILANG_EASE_CAP_MS;
}

uint32_t lumilang_motion_reveal_delay_ms(lumilang_display_t display, uint32_t index)
{
    if (!animates(display)) {
        return 0;
    }
    uint32_t latest = LUMILANG_REVEAL_TOTAL_MS > LUMILANG_ROLE_REVEAL_MS
                      ? LUMILANG_REVEAL_TOTAL_MS - LUMILANG_ROLE_REVEAL_MS : 0;
    uint32_t d = index * (uint32_t) LUMILANG_REVEAL_STAGGER_MS;
    return d > latest ? latest : d;
}

const char *lumilang_motion_role_name(lumilang_motion_role_t role)
{
    return (unsigned) role < LUMILANG_MOTION_ROLE_COUNT ? LUMILANG_MOTION_ROLES[role].name : "?";
}

bool lumilang_motion_role_from(const char *s, lumilang_motion_role_t *out)
{
    for (unsigned i = 0; i < LUMILANG_MOTION_ROLE_COUNT; i++) {
        if (strcmp(LUMILANG_MOTION_ROLES[i].name, s) == 0) {
            *out = (lumilang_motion_role_t) i;
            return true;
        }
    }
    return false;
}

const char *lumilang_curve_name(lumilang_curve_t curve)
{
    unsigned c = (unsigned) curve;
    return c < sizeof LUMILANG_CURVES / sizeof LUMILANG_CURVES[0] ? LUMILANG_CURVES[c] : "?";
}

bool lumilang_curve_from(const char *s, lumilang_curve_t *out)
{
    for (unsigned i = 0; i < sizeof LUMILANG_CURVES / sizeof LUMILANG_CURVES[0]; i++) {
        if (strcmp(LUMILANG_CURVES[i], s) == 0) {
            *out = (lumilang_curve_t) i;
            return true;
        }
    }
    return false;
}

bool lumilang_motion_display_from(const char *s, lumilang_display_t *out)
{
    for (unsigned i = 0; i < sizeof LUMILANG_CLASS_NAMES / sizeof LUMILANG_CLASS_NAMES[0]; i++) {
        if (strcmp(LUMILANG_CLASS_NAMES[i], s) == 0) {
            *out = (lumilang_display_t) i;
            return true;
        }
    }
    return false;
}
