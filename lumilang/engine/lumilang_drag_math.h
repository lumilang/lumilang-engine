#pragma once
/* A drag's arithmetic, and a grab area's: a finger position in a node to a
 * value, and a press to the target it meant. LVGL-free so
 * panel/test/test_lumilang_drag.c asks it directly. Positions are in the node's
 * own Coordinates: 0-100 of its content box, and for a polar drag a radius
 * (50 reaches the edge) and an angle in degrees, 0 at three o'clock,
 * clockwise. @req UI-57 */
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

enum { DRAG_X, DRAG_Y, DRAG_ANGLE, DRAG_RADIUS };

typedef struct {
    double min, max, step;          /* step 0: continuous                   */
    double min_angle, max_angle;    /* DRAG_ANGLE: the gesture range         */
    double min_radius, max_radius;  /* the ring: inside min_radius, dead     */
    double travel;                  /* relative gesture range; 0: drag_travel's own */
    bool   reverse, wrap;
    unsigned char kind;
} drag_axis_t;

static inline double drag_clamp(double v, double lo, double hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

static inline double drag_wrap360(double a)
{
    a = fmod(a, 360.0);
    return a < 0 ? a + 360.0 : a;
}

/* The shortest turn from one angle to another, in (-180, 180]. */
static inline double drag_turn(double from, double to)
{
    double d = drag_wrap360(to - from);
    return d > 180.0 ? d - 360.0 : d;
}

/* The angle part's gesture range in degrees: a full turn when unlimited. */
static inline double drag_sweep(const drag_axis_t *a)
{
    double s = drag_wrap360(a->max_angle - a->min_angle);
    return s == 0.0 ? 360.0 : s;
}

/* The gesture range a relative drag's whole travel is: a stated `travel`,
 * 100 (% of the box), the sweep, or the ring's width. */
static inline double drag_travel(const drag_axis_t *a)
{
    if (a->travel > 0.0) return a->travel;
    if (a->kind == DRAG_ANGLE) return drag_sweep(a);
    if (a->kind == DRAG_RADIUS) return a->max_radius > a->min_radius ? a->max_radius - a->min_radius : 50.0;
    return 100.0;
}

/* A value kept in min..max: wrapped when the part wraps, clamped otherwise. */
static inline double drag_keep(const drag_axis_t *a, double v)
{
    double span = a->max - a->min;
    if (!(span > 0.0)) return a->min;
    if (!a->wrap) return drag_clamp(v, a->min, a->max);
    double m = fmod(v - a->min, span);
    return a->min + (m < 0 ? m + span : m);
}

/* A fraction 0..1 of the gesture range to a value, its direction applied. */
static inline double drag_from_frac(const drag_axis_t *a, double f)
{
    f = drag_clamp(f, 0.0, 1.0);
    if (a->reverse) f = 1.0 - f;
    return a->min + f * (a->max - a->min);
}

/* The fraction a value sits at, the inverse of drag_from_frac(). */
static inline double drag_to_frac(const drag_axis_t *a, double v)
{
    double span = a->max - a->min;
    double f = span > 0.0 ? drag_clamp((v - a->min) / span, 0.0, 1.0) : 0.0;
    return a->reverse ? 1.0 - f : f;
}

/* Where a finger at `angle` lands in the gesture range, 0..sweep; one in the
 * gap outside a limited range takes the nearer end. */
static inline double drag_theta_at(const drag_axis_t *a, double angle)
{
    double sweep = drag_sweep(a), t = drag_wrap360(angle - a->min_angle);
    if (t <= sweep) return t;
    return t - sweep < 360.0 - t ? sweep : 0.0;
}

/* Theta moved by `delta` degrees: clamped to the range (a finger going on through the gap stays at the end), wrapped on a full turn. */
static inline double drag_theta_add(const drag_axis_t *a, double theta, double delta)
{
    double moved = theta + delta, sweep = drag_sweep(a);
    return sweep >= 360.0 ? drag_wrap360(moved) : drag_clamp(moved, 0.0, sweep);
}

/* Turn's share by `rho` radii from the centre: 1 inside, 0 from 2 out; steep so the height wins from 1.25 radii (#1268). @req UI-68 */
static inline double drag_turn_weight(double rho)
{
    double u = 2.0 - rho;
    return u >= 1.0 ? 1.0 : u <= 0.0 ? 0.0 : u * u * u;
}

/* Finger travel (px) for the whole range by height: the rim's arc, capped by the room from the knob's far edge so a sweep fits. */
static inline double drag_vertical_travel(double sweep, double diameter, double cy, double screen_h)
{
    double rim = sweep * 3.14159265358979323846 / 360.0 * diameter;
    cy = drag_clamp(cy, 0.0, screen_h);
    double up = fmin(cy + diameter / 2.0, screen_h);            /* room above the far bottom edge */
    double down = screen_h - fmax(cy - diameter / 2.0, 0.0);    /* room below the far top edge */
    return fmin(rim, fmin(up, down));
}

/* The finger rising `up_px` as a gesture delta: up raises the value whatever the direction. */
static inline double drag_rise(const drag_axis_t *a, double up_px, double travel_px)
{
    if (!(travel_px > 0.0)) return 0.0;
    double d = up_px / travel_px * drag_travel(a);
    return a->reverse ? -d : d;
}

/* A linear part's absolute value at `p`, 0-100 of the box on its axis. */
static inline double drag_linear_value(const drag_axis_t *a, double p)
{
    return drag_from_frac(a, p / 100.0);
}

/* A radius part's absolute value at radius `r`. */
static inline double drag_radius_value(const drag_axis_t *a, double r)
{
    return drag_from_frac(a, (r - a->min_radius) / drag_travel(a));
}

/* A relative drag: the value moved by `delta` of the gesture range's units. */
static inline double drag_relative(const drag_axis_t *a, double v, double delta)
{
    double d = delta / drag_travel(a) * (a->max - a->min);
    return drag_keep(a, v + (a->reverse ? -d : d));
}

/* The finger's distance from a box's centre in radii (`diam` px across), from its offset (dx, dy) px. */
static inline double drag_rho(double dx, double dy, double diam)
{
    return diam > 0.0 ? sqrt(dx * dx + dy * dy) * 2.0 / diam : 0.0;
}

/* A sample's gesture delta: w * turn + (1 - w) * rise, an increment, so a change of w moves nothing. `up_px` is the finger's rise. */
static inline double drag_blend(const drag_axis_t *a, double rho, double turn, double up_px, double diam, double centre_y, double display_h)
{
    double w = drag_turn_weight(rho);
    if (w >= 1.0) return turn;
    return w * turn + (1.0 - w) * drag_rise(a, up_px, drag_vertical_travel(drag_travel(a), diam, centre_y, display_h));
}

/* One angle-part sample at radius `r`, moved by `delta`. Inside the dead zone the value holds; the first sample out (`was_dead`) re-anchors. */
static inline double drag_angle_step(const drag_axis_t *a, bool relative, bool was_dead, double r,
                                     double v, double *theta, double angle, double delta)
{
    if (r < a->min_radius) return v;
    if (relative) return was_dead ? v : drag_relative(a, v, delta);
    *theta = was_dead ? drag_theta_at(a, angle) : drag_theta_add(a, *theta, delta);
    return drag_from_frac(a, *theta / drag_sweep(a));
}

/* The default dead zone, in the ring's units: max(3 mm, a quarter of the outer radius). */
static inline double drag_dead_default(double outer, double mm3)
{
    return mm3 > outer / 4.0 ? mm3 : outer / 4.0;
}

/* The pad that grows a w x h box's shorter side to `floor`, in the same units. */
static inline double drag_pad_auto(double w, double h, double floor)
{
    double side = w < h ? w : h;
    return side < floor ? ceil((floor - side) / 2.0) : 0.0;
}

/* A drawn box in px, inclusive, as LVGL's areas are. @req UI-64 */
typedef struct { int32_t x1, y1, x2, y2; } zone_box_t;

/* Whether the box grown by `pad` on every side holds (x, y). */
static inline bool zone_holds(zone_box_t b, int32_t pad, int32_t x, int32_t y)
{
    return x >= b.x1 - pad && x <= b.x2 + pad && y >= b.y1 - pad && y <= b.y2 + pad;
}

/* Four times the squared distance from (x, y) to the box's centre: whole numbers, compared only. */
static inline int64_t zone_d2(zone_box_t b, int32_t x, int32_t y)
{
    int64_t dx = 2 * (int64_t) x - b.x1 - b.x2, dy = 2 * (int64_t) y - b.y1 - b.y2;
    return dx * dx + dy * dy;
}

/* (x, y) moved into the box by the least distance. */
static inline void zone_clamp(zone_box_t b, int32_t *x, int32_t *y)
{
    *x = *x < b.x1 ? b.x1 : *x > b.x2 ? b.x2 : *x;
    *y = *y < b.y1 ? b.y1 : *y > b.y2 ? b.y2 : *y;
}

enum { DRAG_WAIT, DRAG_TAKE, DRAG_YIELD };

/* Whether a press that moved (dx, dy) is a drag yet: below `slop` it waits;
 * past it a part locked to one linear axis (`lock` DRAG_X or DRAG_Y, else -1)
 * whose travel runs along the other gives the press up to the scroll. */
static inline int drag_slop(double dx, double dy, double slop, int lock)
{
    if (sqrt(dx * dx + dy * dy) < slop) return DRAG_WAIT;
    if (lock == DRAG_X && fabs(dy) > fabs(dx)) return DRAG_YIELD;
    if (lock == DRAG_Y && fabs(dx) > fabs(dy)) return DRAG_YIELD;
    return DRAG_TAKE;
}

/* The value a release snaps to: the nearest min + n*step, kept in range. */
static inline double drag_snap(const drag_axis_t *a, double v)
{
    if (!(a->step > 0.0)) return v;
    return drag_keep(a, a->min + round((v - a->min) / a->step) * a->step);
}

/* Where an ease from `live` to a snapped `to` should aim, so a wrapping part
 * goes the short way round rather than back across the whole range. */
static inline double drag_ease_target(const drag_axis_t *a, double live, double to)
{
    double span = a->max - a->min;
    if (!a->wrap || !(span > 0.0)) return to;
    double d = to - live;
    if (d > span / 2.0) return to - span;
    if (d < -span / 2.0) return to + span;
    return to;
}

/* A point in the box, 0-100 each axis, as a radius and an angle about its centre. */
static inline void drag_polar(double x, double y, double *r, double *angle)
{
    double rx = x - 50.0, ry = y - 50.0;
    *r = sqrt(rx * rx + ry * ry);
    *angle = drag_wrap360(atan2(ry, rx) * 180.0 / 3.14159265358979323846);
}
