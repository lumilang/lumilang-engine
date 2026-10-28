#pragma once
/* A drag's arithmetic, LVGL-free: positions are 0-100 of the content box; a polar drag reads a radius (50 = the edge of the shorter side) and an angle in degrees, 0 at three o'clock, clockwise. Single precision: the S3's FPU does it, double is soft-float. @req UI-57 */
#include <float.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

#include "lumilang_math.h"

enum { DRAG_X, DRAG_Y, DRAG_ANGLE, DRAG_RADIUS };

typedef struct {
    float min, max, step;          /* step 0: continuous                   */
    float min_angle, max_angle;    /* DRAG_ANGLE: the gesture range         */
    float min_radius, max_radius;  /* the ring: inside min_radius, dead     */
    float travel;                  /* relative gesture range; 0: drag_travel's own */
    bool   reverse, wrap;
    unsigned char kind;
} drag_axis_t;

static inline float drag_clamp(float v, float lo, float hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static inline float drag_min(float a, float b)
{
    return a < b ? a : b;
}

static inline float drag_wrap360(float a)
{
    a = lumilang_remainder_float(a, 360.0f);
    return a < 0 ? a + 360.0f : a;
}

/* The shortest turn from one angle to another (each 0-360), in (-180, 180]. */
static inline float drag_turn(float from, float to)
{
    float d = to - from;
    return d > 180.0f ? d - 360.0f : d <= -180.0f ? d + 360.0f : d;
}

/* The angle part's gesture range in degrees: a full turn when unlimited. */
static inline float drag_sweep(const drag_axis_t *a)
{
    float s = drag_wrap360(a->max_angle - a->min_angle);
    return s == 0.0f ? 360.0f : s;
}

/* The gesture range a relative drag's whole travel is: a stated `travel`,
 * 100 (% of the box), the sweep, or the ring's width. */
static inline float drag_travel(const drag_axis_t *a)
{
    if (a->travel > 0.0f) return a->travel;
    if (a->kind == DRAG_ANGLE) return drag_sweep(a);
    if (a->kind == DRAG_RADIUS) return a->max_radius > a->min_radius ? a->max_radius - a->min_radius : 50.0f;
    return 100.0f;
}

/* A value kept in min..max: wrapped when `wrap`, clamped otherwise. */
static inline float drag_fold(const drag_axis_t *a, float v, bool wrap)
{
    float span = a->max - a->min;
    if (!(span > 0.0f)) return a->min;
    if (!wrap) return drag_clamp(v, a->min, a->max);
    float offset = lumilang_remainder_float(v - a->min, span);
    return a->min + (offset < 0 ? offset + span : offset);
}

static inline float drag_keep(const drag_axis_t *a, float v)
{
    return drag_fold(a, v, a->wrap);
}

/* A running value moved by `frac` of its range, unclamped: what a finger runs past an end it must come back across (drag_written keeps it in range). */
static inline float drag_step(const drag_axis_t *a, float v, float frac)
{
    return v + frac * (a->max - a->min);
}

/* A fraction 0..1 of the gesture range to a value, its direction applied. */
static inline float drag_from_frac(const drag_axis_t *a, float f)
{
    f = drag_clamp(f, 0.0f, 1.0f);
    return drag_step(a, a->min, a->reverse ? 1.0f - f : f);
}

/* Where a finger at `angle` lands in the range; one in the gap outside a limited range takes the nearer end. */
static inline float drag_land(const drag_axis_t *a, float angle)
{
    float sweep = drag_sweep(a), t = drag_wrap360(angle - a->min_angle);
    if (t >= (sweep + 360.0f) / 2.0f) t -= 360.0f;
    return drag_from_frac(a, t / sweep);
}

/* A finger `radius` (0-100, 50 the content box's shorter side `diam` px) out, in radii of the touch area: the `box` px across grown by `pad` px on every side, which is the knob's own, so the turn owns all of it. */
static inline float drag_rho(float radius, float diam, float box, float pad)
{
    return (radius / 50.0f * diam - 2.0f * pad) / box;
}

/* Turn's share by `rho` radii from the centre: 1 inside, 0 from 2 out, (u^2 + u^3) / 2 between: the height wins from 1.25 radii (#1268), and a finger just outside the ring still mostly turns. @req UI-68 */
static inline float drag_turn_weight(float rho)
{
    float u = drag_clamp(2.0f - rho, 0.0f, 1.0f);
    return u * u * (1.0f + u) * 0.5f;
}

/* Finger travel (px) for the whole range by height: the rim's arc, capped by the room from the knob's far edge so a sweep fits. */
static inline float drag_vertical_travel(float sweep, float diameter, float cy, float screen_h)
{
    float rim = sweep * 3.14159265358979323846f / 360.0f * diameter;
    float edge = drag_min(cy, screen_h - cy);   /* the centre's distance to the nearer display edge */
    return drag_min(rim, drag_min(screen_h, diameter / 2.0f + (edge > 0.0f ? edge : 0.0f)));
}

/* An absolute linear or radius part's value at coordinate `c`: 0-100 of the box on its axis, or a radius, mapped over its gesture range. */
static inline float drag_absolute(const drag_axis_t *a, float c)
{
    return drag_from_frac(a, (c - (a->kind == DRAG_RADIUS ? a->min_radius : 0.0f)) / drag_travel(a));
}

/* A gesture move of `d` units as a fraction of the value range, its direction applied. */
static inline float drag_frac(const drag_axis_t *a, float d)
{
    d /= drag_travel(a);
    return a->reverse ? -d : d;
}

/* A relative drag: the running value moved by `delta` of the gesture range's units. */
static inline float drag_relative(const drag_axis_t *a, float v, float delta)
{
    return drag_step(a, v, drag_frac(a, delta));
}

/* The value a running one writes: wrapped where the part wraps (cyclic, or a full-turn absolute knob), else clamped. */
static inline float drag_written(const drag_axis_t *a, bool relative, float run)
{
    return drag_fold(a, run, relative ? a->wrap : a->kind == DRAG_ANGLE && drag_sweep(a) >= 360.0f);
}

/* The fraction of the range a finger rising `up_px` moves a knob whose whole range takes `travel_px` of height: up raises the value whatever the direction. */
static inline float drag_rise(float up_px, float travel_px)
{
    return travel_px > 0.0f ? up_px / travel_px : 0.0f;
}

/* A sample's move as a fraction of the range: w * turn + (1 - w) * rise, an increment, so a change of w moves nothing. While the turn leads (w >= 1/2) a rise against it is dropped: summed, a finger circling just outside the ring stalls short of an end where turning and rising disagree. `turn` degrees, `up_px` the finger's rise. @req UI-68 */
static inline float drag_blend(const drag_axis_t *a, float rho, float turn, float up_px, float diam, float centre_y, float display_h)
{
    float weight = drag_turn_weight(rho), rise = drag_rise(up_px, drag_vertical_travel(drag_travel(a), diam, centre_y, display_h));
    if (weight >= 0.5f && drag_frac(a, turn) * rise < 0.0f) return drag_frac(a, turn);
    return drag_frac(a, weight * turn) + (1.0f - weight) * rise;
}

/* One angle-part sample at radius `r`: the running value `v` moved by `frac`. Inside the dead zone it holds; the first sample out (`was_dead`) re-anchors: a relative part holds what it wrote, an absolute one lands on the finger. */
static inline float drag_angle_step(const drag_axis_t *a, bool relative, bool was_dead, float r, float v, float angle, float frac)
{
    if (r < a->min_radius) return v;
    if (was_dead) return relative ? drag_written(a, true, v) : drag_land(a, angle);
    return drag_step(a, v, frac);
}

/* The default dead zone, in the ring's units: max(3 mm, a quarter of the outer radius). */
static inline float drag_dead_default(float outer, float mm3)
{
    return mm3 > outer / 4.0f ? mm3 : outer / 4.0f;
}

enum { DRAG_WAIT, DRAG_TAKE, DRAG_YIELD };

/* Whether a press that moved (dx, dy) is a drag yet: below `slop` it waits;
 * past it a part locked to one linear axis (`lock` DRAG_X or DRAG_Y, else -1)
 * whose travel runs along the other gives the press up to the scroll. */
static inline int drag_slop(float dx, float dy, float slop, int lock)
{
    if (slop > 0.0f && dx * dx + dy * dy < slop * slop) return DRAG_WAIT;
    if (lock == DRAG_X && dy * dy > dx * dx) return DRAG_YIELD;
    if (lock == DRAG_Y && dx * dx > dy * dy) return DRAG_YIELD;
    return DRAG_TAKE;
}

/* The value a release snaps to: the nearest min + n*step, kept in range. */
static inline float drag_snap(const drag_axis_t *a, float v)
{
    if (!(a->step > 0.0f)) return v;
    return drag_keep(a, a->min + (double) lumilang_round_float_whole((v - a->min) / a->step) * a->step);
}

/* A fling's time constant: the finger's speed decays as e^(-t/tau), as a platform scroll's does. @req UI-91 */
#define DRAG_FLING_TAU_MS 325
/* The fastest fling, in ranges a second: 2.5 carries a part at most 0.81 of its range on. */
#define DRAG_FLING_RANGES_PER_S 2.5f
/* log2(e) / tau x 2^40, and the half-life tau ln(2) x 2^24: the decay and the length in integers, folded by the compiler. */
#define DRAG_FLING_DECAY_Q40 ((int64_t) (1.4426950408889634 * 1099511627776.0 / DRAG_FLING_TAU_MS + 0.5))
#define DRAG_FLING_HALF_LIFE_Q24 ((int64_t) (DRAG_FLING_TAU_MS * 0.6931471805599453 * 16777216.0 + 0.5))

/* The speed a fling starts at, capped (value units a millisecond). */
static inline float drag_fling_speed(const drag_axis_t *a, float vel)
{
    float cap = (a->max - a->min) * DRAG_FLING_RANGES_PER_S / 1000.0f;
    return drag_clamp(vel, -cap, cap);
}

/* Where a fling from `v` at `vel` comes to rest, chosen up front: the decay's whole distance, speed times tau,
 * snapped to `step`; an end stop on a bounded part (the decay then eases into it), unwrapped on a cyclic one. */
static inline float drag_fling_target(const drag_axis_t *a, float v, float vel)
{
    float t = v + drag_fling_speed(a, vel) * DRAG_FLING_TAU_MS;
    if (a->step > 0.0f) t = a->min + lumilang_round_float_whole((t - a->min) / a->step) * a->step;
    return a->wrap ? t : drag_clamp(t, a->min, a->max);
}

/* e^(-elapsed/tau) x 2^30 for `elapsed` ms (0 or more), as 2^(14 - elapsed log2(e)/tau) in Q16: within 2^-24 relative; 0 past 64 tau. */
static inline int64_t drag_fling_decay_q30(int32_t elapsed)
{
    if (elapsed > 64 * DRAG_FLING_TAU_MS) return 0;
    return fixed_power_of_two_q16(((int64_t) 14 << 32) - q16_shift_round(DRAG_FLING_DECAY_Q40 * (int64_t) elapsed, 8));
}

/* The fling `elapsed` ms into its `length`: the friction decay 1 - e^(-t/tau), rescaled to reach `to` exactly at `length`,
 * so every frame moves a fixed fraction less than the last and the final one is no jump. The fraction is Q30, rounded
 * once; only the move along the part's own float range stays float. */
static inline float drag_fling_at(float start, float to, int32_t elapsed, int32_t length)
{
    if (!(elapsed < length)) return to;
    if (elapsed <= 0) return start;
    int64_t one = (int64_t) 1 << 30, gone = one - drag_fling_decay_q30(elapsed), whole = one - drag_fling_decay_q30(length);
    int32_t fraction = (int32_t) q16_divide_round(gone << 30, whole);   /* 0 .. 2^30: elapsed < length */
    return start + (to - start) * ((float) fraction * 0x1p-30f);
}

/* log2 of a positive finite float x 2^32, from its bits: its mantissa's log2 (within 2^-26), then its exponent. */
static inline int64_t drag_log_base_two_q32(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    int32_t exponent = (int32_t) (bits >> 23 & 0xFF);
    uint32_t mantissa = (bits & 0x7FFFFFu) | (exponent ? 0x800000u : 0);   /* a subnormal has no leading 1 */
    return fixed_log_base_two_q32(mantissa) + (int64_t) ((exponent ? exponent : 1) - 127 - 23 + 16) * ((int64_t) 1 << 32);
}

/* How long it runs: until what is left is a fiftieth of a step (a thousandth of the range when continuous),
 * at least one tau and at most five, when the last move left is under 0.7 % of the fling. In whole ms:
 * floor(tau ln(distance / tolerance)), within 2^-15 ms of the exact value. */
static inline int32_t drag_fling_ms(const drag_axis_t *axis, float start, float to)
{
    float distance = to > start ? to - start : start - to;
    float tolerance = axis->step > 0.0f ? axis->step / 50.0f : (axis->max - axis->min) / 1000.0f;
    if (!(distance > tolerance) || !(tolerance > 0.0f)) return 0;
    if (!(distance <= FLT_MAX)) return 5 * DRAG_FLING_TAU_MS;
    int64_t ratio = drag_log_base_two_q32(distance) - drag_log_base_two_q32(tolerance);   /* log2(distance / tolerance) x 2^32 */
    if (ratio > (int64_t) 8 << 32) ratio = (int64_t) 8 << 32;   /* past 5 tau's 7.21: held by the clamp below */
    int64_t ms = (ratio >> 8) * DRAG_FLING_HALF_LIFE_Q24 >> 48;
    return ms < DRAG_FLING_TAU_MS ? DRAG_FLING_TAU_MS : ms > 5 * DRAG_FLING_TAU_MS ? 5 * DRAG_FLING_TAU_MS : (int32_t) ms;
}

/* Where an ease from `live` to a snapped `to` should aim, so a wrapping part
 * goes the short way round rather than back across the whole range. */
static inline float drag_ease_target(const drag_axis_t *a, float live, float to)
{
    float span = a->max - a->min;
    if (!a->wrap || !(span > 0.0f)) return to;
    float d = to - live;
    if (d > span / 2.0f) return to - span;
    if (d < -span / 2.0f) return to + span;
    return to;
}

/* A finger's offset (dx, dy) px from a knob's centre, `diam` px across: its radius (50 = the rim) and angle. */
static inline void drag_polar(float dx, float dy, float diam, float *r, float *angle)
{
    *r = fx_hypot_f(dx, dy) * 100.0f / diam;
    *angle = drag_wrap360(fx_atan2_f(dy, dx));
}

#include "lumilang_zone_math.h"
/* A box in px, inclusive, as LVGL's areas are. */
typedef zone_box_t drag_box_t;

/* What a drag maps over: the content box, except on an axis its padding empties (a fader's narrow width), where the whole box stands in. */
static inline drag_box_t drag_area(drag_box_t content, drag_box_t box)
{
    if (content.x2 < content.x1) content.x1 = box.x1, content.x2 = box.x2;
    if (content.y2 < content.y1) content.y1 = box.y1, content.y2 = box.y2;
    return content;
}

/* The pointer at (px, py) over `a`: `c` by DRAG_X..DRAG_RADIUS (0-100 of the box; the radius and angle about its centre), and the shorter side and centre height in px. An empty box is all centre. */
static inline void drag_coords(drag_box_t a, int32_t px, int32_t py, float c[4], float *diam, float *cy)
{
    int32_t w = a.x2 - a.x1 + 1, h = a.y2 - a.y1 + 1;
    *diam = w < h ? (w > 1 ? (float) w : 1.0f) : (h > 1 ? (float) h : 1.0f);
    *cy = a.y1 + h / 2.0f;
    c[DRAG_X] = (px - a.x1) * 100.0f / (w > 1 ? (float) w : 1.0f);
    c[DRAG_Y] = (py - a.y1) * 100.0f / (h > 1 ? (float) h : 1.0f);
    drag_polar(px - (a.x1 + w / 2.0f), py - *cy, *diam, &c[DRAG_RADIUS], &c[DRAG_ANGLE]);
    if (w <= 0 || h <= 0) c[DRAG_X] = c[DRAG_Y] = 50, c[DRAG_RADIUS] = 0;
}
