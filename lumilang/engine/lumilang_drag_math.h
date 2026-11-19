#pragma once
/* A drag's arithmetic, LVGL-free: positions are 0-100 of the content box; a polar drag reads a radius (50 = the edge of the shorter side) and an angle in degrees, 0 at three o'clock, clockwise. A value is single precision (the S3's FPU does it, double is soft-float); the finger's polar read is integers, from its pixel offsets. @req UI-57 */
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
/* log2(e) / tau x 2^40 less 2^32 (it lies between 2^32 and 2^33), and the half-life tau ln(2) x 2^24: folded by the compiler. */
#define DRAG_FLING_DECAY_Q40_LOW ((uint32_t) (1.4426950408889634 * 1099511627776.0 / DRAG_FLING_TAU_MS + 0.5 - 4294967296.0))
#define DRAG_FLING_HALF_LIFE_Q24 ((uint32_t) (DRAG_FLING_TAU_MS * 0.6931471805599453 * 16777216.0 + 0.5))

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

/* e^(-elapsed/tau) x 2^30 for `elapsed` ms (0 or more), within 2^-24 relative; 0 past 64 tau. The exponent elapsed log2(e)/tau
 * is rounded to 2^-32 once, ties to even, and 2^-exponent comes from 30 bits of it, all in 32-bit words. */
static inline uint32_t drag_fling_decay_q30(int32_t elapsed)
{
    if (elapsed > 64 * DRAG_FLING_TAU_MS) return 0;
    uint32_t high, low;
    fixed_multiply_wide((uint32_t) elapsed, DRAG_FLING_DECAY_Q40_LOW, &high, &low);
    high += (uint32_t) elapsed;   /* the 2^32 part of the factor: elapsed x 2^40 log2(e)/tau in high:low */
    uint32_t whole = high >> 8, fraction = high << 24 | low >> 8, rest = low & 0xFFu;
    if (rest > 0x80u || (rest == 0x80u && (fraction & 1u))) whole += !++fraction;
    int32_t shift = (int32_t) whole + (fraction != 0);   /* 2^-exponent = 2^-shift x 2^(1 - fraction / 2^32), shift >= 0 */
    uint32_t power = 1u << 30, steps = 0u - fraction;   /* 2^steps in Q30, a factor per bit */
    for (int bit = 0; bit < 30; bit++)
        if (steps >> (31 - bit) & 1u) {
            fixed_multiply_wide(power, FIXED_EXPONENT_STEPS[bit], &high, &low);
            power = high << 2 | low >> 30;
        }
    if (shift == 0) return power;
    if (shift > 31) return 0;
    return (power + (1u << (shift - 1)) - 1u + (power >> shift & 1u)) >> shift;   /* ties to even */
}

/* The fling `elapsed` ms into its `length`: the friction decay 1 - e^(-t/tau), rescaled to reach `to` exactly at `length`,
 * so every frame moves a fixed fraction less than the last and the final one is no jump. The fraction is Q30, rounded
 * once; only the move along the part's own float range stays float. */
static inline float drag_fling_at(float start, float to, int32_t elapsed, int32_t length)
{
    if (!(elapsed < length)) return to;
    if (elapsed <= 0) return start;
    uint32_t gone = (1u << 30) - drag_fling_decay_q30(elapsed), whole = (1u << 30) - drag_fling_decay_q30(length);
    uint32_t fraction = gone / whole, rest = gone % whole;   /* gone x 2^30 / whole, rounded to even: 0 .. 2^30 */
    for (int bit = 0; bit < 30; bit++) {   /* rest < whole <= 2^30: doubling it fits */
        rest <<= 1;
        fraction <<= 1;
        if (rest >= whole) rest -= whole, fraction |= 1u;
    }
    fraction += rest > whole - rest || (rest == whole - rest && (fraction & 1u));
    return start + (to - start) * ((float) fraction * 0x1p-30f);
}

/* log2 of a positive finite float: its whole part returned, 32 bits of fraction in `fraction` by squaring its mantissa (within 2^-26). */
static inline int32_t drag_log_base_two(float value, uint32_t *fraction)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    int32_t exponent = (int32_t) (bits >> 23 & 0xFF);
    uint32_t mantissa = (bits & 0x7FFFFFu) | (exponent ? 0x800000u : 0);   /* a subnormal has no leading 1 */
    int32_t top = 31 - __builtin_clz(mantissa);
    mantissa <<= 31 - top;   /* [1, 2) in Q31 */
    *fraction = 0;
    for (int bit = 31; bit >= 0; bit--) {
        uint32_t high, low;
        fixed_multiply_wide(mantissa, mantissa, &high, &low);   /* [1, 4) in Q62 */
        if (high >> 31) mantissa = high, *fraction |= 1u << bit;
        else mantissa = high << 1 | low >> 31;
    }
    return top + (exponent ? exponent : 1) - 150;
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
    uint32_t far, near, high, low;   /* log2(distance / tolerance): `whole` and 32 bits of fraction */
    int32_t whole = drag_log_base_two(distance, &far) - drag_log_base_two(tolerance, &near) - (far < near);
    if (whole < 0) return DRAG_FLING_TAU_MS;
    if (whole >= 8) whole = 8, far = near;   /* past 5 tau's 7.21: held by the clamp below */
    fixed_multiply_wide((uint32_t) whole << 24 | (far - near) >> 8, DRAG_FLING_HALF_LIFE_Q24, &high, &low);
    int32_t ms = (int32_t) (high >> 16);   /* the ratio in Q24 times the half-life in Q24, floored to whole ms */
    return ms < DRAG_FLING_TAU_MS ? DRAG_FLING_TAU_MS : ms > 5 * DRAG_FLING_TAU_MS ? 5 * DRAG_FLING_TAU_MS : ms;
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

/* A finger `dx`, `dy` half px from a knob's centre (any common scale for an angle): its angle in degrees, 0 at three o'clock, clockwise, [0, 360).
 * Past 2^32 its degrees x 2^24 are kept halved with the dropped bit in the last (round to odd), so the float is rounded once. */
static inline float drag_angle(int32_t dx, int32_t dy)
{
    int32_t angle = fixed_arctangent_q24(dy < 0 ? 0u - (uint32_t) dy : (uint32_t) dy, dx < 0 ? 0u - (uint32_t) dx : (uint32_t) dx);
    int32_t side = (dx < 0) == (dy < 0) ? angle : -angle;   /* off the axis, or off the half turn when dx < 0 */
    uint32_t halves = ((dx < 0 ? 90u : side < 0 ? 180u : 0u) << 24) + (uint32_t) (side >> 1), odd = (uint32_t) side & 1u;
    return halves < 1u << 25 ? (float) (2 * halves + odd) * 0x1p-24f : (float) (halves | odd) * 0x1p-23f;
}

/* A finger `dx`, `dy` half px out: its `radius` (50 = the rim of a knob `diameter` px across), the exact value rounded
 * once, and `touch_radii` (rho, unless NULL), its distance in radii of the `box` px across grown by `pad` px each side,
 * within 2^-29 of its terms. 32-bit integers; past 2^15 an offset or a diameter is read at that limit. */
static inline void drag_reach(int32_t dx, int32_t dy, int32_t diameter, int32_t box, int32_t pad, float *radius, float *touch_radii)
{
    dx = dx < -32767 ? -32767 : dx > 32767 ? 32767 : dx, dy = dy < -32767 ? -32767 : dy > 32767 ? 32767 : dy;
    diameter = diameter > 32767 ? 32767 : diameter;
    uint32_t sum = (uint32_t) (dx * dx) + (uint32_t) (dy * dy), high, low, root = 0;   /* half px squared, under 2^31 */
    int fraction = 30;
    bool inexact = false;
    fixed_multiply_wide(sum, 2500, &high, &low);
    if (sum) root = fixed_root_of_quotient(high, low, (uint32_t) (diameter * diameter), &fraction, &inexact);
    *radius = sum ? fixed_to_float((int32_t) (root | inexact), fraction) : 0.0f;   /* round to odd: rounded once */
    if (!touch_radii) return;
    if (sum) root = fixed_root_of_quotient(0, sum, 1, &fraction, &inexact);   /* the distance x 2^fraction */
    int room = pad ? __builtin_clz((uint32_t) (2 * pad)) - 1 : fraction, scale = room < fraction ? room : fraction;   /* 2 pad x 2^scale under 2^31 */
    int32_t past = (int32_t) (root >> (fraction - scale)) - (int32_t) ((uint32_t) (2 * pad) << scale);
    float rho = fixed_quotient_to_float(past < 0 ? 0u - (uint32_t) past : (uint32_t) past, (uint32_t) box, scale);
    *touch_radii = past < 0 ? -rho : rho;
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

/* The pointer: its coordinates by DRAG_X..DRAG_RADIUS (0-100 of the content box; the angle and the radius, 50 the shorter side's edge, about its centre), in px, the box's shorter side and centre height, and `rho`: its distance in radii of the whole box grown by its grab pad (the knob's own touch circle). */
typedef struct { float c[4], diam, cy, rho; int32_t px, py; } drag_pt_t;
#define DRAG_PART(kind) (1u << (kind))

/* The pointer at (x, y) over `area`, read for the part kinds `parts` (an OR of DRAG_PART) and no more: the rest of `c` is 0, and
 * diam, cy and rho are read with an angle. `box` px is the whole box's shorter side, `pad` px its grab pad. An empty box is all centre. */
static inline drag_pt_t drag_coordinates(drag_box_t area, int32_t x, int32_t y, unsigned parts, int32_t box, int32_t pad)
{
    int32_t width = area.x2 - area.x1 + 1, height = area.y2 - area.y1 + 1;
    bool empty = width <= 0 || height <= 0;
    drag_pt_t pointer = { .px = x, .py = y };
    if (empty) {
        pointer.c[DRAG_X] = pointer.c[DRAG_Y] = 50;
    } else {
        if (parts & DRAG_PART(DRAG_X)) pointer.c[DRAG_X] = (x - area.x1) * 100.0f / (width > 1 ? (float) width : 1.0f);
        if (parts & DRAG_PART(DRAG_Y)) pointer.c[DRAG_Y] = (y - area.y1) * 100.0f / (height > 1 ? (float) height : 1.0f);
    }
    if (!(parts & (DRAG_PART(DRAG_ANGLE) | DRAG_PART(DRAG_RADIUS)))) return pointer;
    int32_t dx = 2 * x - (area.x1 + area.x2 + 1), dy = 2 * y - (area.y1 + area.y2 + 1), side = width < height ? width : height;   /* half px from the centre */
    side = side > 1 ? side : 1;
    drag_reach(empty ? 0 : dx, empty ? 0 : dy, side, box, pad, &pointer.c[DRAG_RADIUS], parts & DRAG_PART(DRAG_ANGLE) ? &pointer.rho : NULL);
    if (parts & DRAG_PART(DRAG_ANGLE)) {
        pointer.c[DRAG_ANGLE] = drag_angle(dx, dy);
        pointer.diam = (float) side;
        pointer.cy = fixed_to_float(area.y1 + area.y2 + 1, 1);
    }
    return pointer;
}
