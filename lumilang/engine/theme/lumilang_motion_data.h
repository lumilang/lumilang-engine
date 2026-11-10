/* GENERATED from lumilang-tools/packages/lumilangcheck/motion.json - do not edit.
 * Regenerate with:  python3 lumilang/motion.py header  */
#pragma once

#include <stdint.h>

/* The roles and the curves in motion.json's order: LUMILANG_MOTION_ROLES and LUMILANG_CURVES are indexed by these. */
typedef enum {
    LUMILANG_MOTION_VALUE,
    LUMILANG_MOTION_FOLLOW,
    LUMILANG_MOTION_STATE,
    LUMILANG_MOTION_PRESS_DOWN,
    LUMILANG_MOTION_PRESS_UP,
    LUMILANG_MOTION_REVEAL,
    LUMILANG_MOTION_HISTORY,
    LUMILANG_MOTION_ROLE_COUNT
} lumilang_motion_role_t;

typedef enum {
    LUMILANG_CURVE_LINEAR,
    LUMILANG_CURVE_EASE_IN,
    LUMILANG_CURVE_EASE_OUT,
    LUMILANG_CURVE_EASE_IN_OUT,
    LUMILANG_CURVE_STEP_END,
    LUMILANG_CURVE_OVERSHOOT,
    LUMILANG_CURVE_BOUNCE,
} lumilang_curve_t;

typedef struct { const char *name; uint16_t ms; uint8_t curve; } lumilang_motion_row_t;

static const char *const LUMILANG_CURVES[] = {"linear", "ease-in", "ease-out", "ease-in-out", "step-end", "overshoot", "bounce"};
static const lumilang_motion_row_t LUMILANG_MOTION_ROLES[] = {
  {"value", 300, 2},
  {"follow", 0, 0},
  {"state", 180, 2},
  {"press_down", 0, 0},
  {"press_up", 120, 2},
  {"reveal", 300, 2},
  {"history", 0, 4},
};
#define LUMILANG_FOLLOW_CAP_MS 1000
#define LUMILANG_FOLLOW_TOLERANCE_PCT 10
#define LUMILANG_PRESS_FLOOR_MS 100
#define LUMILANG_TRANSITION_CAP_MS 1000
#define LUMILANG_EASE_CAP_MS 2000
#define LUMILANG_REVEAL_STAGGER_MS 40
#define LUMILANG_REVEAL_TOTAL_MS 600
#define LUMILANG_ROLE_VALUE_MS 300
#define LUMILANG_ROLE_VALUE_CURVE LUMILANG_CURVE_EASE_OUT
#define LUMILANG_ROLE_FOLLOW_MS 0
#define LUMILANG_ROLE_FOLLOW_CURVE LUMILANG_CURVE_LINEAR
#define LUMILANG_ROLE_STATE_MS 180
#define LUMILANG_ROLE_STATE_CURVE LUMILANG_CURVE_EASE_OUT
#define LUMILANG_ROLE_PRESS_DOWN_MS 0
#define LUMILANG_ROLE_PRESS_DOWN_CURVE LUMILANG_CURVE_LINEAR
#define LUMILANG_ROLE_PRESS_UP_MS 120
#define LUMILANG_ROLE_PRESS_UP_CURVE LUMILANG_CURVE_EASE_OUT
#define LUMILANG_ROLE_REVEAL_MS 300
#define LUMILANG_ROLE_REVEAL_CURVE LUMILANG_CURVE_EASE_OUT
#define LUMILANG_ROLE_HISTORY_MS 0
#define LUMILANG_ROLE_HISTORY_CURVE LUMILANG_CURVE_STEP_END
#define LUMILANG_FLOW_LOOP_MS_MIN 6000
#define LUMILANG_FLOW_LOOP_MS_MAX 1000
static const char *const LUMILANG_AMBIENT_KINDS[] = {"flow"};
static const uint8_t LUMILANG_CLASS_ANIMATES[] = {1, 0, 0, 0};
static const char *const LUMILANG_CLASS_NAMES[] = {"colour", "grey", "mono", "palette"};
