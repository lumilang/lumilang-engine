#pragma once
/* A procedural fill's pixels: a colour as a function of the place inside the node's box and of the node's keys alone, in
 * 32-bit integers and LVGL-free, so a band, a clip stripe or a whole draw give the same pixels. @req UI-134 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "lumilang_imath.h"

/* Each kind is flash a board that never draws it can leave out: a build defines PAINT_WITH_x to 0. @req UI-134 */
#ifndef PAINT_WITH_CONIC
#define PAINT_WITH_CONIC 1     /* the conic ramp */
#endif
#ifndef PAINT_WITH_LINES
#define PAINT_WITH_LINES 1     /* lines and grid */
#endif
#ifndef PAINT_WITH_STREAKS
#define PAINT_WITH_STREAKS 1
#endif
#ifndef PAINT_WITH_RINGS
#define PAINT_WITH_RINGS 1
#endif
#ifndef PAINT_WITH_SPOKES
#define PAINT_WITH_SPOKES 1
#endif
#ifndef PAINT_WITH_DOTS
#define PAINT_WITH_DOTS 1      /* dots and the dither mark */
#endif
#ifndef PAINT_WITH_INKS
#define PAINT_WITH_INKS 1      /* the two-ink path of a mono panel */
#endif
#define PAINT_NEEDS_TURN (PAINT_WITH_CONIC || PAINT_WITH_SPOKES)
#define PAINT_NEEDS_TRACK (PAINT_WITH_LINES || PAINT_WITH_STREAKS || PAINT_WITH_RINGS || PAINT_WITH_SPOKES)

enum { PAINT_RAMP_FLAT, PAINT_RAMP_LINEAR_X, PAINT_RAMP_LINEAR_Y, PAINT_RAMP_RADIAL, PAINT_RAMP_CONIC };
enum { PAINT_MARK_NONE, PAINT_MARK_LINES, PAINT_MARK_GRID, PAINT_MARK_STREAKS, PAINT_MARK_RINGS, PAINT_MARK_SPOKES,
       PAINT_MARK_DOTS, PAINT_MARK_DITHER };
#define PAINT_DITHER 1u   /* in `flags`: ordered-dither the ramp into 5-6-5 */
#define PAINT_INKS 2u     /* in `flags`: the glass has two inks, so every blend is a threshold */

/* A fill's soft light: `fill-glow` 0-100 % (0 off) and `fill-glow-at`, its focus 1-99 % down the box (0 the centre). */
typedef struct { uint8_t glow, at; } paint_light_t;

typedef struct {
    uint8_t ramp, mark, stops, flags;   /* stops: 1 flat, 2 near and far, 3 with a middle one */
    uint8_t grain, seed, level, pitch;   /* grain 0-20 %, level 1-99 %, pitch 2-64 px */
    uint8_t angle_step, jitter, alpha, count;   /* angle 0-3 (x 45 degrees), jitter 0-100 %, alpha 1-100 %, spokes 2-128 */
    uint8_t via_at;                      /* the middle stop's place, 1-99 % */
    paint_light_t light;                 /* a soft light in the box's ellipse, independent of ramp or mark */
    uint8_t blur;                        /* fill-blur: 0-100 %, 0 off - softens a mark's own edge (lines, grid, rings, spokes) */
} paint_recipe_t;

#define PAINT_CHUNK 32
#define PAINT_PARAMETER_MAX 4095              /* a ramp parameter is 12 bits */
#define PAINT_ANGLE_TURN 1024         /* a turn in angle units */
#define PAINT_DIAGONAL_OFFSET 4096    /* times the pitch: keeps column - row positive */

typedef struct {
    const paint_recipe_t *recipe;
    int32_t width, height;
    uint16_t colour[3], ink;
    int32_t place[3], inverse[2];     /* the stops' places in 0..4095 and 4096 << 14 over each segment */
    int32_t step_x, step_y;           /* linear: the parameter per pixel, in Q12 */
    int32_t reach, step_r;            /* radial: the half-pixel radius that ends the ramp, and the parameter per unit */
    int32_t period, mark_width, offset_max, dot_radius2, streak_gain, ink_alpha, level16;
    int32_t blur_soft;                /* fill-blur in phase units: 0 keeps the hard step */
    int32_t grain_gain;               /* the grain's noise gain: grain * 11 */
    int32_t base[2][3], gain[2][3];   /* each segment's near stop and its far-minus-near, per channel (5-6-5 levels, base with eight fraction bits) */
    bool clamp;                       /* a channel can leave its range: grain near a stop at a channel's end */
    int32_t level_key;                /* the row `level` holds times 4 plus its first lane's column phase, INT32_MIN none */
    uint16_t level[4 * 32];           /* a row of one colour: its pixel by lane (column phase from the first) and grain level */
} paint_frame_t;

#ifndef PAINT_BAYER_HELD   /* the engine's is lumilang_poly_raster.inc's, one table for fills and shadows */
static const uint8_t PAINT_BAYER[16] = { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };
#endif

#define PAINT_HASH_FIRST 0x27d4eb2dU   /* a pixel's hash adds this for each column: its first product is stepped along a row */

static inline uint32_t paint_hash_second(int32_t second, int32_t seed)   /* the row's and the seed's part, one for the row */
{
    return (uint32_t) second * 0x165667b1U ^ ((uint32_t) seed + 1u) * 0x9e3779b1U;
}

static inline uint32_t paint_hash_end(uint32_t hashed)
{
    hashed ^= hashed >> 15;
    hashed *= 0x2c1b3c6dU;
    hashed ^= hashed >> 12;
    return hashed;
}

static inline uint32_t paint_hash(int32_t first, int32_t second, int32_t seed)
{
    return paint_hash_end((uint32_t) first * PAINT_HASH_FIRST ^ paint_hash_second(second, seed));
}

/* paint_hash_end(key) >> 27, the grain's level: the end's last mixing moves no bit above the 20th, so it is left out. */
static inline uint32_t paint_grain_level(uint32_t key)
{
    key ^= key >> 15;
    return key * 0x2c1b3c6dU >> 27;
}

/* The turn clockwise from twelve o'clock to (dx, dy), screen y down, in 1/1024 turns: atan(x) as x (1 + 0.348 (1 - x)),
 * within 1/1700 turn. */
#if PAINT_NEEDS_TURN
static int32_t paint_turn(int32_t dx, int32_t dy)
{
    int32_t across = dx < 0 ? -dx : dx, up = dy > 0 ? dy : -dy, angle;   /* up: the distance along the vertical axis */
    if (!across && !up) return 0;
    bool near_vertical = across <= up;
    int32_t small = near_vertical ? across : up, big = near_vertical ? up : across;
    int32_t ratio = (small << 12) / big;   /* 0..4096 */
    int32_t octant = (ratio + ((((ratio * (4096 - ratio)) >> 12) * 1425) >> 12)) >> 5;   /* 0..128 */
    angle = near_vertical ? octant : 256 - octant;
    if (dy > 0) angle = 512 - angle;       /* below the centre */
    return dx < 0 ? (PAINT_ANGLE_TURN - angle) & (PAINT_ANGLE_TURN - 1) : angle;
}
#endif

static void paint_frame_make(paint_frame_t *frame, const paint_recipe_t *recipe, const uint16_t stop[3], uint16_t ink, int32_t width,
                             int32_t height)
{
    int32_t shorter = width < height ? width : height;
    frame->recipe = recipe;
    frame->width = width;
    frame->height = height;
    frame->ink = ink;
    frame->colour[0] = stop[0];
    frame->colour[1] = recipe->stops > 2 ? stop[1] : stop[2];
    frame->colour[2] = stop[2];
    frame->place[0] = 0;
    frame->place[1] = recipe->stops > 2 ? recipe->via_at * PAINT_PARAMETER_MAX / 100 : PAINT_PARAMETER_MAX;
    frame->place[2] = PAINT_PARAMETER_MAX;
    frame->inverse[0] = (4096 << 14) / frame->place[1];
    frame->inverse[1] = recipe->stops > 2 ? (4096 << 14) / (PAINT_PARAMETER_MAX - frame->place[1]) : 0;
    frame->step_x = width > 1 ? (PAINT_PARAMETER_MAX << 12) / (width - 1) : 0;
    frame->step_y = height > 1 ? (PAINT_PARAMETER_MAX << 12) / (height - 1) : 0;
    frame->reach = shorter > 2 ? shorter - 1 : 1;
    frame->step_r = (PAINT_PARAMETER_MAX << 12) / frame->reach;
    frame->period = recipe->mark == PAINT_MARK_SPOKES ? PAINT_ANGLE_TURN : recipe->pitch;
    frame->mark_width = frame->period * recipe->level / 100;
    if (frame->mark_width < 1) frame->mark_width = 1;
    frame->offset_max = frame->period * recipe->jitter / 100;
    frame->dot_radius2 = (recipe->pitch * recipe->pitch * recipe->level * 834) >> 16;
    frame->ink_alpha = recipe->alpha * 255 / 100;
    frame->streak_gain = recipe->level * recipe->alpha * 256 / 10000;
    frame->level16 = (recipe->level * 16 + 50) / 100;
    for (int32_t segment = 0; segment < 2; segment++) {
        uint16_t near_colour = frame->colour[segment], far_colour = frame->colour[segment + 1];
        frame->base[segment][0] = (near_colour >> 11) << 8;
        frame->base[segment][1] = ((near_colour >> 5) & 63) << 8;
        frame->base[segment][2] = (near_colour & 31) << 8;
        frame->gain[segment][0] = (far_colour >> 11) - (near_colour >> 11);
        frame->gain[segment][1] = ((far_colour >> 5) & 63) - ((near_colour >> 5) & 63);
        frame->gain[segment][2] = (far_colour & 31) - (near_colour & 31);
    }
    frame->grain_gain = recipe->grain * 11;
    frame->level_key = INT32_MIN;
    frame->clamp = false;
    for (int32_t channel = 0; recipe->grain && channel < 3; channel++) {   /* a ramp stays within its stops' levels; grain moves +-3.4 */
        const int32_t shift = channel == 0 ? 11 : channel == 1 ? 5 : 0, top = channel == 1 ? 63 : 31, times = channel == 1 ? 2 : 1;
        int32_t low = top, high = 0;
        for (int32_t stop_index = 0; stop_index < 3; stop_index++) {
            int32_t level = (frame->colour[stop_index] >> shift) & top;
            low = level < low ? level : low;
            high = level > high ? level : high;
        }
        if (low * 256 + times * ((-16 * frame->grain_gain) >> 2) + 8 < 0 || (high * 256 + times * ((15 * frame->grain_gain) >> 2) + 248) >> 8 > top)
            frame->clamp = true;
    }
    frame->blur_soft = recipe->blur ? (frame->period * recipe->blur) / 200 : 0;
    if (recipe->blur && frame->blur_soft < 1) frame->blur_soft = 1;
}

/* A helper a pixel's loop calls: always inlined, so -Os keeps no call a pixel. */
#define PAINT_PIXEL_PART static inline __attribute__((always_inline))

/* The ramp's colour at parameter `parameter`, each channel in 5-6-5 units with eight fraction bits. */
PAINT_PIXEL_PART void paint_ramp(const paint_frame_t *frame, int32_t parameter, int32_t *red, int32_t *green, int32_t *blue)
{
    int32_t segment = frame->recipe->stops > 2 && parameter > frame->place[1];
    int32_t mix = ((parameter - frame->place[segment]) * frame->inverse[segment]) >> 14;   /* 0..4096 */
    mix = mix < 0 ? 0 : mix > 4096 ? 4096 : mix;
    *red = frame->base[segment][0] + (frame->gain[segment][0] * mix >> 4);
    *green = frame->base[segment][1] + (frame->gain[segment][1] * mix >> 4);
    *blue = frame->base[segment][2] + (frame->gain[segment][2] * mix >> 4);
}

/* The parameter of `count` pixels from box column `column` on row `row`, into `out`: a linear ramp's. */
static void paint_linear_run(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, int32_t *out)
{
    if (frame->recipe->ramp == PAINT_RAMP_LINEAR_Y) {
        int32_t parameter = (row * frame->step_y) >> 12;
        for (int32_t index = 0; index < count; index++) out[index] = parameter;
        return;
    }
    for (int32_t index = 0; index < count; index++) out[index] = ((column + index) * frame->step_x) >> 12;
}

/* The distance from the box's centre in half pixels, stepped along the row: it moves by at most 2 a pixel; `ramp`, the
 * radial ramp's parameter of it instead. */
static void paint_radius_run(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, int32_t *out, bool ramp)
{
    int32_t dy = 2 * row - (frame->height - 1), dx = 2 * column - (frame->width - 1);
    int32_t square = dx * dx + dy * dy, root = (int32_t) lumim_isqrt((uint32_t) square);
    int32_t below = root * root, above = below + 2 * root + 1;   /* root squared and root + 1 squared, moved by their differences */
    for (int32_t index = 0; index < count; index++, dx += 2) {
        out[index] = ramp ? ((root < frame->reach ? root : frame->reach) * frame->step_r) >> 12 : root;
        square += 4 * dx + 4;
        while (above <= square) { root++; below = above; above += 2 * root + 1; }
        while (below > square) { above = below; below -= 2 * root - 1; root--; }
    }
}

/* `count` pixels of row `row`'s glow coverage from column `column`, 0..255 of the node's opacity: the soft profile
 * (1 - q)^2 of q, the squared distance in the ellipse inscribed in the box from its focus (centred across, `at` percent
 * down; it reaches the box's top above and its bottom below). `glow` percent fades out by the ellipse, the rest fills
 * the box. Half pixels, q in 1/2^30 stepped by its exact second difference, so any start column gives the same
 * values. 255 everywhere (a no-op) with no glow. */
/* @cost O(count) per call; count <= 800, two divisions a row and none a pixel */
static void paint_glow_row(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint8_t *out)
{
    const int32_t glow = frame->recipe->light.glow, height = frame->height;
    if (!glow) {
        memset(out, 255, (size_t) count);
        return;
    }
    const int32_t focus = (2 * height * (frame->recipe->light.at ? frame->recipe->light.at : 50) + 50) / 100;
    const int32_t down = 2 * row + 1 - focus, across = 2 * column - (frame->width - 1);
    const uint32_t reach = (uint32_t) (down < 0 ? focus : 2 * height - focus);   /* >= 1: a row lies inside its box */
    const uint32_t wide = (1u << 30) / ((uint32_t) frame->width * (uint32_t) frame->width);
    uint32_t distance = (uint32_t) down * (uint32_t) down * ((1u << 30) / (reach * reach)) + (uint32_t) across * (uint32_t) across * wide;
    uint32_t step = (uint32_t) (4 * across + 4) * wide;   /* to the next column; wraps as the exact difference does */
    for (int32_t index = 0; index < count; index++, distance += step, step += 8 * wide) {
        int32_t soft = 0;
        if (distance < 1u << 30) {   /* inside the ellipse */
            const int32_t inside = 4096 - (int32_t) (distance >> 18);
            soft = (inside * inside + 32768) >> 16;
            soft = soft > 255 ? 255 : soft;
        }
        out[index] = (uint8_t) (255 - (255 - soft) * glow / 100);
    }
}

#if PAINT_NEEDS_TURN
static void paint_angle_run(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, int32_t *out)
{
    int32_t dy = 2 * row - (frame->height - 1), dx = 2 * column - (frame->width - 1);
    for (int32_t index = 0; index < count; index++, dx += 2) out[index] = paint_turn(dx, dy);
}
#endif

#if PAINT_NEEDS_TRACK
/* One family of marks keeps the index of its line and the place in it. */
typedef struct { int32_t index, phase; } paint_track_t;

static inline void paint_track_move(paint_track_t *track, int32_t by, int32_t period)
{
    track->phase += by;
    while (track->phase >= period) { track->phase -= period; track->index++; }
    while (track->phase < 0) { track->phase += period; track->index--; }
}

static inline void paint_track_start(paint_track_t *track, int32_t at, int32_t period)
{
    track->index = at / period;
    track->phase = at % period;
}

/* What a line's index decides about it: a streak's alpha, else how far the line strays from its even place. */
static inline int32_t paint_line_key(const paint_frame_t *frame, int32_t index)
{
    const paint_recipe_t *recipe = frame->recipe;
#if PAINT_WITH_STREAKS
    if (recipe->mark == PAINT_MARK_STREAKS) return (int32_t) ((paint_hash(index, 7, recipe->seed) >> 24) * (uint32_t) frame->streak_gain >> 8);
#endif
    if (!frame->offset_max) return 0;
    return (int32_t) ((paint_hash(index, 3, recipe->seed) >> 16) * (uint32_t) (frame->offset_max + 1) >> 16);
}

/* How opaque the mark is `phase` into a line whose key is `key`; 0 off it, `ink_alpha` dead centre.
 * `fill-blur` (frame->blur_soft > 0) turns the mark's two edges - the step up at phase 0 and the step down at
 * mark_width - from a hard line into a linear fade of that many phase units each side, the cheap stand-in for a
 * real per-pixel blur (no neighbour pixel is read, cost stays O(1) here). 0 keeps today's hard step exactly. */
static inline int32_t paint_line_alpha(const paint_frame_t *frame, int32_t key, int32_t phase)
{
#if PAINT_WITH_STREAKS
    if (frame->recipe->mark == PAINT_MARK_STREAKS) return key;
#endif
    phase -= key;
    if (phase < 0) phase += frame->period;
    int32_t soft = frame->blur_soft;
    if (!soft) return phase < frame->mark_width ? frame->ink_alpha : 0;
    int32_t inside = phase < frame->mark_width;
    int32_t near_a = inside ? phase : phase - frame->mark_width, near_b = inside ? frame->mark_width - phase : frame->period - phase;
    int32_t distance = (inside ? 1 : -1) * (near_a < near_b ? near_a : near_b);
    int32_t alpha = frame->ink_alpha / 2 + (distance * frame->ink_alpha) / (2 * soft);
    return alpha < 0 ? 0 : alpha > frame->ink_alpha ? frame->ink_alpha : alpha;
}

/* One line's key held while the index stays: a row of streaks takes one hash, not one a pixel. */
typedef struct { int32_t index, key; } paint_key_t;

static inline int32_t paint_track_alpha(const paint_frame_t *frame, const paint_track_t *track, paint_key_t *held)
{
    if (track->index != held->index) {
        held->index = track->index;
        held->key = paint_line_key(frame, track->index);
    }
    return paint_line_alpha(frame, held->key, track->phase);
}

#if PAINT_WITH_LINES || PAINT_WITH_STREAKS
/* The mark's alpha on each of `count` pixels, 0..255: the families that step by one pixel along the row. */
static void paint_family_run(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint8_t *out)
{
    const int32_t period = frame->period;
    int32_t offset = period * PAINT_DIAGONAL_OFFSET;
    for (int32_t family = 0; family < (frame->recipe->mark == PAINT_MARK_GRID ? 2 : 1); family++) {
        int32_t angle = (frame->recipe->angle_step + family * 2) & 3;   /* a grid's second family is 90 degrees on */
        int32_t at = angle == 0 ? row : angle == 1 ? column + row : angle == 2 ? column : column - row + offset;
        int32_t by = angle == 0 ? 0 : 1;
        paint_track_t track;
        paint_key_t held = { INT32_MIN, 0 };
        paint_track_start(&track, at, period);
        for (int32_t index = 0; index < count; index++, paint_track_move(&track, by, period)) {
            int32_t alpha = paint_track_alpha(frame, &track, &held);
            if (family == 0 || alpha > out[index]) out[index] = (uint8_t) alpha;
        }
    }
}
#endif

#if PAINT_WITH_RINGS
static void paint_ring_run(const paint_frame_t *frame, const int32_t *radius, int32_t count, uint8_t *out)
{
    paint_track_t track;
    paint_key_t held = { INT32_MIN, 0 };
    paint_track_start(&track, radius[0] >> 1, frame->period);
    for (int32_t index = 0; index < count; index++) {
        out[index] = (uint8_t) paint_track_alpha(frame, &track, &held);
        if (index + 1 < count) paint_track_move(&track, (radius[index + 1] >> 1) - (radius[index] >> 1), frame->period);
    }
}
#endif

#endif

#if PAINT_WITH_SPOKES
static void paint_spoke_run(const paint_frame_t *frame, const int32_t *turn, int32_t count, uint8_t *out)
{
    for (int32_t index = 0; index < count; index++) {
        int32_t at = turn[index] * frame->recipe->count;
        out[index] = (uint8_t) paint_line_alpha(frame, paint_line_key(frame, at >> 10), at & (PAINT_ANGLE_TURN - 1));
    }
}
#endif

#if PAINT_WITH_DOTS
static void paint_dot_run(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint8_t *out)
{
    const int32_t pitch = frame->recipe->pitch;
    int32_t down = 2 * (row % pitch) + 1 - pitch, row2 = down * down, across = column % pitch;
    for (int32_t index = 0; index < count; index++) {
        int32_t side = 2 * across + 1 - pitch;
        out[index] = (uint8_t) (side * side + row2 <= frame->dot_radius2 ? frame->ink_alpha : 0);
        if (++across == pitch) across = 0;
    }
}

static void paint_halftone_run(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint8_t *out)
{
    for (int32_t index = 0; index < count; index++)
        out[index] = (uint8_t) (PAINT_BAYER[(row & 3) * 4 + ((column + index) & 3)] < frame->level16 ? frame->ink_alpha : 0);
}
#endif

#if PAINT_WITH_INKS
/* The pixel of a two-ink glass: the ramp, the grain and the mark are thresholds between the inks. */
static uint16_t paint_pixel_inks(const paint_frame_t *frame, int32_t column, int32_t row, int32_t parameter, int32_t mark, uint32_t grain_key)
{
    const paint_recipe_t *recipe = frame->recipe;
    const int32_t threshold = PAINT_BAYER[(row & 3) * 4 + (column & 3)];
    uint32_t noise = recipe->grain ? paint_hash_end(grain_key) >> 24 : 255;
    bool speckle = recipe->grain && (int32_t) noise * 100 < recipe->grain * 256;   /* the other ink, G % of the pixels */
    bool far_ink = recipe->ramp != PAINT_RAMP_FLAT && parameter > threshold * 256 + 128;
    uint16_t colour = (far_ink != speckle) ? frame->colour[recipe->stops > 2 ? 2 : 1] : frame->colour[0];
    if (recipe->ramp == PAINT_RAMP_FLAT && speckle) colour = frame->ink;
    return mark > threshold * 16 + 8 ? frame->ink : colour;
}
#endif

/* The 5-6-5 pixel of channels with the grain and the rounding added (5-6-5 levels, eight fraction bits), held to range. */
PAINT_PIXEL_PART uint16_t paint_pack(const paint_frame_t *frame, int32_t red, int32_t green, int32_t blue)
{
    red >>= 8;
    green >>= 8;
    blue >>= 8;
    if (frame->clamp) {   /* one unsigned test a channel: a level below 0 is as far out as one above the top */
        if ((uint32_t) red > 31) red = red < 0 ? 0 : 31;
        if ((uint32_t) green > 63) green = green < 0 ? 0 : 63;
        if ((uint32_t) blue > 31) blue = blue < 0 ? 0 : 31;
    }
    return (uint16_t) (red << 11 | green << 5 | blue);
}

/* The grain's offset at its level `noise` (0..31) in 5-6-5 levels with eight fraction bits; green moves twice as far. */
PAINT_PIXEL_PART int32_t paint_noise(const paint_frame_t *frame, int32_t noise) { return (noise - 16) * frame->grain_gain >> 2; }

/* Row `row`'s rounding at each column phase: the ordered threshold's 1/32 steps of a level, centred, or a half undithered. */
static void paint_round_row(const paint_frame_t *frame, int32_t row, int32_t round_by[4])
{
    for (int32_t phase = 0; phase < 4; phase++)
        round_by[phase] = frame->recipe->flags & PAINT_DITHER ? PAINT_BAYER[(row & 3) * 4 + phase] * 16 + 8 : 128;
}

/* The ink over `colour` at `mark` / 255, 5-6-5 mixed as LVGL blends. */
PAINT_PIXEL_PART uint16_t paint_ink_over(const paint_frame_t *frame, uint16_t colour, int32_t mark)
{
    uint32_t weight = ((uint32_t) mark + 4) >> 3;
    uint32_t back = (colour | ((uint32_t) colour << 16)) & 0x7E0F81FU, front = (frame->ink | ((uint32_t) frame->ink << 16)) & 0x7E0F81FU;
    uint32_t mixed = ((((front - back) * weight) >> 5) + back) & 0x7E0F81FU;
    return (uint16_t) ((mixed >> 16) | mixed);
}

/* The ramp parameter of `length` pixels from column `at` of row `row`. */
static void paint_ramp_chunk(const paint_frame_t *frame, int32_t at, int32_t row, int32_t length, int32_t *ramp)
{
    switch (frame->recipe->ramp) {
    case PAINT_RAMP_LINEAR_X: case PAINT_RAMP_LINEAR_Y: paint_linear_run(frame, at, row, length, ramp); break;
    case PAINT_RAMP_RADIAL:
        paint_radius_run(frame, at, row, length, ramp, true);
        break;
#if PAINT_WITH_CONIC
    case PAINT_RAMP_CONIC:
        paint_angle_run(frame, at, row, length, ramp);
        for (int32_t index = 0; index < length; index++) ramp[index] <<= 2;
        break;
#endif
    default: break;
    }
}

#if PAINT_WITH_RINGS
static void paint_ring_mark(const paint_frame_t *frame, int32_t at, int32_t row, int32_t length, uint8_t *mark)
{
    int32_t radius[PAINT_CHUNK];
    paint_radius_run(frame, at, row, length, radius, false);
    paint_ring_run(frame, radius, length, mark);
}
#endif

#if PAINT_WITH_SPOKES
static void paint_spoke_mark(const paint_frame_t *frame, int32_t at, int32_t row, int32_t length, uint8_t *mark)
{
    int32_t turn[PAINT_CHUNK];
    paint_angle_run(frame, at, row, length, turn);
    paint_spoke_run(frame, turn, length, mark);
}
#endif

/* The mark's alpha over `length` pixels from column `at` of row `row`; none where this image draws no such mark. */
static void paint_mark_chunk(const paint_frame_t *frame, int32_t at, int32_t row, int32_t length, uint8_t *mark)
{
    switch (frame->recipe->mark) {
#if PAINT_WITH_LINES || PAINT_WITH_STREAKS
    case PAINT_MARK_LINES: case PAINT_MARK_GRID: case PAINT_MARK_STREAKS: paint_family_run(frame, at, row, length, mark); return;
#endif
#if PAINT_WITH_RINGS
    case PAINT_MARK_RINGS: paint_ring_mark(frame, at, row, length, mark); return;
#endif
#if PAINT_WITH_SPOKES
    case PAINT_MARK_SPOKES: paint_spoke_mark(frame, at, row, length, mark); return;
#endif
#if PAINT_WITH_DOTS
    case PAINT_MARK_DOTS: paint_dot_run(frame, at, row, length, mark); return;
    case PAINT_MARK_DITHER: paint_halftone_run(frame, at, row, length, mark); return;
#endif
    default: memset(mark, 0, (size_t) length);
    }
}

/* Row `row`'s pixels where its colour is one along it (a flat fill, a ramp down, not two inks), lane `lane` (0..3) at
 * column phase `phase` + `lane` and grain level `noise` at level[lane * 32 + noise], so a pixel is a hash and a lookup. */
/* @cost O(1) per row; 128 pixels packed with grain, 4 without */
static void paint_level_make(paint_frame_t *frame, int32_t row, int32_t phase)
{
    const paint_recipe_t *recipe = frame->recipe;
    int32_t red, green, blue, round_by[4];
    paint_ramp(frame, recipe->ramp == PAINT_RAMP_LINEAR_Y ? (row * frame->step_y) >> 12 : 0, &red, &green, &blue);
    paint_round_row(frame, row, round_by);
    for (int32_t lane = 0; lane < 4; lane++)
        for (int32_t noise = 0; noise < (recipe->grain ? 32 : 1); noise++) {
            int32_t by = round_by[(phase + lane) & 3], shift = paint_noise(frame, noise);
            frame->level[lane * 32 + noise] = paint_pack(frame, red + shift + by, green + 2 * shift + by, blue + shift + by);
        }
    frame->level_key = row * 4 + phase;
}

/* One pixel of a row of one colour, lane `lane`: the grain's level picks it, and the hash steps to the next column. */
#define PAINT_LEVEL_PIXEL(lane) (frame->level[(lane) * 32 + (int32_t) paint_grain_level(across ^ second)]); across += PAINT_HASH_FIRST

/* `count` pixels of row `row` of the box from column `column`, opaque 5-6-5 into `out`: a row of one colour by its level
 * table, else each pixel's ramp, grain, rounding and ink in one loop a chunk. */
/* @cost O(count) per call; count <= 800 */
static void paint_row(paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint16_t *out)
{
    const paint_recipe_t *recipe = frame->recipe;
    int32_t ramp[PAINT_CHUNK], round_by[4];
    uint8_t mark[PAINT_CHUNK];
    if (!recipe->ramp && !recipe->grain && !recipe->mark) {   /* flat: every pixel is the near stop */
        for (int32_t index = 0; index < count; index++) out[index] = frame->colour[0];
        return;
    }
    const bool inks = PAINT_WITH_INKS && (recipe->flags & PAINT_INKS);
    uint32_t across = (uint32_t) column * PAINT_HASH_FIRST, second = paint_hash_second(row, recipe->seed);
    if ((recipe->ramp == PAINT_RAMP_FLAT || recipe->ramp == PAINT_RAMP_LINEAR_Y) && !inks) {   /* one colour along the row */
        if (frame->level_key != row * 4 + (column & 3)) paint_level_make(frame, row, column & 3);
        int32_t index = 0;
        for (; recipe->grain && index + 4 <= count; index += 4) {   /* four lanes a step: each reads its own quarter */
            out[index] = PAINT_LEVEL_PIXEL(0);
            out[index + 1] = PAINT_LEVEL_PIXEL(1);
            out[index + 2] = PAINT_LEVEL_PIXEL(2);
            out[index + 3] = PAINT_LEVEL_PIXEL(3);
        }
        for (; recipe->grain && index < count; index++, across += PAINT_HASH_FIRST)
            out[index] = frame->level[(index & 3) * 32 + (int32_t) paint_grain_level(across ^ second)];
        for (; index < count; index++) out[index] = frame->level[(index & 3) * 32];
        for (int32_t done = 0; recipe->mark && done < count; done += PAINT_CHUNK) {
            int32_t length = count - done < PAINT_CHUNK ? count - done : PAINT_CHUNK;
            paint_mark_chunk(frame, column + done, row, length, mark);
            for (int32_t index = 0; index < length; index++)
                if (mark[index]) out[done + index] = paint_ink_over(frame, out[done + index], mark[index]);
        }
        return;
    }
    paint_round_row(frame, row, round_by);
    for (int32_t done = 0; done < count; done += PAINT_CHUNK) {
        int32_t length = count - done < PAINT_CHUNK ? count - done : PAINT_CHUNK, at = column + done;
        paint_ramp_chunk(frame, at, row, length, ramp);
        if (recipe->mark) paint_mark_chunk(frame, at, row, length, mark);
#if PAINT_WITH_INKS
        for (int32_t index = 0; inks && index < length; index++)
            out[done + index] = paint_pixel_inks(frame, at + index, row, recipe->ramp ? ramp[index] : 0, recipe->mark ? mark[index] : 0,
                                                 (across + (uint32_t) index * PAINT_HASH_FIRST) ^ second);
        if (inks) {
            across += (uint32_t) length * PAINT_HASH_FIRST;
            continue;
        }
#endif
        for (int32_t index = 0; index < length; index++, across += PAINT_HASH_FIRST) {
            int32_t parameter = ramp[index], alpha = recipe->mark ? mark[index] : 0;
            int32_t red, green, blue, noise = recipe->grain ? paint_noise(frame, (int32_t) paint_grain_level(across ^ second)) : 0;
            int32_t by = round_by[(at + index) & 3];
            paint_ramp(frame, parameter, &red, &green, &blue);
            uint16_t colour = paint_pack(frame, red + noise + by, green + 2 * noise + by, blue + noise + by);
            out[done + index] = alpha ? paint_ink_over(frame, colour, alpha) : colour;
        }
    }
}
