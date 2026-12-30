/* A drag's arithmetic, asked directly: position to value, the gesture range
 * against the value range, wrap and accumulate, relative travel, the step a
 * release snaps to, and where the finger is read: the slop, the dead zone
 * and the grab area; and a circled value, which follows the finger's angle alone at any
 * distance; lumilang_math.h's integer forms and the arc's value map, exactly.
 * @req UI-57 @req UI-68 @req UI-7 @req FMT-30 @req SEC-22
 *
 *     python3 host/test/test_lumilang_drag.py
 */
#include <stdio.h>

#include "lumilang_drag_math.h"
#include "lumilang_zone_math.h"
#include "lumilang_math.h"
#define LUMILANG_AMALGAMATION   /* lumilang_native.inc's value map, alone */
#include "lumilang_native.inc"
#include "theme/lumilang_theme_data.h"   /* LUMILANG_SIN_Q, the table fx_sin_deg() reads: the firmware links it from lumilang_theme.c */

static int checks, fails;

static void near(double got, double want, const char *what)
{
    checks++;
    if (fabs(got - want) > 1e-4) {   /* the drag's arithmetic is single precision: 7 digits of 0-360 */
        fails++;
        printf("  FAIL  %s: got %.6f, want %.6f\n", what, got, want);
    } else {
        printf("  ok    %s\n", what);
    }
}

static drag_axis_t axis(unsigned char kind, double min, double max)
{
    drag_axis_t a = { .min = min, .max = max, .kind = kind, .min_radius = 15, .max_radius = 50 };
    return a;
}

static void linear(void)
{
    drag_axis_t vol = axis(DRAG_X, 0, 100);
    near(drag_absolute(&vol, 25), 25, "a slider at 25% of its track is 25");
    near(drag_absolute(&vol, -10), 0, "a finger left of the track clamps to min");
    near(drag_absolute(&vol, 130), 100, "and right of it to max");
    drag_axis_t lvl = axis(DRAG_Y, 0, 100);
    lvl.reverse = true;   /* direction: to-top */
    near(drag_absolute(&lvl, 20), 80, "a level growing to-top reads 80 a fifth of the way down");
    drag_axis_t pan = axis(DRAG_X, -90, 90);
    near(drag_absolute(&pan, 50), 0, "an XY pad's centre is the middle of its range");
}

/* A 270-degree knob from 135 to 45, clockwise, onto 16-30 in 0.5 steps. */
static drag_axis_t knob(void)
{
    drag_axis_t k = axis(DRAG_ANGLE, 16, 30);
    k.min_angle = 135;
    k.max_angle = 45;
    k.step = 0.5;
    return k;
}

/* An absolute angle part `deg` degrees into its range, its finger turned by `turn` degrees inside the knob. */
static double turned(const drag_axis_t *a, double deg, double turn)
{
    double v = drag_from_frac(a, deg / drag_sweep(a));
    return drag_written(a, false, drag_angle_step(a, false, false, 50, v, 0, drag_frac(a, turn)));
}

static void polar(void)
{
    near(drag_reach(0, -80, 100), 40, "a point above the centre is 40 out");
    near(drag_angle(0, -80), 270, "at twelve o'clock, 270 degrees");
    near(drag_angle(60, 60), 45, "equal px offsets are 45 degrees, however wide the box: the angle is the finger's, not the box's");
    drag_axis_t k = knob();
    near(drag_sweep(&k), 270, "the knob's gesture range is 270 degrees");
    near(drag_land(&k, 270), 23, "twelve o'clock is the middle: 23");
    near(drag_land(&k, 135), 16, "135 degrees is the start of the range");
    near(drag_land(&k, 80), 30, "a press in the gap near 45 takes the max end");
    near(drag_land(&k, 100), 16, "and near 135 the min end");
    near(turned(&k, 260, drag_turn(40, 60)), 30, "a finger going on through the gap stays at the max end, no jump to min");
    near(turned(&k, 10, drag_turn(140, 120)), 16, "and backwards past the start stays at min");
    drag_axis_t ring = axis(DRAG_ANGLE, 0, 360);
    near(drag_sweep(&ring), 360, "no gesture range is a full turn");
    near(turned(&ring, 350, drag_turn(350, 20)), 20, "a full-turn absolute drag wraps through 0");
    drag_axis_t rad = axis(DRAG_RADIUS, 0, 100);
    near(drag_absolute(&rad, 32.5), 50, "a radius part maps its ring 15..50 onto the value");
    near(drag_absolute(&rad, 5), 0, "inside the ring is min");
    drag_axis_t ccw = knob();
    ccw.reverse = true;
    near(drag_land(&ccw, 135), 30, "counter-clockwise puts max at min-angle");
}

/* A relative part's value after moves of `deltas` from `v`, as drag_track() steps it: a running value, kept in range when written. */
static double moved(const drag_axis_t *a, double v, const double *deltas, int n)
{
    for (int i = 0; i < n; i++) v = drag_relative(a, v, deltas[i]);
    return drag_written(a, true, v);
}

/* A cyclic full-turn ring, 0-360 in steps of `step`. */
static drag_axis_t spinner(double step)
{
    drag_axis_t spin = axis(DRAG_ANGLE, 0, 360);
    spin.wrap = true;
    spin.step = step;
    return spin;
}

static void relative(void)
{
    drag_axis_t spin = spinner(45);
    near(moved(&spin, 350, (double[]) { drag_turn(350, 20) }, 1), 20, "a ring spun past 360 wraps to 20");
    near(drag_turn(350, 20), 30, "the short turn from 350 to 20 is +30");
    near(drag_turn(20, 350), -30, "and back is -30");
    drag_axis_t k = knob();
    near(moved(&k, 23, (double[]) { 135 }, 1), 30, "a relative knob moves its range per its 270 degrees, clamped");
    drag_axis_t jog = axis(DRAG_ANGLE, 0, 100);
    near(moved(&jog, 0, (double[]) { 90, 90 }, 2), 50, "without wrap, turns accumulate: two quarters are half");
    drag_axis_t vol = axis(DRAG_X, 0, 100);
    near(moved(&vol, 40, (double[]) { 10 }, 1), 50, "a relative slider moves by the finger's travel");
    /* The excavator's boom: -10..60 over 70 degrees, turned 40 past max and back 15 in one stroke. */
    drag_axis_t boom = axis(DRAG_ANGLE, -10, 60);
    boom.max_angle = 70;
    double past[] = { 10, 10, 10, 10, 10, 10, 10, 10, -5, -5, -5 };
    near(moved(&boom, 40, past, 8), 60, "a relative knob turned past its end stays there");
    near(moved(&boom, 40, past, 11), 60, "and a finger coming back 15 of the 60 degrees it ran on is still past it: no value moves");
    near(moved(&boom, 40, (double[]) { 60, -50 }, 2), 50, "back across the end, the value moves only by the turn after it: 40 + 60 - 50");
    near(moved(&vol, 40, (double[]) { 80, -30 }, 2), 90, "a relative slider run 20 past max and back 30 is at 90, the finger's place");
    near(moved(&vol, 40, (double[]) { -70, 20 }, 2), 0, "and run 30 below min and back 20, still at min");
    spin.step = 0;
    near(moved(&spin, 350, (double[]) { 30, -40 }, 2), 340, "a cyclic part has no end to run past: it wraps both ways");
    drag_axis_t abs = knob();
    double v = drag_from_frac(&abs, 260.0 / 270);   /* 10 degrees short of the max end */
    v = drag_angle_step(&abs, false, false, 50, v, 0, drag_frac(&abs, 30));
    near(drag_written(&abs, false, v), 30, "an absolute knob turned 20 degrees into its gap stays at max");
    v = drag_angle_step(&abs, false, false, 50, v, 0, drag_frac(&abs, -10));
    near(drag_written(&abs, false, v), 30, "and coming back 10 degrees, still in the gap, stays there");
    v = drag_angle_step(&abs, false, false, 50, v, 0, drag_frac(&abs, -27));
    near(drag_written(&abs, false, v), 30 - 14.0 * 17 / 270, "out of the gap it follows the finger again, from the end");
}

#define PI 3.14159265358979323846

static char ctx[96];   /* what a run of checks is about, in front of each one's text */

/* near() with what the run is about (ctx) in front of the text. */
static void chk(double got, double want, const char *what)
{
    char msg[256];
    snprintf(msg, sizeof msg, "%s%s", ctx, what);
    near(got, want, msg);
}

static void yes(bool cond, const char *what) { chk(cond ? 1 : 0, 1, what); }

/* A finger path in px from an arc slider's centre, y down. */
typedef struct { double dx, dy; } pt_t;
typedef struct { bool rel, rev; } how_t;   /* relative or absolute; counter-clockwise or not */

enum { MAXPT = 2000 };

static pt_t path[MAXPT];
static double val[MAXPT];   /* the knob's value at each sample of `path` */

static const char *name(how_t m)
{
    return m.rel ? (m.rev ? "relative, ccw" : "relative") : (m.rev ? "absolute, ccw" : "absolute");
}

/* The point `rad` px out from the centre at `deg` degrees. */
static pt_t at(double rad, double deg)
{
    return (pt_t) { rad * cos(deg * PI / 180.0), rad * sin(deg * PI / 180.0) };
}

/* Sample `sample` of `path` as the drag reads it on a ring `diameter` px across: radius and angle about its centre, for a
 * finger anywhere (the path's points are not whole px: polar_in_integers() holds the integer read to this one). */
static void read_at(double diameter, int sample, double *radius, double *angle)
{
    *radius = hypot(path[sample].dx, path[sample].dy) * 100 / diameter;
    *angle = drag_wrap360(atan2(path[sample].dy, path[sample].dx) * 180 / PI);
}

/* `path[0..n)` stepped as the renderer does, into `val`. */
static void run(const drag_axis_t *a, bool relative, double diameter, int n, double value)
{
    double radius, ang;
    read_at(diameter, 0, &radius, &ang);
    double prev = ang;
    value = drag_angle_step(a, relative, true, radius, value, ang, 0);   /* the press: an absolute one lands */
    val[0] = drag_written(a, relative, value);
    bool dead = radius < a->min_radius;
    for (int s = 1; s < n; s++) {
        read_at(diameter, s, &radius, &ang);
        value = drag_angle_step(a, relative, dead, radius, value, ang, drag_frac(a, drag_turn(prev, ang)));
        dead = radius < a->min_radius;
        prev = ang;
        val[s] = drag_written(a, relative, value);
    }
}

/* Extend `path` (holding `n` samples) by a straight run of 1 px steps to (x1, y1); the new count. */
static int line(int n, double x1, double y1)
{
    pt_t from = path[n - 1];
    double len = ceil(hypot(x1 - from.dx, y1 - from.dy)), sx = (x1 - from.dx) / len, sy = (y1 - from.dy) / len;
    int i = 0;
    while (i++ < len) path[n++] = (pt_t) { from.dx + sx * i, from.dy + sy * i };
    return n;
}

/* `path` as one-degree steps along a circle of radius `rad` px, `from` to `to` degrees (clockwise when to > from). */
static int arc(double rad, double from, double to)
{
    int n = 1 + (int) ceil(fabs(to - from));
    for (int k = n; k--;) path[k] = at(rad, from + (to - from) * k / (n - 1));
    return n;
}

/* The lowest and the highest single change over the samples from `first`. */
typedef struct { double lo, hi; } span_t;

static span_t steps(int n, int first)
{
    span_t s = { 1e9, -1e9 };
    for (int i = first > 0 ? first : 1; i < n; i++) {
        double d = val[i] - val[i - 1];
        s.lo = fmin(s.lo, d);
        s.hi = fmax(s.hi, d);
    }
    return s;
}

/* `path[0..n)` through mode `m` on a ring `diameter` px across from `start`, and its steps from sample `first`. */
static span_t trace(how_t m, double diameter, int n, double start, int first)
{
    drag_axis_t kn = knob();
    kn.reverse = m.rev;
    run(&kn, m.rel, diameter, n, start);
    return steps(n, first);
}

/* A finger's samples {radius, angle} in the box's 0-100 through a knob, fed as drag_track() feeds them; the value it ends on. */
static double drive(const drag_axis_t *a, bool relative, const double pts[][2], int n, double value)
{
    for (int s = 0; s < n; s++) path[s] = at(pts[s][0], pts[s][1]);
    run(a, relative, 100, n, value);
    return val[n - 1];
}

static void zones(void)
{
    drag_axis_t dial = knob();
    dial.min_radius = 10;
    const double through[][2] = { { 40, 270 }, { 40, 300 }, { 5, 123 } };
    near(drive(&dial, true, through, 3, 20), 20 + 14.0 * 30 / 270, "a relative knob holds its value inside the dead zone");
    const double out[][2] = { { 40, 270 }, { 40, 300 }, { 5, 123 }, { 40, 120 }, { 40, 150 } };
    near(drive(&dial, true, out, 5, 20), 20 + 14.0 * 60 / 270,
         "and leaves it re-anchored: only the 60 degrees turned outside move it, no jump across the centre");
    const double abs_out[][2] = { { 40, 270 }, { 5, 200 }, { 40, 150 } };
    near(drive(&dial, false, abs_out, 3, 23), drag_land(&dial, 150),
         "an absolute knob leaving the centre lands on the finger");
    drag_axis_t free = axis(DRAG_ANGLE, 0, 100);
    free.travel = 270;
    near(moved(&free, 0, (double[]) { 135 }, 1), 50, "a relative angle with no range of its own moves its whole range in 270 degrees");
    drag_axis_t fader = axis(DRAG_Y, -60, 10);
    fader.travel = 250;   /* 40 mm over a 16 mm box: 250% of it */
    near(moved(&fader, -60, (double[]) { 125 }, 1), -25, "`travel` maps its finger distance onto the range whatever the box's size");
    near(moved(&fader, -60, (double[]) { 400 }, 1), 10, "and past the node's edge the finger still drives it, to max");
    /* In along a ray, through the centre, out along the opposite one, at px a finger reports: only rounding moves it. */
    double rays[24][2];
    for (int i = 0; i < 24; i++) {
        double t = i < 12 ? 40 - i * 4 : (i - 11) * 4, deg = i < 12 ? 330 : 150;
        double x = round(50 + t * cos(deg * PI / 180)), y = round(50 + t * sin(deg * PI / 180));
        rays[i][0] = hypot(x - 50, y - 50);
        rays[i][1] = drag_wrap360(atan2(y - 50, x - 50) * 180 / PI);
    }
    double crossed = drive(&dial, true, (const double (*)[2]) rays, 24, 20);
    yes(fabs(crossed - 20) < 0.1, "a relative knob driven in and out through its centre on px-rounded rays moves under a fifth of a step, no jump");
    near(drag_dead_default(50, 5), 12.5, "the default dead zone is a quarter of the outer radius");
    near(drag_dead_default(50, 20), 20, "or 3 mm where that is larger");
}

static void slop(void)
{
    near(drag_slop(5, 5, 12, -1), DRAG_WAIT, "below the slop the press waits: a tap");
    near(drag_slop(13, 2, 12, DRAG_X), DRAG_TAKE, "past it along a slider's axis the drag takes it");
    near(drag_slop(2, 13, 12, DRAG_X), DRAG_YIELD, "across a horizontal slider's axis it goes to the scroll");
    near(drag_slop(13, 2, 12, DRAG_Y), DRAG_YIELD, "and across a vertical one's");
    near(drag_slop(2, 13, 12, -1), DRAG_TAKE, "a 2-D or polar drag takes any direction");
    near(drag_slop(0, 0, 0, DRAG_X), DRAG_TAKE, "slop 0: the first move drags");
    near(zone_pad_auto(300, 18, 36), 9, "a 3 mm track's grab area grows 1.5 mm each side, to 6 mm");
    near(zone_pad_auto(300, 36, 36), 0, "a 6 mm one needs no pad");
}

/* The key padded 9 px whose grab area holds (x, y) with the nearest centre, as zone_walk() picks; -1 none. */
static int pick(const zone_box_t *k, int n, int32_t x, int32_t y)
{
    int best = -1;
    int32_t d2 = INT32_MAX;
    for (int i = 0; i < n; i++)
        if (zone_holds(k[i], 9, x, y) && zone_d2(k[i], x, y) < d2) best = i, d2 = zone_d2(k[i], x, y);
    return best;
}

/* Grab areas: three 24 px keys, two in one row 12 px apart and one below. @req UI-64 */
static void grab(void)
{
    const zone_box_t k[] = { { 0, 0, 23, 23 }, { 36, 0, 59, 23 }, { 0, 36, 23, 59 } };
    near(zone_holds(k[0], 9, -6, 12), 1, "a key padded 9 px holds a point 6 px off its box");
    near(zone_holds(k[0], 0, -6, 12), 0, "and without a pad does not");
    near(pick(k, 3, 12, 28), 0, "4 px below the upper key, in both pads: the upper key's centre is nearer");
    near(pick(k, 3, 12, 32), 2, "8 px below it: the lower key, across rows");
    near(zone_d2((zone_box_t) { 0, 0, 0, 0 }, 30000, -30000), 2.0 * INT16_MAX * INT16_MAX, "far off on both axes it caps, in 32 bits");
    int32_t x = -6, y = 30;
    zone_clamp(k[0], &x, &y);
    near(x, 0, "a point off the box moves in to its edge");
    near(y, 23, "on both axes, by the least distance");
}

static void snapping(void)
{
    drag_axis_t k = knob();
    near(drag_snap(&k, 22.3), 22.5, "22.3 snaps to 22.5");
    near(drag_snap(&k, 22.2), 22.0, "22.2 snaps to 22");
    near(drag_snap(&k, 30.4), 30, "a snap never leaves the range");
    drag_axis_t spin = spinner(45);
    near(drag_snap(&spin, 350), 0, "a wrapping ring snaps 350 to 0, not 360");
    near(drag_ease_target(&spin, 350, 0), 360, "and eases there forwards, the short way");
    near(drag_snap(&spin, 20), 0, "20 snaps back to 0");
    drag_axis_t cont = axis(DRAG_X, 0, 100);
    near(drag_snap(&cont, 33.3), 33.3, "no step: continuous");
}

static float coord_at(drag_box_t area, int32_t px, int32_t py, int which)
{
    return drag_coordinates(area, px, py, DRAG_PART(which)).c[which];
}

/* A fader's value with the pointer at row `py`: 11 wide, `bh` tall at the origin, `pad` on every side (audio_mixer on 320x240: 16 padded), -60..10 to-top. */
static double fader_at(int32_t bh, int32_t pad, int32_t py)
{
    drag_box_t box = { 0, 0, 10, bh - 1 }, in = { pad, pad, 10 - pad, bh - 1 - pad };
    drag_axis_t f = axis(DRAG_Y, -60, 10);
    f.reverse = true;
    return drag_absolute(&f, coord_at(drag_area(in, box), 5, py, DRAG_Y));
}

/* Padding wider than the box leaves no content width; the drag still tracks along the other axis. */
static void narrow_fader(void)
{
    /* 100 rows, content rows 16..83 */
    chk(fader_at(100, 16, 0), 10, "narrow padded fader: a finger above its content reads max");
    chk(fader_at(100, 16, 99), -60, "and below it, min");
    chk(fader_at(100, 16, 16), 10, "the content's top row is max");
    chk(fader_at(100, 16, 50), 10 - 70 * (50 - 16) / 67.0, "row 50 is its share of the content height");
    int steady = 0;
    for (int y = 1; y < 100; y++)
        steady += fader_at(100, 16, y) <= fader_at(100, 16, y - 1);
    chk(steady, 99, "each row down lowers the value, so each row up raises it");
    yes(fader_at(100, 16, 20) > -25 && fader_at(100, 16, 80) < -25, "above the middle reads above -25, below it below");
    chk(fader_at(100, 0, 25), 10 - 70 * 25 / 99.0, "an unpadded one follows the same rule");
    drag_box_t a = drag_area((drag_box_t) { 16, 16, -6, 83 }, (drag_box_t) { 0, 0, 10, 99 });
    yes(a.x1 == 0 && a.x2 == 10 && a.y1 == 16 && a.y2 == 83, "only the emptied axis falls back to the whole box");
    drag_box_t none = { 5, 5, 4, 4 };
    yes(coord_at(none, 9, 9, DRAG_X) == 50 && coord_at(none, 9, 9, DRAG_Y) == 50 && coord_at(none, 9, 9, DRAG_RADIUS) == 0, "a box empty on both axes is all centre");
}

#define LO (knob().min)
#define HI (knob().max)

/* Round an arc slider at `radii` radii of its ring, inside it, on it and well outside: the value turns the finger's way at every step, to both ends. */
static void circle(how_t m, double radii)
{
    enum { RING = 200 };   /* px across: 34 mm at 150 dpi */
    snprintf(ctx, sizeof ctx, "%s at %.1f radii: ", name(m), radii);
    int n = arc(radii * RING / 2, 180, 540);
    span_t s = trace(m, RING, n, 23, 1);
    yes(m.rev ? s.hi <= 1e-9 : s.lo >= -1e-9, "a full circle only turns it the finger's way");
    chk(val[n - 1], m.rev ? LO : HI, "and takes it to the end of its range");
    n = arc(radii * RING / 2, 270, 135);
    trace(m, RING, n, 23, 1);
    chk(val[n - 1], m.rev ? HI : LO, "counter-clockwise to its start at 135 degrees reaches the other");
    int turn = arc(radii * RING / 2, 0, -150);
    n = turn;
    for (int deg = -149; deg <= -60; deg++) path[n++] = at(radii * RING / 2, deg);
    trace(m, RING, turn, 23, 1);
    s = trace(m, RING, n, 23, turn);
    yes(m.rev ? s.hi <= 1e-9 : s.lo >= -1e-9, "reversed mid-turn, the value reverses with the finger");
}

/* A finger that leaves the ring along a ray, and one that climbs beside it: only the angle counts, however high the finger goes. @req UI-68 */
static void outside(how_t m)
{
    snprintf(ctx, sizeof ctx, "%s: ", name(m));
    path[0] = at(90, 300);
    pt_t far = at(300, 300);
    int n = line(1, far.dx, far.dy);
    span_t s = trace(m, 200, n, 23, 1);
    yes(fabs(s.lo) < 1e-3 && fabs(s.hi) < 1e-3, "out along a ray, up and away, moves nothing");
    path[0] = (pt_t) { 150, 100 };
    n = line(1, 150, -100);
    trace(m, 200, n, 23, 1);
    double turned_by = 2 * atan2(100, 150) * 180 / PI, moved_by = (HI - LO) * turned_by / 270;
    double from = m.rel ? 23 : val[0];
    chk(val[n - 1], drag_clamp(from + (m.rev ? moved_by : -moved_by), LO, HI), "200 px straight up at one and a half radii moves it by the angle it turned alone");
}

static void circled(void)
{
    for (int mode = 0; mode < 4; mode++) {
        how_t m = { mode & 1, mode & 2 };
        for (double radii = 0.6; radii <= 3.01; radii += 0.4) circle(m, radii);
        outside(m);
    }
    ctx[0] = 0;
}

/* A fling's landing step is chosen up front from speed x tau, capped, snapped, eased into an end stop or unwrapped on a
 * ring; its friction decay moves less every frame, starts at the speed that lands it, and ends on the step. @req UI-91 */
static void fling(void)
{
    drag_axis_t a = { .min = 0, .max = 1000, .step = 10 };
    chk(drag_fling_target(&a, 200, 0.0f), 200, "a fling with no speed stays");
    chk(drag_fling_target(&a, 200, 1.0f), 530, "1 a ms carries 325 on, 525 snapped to 530");
    yes(drag_fling_target(&a, 200, 2.0f) > drag_fling_target(&a, 200, 1.0f), "twice the speed goes further");
    chk(drag_fling_target(&a, 200, 100.0f), 1000, "a fling past the end stops at it");
    chk(drag_fling_target(&a, 0, 1000.0f) <= 0 + 0.82f * 1000 ? 1 : 0, 1, "the speed is capped: at most 0.81 of the range");
    drag_axis_t ring = { .min = 0, .max = 360, .step = 30, .wrap = true };
    chk(drag_fling_target(&ring, 300, 0.4f), 420, "a ring flung past its end runs on, unwrapped (300 + 130, snapped)");
    chk(drag_keep(&ring, drag_fling_target(&ring, 300, 0.4f)), 60, "and lands at 60 once wrapped");
    /* the trajectory, a 33 ms frame at a time */
    float to = drag_fling_target(&a, 200, 1.0f), last = 200, prev_d = 1e9f;
    int32_t ms = drag_fling_ms(&a, 200, to);
    bool shrinks = true;
    for (int32_t millisecond = 33; millisecond < ms; millisecond += 33) {
        float x = drag_fling_at(200, to, millisecond, ms), d = x - last;
        shrinks &= d > 0.0f && d < prev_d;
        prev_d = d;
        last = x;
    }
    yes(shrinks, "every frame of a fling moves less than the one before, and never back");
    yes(to - last < 0.001f * (to - 200) + 0.05f && to - last < prev_d, "the last step onto the target is smaller still: no stop");
    yes(fabsf((drag_fling_at(200, to, 1, ms) - 200) / ((to - 200) / DRAG_FLING_TAU_MS) - 1) < 0.01f, "it starts at the speed that lands on the step, within 1 %");
    yes(ms >= DRAG_FLING_TAU_MS && ms <= 5 * DRAG_FLING_TAU_MS, "and runs one to five tau");
    chk(drag_fling_ms(&a, 200, 200), 0, "no distance, no fling");
    drag_axis_t unit = { .min = 0, .max = 1000, .step = 50 };   /* eps 1 */
    chk(drag_fling_ms(&unit, 0, 100), 1496, "100 eps away runs floor(325 ln 100) = 1496 ms");
    chk(drag_fling_ms(&unit, 0, 2), DRAG_FLING_TAU_MS, "2 eps away runs one tau, the least");
    chk(drag_fling_ms(&unit, -1e30f, 1e30f), 5 * DRAG_FLING_TAU_MS, "and an endless distance five, the most");
    double worst = 0;
    for (int32_t millisecond = 0; millisecond < ms; millisecond++) {   /* the integer decay against the double one, every ms */
        double exact = 200 + (to - 200) * (1 - exp(-millisecond / 325.0)) / (1 - exp(-ms / 325.0));
        worst = fmax(worst, fabs(drag_fling_at(200, to, millisecond, ms) - exact) / (to - 200));
    }
    yes(worst < 1e-6, "every ms of the integer decay is within a millionth of the fling of e^(-t/tau)");
    chk(drag_fling_at(200, to, ms, ms), to, "and it ends on the step");
}

/* The integer fling against the exact double one over a fixed-seed draw of spans (1 to 1e6), steps, starts, directions and speeds. @req UI-91 */
static void fling_accuracy(void)
{
    static const double spans[] = { 1, 10, 100, 360, 1000, 65535, 1e6 }, steps[] = { 0, 0, 0.5, 0.1, 0.01, 1e-3, 1e-4 };
    uint32_t seed = 12345;
    int flings = 0, dormant = 0, off_by_one = 0;
    double worst_length = 0, worst_path = 0;
    for (int draw = 0; draw < 3000; draw++) {
        double unit[4];
        for (int part = 0; part < 4; part++) {
            seed = seed * 1664525u + 1013904223u;
            unit[part] = (seed >> 8) / 16777216.0;
        }
        double span = spans[(int) (unit[0] * 7)], low = unit[1] < 0.5 ? 0 : -span / 2;
        drag_axis_t fling_axis = { .min = (float) low, .max = (float) (low + span), .step = (float) (steps[(int) (unit[0] * 49) % 7] * span) };
        float from = (float) (low + unit[1] * span), cap = (float) (span * DRAG_FLING_RANGES_PER_S / 1000.0);
        float speed = (unit[2] < 0.5 ? -1.0f : 1.0f) * cap * (float) pow(10, -3 * unit[3]);
        float to = drag_fling_target(&fling_axis, from, speed);
        double distance = fabs((double) to - from), eps = fling_axis.step > 0 ? fling_axis.step / 50.0 : span / 1000.0;
        int32_t length = drag_fling_ms(&fling_axis, from, to);
        if (!(distance > eps)) {
            dormant++;
            continue;
        }
        double exact_length = floor(325.0 * fmin(5.0, fmax(1.0, log(distance / eps))));
        flings++;
        worst_length = fmax(worst_length, fabs(length - exact_length));
        off_by_one += length != (int32_t) exact_length;
        for (int32_t millisecond = 0; millisecond < length; millisecond += 5) {
            double exact = from + ((double) to - from) * (1 - exp(-millisecond / 325.0)) / (1 - exp(-length / 325.0));
            worst_path = fmax(worst_path, fabs(drag_fling_at(from, to, millisecond, length) - exact) / span);
        }
    }
    double worst_shift = 0;   /* a length one ms off, the only way two roundings of tau ln(d / eps) differ: its path moves by */
    for (int32_t length = DRAG_FLING_TAU_MS; length < 5 * DRAG_FLING_TAU_MS; length++) {
        double reach = fmin(0.81, 0.01 * exp(length / 325.0));   /* the distance that runs `length`, in spans, at the coarsest step */
        for (int32_t millisecond = 0; millisecond < length; millisecond += 3)
            worst_shift = fmax(worst_shift, fabs(drag_fling_at(0, 1, millisecond, length) - drag_fling_at(0, 1, millisecond, length + 1)) * reach);
    }
    printf("  (%d flings, %d too short to run: length off by 1 ms in %d, path within %.3g of the span; a length one ms off moves a frame by at most %.3g)\n",
           flings, dormant, off_by_one, worst_path, worst_shift);
    yes(flings > 2500, "the sweep covers thousands of flings");
    yes(worst_length <= 1, "the integer length is within 1 ms of floor(tau ln(d / eps))");
    yes(worst_path < 1e-6, "on its own length every 5th ms of every fling is within a millionth of its span of e^(-t/tau)");
    yes(worst_shift < 1e-4, "a length one ms off moves no frame of a fling by 1e-4 of its span: an eighth of a pixel on 1280 px");
}

static uint32_t float_bits(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof bits);
    return bits;
}

static float float_of(uint32_t bits)
{
    float value;
    memcpy(&value, &bits, sizeof value);
    return value;
}

static bool same_float(float got, float want)
{
    return float_bits(got) == float_bits(want) || (got != got && want != want);
}

static uint32_t s_draw_state = 2463534242u;

static uint32_t draw_bits(void)
{
    s_draw_state ^= s_draw_state << 13;
    s_draw_state ^= s_draw_state >> 17;
    s_draw_state ^= s_draw_state << 5;
    return s_draw_state;
}

/* The floats the sweeps try: every 16381st bit pattern of the 2^32, the edges, and a fixed-seed draw. */
static float sweep_float(long index)
{
    static const uint32_t edges[] = { 0x00000000u, 0x80000000u, 0x00000001u, 0x007FFFFFu, 0x00800000u, 0x3EFFFFFFu, 0x3F000000u, 0x3F800000u,
                                      0x43B40000u, 0x43B3FFFFu, 0x43B40001u, 0x4B7FFFFFu, 0x4B800000u, 0x7F7FFFFFu, 0x7F800000u, 0x7FC00000u };
    if (index < 16) return float_of(edges[index]);
    if (index < 16 + 262000) return float_of((uint32_t) ((index - 16) * 16381u));
    return float_of(draw_bits());
}

#define SWEEP_FLOATS (16L + 262000 + 250000)

/* How many of the sweep's x and y `under_test` answers otherwise than fmodf: x against 360, and against a y of every size. */
static long remainder_misses(float (*under_test)(float, float))
{
    long misses = 0;
    for (long index = 0; index < SWEEP_FLOATS; index++) {
        float x = sweep_float(index), y = float_of(draw_bits());
        if (index % 8 == 1) y = float_of((float_bits(x) & 0xFF800000u) - ((draw_bits() % 30) << 23) + (draw_bits() & 0x7FFFFFu));   /* a few binary orders under x */
        if (index % 8 == 2) y = float_of(draw_bits() & 0x00FFFFFFu);   /* subnormal and tiny */
        misses += !same_float(under_test(x, 360.0f), fmodf(x, 360.0f)) + !same_float(under_test(x, y), fmodf(x, y));
    }
    return misses;
}

static float skewed_remainder(float x, float y) { return nextafterf(fixed_remainder_float(x, y), INFINITY); }

static long round_misses(float (*under_test)(float))
{
    long misses = 0;
    for (long index = 0; index < SWEEP_FLOATS; index++) {
        float x = sweep_float(index), halves = (float) (int32_t) (draw_bits() % 4001 - 2000) * 0.5f;
        misses += !same_float(under_test(x), roundf(x)) + !same_float(under_test(halves), roundf(halves)) + !same_float(under_test(halves * 0.01f), roundf(halves * 0.01f));
    }
    return misses;
}

static float skewed_round(float x) { return lumilang_round_float_whole(x + 0.001f); }

/* fx_sin_d() before its fmod went: any whole-step reduction past 2048 degrees through libm. */
static double reference_sine(double degrees)
{
    if (!(degrees > -1e15 && degrees < 1e15)) return 0.0;
    int32_t steps;
    if (degrees > -2048.0 && degrees < 2048.0) {
        steps = lumilang_round_float((float) degrees * FX_STEPS);   // namecheck: ok FX_STEPS: lumilang_math.h's own macro
    } else {
        if (!(degrees > -262144.0 && degrees < 262144.0)) degrees = fmod(degrees, 360.0);
        double scaled = degrees * FX_STEPS;   // namecheck: ok FX_STEPS: lumilang_math.h's own macro
        steps = (int32_t) (scaled + (scaled >= 0.0 ? 0.5 : -0.5));
    }
    return (double) fx_sin_u(steps);
}

static double skewed_sine(double degrees) { return reference_sine(degrees + 1.0 / 8192); }

/* How many of the sweep's angles fx_sin_d() answers other than the libm one did, over floats, whole steps and doubles up to 2^51 degrees. */
static long sine_misses(double (*reference)(double))
{
    long misses = 0;
    for (long index = 0; index < SWEEP_FLOATS; index++) {
        double angle = (double) sweep_float(index);
        if (index % 4 == 1) angle = ((double) (draw_bits() >> 5) / 134217728.0) * ldexp(1.0, (int) (draw_bits() % 52)) * (draw_bits() & 1 ? 1 : -1);
        if (index % 4 == 2) angle = (double) (int32_t) draw_bits() / 4096.0;
        if (index % 4 == 3) angle = (double) draw_bits() * 4294967296.0 / 7.0 + (double) draw_bits();
        double got = fx_sin_d(angle), want = reference(angle);
        misses += memcmp(&got, &want, sizeof got) != 0;
    }
    return misses;
}

/* A camera turn is fmodf(angle, 360) in 1/4096 degrees, rounded, from the float's bits. */
static long turn_misses(int skew)
{
    long misses = 0;
    for (long index = 0; index < SWEEP_FLOATS; index++) {
        float x = sweep_float(index);
        int32_t got = fixed_turn_steps_double((double) x);
        misses += (x != x || isinf(x)) ? got != 0 : got + skew != (int32_t) lroundf(fmodf(x, 360.0f) * (float) FX_STEPS);
    }
    return misses;
}

/* The wrap, fold and snap through the drag's own functions against the libm forms they had. */
static long drag_misses(void)
{
    long misses = 0;
    for (long index = 0; index < SWEEP_FLOATS / 4; index++) {
        float value = sweep_float(index), min = (float) (int32_t) (draw_bits() % 2000) - 1000, span = (float) (draw_bits() % 5000) / 8.0f + 0.125f, step = (draw_bits() & 1) ? 0.0f : (float) (draw_bits() % 100 + 1) / 16.0f;
        drag_axis_t wrapping = { .min = min, .max = min + span, .step = step, .wrap = true };
        float wrapped = fmodf(value, 360.0f), folded = fmodf(value - min, span);
        wrapped = wrapped < 0 ? wrapped + 360.0f : wrapped;
        folded = min + (folded < 0 ? folded + span : folded);
        misses += !same_float(drag_wrap360(value), wrapped) + !same_float(drag_fold(&wrapping, value, true), folded);
        if (step > 0.0f && value > -1e6f && value < 1e6f) {
            float snapped = min + roundf((value - min) / step) * step, kept = (float) (min + (double) roundf((value - min) / step) * step);
            float offset = fmodf(kept - min, span), landed = min + (offset < 0 ? offset + span : offset);
            misses += !same_float(drag_fling_target(&wrapping, value, 0.0f), snapped) + !same_float((float) drag_snap(&wrapping, value), landed);
        }
    }
    return misses;
}

/* The integer fmodf, roundf and turn are libm's bit for bit; each sweep is shown able to fail by a skewed copy. @req UI-57 @req UI-42 */
static void exact_remainder_and_round(void)
{
    long remainder = remainder_misses(fixed_remainder_float), rounding = round_misses(lumilang_round_float_whole);
    long sine = sine_misses(reference_sine), turn = turn_misses(0), drags = drag_misses();
    printf("  (%ld floats each: fmodf %ld, roundf %ld, fx_sin_d %ld, camera turn %ld, drag wrap/fold/snap %ld differ)\n", SWEEP_FLOATS, remainder, rounding, sine, turn, drags);
    yes(remainder == 0, "the integer remainder is fmodf's, bit for bit, for x against 360 and against any y");
    yes(rounding == 0, "the integer rounding is roundf's, bit for bit, zero signs and NaN included");
    yes(sine == 0, "fx_sin_d() past 2048 degrees answers as it did through fmod, to the bit");
    yes(turn == 0, "a camera's turn is lroundf(fmodf(angle, 360) x 4096), NaN and infinity reading 0");
    yes(drags == 0, "drag_wrap360, drag_fold and a snap equal the libm forms they had");
    yes(remainder_misses(skewed_remainder) > 1000, "the remainder sweep fails on a result one ulp off");
    yes(round_misses(skewed_round) > 1000, "the rounding sweep fails on an input a thousandth high");
    yes(sine_misses(skewed_sine) > 1000, "the sine sweep fails on an angle an eighth step off");
    yes(turn_misses(1) > 1000, "the turn sweep fails on a step off by one");
}

/* The polar read as it was before the integer one, verbatim in single precision: the oracle the integer read is held to. */
static float reference_arctangent(float ratio)
{
    float base = 0.0f;
    if (ratio > 0.41421356f) {
        base = 0.78539816f;
        ratio = (ratio - 1.0f) / (ratio + 1.0f);
    }
    float square = ratio * ratio;
    return base + (((8.05374449538e-2f * square - 1.38776856032e-1f) * square + 1.99777106478e-1f) * square - 3.33329491539e-1f) * square * ratio + ratio;
}

static float reference_angle(float down, float across)
{
    float up = fabsf(down), side = fabsf(across), larger = up > side ? up : side, smaller = up > side ? side : up;
    if (!(larger > 0.0f)) return 0.0f;
    float degrees = reference_arctangent(smaller / larger) * 57.2957795f;
    if (up > side) degrees = 90.0f - degrees;
    if (across < 0.0f) degrees = 180.0f - degrees;
    return drag_wrap360(down < 0.0f ? -degrees : degrees);
}

static float reference_radius(float across, float down, float diameter)
{
    return sqrtf(across * across + down * down) * 100.0f / diameter;
}

/* The turn between two angles in degrees, either side of 360. */
static double apart(double first, double second)
{
    double gap = fabs(first - second);
    return gap < 180 ? gap : 360 - gap;
}

/* Whether the offset (across, down) half px out on a knob `diameter` px across reads outside its bounds: 1.7e-5 degrees, and 6.1e-8 of the radius, from exact; 3.1e-5 and 2.3e-7 from the float read it replaced. `skew_*` bends the read, so a sweep can be seen to fail. */
static int polar_miss(int32_t across, int32_t down, int32_t diameter, double skew_angle, double skew_radius)
{
    float radius = drag_reach(across, down, diameter);
    double angle = (double) drag_angle(across, down) + skew_angle, exact_angle = across || down ? atan2(down, across) * 180 / PI : 0;
    if (exact_angle < 0) exact_angle += 360;
    double distance = sqrt((double) across * across + (double) down * down), exact_radius = distance * 50 / diameter, bent = radius * (1 + skew_radius);
    double old_angle = reference_angle(down / 2.0f, across / 2.0f), old_radius = reference_radius(across / 2.0f, down / 2.0f, (float) diameter);
    return apart(angle, exact_angle) > 1.7e-5 || apart(angle, old_angle) > 3.1e-5
           || fabs(bent - exact_radius) > 6.1e-8 * exact_radius || fabs(bent - old_radius) > 2.3e-7 * exact_radius;
}

/* Every offset within `span` half px of the centre, `random` more out to 4095 (2047 px), and every axis and diagonal point, each on a few diameters. */
static long polar_misses(int span, long random, double skew_angle, double skew_radius)
{
    static const int32_t DIAMETERS[] = { 1, 2, 71, 100, 192, 240, 480, 1279 };
    long misses = 0, turn = 0;
    for (int32_t across = -span; across <= span; across++)
        for (int32_t down = -span; down <= span; down++) misses += polar_miss(across, down, DIAMETERS[turn++ % 8], skew_angle, skew_radius);
    uint64_t seed = 88172645463325252ull;
    for (long sample = 0; sample < random; sample++) {
        seed ^= seed << 13, seed ^= seed >> 7, seed ^= seed << 17;
        misses += polar_miss((int32_t) (seed >> 40 & 0x1FFF) - 4096, (int32_t) (seed >> 20 & 0x1FFF) - 4096, DIAMETERS[turn++ % 8], skew_angle, skew_radius);
    }
    for (int32_t offset = 1; offset <= 4095; offset++)
        for (int sign = -1; sign <= 1; sign += 2) {
            const int32_t points[4][2] = { { sign * offset, 0 }, { 0, sign * offset }, { sign * offset, offset }, { sign * offset, -offset } };
            for (int point = 0; point < 4; point++) misses += polar_miss(points[point][0], points[point][1], DIAMETERS[turn++ % 8], skew_angle, skew_radius);
        }
    return misses;
}

static void polar_in_integers(void)
{
    yes(polar_misses(255, 1000000, 0, 0) == 0, "the integer polar read is within 1.7e-5 degrees and 6.1e-8 of the exact one, and 3.1e-5 degrees and 2.3e-7 of the float it replaced");
    yes(polar_misses(40, 0, 1e-4, 0) > 0, "an angle 1e-4 degrees off fails that sweep");
    yes(polar_misses(40, 0, 0, 1e-6) > 0, "and a radius a millionth high");
    yes(drag_reach(120, 160, 250) == 40.0f, "a 3-4-5 offset on a 250 px knob is exactly 40 out: a square root that is whole is read whole");
    yes(drag_reach(0, 0, 192) == 0.0f, "and the centre is 0");
    chk(drag_angle(-5, 0), 180, "an offset along an axis is its angle exactly");
    chk(drag_angle(0, 7), 90, "down is 90");
    chk(drag_angle(0, 0), 0, "and no offset reads 0");
}

/* The first and the last pixel of a track read exactly the ends, whatever its length, on either axis. */
static void track_ends(void)
{
    static const int32_t lengths[] = { 2, 3, 60, 100, 150, 200, 321 };
    for (unsigned i = 0; i < sizeof lengths / sizeof *lengths; i++) {
        int32_t n = lengths[i], x0 = 7;
        drag_box_t across = { x0, 0, x0 + n - 1, 9 }, down = { 0, x0, 9, x0 + n - 1 };
        yes(coord_at(across, x0, 5, DRAG_X) == 0 && coord_at(across, x0 + n - 1, 5, DRAG_X) == 100, "a track's first and last pixel read 0 and 100 across");
        yes(coord_at(down, 5, x0, DRAG_Y) == 0 && coord_at(down, 5, x0 + n - 1, DRAG_Y) == 100, "and 0 and 100 down");
    }
    yes(coord_at((drag_box_t) { 3, 0, 3, 9 }, 3, 5, DRAG_X) == 0, "a one pixel track reads 0 and never divides by zero");
}

/* A stated `travel` is the finger's distance over the whole range, whatever the node's size: a window dragged by a 40 px bar stays under the finger. */
static void travel_in_px(void)
{
    static const int32_t lengths[] = { 1, 2, 16, 40, 200 };
    for (unsigned i = 0; i < sizeof lengths / sizeof *lengths; i++) {
        int32_t n = lengths[i], travel = 200;
        drag_box_t bar = { 7, 7, 7 + n - 1, 7 + n - 1 };
        float share = travel * 100.0f / drag_steps(n);   /* as drag_axis_read() keeps it */
        for (int kind = DRAG_X; kind <= DRAG_Y; kind++) {
            float from = coord_at(bar, 7, 7, kind), to = kind == DRAG_X ? coord_at(bar, 7 + 160, 7, kind) : coord_at(bar, 7, 7 + 160, kind);
            yes(fabsf((to - from) / share - 0.8f) < 1e-5f, "160 px of a 200 px travel is 80 % of the range");
        }
    }
}

/* A part reads only what it uses: the others stay 0, and what it reads is what a read of every kind gives. */
static void polar_parts(void)
{
    drag_box_t box = { 24, 24, 215, 215 };
    drag_pt_t all = drag_coordinates(box, 150, 80, DRAG_PART(DRAG_X) | DRAG_PART(DRAG_Y) | DRAG_PART(DRAG_ANGLE) | DRAG_PART(DRAG_RADIUS));
    drag_pt_t slider = drag_coordinates(box, 150, 80, DRAG_PART(DRAG_X));
    drag_pt_t turn = drag_coordinates(box, 150, 80, DRAG_PART(DRAG_ANGLE));
    drag_pt_t ring = drag_coordinates(box, 150, 80, DRAG_PART(DRAG_RADIUS));
    yes(all.c[DRAG_X] == (150 - 24) * 100.0f / 191.0f && all.c[DRAG_Y] == (80 - 24) * 100.0f / 191.0f, "a linear coordinate is its px share of the box, in single precision as before");
    yes(slider.c[DRAG_X] == all.c[DRAG_X] && !slider.c[DRAG_Y] && !slider.c[DRAG_ANGLE] && !slider.c[DRAG_RADIUS], "a slider's read leaves the polar fields unread");
    yes(turn.c[DRAG_ANGLE] == all.c[DRAG_ANGLE] && turn.c[DRAG_RADIUS] == all.c[DRAG_RADIUS] && !turn.c[DRAG_X],
        "an angle part's read is its angle and radius");
    yes(ring.c[DRAG_RADIUS] == all.c[DRAG_RADIUS] && !ring.c[DRAG_ANGLE], "a radius part reads the radius alone");
}

static int64_t rounded_reference(int64_t numerator, int64_t divisor)
{
    int64_t quotient = numerator / divisor, remainder = numerator % divisor;
    if (2 * (remainder < 0 ? -remainder : remainder) >= divisor) quotient += numerator < 0 ? -1 : 1;
    return quotient;
}

static void placement_rounds_exactly(void)
{
    static const int32_t sides[] = { 0, 1, 2, 3, 99, 100, 319, 320, 480, 1375, 2625, 4095, 4096, 63999, 64000,
                                     64001, 100000, 1 << 20, 1 << 29 };
    long wrong = 0, ties = 0;
    for (int32_t units = 0; units <= 65535; units++) {
        int32_t from_centre = units - 32000;
        for (int32_t side = -64; side <= 64; side++)
            wrong += lumim_scale_rounded(from_centre, side, 64000) != rounded_reference((int64_t) from_centre * side, 64000);
        for (unsigned k = 0; k < sizeof sides / sizeof sides[0]; k++)
            for (int sign = -1; sign <= 1; sign += 2) {
                int64_t product = (int64_t) from_centre * sides[k] * sign;
                ties += product % 64000 == 32000 || product % 64000 == -32000;
                wrong += lumim_scale_rounded(from_centre, sides[k] * sign, 64000) != rounded_reference(product, 64000);
            }
    }
    near(wrong, 0, "an `at` offset is (units - 50%) x side / 100%, rounded half away, for every unit and side");
    near(ties > 0, 1, "and the sides tried put some offsets on an exact half");
    near(lumim_scale_rounded(2048 - 32000, 1375, 64000), -644, "3.2% of a 1375 px box is -643.5 px from its centre: -644");
    near(lumim_scale_rounded(61952 - 32000, 1375, 64000), 644, "and 96.8% is +643.5 px: 644");
    near(lumim_scale_rounded(0 - 32000, 4096, 64000), -2048, "0% of 4096 px is the box's left edge");
    near(lumim_scale_rounded(65535 - 32000, -(1 << 29), 64000), (long) rounded_reference((int64_t) 33535 * -(1 << 29), 64000),
          "the largest unit on the largest side stays exact");
    near(lumim_divide_rounded(32000, 64000), 1, "a half rounds up");
    near(lumim_divide_rounded(-32000, 64000), -1, "a negative half rounds down");
    near(lumim_divide_rounded(31999, 64000), 0, "under a half rounds to zero");
    near(lumim_divide_rounded(-31999, 64000), 0, "and from below as well");

    wrong = 0;
    for (int32_t share = -32768; share <= 32767; share++)
        for (unsigned k = 0; k < sizeof sides / sizeof sides[0] - 2; k++)
            for (int sign = -1; sign <= 1; sign += 2)
                wrong += lumim_scale_rounded(share, sides[k] * sign, 10000)
                         != rounded_reference((int64_t) share * sides[k] * sign, 10000);
    near(wrong, 0, "a bound `%` size's hundredths of a percent of its box round half away, for every share");

    wrong = 0;
    long slack = 0;
    for (uint32_t dpi = 60; dpi <= 700; dpi++)
        for (uint32_t milli = 0; milli <= 25400 + 100; milli++) {   /* every remainder of milli x dpi by 25400 */
            uint64_t scaled = (uint64_t) milli * dpi, down = scaled / 25400;
            uint64_t want = 20 * (scaled - down * 25400) > 25400 ? down + 1 : down;
            slack += scaled % 25400 == 1270;
            wrong += lumim_millimetres_px(milli, dpi) != want;
        }
    uint32_t largest = 4096u * 25400u / 60u;   /* mm_milli_px()'s bound at the lowest dpi: 4096 px */
    wrong += lumim_millimetres_px(largest, 60) != (uint32_t) ((uint64_t) largest * 60 / 25400 + ((uint64_t) largest * 60 % 25400 > 1270));
    near(wrong, 0, "millimetres round up past 1/20 px, exactly, at every dpi a panel may state");
    near(slack > 0, 1, "and some lengths land on the slack itself, which stays down");

}

/* The two-word products against a 64-bit reference; the misses each helper had. */
enum { WIDE, HALVES, SIGNED, SIGNED_HALVES, FLOOR, ROUND, CROSS, CROSS_SIGN, PRODUCT_HELPERS };
static long product_misses[PRODUCT_HELPERS];

static uint64_t two_words(uint32_t high, uint32_t low) { return (uint64_t) high << 32 | low; }

static void product_pair(uint32_t first, uint32_t second, unsigned shift)
{
    uint64_t unsigned_product = (uint64_t) first * second;
    int64_t signed_product = (int64_t) (int32_t) first * (int32_t) second;
    uint32_t high, low;
    fixed_multiply_wide(first, second, &high, &low);
    product_misses[WIDE] += two_words(high, low) != unsigned_product;
    fixed_product_halves(first, second, &high, &low);
    product_misses[HALVES] += two_words(high, low) != unsigned_product;
    fixed_signed_product_halves((int32_t) first, (int32_t) second, &high, &low);
    product_misses[SIGNED_HALVES] += two_words(high, low) != (uint64_t) signed_product;
    fixed_multiply_signed((int32_t) first, (int32_t) second, &high, &low);
    product_misses[SIGNED] += two_words(high, low) != (uint64_t) signed_product;
    product_misses[FLOOR] += fixed_wide_floor(high, low, shift) != (int32_t) (uint32_t) (signed_product >> shift);
    product_misses[ROUND] += fixed_multiply_round((int32_t) first, (int32_t) second, shift)
                             != (int32_t) (uint32_t) ((signed_product + ((int64_t) 1 << (shift - 1))) >> shift);
}

static void product_cross(int32_t first, int32_t second, int32_t third, int32_t fourth)
{
    int64_t want = (int64_t) first * second - (int64_t) third * fourth;
    uint32_t high, low;
    fixed_cross_wide(first, second, third, fourth, &high, &low);
    product_misses[CROSS] += two_words(high, low) != (uint64_t) want;
    product_misses[CROSS_SIGN] += fixed_cross_sign(first, second, third, fourth) != (want > 0) - (want < 0);
}

/* xorshift32, cut to a random width and sign: carries across the 16-bit halves and small factors both come up. */
static uint32_t random_factor(void)
{
    static uint32_t state = 2463534242u;
    uint32_t words[3];
    for (int word = 0; word < 3; word++) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        words[word] = state;
    }
    uint32_t factor = words[0] >> (words[1] % 32);
    return words[2] & 1 ? 0u - factor : factor;
}

static void wide_products_are_exact(void)
{
    static const uint32_t edges[] = { 0, 1, 2, 3, 0x7FFFu, 0x8000u, 0xFFFFu, 0x10000u, 0x10001u, 0x8000FFFFu, 0x7FFF8000u,
                                      0xFFFF0000u, 0x12345678u, 0xDEADBEEFu, 0x7FFFFFFFu, 0x80000000u, 0x80000001u,
                                      0xFFFFFFFEu, 0xFFFFFFFFu };
    enum { EDGES = sizeof edges / sizeof edges[0] };
    for (unsigned first = 0; first < EDGES; first++)
        for (unsigned second = 0; second < EDGES; second++) {
            for (unsigned shift = 1; shift <= 32; shift++) product_pair(edges[first], edges[second], shift);
            for (unsigned third = 0; third < EDGES; third++)
                for (unsigned fourth = 0; fourth < EDGES; fourth++)
                    product_cross((int32_t) edges[first], (int32_t) edges[second], (int32_t) edges[third], (int32_t) edges[fourth]);
        }
    for (long draw = 0; draw < 1000000; draw++) {
        uint32_t first = random_factor(), second = random_factor();
        product_pair(first, second, 1 + (first ^ second) % 32);
        product_cross((int32_t) first, (int32_t) second, (int32_t) random_factor(), (int32_t) random_factor());
    }
    near(product_misses[WIDE], 0, "a x b in two words is exact on this ISA's core, every edge pair and a million random");
    near(product_misses[HALVES], 0, "and from four 16-bit products, the core of an ISA without a high multiply");
    near(product_misses[SIGNED], 0, "a signed product in two words is exact on this ISA's core");
    near(product_misses[SIGNED_HALVES], 0, "and from the unsigned halves, each negative factor's partner taken off");
    near(product_misses[FLOOR], 0, "a two-word value shifted 1..32 and floored keeps its low 32 bits");
    near(product_misses[ROUND], 0, "a product over 2^shift rounds half up, for every shift 1..32");
    near(product_misses[CROSS], 0, "a x b - c x d is exact in two words, every edge quadruple");
    near(product_misses[CROSS_SIGN], 0, "and its sign is -1, 0 or 1 as the exact value's");
}

/* The int64 form double_steps() had, held to int32 as its callers hold it: the reference. */
static int32_t reference_steps(double value, unsigned shift)
{
    uint64_t bits;
    memcpy(&bits, &value, sizeof bits);
    int exponent = (int) (bits >> 52 & 0x7FFu) - 1023 + (int) shift;
    bool negative = bits >> 63;
    if (exponent >= 62) return exponent - (int) shift == 1024 && (bits << 12) ? 0 : negative ? INT32_MIN : INT32_MAX;
    if (exponent < -2) return 0;
    uint64_t mantissa = (bits & 0xFFFFFFFFFFFFFull) | 1ull << 52, raw;
    int drop = 52 - exponent;
    if (drop <= 0) {
        raw = mantissa << -drop;
    } else {
        uint64_t half = (uint64_t) 1 << (drop - 1), rest = mantissa & ((half << 1) - 1);
        raw = mantissa >> drop;
        raw += rest > half || (rest == half && (raw & 1));
    }
    int64_t steps = negative ? -(int64_t) raw : (int64_t) raw;
    return steps < INT32_MIN ? INT32_MIN : steps > INT32_MAX ? INT32_MAX : (int32_t) steps;
}

/* lv_map() with its product in 64 bits, as native_value_map() had it: the reference. */
static int32_t reference_map(int32_t value, int32_t in_min, int32_t in_max, int32_t out_min, int32_t out_max)
{
    if (in_max == in_min) return out_min;
    bool rising = in_max > in_min;
    if (rising ? value >= in_max : value <= in_max) return out_max;
    if (rising ? value <= in_min : value >= in_min) return out_min;
    return (int32_t) (((int64_t) value - in_min) * ((int64_t) out_max - out_min) / ((int64_t) in_max - in_min) + out_min);
}

/* A value in +-2^30, the reach of a bound range's ends: a random factor cut to 31 bits, or an edge. */
static int32_t bound_draw(void)
{
    static const int32_t edges[] = { 0, 1, -1, 2, 359, 360, 0x7FFF, -0x8000, (1 << 29) - 1, -(1 << 29) + 1, (1 << 30) - 1, -(1 << 30) + 1 };
    uint32_t pick = draw_bits();
    return pick % 4 ? (int32_t) random_factor() / 2 : edges[pick / 4 % (sizeof edges / sizeof edges[0])];
}

static void double_steps_and_value_map_are_exact(void)
{
    static const uint64_t edges[] = { 0, 0x8000000000000000ull, 1, 0x000FFFFFFFFFFFFFull, 0x0010000000000000ull, 0x3FD0000000000000ull,
                                      0x3FDFFFFFFFFFFFFFull, 0x3FE0000000000000ull, 0x3FE0000000000001ull, 0x3FF8000000000000ull,
                                      0x4004000000000000ull, 0x41DFFFFFFFC00000ull, 0x41DFFFFFFFE00000ull, 0x41DFFFFFFFFFFFFFull,
                                      0x41E0000000000000ull, 0xC1E0000000000000ull, 0xC1E0000000000001ull, 0x43E0000000000000ull,
                                      0x7FEFFFFFFFFFFFFFull, 0x7FF0000000000000ull, 0xFFF0000000000000ull, 0x7FF8000000000000ull,
                                      0x7FF0000000000001ull };
    long misses = 0, rounded = 0, saturated = 0;
    for (long draw = 0; draw < 3000000; draw++) {
        uint64_t bits;
        unsigned shift = (unsigned) (draw % 32);
        if (draw < (long) (sizeof edges / sizeof edges[0]) * 32) {
            bits = edges[draw / 32];
        } else if (draw % 3) {   /* a step count and a fraction near it: halves and their neighbours */
            double near_step = ((double) (int32_t) draw_bits() / (double) (1u << (draw_bits() % 32)) + (draw_bits() % 5) * 0.25) / (double) (1u << shift);
            memcpy(&bits, &near_step, sizeof bits);
            bits += (uint64_t) (int) (draw_bits() % 5) - 2;
        } else {
            bits = (uint64_t) draw_bits() << 32 | draw_bits();
        }
        double value;
        memcpy(&value, &bits, sizeof value);
        int32_t got = double_steps(value, shift), want = reference_steps(value, shift);
        misses += got != want;
        rounded += got != 0 && got != INT32_MIN && got != INT32_MAX;
        saturated += got == INT32_MIN || got == INT32_MAX;
    }
    near(misses, 0, "a double in steps of 2^-shift from its 32-bit words is the 64-bit form's, held to int32: every shift 0..31");
    near(rounded > 1000000 && saturated > 100000, 1, "and the draws round in range and saturate past it");
    misses = 0;
    for (long draw = 0; draw < 3000000; draw++) {
        int32_t in_min = bound_draw(), in_max = bound_draw(), out_min = bound_draw(), out_max = bound_draw(), value = bound_draw();
        if (draw % 2) value = in_min + (int32_t) ((int64_t) (in_max - (int64_t) in_min) * (draw_bits() % 1024) / 1024);
        misses += native_value_map(value, in_min, in_max, out_min, out_max) != reference_map(value, in_min, in_max, out_min, out_max);
    }
    near(misses, 0, "a value mapped between ranges with ends in +-2^30 is the 64-bit product's, exactly, three million draws");
}

int main(void)
{
    linear();
    polar();
    relative();
    zones();
    slop();
    grab();
    snapping();
    narrow_fader();
    circled();
    fling();
    fling_accuracy();
    exact_remainder_and_round();
    polar_in_integers();
    polar_parts();
    track_ends();
    travel_in_px();
    placement_rounds_exactly();
    wide_products_are_exact();
    double_steps_and_value_map_are_exact();
    printf("UI-57 drag maths: %d check(s), %d failure(s)\n", checks, fails);
    return fails ? 1 : 0;
}
