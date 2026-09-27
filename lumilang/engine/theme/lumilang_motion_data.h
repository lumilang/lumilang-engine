/* GENERATED from lumilang-tools/packages/lumilangcheck/motion.json - do not edit.
 * Regenerate with:  python3 lumilang/motion.py header  */
#pragma once

#include <stdint.h>

typedef struct { const char *name; uint16_t ms; uint8_t curve; } lumilang_motion_row_t;

static const char *const LUMILANG_CURVES[] = {"linear", "ease_in", "ease_out", "ease_in_out", "step_end", "overshoot", "bounce"};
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
static const char *const LUMILANG_TRANSITION_PROPS[] = {"background_color", "background_opacity", "color", "opacity", "border_color", "border_radius", "stroke_color", "stroke_width"};
static const uint8_t LUMILANG_CLASS_ANIMATES[] = {1, 0, 0, 0};
static const char *const LUMILANG_CLASS_NAMES[] = {"colour", "grey", "mono", "palette"};
