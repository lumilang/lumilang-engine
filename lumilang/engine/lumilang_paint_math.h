#pragma once
/* A procedural fill's pixels: a colour as a function of the place inside the node's box and of the node's keys alone, in
 * 32-bit integers and LVGL-free, so a band, a clip stripe or a whole draw give the same pixels. @req UI-134 */
#include <assert.h>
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
#ifndef PAINT_WITH_RADIAL
#define PAINT_WITH_RADIAL 1    /* the radial ramp */
#endif
#ifndef PAINT_WITH_GRAIN
#define PAINT_WITH_GRAIN 1     /* grain: a share of the pixels in the other colour */
#endif
#ifndef PAINT_WITH_GLOW
#define PAINT_WITH_GLOW 1      /* a glow's coverage, fading out from its place */
#endif
#ifndef PAINT_WITH_DITHER
#define PAINT_WITH_DITHER 1    /* `fill-dither`: a ramp rounded by the ordered matrix */
#endif
#ifndef PAINT_WITH_VIA
#define PAINT_WITH_VIA 1       /* a middle stop */
#endif
/* A field read where its kind is built, else 0, so the code behind it folds away (UI-208); the read itself where it is. */
#if PAINT_WITH_GRAIN
#define PAINT_GRAIN(grain) (grain)
#else
#define PAINT_GRAIN(grain) 0
#endif
#if PAINT_WITH_GLOW
#define PAINT_GLOW(glow) (glow)
#else
#define PAINT_GLOW(glow) 0
#endif
#ifndef PAINT_PACKED_PAIRS
#define PAINT_PACKED_PAIRS 0   /* a radial grain row's inside pairs summed in packed fields (a grain of at most 3 %); off until its flash is ruled */
#endif
#define PAINT_NEEDS_TURN (PAINT_WITH_CONIC || PAINT_WITH_SPOKES)
#define PAINT_NEEDS_TRACK (PAINT_WITH_LINES || PAINT_WITH_STREAKS || PAINT_WITH_RINGS || PAINT_WITH_SPOKES)
#define PAINT_WITH_MARKS (PAINT_NEEDS_TRACK || PAINT_WITH_DOTS)
#if PAINT_WITH_MARKS
#define PAINT_MARK(recipe) ((recipe)->mark)
#else
#define PAINT_MARK(recipe) 0
#endif
#if PAINT_WITH_DITHER
#define PAINT_DITHERED(recipe) ((recipe)->flags & PAINT_DITHER)
#else
#define PAINT_DITHERED(recipe) 0
#endif
#define PAINT_VIA(recipe) (PAINT_WITH_VIA && (recipe)->stops > 2)
/* Rows whose colour moves along them other than a plain ramp across (paint_moving_row()); without, every such row is paint_linear_row()'s. */
#define PAINT_MOVES (PAINT_WITH_GRAIN || PAINT_WITH_INKS || PAINT_WITH_RADIAL || PAINT_WITH_CONIC)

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
    int32_t level_key;                /* what `level` holds, paint_level_key(); PAINT_LEVEL_NONE nothing yet, PAINT_LEVEL_OFF never */
    uint16_t level[32 * 4];           /* a row of one colour: its pixel at level[grain level * 4 + column % 4] */
    uint8_t *grain_plane;             /* the grain's noise plane of this draw (paint_grain_open), NULL without one: the entries are computed */
    uint16_t *grain_tails;            /* the plane as the colours of the row's table (a slot's colour), NULL where no row is made of them */
    uint32_t grain_mask;              /* the plane's entries less one */
    uint8_t grain_bits;               /* the plane has 1 << grain_bits entries: the box's width held to 9..11 bits */
    bool tails_fresh;                 /* grain_tails holds the colours of the table now in the frame */
    void *radial;                     /* a radial ramp's table of this draw (paint_radial_open), NULL without one */
    int32_t radial_lo, radial_n;      /* the table's roots: radial_lo .. radial_lo + radial_n - 1, the last `reach` when any pixel passes it */
    int32_t radial_phase;             /* no grain: the row phase (row & 3) the table's colours are made for, -1 none */
#if PAINT_PACKED_PAIRS
    bool radial_packed;               /* the table also holds the packed fractions of its roots */
#endif
    bool linear_row;                  /* a ramp across with no grain or ink: paint_linear_row's, not the chunked row's */
    int32_t radial_box[4];            /* the box columns and rows the table was sized for: x1, y1, x2, y2 */
    bool vector_rows;                 /* esp32s3: this draw's covered rows take the PIE body; its row buffer has room to place them */
} paint_frame_t;
#define PAINT_LEVEL_NONE (-1)
#define PAINT_LEVEL_OFF (-2)
/* A draw's rows narrower than this paint pixel by pixel: the level table (up to 128 pixels, a row of a ramp down or 4 a
 * band of a flat fill) costs more than it saves. */
#define PAINT_LEVEL_MIN 64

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

/* paint_hash_end(key) >> 24, the byte of a two-ink glass's grain (a threshold between the inks, so all eight bits count): the end's
 * last mixing moves no bit above the 20th, so it is left out. Every other grain is the plane's. */
static inline __attribute__((always_inline)) uint32_t paint_noise_byte(uint32_t key)
{
    key ^= key >> 15;
    return key * 0x2c1b3c6dU >> 24;
}

/* The grain's noise: a pixel's level is entry `column + its row's shift` of a plane of 1 << grain_bits slots (level << 2 | column phase), a
 * function of its place and the seed alone, so a band, a stripe or a whole draw give the same pixels. Each column phase permutes the
 * levels, so every phase holds every level equally. A draw keeps the plane in its scratch or computes the entries it reads; a plane as
 * wide as the box never repeats within a row. */
#define PAINT_GRAIN_BITS_MIN 9
#define PAINT_GRAIN_BITS_MAX 11

/* The hash of a row and the seed: the row's shift into the plane, or, on the rows below zero that no pixel has, a column phase's key. */
static __attribute__((noinline)) uint32_t paint_grain_hash(int32_t seed, int32_t row) { return paint_hash_end(paint_hash_second(row, seed)); }

/* The plane's size: the least power of two holding the box's width, within bits 9..11. */
static void paint_grain_size(paint_frame_t *frame)
{
    uint32_t bits = PAINT_GRAIN_BITS_MIN;
    while (bits < PAINT_GRAIN_BITS_MAX && (1 << bits) < frame->width) bits++;
    frame->grain_bits = (uint8_t) bits;
    frame->grain_mask = (1u << bits) - 1u;
}

/* Level (0..31) of position `position` in a phase's permutation of `width` bits (7..9): three rounds of xor-shift and an odd multiply
 * (`odd`) held to `width` bits, each a bijection, the level its top five bits. */
static inline __attribute__((always_inline)) uint32_t paint_grain_level(const uint32_t *odd, uint32_t position, uint32_t width)
{
    const uint32_t mask = (1u << width) - 1u;
    position ^= position >> 4;
    position = position * odd[0] & mask;
    position ^= position >> 3;
    position = position * odd[1] & mask;
    position ^= position >> 2;
    position = position * odd[2] & mask;
    return position >> (width - 5);
}

/* Row `row`'s shift into the plane: a multiple of four, from the row and the seed. */
static inline uint32_t paint_grain_shift(const paint_frame_t *frame, int32_t row)
{
    return (paint_grain_hash(frame->recipe->seed, row) >> (32 - frame->grain_bits)) & ~3u;
}

/* The slots of `count` plane entries from entry `first` (wrapping), into `slots`: the plane is the slots of its entries from 0, a draw that
 * has no plane computes the few entries a chunk of pixels reads. Each column phase has its own permutation of the levels, keyed by the seed. */
/* @cost O(count) per call; count <= 2048, the plane's own, and four hashes */
static void paint_grain_slots(const paint_frame_t *frame, uint32_t first, uint32_t count, uint8_t *__restrict slots)
{
    const uint32_t mask = frame->grain_mask, width = frame->grain_bits - 2u;
    for (uint32_t phase = 0; phase < 4; phase++) {   /* a phase at a time: its multipliers are made once */
        const uint32_t key = paint_grain_hash(frame->recipe->seed, -1 - (int32_t) phase), odd[3] = { key | 1u, (key >> 11) | 1u, (key >> 21) | 1u };
        for (uint32_t index = (phase - first) & 3u; index < count; index += 4)
            slots[index] = (uint8_t) (paint_grain_level(odd, ((first + index) & mask) >> 2, width) << 2 | phase);
    }
}

/* Whether a draw of `pixels` pixels makes the plane: a grain that is not a two-ink glass's, and as many pixels as the plane has entries. */
static inline bool paint_grain_wanted(const paint_frame_t *frame, int32_t pixels)
{
    return PAINT_GRAIN(frame->recipe->grain) && !(PAINT_WITH_INKS && (frame->recipe->flags & PAINT_INKS)) && pixels >= (1 << frame->grain_bits);
}

/* The block the plane takes: its entries, and with `tails` the colours of them, two bytes an entry, after. */
static inline size_t paint_grain_bytes(const paint_frame_t *frame, bool tails) { return (size_t) (tails ? 3u : 1u) << frame->grain_bits; }

/* Takes `block` (paint_grain_bytes) as the plane of this draw, and makes it. */
static inline void paint_grain_open(paint_frame_t *frame, void *block, bool tails)
{
    frame->grain_plane = block;
    frame->grain_tails = tails ? (uint16_t *) (frame->grain_plane + (1u << frame->grain_bits)) : NULL;
    frame->tails_fresh = false;
    paint_grain_slots(frame, 0, 1u << frame->grain_bits, frame->grain_plane);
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

#if PAINT_WITH_MARKS
/* What a mark reads of the frame: its period, width, stray, dot, alpha and edge. */
static void paint_frame_marks(paint_frame_t *frame, const paint_recipe_t *recipe)
{
    frame->period = recipe->mark == PAINT_MARK_SPOKES ? PAINT_ANGLE_TURN : recipe->pitch;
    frame->mark_width = frame->period * recipe->level / 100;
    if (frame->mark_width < 1) frame->mark_width = 1;
    frame->offset_max = frame->period * recipe->jitter / 100;
    frame->dot_radius2 = (recipe->pitch * recipe->pitch * recipe->level * 834) >> 16;
    frame->ink_alpha = lumim_percent_opa(recipe->alpha);
    frame->streak_gain = recipe->level * recipe->alpha * 256 / 10000;
    frame->level16 = (recipe->level * 16 + 50) / 100;
    frame->blur_soft = recipe->blur ? (frame->period * recipe->blur) / 200 : 0;
    if (recipe->blur && frame->blur_soft < 1) frame->blur_soft = 1;
}
#endif

/* How the frame's rows are made: rows of one colour (the level table), a ramp across (its own row), a radial ramp from the
 * draw's table (none yet: paint_radial_open), else the chunked row. */
static void paint_frame_rows(paint_frame_t *frame, const paint_recipe_t *recipe)
{
    const bool plain = !(PAINT_WITH_INKS && (recipe->flags & PAINT_INKS));
#if LUMILANG_TEST_COUNTERS   /* host builds: paint_row() and paint_phases() fold to rows of one colour or a ramp across */
    assert(PAINT_MOVES || recipe->ramp <= PAINT_RAMP_LINEAR_Y);
#endif
    frame->radial = NULL;
    frame->radial_n = 0;
    frame->radial_phase = -1;
    frame->linear_row = recipe->ramp == PAINT_RAMP_LINEAR_X && !PAINT_GRAIN(recipe->grain) && plain;
    frame->level_key = (recipe->ramp == PAINT_RAMP_FLAT || recipe->ramp == PAINT_RAMP_LINEAR_Y) && plain ? PAINT_LEVEL_NONE : PAINT_LEVEL_OFF;   /* rows of one colour */
}

static void paint_frame_make(paint_frame_t *frame, const paint_recipe_t *recipe, const uint16_t stop[3], uint16_t ink, int32_t width,
                             int32_t height)
{
    int32_t shorter = width < height ? width : height;
    frame->recipe = recipe;
    frame->width = width;
    frame->height = height;
    frame->ink = ink;
    frame->colour[0] = stop[0];
    frame->colour[1] = PAINT_VIA(recipe) ? stop[1] : stop[2];
    frame->colour[2] = stop[2];
    frame->place[0] = 0;
    frame->place[1] = PAINT_VIA(recipe) ? recipe->via_at * PAINT_PARAMETER_MAX / 100 : PAINT_PARAMETER_MAX;
    frame->place[2] = PAINT_PARAMETER_MAX;
    frame->inverse[0] = (4096 << 14) / frame->place[1];
    frame->inverse[1] = PAINT_VIA(recipe) ? (4096 << 14) / (PAINT_PARAMETER_MAX - frame->place[1]) : 0;
    frame->step_x = width > 1 ? (PAINT_PARAMETER_MAX << 12) / (width - 1) : 0;
    frame->step_y = recipe->ramp == PAINT_RAMP_LINEAR_Y && height > 1 ? (PAINT_PARAMETER_MAX << 12) / (height - 1) : 0;   /* 0: flat */
    if (PAINT_WITH_RADIAL) {   /* read by the radial ramp alone */
        frame->reach = shorter > 2 ? shorter - 1 : 1;
        frame->step_r = (PAINT_PARAMETER_MAX << 12) / frame->reach;
    }
#if PAINT_WITH_MARKS
    paint_frame_marks(frame, recipe);
#endif
    for (int32_t segment = 0; segment < 2; segment++) {
        uint16_t near_colour = frame->colour[segment], far_colour = frame->colour[segment + 1];
        frame->base[segment][0] = (near_colour >> 11) << 8;
        frame->base[segment][1] = ((near_colour >> 5) & 63) << 8;
        frame->base[segment][2] = (near_colour & 31) << 8;
        frame->gain[segment][0] = (far_colour >> 11) - (near_colour >> 11);
        frame->gain[segment][1] = ((far_colour >> 5) & 63) - ((near_colour >> 5) & 63);
        frame->gain[segment][2] = (far_colour & 31) - (near_colour & 31);
    }
    frame->grain_gain = PAINT_GRAIN(recipe->grain) * 11;
    frame->grain_plane = NULL;
    frame->grain_tails = NULL;
    frame->tails_fresh = false;
    if (PAINT_GRAIN(recipe->grain)) paint_grain_size(frame);
    paint_frame_rows(frame, recipe);
}

/* A helper a pixel's loop calls: always inlined, so -Os keeps no call a pixel. */
#define PAINT_PIXEL_PART static inline __attribute__((always_inline))

/* The ramp's colour at parameter `parameter` (0..PAINT_PARAMETER_MAX), each channel in 5-6-5 units with eight fraction
 * bits; past the middle stop's place the far segment, which two stops never reach (their place[1] is the maximum). */
PAINT_PIXEL_PART void paint_ramp(const paint_frame_t *frame, int32_t parameter, int32_t *red, int32_t *green, int32_t *blue)
{
    int32_t segment = PAINT_WITH_VIA && parameter > frame->place[1];   /* two stops: place[1] is the maximum, never passed */
    int32_t mix = ((parameter - frame->place[segment]) * frame->inverse[segment]) >> 14;   /* 0..4096 */
    mix = mix < 0 ? 0 : mix > 4096 ? 4096 : mix;
    *red = frame->base[segment][0] + (frame->gain[segment][0] * mix >> 4);
    *green = frame->base[segment][1] + (frame->gain[segment][1] * mix >> 4);
    *blue = frame->base[segment][2] + (frame->gain[segment][2] * mix >> 4);
}

/* A ramp down's parameter on row `row`, one along the row; 0 on a flat fill. */
PAINT_PIXEL_PART int32_t paint_down_parameter(const paint_frame_t *frame, int32_t row) { return (row * frame->step_y) >> 12; }

/* The parameter of `count` pixels from box column `column` on row `row`, into `out`: a linear ramp's. */
static void paint_linear_run(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, int32_t *out)
{
    if (frame->recipe->ramp == PAINT_RAMP_LINEAR_Y) {
        int32_t parameter = paint_down_parameter(frame, row);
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
 * (1 - q)^2 of q, the squared distance in the ellipse inscribed in the box from its focus (`at` percent down).
 * `glow` percent fades out by the ellipse, the rest fills the box. Half pixels, q in 1/2^30 stepped by its exact
 * second difference, so any start column agrees; 255 with no glow. `*from` .. `*to` is the ellipse's columns
 * where the margin is 0 (`glow` 100), the only ones written; else all. */
/* @cost O(count) per call; count <= 800, two divisions a row and none a pixel */
static void paint_glow_row(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint8_t *out, int32_t *from,
                           int32_t *to)
{
    const int32_t glow = frame->recipe->light.glow, height = frame->height, width = frame->width;
    *from = 0;
    *to = count;
    if (!glow) {
        memset(out, 255, (size_t) count);
        return;
    }
    const int32_t focus = (2 * height * (frame->recipe->light.at ? frame->recipe->light.at : 50) + 50) / 100;
    const int32_t down = 2 * row + 1 - focus;
    const uint32_t reach = (uint32_t) (down < 0 ? focus : 2 * height - focus);   /* >= 1: a row lies inside its box */
    const uint32_t wide = (1u << 30) / ((uint32_t) width * (uint32_t) width);
    const uint32_t vertical = (uint32_t) down * (uint32_t) down * ((1u << 30) / (reach * reach));
    const uint8_t outside = (uint8_t) (255 - 255 * glow / 100);   /* the coverage where the ellipse is not */
    /* the columns with distance < 1 << 30: |2 c - (width - 1)| squared times `wide` stays under what the row leaves */
    int32_t first = 0, last = -1;   /* box columns, inclusive */
    if (vertical < 1u << 30 && wide) {
        const int32_t half = (int32_t) lumim_isqrt(((1u << 30) - vertical - 1) / wide);
        first = (width - half) >> 1;   /* ceil((width - 1 - half) / 2) */
        last = (width - 1 + half) >> 1;
    }
    int32_t start = first - column, stop = last + 1 - column;   /* this call's indexes */
    start = start < 0 ? 0 : start > count ? count : start;
    stop = stop < start ? start : stop > count ? count : stop;
    if (outside) {   /* the margin is a coverage of its own: written, and the caller's span stays whole */
        memset(out, outside, (size_t) start);
        memset(out + stop, outside, (size_t) (count - stop));
    } else {
        *from = start;
        *to = stop;
    }
    const int32_t across = 2 * (column + start) - (width - 1);
    uint32_t distance = vertical + (uint32_t) across * (uint32_t) across * wide;
    uint32_t step = (uint32_t) (4 * across + 4) * wide;   /* to the next column; wraps as the exact difference does */
    for (int32_t index = start; index < stop; index++, distance += step, step += 8 * wide) {
        const int32_t inside = 4096 - (int32_t) (distance >> 18);
        int32_t soft = (inside * inside + 32768) >> 16;
        soft = soft > 255 ? 255 : soft;
        out[index] = (uint8_t) (glow == 100 ? soft : 255 - (255 - soft) * glow / 100);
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
/* The pixel of a two-ink glass: the ramp and the grain (`noise`, its byte) are thresholds between the inks; a mark is
 * one over it (paint_mark_over()). */
static uint16_t paint_pixel_inks(const paint_frame_t *frame, int32_t column, int32_t row, int32_t parameter, int32_t noise)
{
    const paint_recipe_t *recipe = frame->recipe;
    const int32_t threshold = PAINT_BAYER[(row & 3) * 4 + (column & 3)];
    bool speckle = PAINT_GRAIN(recipe->grain) && noise * 100 < PAINT_GRAIN(recipe->grain) * 256;   /* the other ink, G % of the pixels */
    bool far_ink = recipe->ramp != PAINT_RAMP_FLAT && parameter > threshold * 256 + 128;
    uint16_t colour = (far_ink != speckle) ? frame->colour[recipe->stops > 2 ? 2 : 1] : frame->colour[0];
    if (recipe->ramp == PAINT_RAMP_FLAT && speckle) colour = frame->ink;
    return colour;
}
#endif

/* The 5-6-5 pixel of channels with the grain and the rounding added (5-6-5 levels, eight fraction bits), held to range. */
PAINT_PIXEL_PART uint16_t paint_pack(int32_t red, int32_t green, int32_t blue)
{
    red >>= 8;
    green >>= 8;
    blue >>= 8;
    if ((uint32_t) red > 31) red = red < 0 ? 0 : 31;   /* one unsigned test a channel: below 0 is as far out as above */
    if ((uint32_t) green > 63) green = green < 0 ? 0 : 63;
    if ((uint32_t) blue > 31) blue = blue < 0 ? 0 : 31;
    return (uint16_t) (red << 11 | green << 5 | blue);
}

/* The grain's offset at its level `noise` (0..31) in 5-6-5 levels with eight fraction bits; green moves twice as far. */
PAINT_PIXEL_PART int32_t paint_noise(const paint_frame_t *frame, int32_t noise) { return (noise - 16) * frame->grain_gain >> 2; }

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
#if PAINT_WITH_RADIAL
    case PAINT_RAMP_RADIAL:
        paint_radius_run(frame, at, row, length, ramp, true);
        break;
#endif
#if PAINT_WITH_CONIC
    case PAINT_RAMP_CONIC:
        paint_angle_run(frame, at, row, length, ramp);
        for (int32_t index = 0; index < length; index++) ramp[index] <<= 2;
        break;
#endif
    default: memset(ramp, 0, (size_t) length * sizeof *ramp); break;   /* flat */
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


/* `length` pixels from box column `at` of row `row`, not two inks: each one's ramp parameter and grain level (`noise`, 0..31;
 * none without grain) in 5-6-5, rounded by the row's ordered threshold at its column's phase;
 * the ramp's colour held while the parameter stays. The one copy of a pixel's arithmetic: the rows whose colour moves
 * along them and the level table (one parameter throughout) both call it. */
/* @cost O(length) per call; length <= PAINT_CHUNK */
static __attribute__((noinline)) void paint_pixels(const paint_frame_t *frame, int32_t at, int32_t row, int32_t length,
                                                   const int32_t *ramp, const uint8_t *noise, uint16_t *out)
{
    int32_t round_by[4];   /* the threshold's 1/32 steps of a level, centred, or a half undithered */
    for (int32_t phase = 0; phase < 4; phase++)
        round_by[phase] = PAINT_DITHERED(frame->recipe) ? PAINT_BAYER[(row & 3) * 4 + phase] * 16 + 8 : 128;
    int32_t red = 0, green = 0, blue = 0, held = -1;   /* the ramp's colour at parameter `held` */
    for (int32_t index = 0; index < length; index++) {
        int32_t shift = paint_noise(frame, noise[index]), by = round_by[(at + index) & 3];
        if (ramp[index] != held) paint_ramp(frame, held = ramp[index], &red, &green, &blue);
        out[index] = paint_pack(red + shift + by, green + 2 * shift + by, blue + shift + by);
    }
}

/* `count` pixels at `out` from a colour for each column phase (`four`, the first pixel's column mod 4 `phase`), two a store
 * where the address allows it; the row of a flat fill or a ramp down, which is four colours repeating. */
typedef uint32_t __attribute__((may_alias)) paint_pair_t;

/* @cost O(count) per call; count <= 800 */
static void paint_fill_phases(uint16_t *out, int32_t count, int32_t phase, const uint16_t *four)
{
    if (count > 0 && ((uintptr_t) out & 2)) { *out++ = four[phase++ & 3]; count--; }   /* a 32-bit store needs a 4-byte address */
    const uint32_t even = four[phase & 3] | (uint32_t) four[(phase + 1) & 3] << 16, odd = four[(phase + 2) & 3] | (uint32_t) four[(phase + 3) & 3] << 16;
    paint_pair_t *pair = (paint_pair_t *) out;
    int32_t quads = count >> 2;   /* four pixels each: two stores */
    for (; quads >= 4; quads -= 4, pair += 8) {   /* sixteen pixels a pass: the loop's own instructions are a third of a store loop's */
        pair[0] = even; pair[1] = odd; pair[2] = even; pair[3] = odd;
        pair[4] = even; pair[5] = odd; pair[6] = even; pair[7] = odd;
    }
    for (; quads > 0; quads--, pair += 2) { pair[0] = even; pair[1] = odd; }
    for (int32_t index = count & ~3; index < count; index++) out[index] = four[(phase + index) & 3];
}

/* The level table for key `key` on row `row`: every grain level's four column phases through paint_pixels(), so a
 * pixel of a row of one colour is a hash and a lookup. */
/* @cost O(1) per row; 32 calls of 4 pixels with grain, 1 without */
static __attribute__((noinline)) void paint_level_make(paint_frame_t *frame, int32_t row, int32_t key)
{
    const int32_t ramp[4] = { key >> 2, key >> 2, key >> 2, key >> 2 };
    for (uint32_t level = 0; level < (PAINT_GRAIN(frame->recipe->grain) ? 32u : 1u); level++) {
        const uint32_t noise = level * 0x01010101u;   /* the level at each phase */
        paint_pixels(frame, 0, row, 4, ramp, (const uint8_t *) &noise, frame->level + level * 4);
    }
    frame->level_key = key;
    frame->tails_fresh = false;
}

/* The level table of row `row`'s key (the ramp's parameter times 4 and the row's phase, the two its pixels depend on),
 * made when it holds another's. */
/* @cost O(1) per row */
static inline const uint16_t *paint_level_table(paint_frame_t *frame, int32_t row)
{
    const int32_t key = paint_down_parameter(frame, row) << 2 | (row & 3);   /* a flat fill's down step is 0 */
    if (key != frame->level_key) paint_level_make(frame, row, key);
    return frame->level;
}

/* The row's four colours, one for each column phase, when it is a row of one colour without grain (a flat fill or a ramp
 * down, not two inks): the level table, or `one` for a flat fill that has no mark. NULL when the colour moves along the
 * row or the grain moves it. The mark, if any, goes over it. */
/* @cost O(1) per row */
static const uint16_t *paint_phases(paint_frame_t *frame, int32_t row, uint16_t *one)
{
    const paint_recipe_t *recipe = frame->recipe;
    if (PAINT_GRAIN(recipe->grain)) return NULL;
    if (!recipe->ramp && !PAINT_MARK(recipe)) {   /* flat: every pixel is the near stop */
        one[0] = one[1] = one[2] = one[3] = frame->colour[0];
        return one;
    }
    if (recipe->ramp == PAINT_RAMP_LINEAR_Y && !PAINT_MARK(recipe) && !PAINT_DITHERED(recipe) && !(recipe->flags & PAINT_INKS)) {   /* a plain ramp down: one colour a row, no table */
        int32_t red, green, blue;
        paint_ramp(frame, paint_down_parameter(frame, row), &red, &green, &blue);
        one[0] = one[1] = one[2] = one[3] = paint_pack(red + 128, green + 128, blue + 128);
        return one;
    }
    return !(PAINT_WITH_DITHER || PAINT_WITH_MARKS) || frame->level_key == PAINT_LEVEL_OFF ? NULL : paint_level_table(frame, row);
}

/* `count` pixels from `from` to `out`, a word at a time where the addresses allow it: the destination is made whole first, then the source
 * is read as words, or as halfwords packed two a word when it lies half a word off. */
/* @cost O(count) per call; count <= 800 */
static void paint_copy_pixels(uint16_t *out, const uint16_t *from, int32_t count)
{
    if (count > 0 && ((uintptr_t) out & 2)) { *out++ = *from++; count--; }
    paint_pair_t *pair = (paint_pair_t *) out;
    if (!((uintptr_t) from & 2)) {
        const paint_pair_t *words = (const paint_pair_t *) from;
        for (; count >= 8; count -= 8, pair += 4, words += 4) { pair[0] = words[0]; pair[1] = words[1]; pair[2] = words[2]; pair[3] = words[3]; }
        for (; count >= 2; count -= 2) *pair++ = *words++;
        from = (const uint16_t *) words;
    } else {
        for (; count >= 2; count -= 2, from += 2) *pair++ = from[0] | (uint32_t) from[1] << 16;
    }
    if (count > 0) *(uint16_t *) pair = *from;
}

/* `count` pixels of a row from box column `column` whose shift into the plane is `shift`, the colours of the plane's slots in `table`: a copy of the
 * grain's tails, made from the plane now when they hold another table's. */
/* @cost O(count) per call, the plane's entries when it is made; count <= 800, entries <= 2048, four makes a draw */
static void paint_tails_row(paint_frame_t *frame, const uint16_t *table, uint32_t shift, int32_t column, int32_t count, uint16_t *out)
{
    const uint32_t entries = frame->grain_mask + 1u;
    if (!frame->tails_fresh) {
        const uint8_t *plane = frame->grain_plane;
        uint16_t *tails = frame->grain_tails;
        for (uint32_t index = 0; index < entries; index++) tails[index] = table[plane[index]];
        frame->tails_fresh = true;
    }
    uint32_t at = ((uint32_t) column + shift) & frame->grain_mask;
    while (count > 0) {   /* the plane wraps: a row of it is a run or two */
        const int32_t run = count < (int32_t) (entries - at) ? count : (int32_t) (entries - at);
        paint_copy_pixels(out, frame->grain_tails + at, run);
        out += run;
        count -= run;
        at = 0;
    }
}

/* `count` pixels of row `row` from column `column` where the rows' colour is one along them but the grain moves it (not two inks), and the
 * plane is made: a flat fill's row is a copy of its tails (the level table's colours at the plane's slots), a ramp down's a lookup a pixel,
 * its table changing with the row. */
/* @cost O(count) per call; count <= 800, the table O(1) */
static void paint_level_row(paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint16_t *out)
{
    const uint16_t *level = paint_level_table(frame, row);
    const uint32_t shift = paint_grain_shift(frame, row);
    if (frame->grain_tails) {
        paint_tails_row(frame, level, shift, column, count, out);
        return;
    }
    for (int32_t index = 0; index < count; index++) out[index] = level[frame->grain_plane[((uint32_t) (column + index) + shift) & frame->grain_mask]];
}

/* The grain levels (0..31) of `length` pixels from box column `at`, the row's shift being `shift`: the plane's, or its entries computed. */
/* @cost O(length) per call; length <= PAINT_CHUNK */
static void paint_grain_levels(const paint_frame_t *frame, int32_t at, uint32_t shift, int32_t length, uint8_t *levels)
{
    const uint32_t first = (uint32_t) at + shift;
    if (frame->grain_plane) {
        for (int32_t index = 0; index < length; index++) levels[index] = frame->grain_plane[(first + (uint32_t) index) & frame->grain_mask] >> 2;
        return;
    }
    paint_grain_slots(frame, first, (uint32_t) length, levels);
    for (int32_t index = 0; index < length; index++) levels[index] >>= 2;
}

/* `count` pixels of row `row` from column `column` whose colour moves along it, or of two inks: by chunks, the ramp's
 * parameters and the grain (the plane's levels, or on two inks each pixel's hashed byte), then paint_pixels() or the inks' thresholds. */
/* @cost O(count) per call; count <= 800 */
static void paint_moving_row(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint16_t *out)
{
    int32_t ramp[PAINT_CHUNK];
    uint8_t noise[PAINT_CHUNK];
    const bool inks = PAINT_WITH_INKS && (frame->recipe->flags & PAINT_INKS);
    uint32_t across = (uint32_t) column * PAINT_HASH_FIRST, second = paint_hash_second(row, frame->recipe->seed);
    const uint32_t shift = PAINT_GRAIN(frame->recipe->grain) && !inks ? paint_grain_shift(frame, row) : 0;
    for (int32_t done = 0; done < count; done += PAINT_CHUNK) {
        int32_t length = count - done < PAINT_CHUNK ? count - done : PAINT_CHUNK, at = column + done;
        paint_ramp_chunk(frame, at, row, length, ramp);
        if (!PAINT_GRAIN(frame->recipe->grain)) memset(noise, 0, sizeof noise);   /* a whole chunk: a fixed size, for -O2's range analysis */
        else if (!inks) paint_grain_levels(frame, at, shift, length, noise);
        for (int32_t index = 0; inks && PAINT_GRAIN(frame->recipe->grain) && index < length; index++, across += PAINT_HASH_FIRST)
            noise[index] = (uint8_t) paint_noise_byte(across ^ second);
#if PAINT_WITH_INKS
        for (int32_t index = 0; inks && index < length; index++)
            out[done + index] = paint_pixel_inks(frame, at + index, row, ramp[index], noise[index]);
        if (inks) continue;
#endif
        paint_pixels(frame, at, row, length, ramp, noise, out + done);
    }
}

#if PAINT_WITH_MARKS
/* The mark over `count` pixels of row `row` from column `column`, by chunks: its ink at its alpha, or on two inks the
 * ink where the alpha passes the ordered threshold. */
/* @cost O(count) per call; count <= 800 */
static void paint_mark_row(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint16_t *out)
{
    uint8_t mark[PAINT_CHUNK];
    const bool inks = PAINT_WITH_INKS && (frame->recipe->flags & PAINT_INKS);
    for (int32_t done = 0; done < count; done += PAINT_CHUNK) {
        int32_t length = count - done < PAINT_CHUNK ? count - done : PAINT_CHUNK, at = column + done;
        paint_mark_chunk(frame, at, row, length, mark);
        for (int32_t index = 0; index < length; index++) {
            uint16_t *pixel = out + done + index;
            if (!mark[index]) continue;
            if (!inks) *pixel = paint_ink_over(frame, *pixel, mark[index]);
            else if (mark[index] > PAINT_BAYER[(row & 3) * 4 + ((at + index) & 3)] * 16 + 8) *pixel = frame->ink;
        }
    }
}
#endif

/* A pixel of a ramp's channels (5-6-5 units, eight fraction bits, 0 up to the channel's maximum) rounded by the threshold `by`
 * (under 256), exactly paint_pack's: the threshold carries into the level or it does not, so nothing is clamped. */
PAINT_PIXEL_PART uint16_t paint_carry(int32_t red, int32_t green, int32_t blue, int32_t by)
{
    return (uint16_t) (((red >> 8) + (((red & 255) + by) >> 8)) << 11 | ((green >> 8) + (((green & 255) + by) >> 8)) << 5 | ((blue >> 8) + (((blue & 255) + by) >> 8)));
}

/* A horizontal ramp's row with no grain or ink: the ramp's colour held while its parameter stays, each pixel rounded by its
 * column's threshold. The same pixels as paint_moving_row's, without its chunk arrays. */
/* @cost O(count) per call; count <= 800 */
static void paint_linear_row(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint16_t *out)
{
    int32_t round_by[4], red = 0, green = 0, blue = 0, held = -1;
    for (int32_t phase = 0; phase < 4; phase++)
        round_by[phase] = PAINT_DITHERED(frame->recipe) ? PAINT_BAYER[(row & 3) * 4 + phase] * 16 + 8 : 128;
    for (int32_t index = 0; index < count; index++) {
        const int32_t parameter = ((column + index) * frame->step_x) >> 12;
        if (parameter != held) paint_ramp(frame, held = parameter, &red, &green, &blue);
        out[index] = paint_carry(red, green, blue, round_by[(column + index) & 3]);
    }
}

/* The four rows a horizontal ramp repeats on (a row's phase, row & 3: `rows` holds phase p's `count` pixels at rows[p * count]),
 * made in one sweep: each column's ramp colour once, then its four roundings. Rows of the same phase are the same pixels. Out of
 * line: inside paint_draw_in()'s row loop it lacked registers (kernel_linear_x's first draw 3 % slower on the host); unused for a
 * unit that includes this header without drawing ramps (lumilang/test_glow_soft.py's kernel). */
/* @cost O(count) per call; count <= 800 */
static __attribute__((noinline, unused)) void paint_linear_rows(const paint_frame_t *frame, int32_t column, int32_t count, uint16_t *rows)
{
    int32_t round_by[16], red = 0, green = 0, blue = 0, held = -1;
    for (int32_t slot = 0; slot < 16; slot++) round_by[slot] = PAINT_DITHERED(frame->recipe) ? PAINT_BAYER[slot] * 16 + 8 : 128;
    for (int32_t index = 0; index < count; index++) {
        const int32_t parameter = ((column + index) * frame->step_x) >> 12, phase = (column + index) & 3;
        if (parameter != held) paint_ramp(frame, held = parameter, &red, &green, &blue);
        for (int32_t down = 0; down < 4; down++) rows[down * count + index] = paint_carry(red, green, blue, round_by[down * 4 + phase]);
    }
}

/* A radial ramp's colour is a function of the integer root alone (the half-pixel distance from the centre, held at `reach`),
 * the dither's threshold and the grain: so a draw makes the colours of the roots its clip reaches once and each pixel is a
 * lookup. The table is the draw's own scratch (paint_radial_bytes), nothing static. Past `reach` the colour is constant and the
 * pixels in the row's tails are written without their root. */

/* How near and how far, in half pixels, the places `first`..`last` of an axis `size` long lie from its centre. */
PAINT_PIXEL_PART void paint_radial_axis(int32_t first, int32_t last, int32_t size, int32_t *near, int32_t *far)
{
    const int32_t one = 2 * first - (size - 1), two = 2 * last - (size - 1), one_up = one < 0 ? -one : one, two_up = two < 0 ? -two : two;
    *near = one > 0 ? one : two < 0 ? -two : 0;
    *far = one_up > two_up ? one_up : two_up;
}

/* The roots the clip (box columns x1..x2, rows y1..y2) reaches, capped at `reach`: `*lo` and how many; 0 where a table
 * does not pay for itself against the pixels (no grain: four colours a root for each of the four row phases). */
static inline int32_t paint_radial_roots(const paint_frame_t *frame, int32_t x1, int32_t y1, int32_t x2, int32_t y2, int32_t *lo)
{
    int32_t near_x, far_x, near_y, far_y;
    paint_radial_axis(x1, x2, frame->width, &near_x, &far_x);
    paint_radial_axis(y1, y2, frame->height, &near_y, &far_y);
    int32_t low = (int32_t) lumim_isqrt((uint32_t) (near_x * near_x + near_y * near_y));
    int32_t high = (int32_t) lumim_isqrt((uint32_t) (far_x * far_x + far_y * far_y));
    low = low > frame->reach ? frame->reach : low;
    high = high > frame->reach ? frame->reach : high;
    const int32_t roots = high - low + 1, pixels = (x2 - x1 + 1) * (y2 - y1 + 1);
    *lo = low;
    if (frame->grain_gain > 20 * 11) return 0;   /* the clamp tables are sized for a grain of at most 20 % */
    return pixels >= roots * (PAINT_GRAIN(frame->recipe->grain) ? 2 : 8) ? roots : 0;
}

/* A grain table's words after the channels: the grain's offsets of its 32 levels at each of the four column phases, twice (red and
 * blue; green's), the 128 colours past the ramp's end, and the three channels' clamp tables (levels with a bias of 8). */
#define PAINT_RADIAL_BIAS 8
#define PAINT_RADIAL_LUT_RB 48
#define PAINT_RADIAL_LUT_G 80
#define PAINT_RADIAL_GRAIN_WORDS (128 * 3 + PAINT_RADIAL_LUT_RB * 2 + PAINT_RADIAL_LUT_G)

/* The packed pairs (PAINT_PACKED_PAIRS 1): a radial grain row's inside pairs are summed in three 10-bit fields of one word, the fractions of
 * the root's channels plus the grain's offset, whose carries pick the pixel's change from the root's levels in a table of 64: the same
 * pixels as the plane's pairs while the sum fits a field, a grain of at most 3 %. Past that the draw keeps the plane's pairs. A
 * root's entry holds its fractions, its levels and its clamp class's table (up to PAINT_PACKED_CLASSES a draw). */
#define PAINT_PACKED_GAIN 33
#define PAINT_PACKED_CLASSES 16
typedef struct { uint32_t fractions; uint16_t levels, table; } paint_radial_ent_t;

/* Whether a draw of this frame's radial ramp with grain may use the packed pairs. */
static inline bool paint_packed_fits(const paint_frame_t *frame) { return PAINT_PACKED_PAIRS && PAINT_GRAIN(frame->recipe->grain) && frame->grain_gain <= PAINT_PACKED_GAIN; }

/* The scratch a table of `roots` roots takes: with no grain four 16-bit colours a root, with grain three 16-bit channels a root and
 * the grain's offsets of its 32 levels at each column phase, twice (red and blue; green's) after them, then where the packed pairs may be
 * used the 32-bit noise word of each of the 128 slots, the roots' entries and the clamp classes' tables. */
static inline size_t paint_radial_bytes(const paint_frame_t *frame, int32_t roots)
{
    const size_t plain = (size_t) roots * (PAINT_GRAIN(frame->recipe->grain) ? 6u : 8u) + (PAINT_GRAIN(frame->recipe->grain) ? PAINT_RADIAL_GRAIN_WORDS * 2u : 0u);
    return paint_packed_fits(frame) ? ((plain + 3u) & ~3u) + 128u * 4u + (size_t) roots * sizeof(paint_radial_ent_t) + PAINT_PACKED_CLASSES * 64u * 2u : plain;
}

/* The packed pairs' part of a table: the slots' noise words, then the roots' entries, then the clamp classes' tables. */
static inline uint32_t *paint_packed_words(const paint_frame_t *frame)
{
    return (uint32_t *) ((uint8_t *) frame->radial + (((size_t) frame->radial_n * 6u + PAINT_RADIAL_GRAIN_WORDS * 2u + 3u) & ~3u));
}

/* One root's ramp colour, its channels in 5-6-5 units with eight fraction bits. */
PAINT_PIXEL_PART void paint_radial_ramp(const paint_frame_t *frame, int32_t root, int32_t *red, int32_t *green, int32_t *blue)
{
    paint_ramp(frame, ((root < frame->reach ? root : frame->reach) * frame->step_r) >> 12, red, green, blue);
}

#if PAINT_PACKED_PAIRS
/* One root's entry from its channels: its fractions and levels, and the clamp class it falls in (returned). A class is which of its channels
 * sit at the bottom of their range, one below the top, or at the top: the change a carry makes is held to range there. */
static uint32_t paint_packed_entry(const int16_t *channel, paint_radial_ent_t *entry)
{
    static const int32_t maxima[3] = { 31, 63, 31 };   /* red, green, blue levels */
    uint32_t kind = 0, fractions = 0, levels = 0;
    for (int32_t part = 0; part < 3; part++) {
        const int32_t level = channel[part] >> 8, top = maxima[part];
        kind |= ((level == 0 ? 4u : 0u) | (level >= top ? 0u : level == top - 1 ? 1u : 2u)) << (3 * part);
        fractions |= (uint32_t) (channel[part] & 255) << (part == 0 ? 20 : part == 1 ? 10 : 0);
        levels |= (uint32_t) level << (part == 0 ? 11 : part == 1 ? 5 : 0);
    }
    entry->fractions = fractions;
    entry->levels = (uint16_t) levels;
    return kind;
}

/* The 64 changes of a class: what each combination of the three carries (0..3, one more than the carry) adds to the levels, held to range. */
static void paint_packed_table(uint32_t kind, int16_t *table)
{
    for (int32_t index = 0; index < 64; index++) {
        int32_t change = 0;
        for (int32_t part = 0; part < 3; part++) {
            const uint32_t code = kind >> (3 * part) & 7;
            const int32_t carry = (part == 0 ? index >> 4 : part == 1 ? index >> 2 & 3 : index & 3) - 1, low = code & 4 ? 0 : -1, high = (code & 3) == 0 ? 0 : (code & 3) == 1 ? 1 : 2;
            change += (carry < low ? low : carry > high ? high : carry) * (1 << (part == 0 ? 11 : part == 1 ? 5 : 0));
        }
        table[index] = (int16_t) change;
    }
}

/* The roots' entries and the clamp classes' tables of the packed pairs, from the channels. False when a draw has more classes than the
 * tables hold: its pairs are then the plane's. */
/* @cost O(roots) per draw, and 64 entries a class; roots <= 800, classes <= 16 */
static void paint_radial_packed_open(paint_frame_t *frame)
{
    const int16_t *channel = frame->radial;
    paint_radial_ent_t *entry = (paint_radial_ent_t *) (paint_packed_words(frame) + 128);
    int16_t *tables = (int16_t *) (entry + frame->radial_n);
    uint32_t seen[PAINT_PACKED_CLASSES];
    int32_t classes = 0;
    for (int32_t root = 0; root < frame->radial_n; root++, channel += 3) {
        const uint32_t kind = paint_packed_entry(channel, &entry[root]);
        int32_t slot = 0;
        while (slot < classes && seen[slot] != kind) slot++;
        if (slot == classes) {
            if (classes == PAINT_PACKED_CLASSES) {
                frame->radial_packed = false;
                return;
            }
            seen[classes++] = kind;
            paint_packed_table(kind, tables + slot * 64);
        }
        entry[root].table = (uint16_t) (slot * 64);
    }
    frame->radial_packed = true;
}
#endif

/* Takes `scratch` (paint_radial_bytes) as the table for the `roots` roots from `lo`, the box rectangle x1, y1, x2, y2. With
 * grain the channels of each root are made now; else the four colours of each root are made, from the ramp, for a row phase when a row of it
 * is first drawn. */
/* @cost O(roots) per draw; roots <= 800 */
static inline void paint_radial_open(paint_frame_t *frame, void *scratch, int32_t lo, int32_t roots, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    frame->radial = scratch;
    frame->radial_lo = lo;
    frame->radial_n = roots;
    frame->radial_phase = -1;
    frame->radial_box[0] = x1;
    frame->radial_box[1] = y1;
    frame->radial_box[2] = x2;
    frame->radial_box[3] = y2;
    if (!PAINT_GRAIN(frame->recipe->grain)) return;   /* no grain: the four colours of a root are made from the ramp for each row phase */
    int16_t *channel = scratch;
    for (int32_t index = 0; index < roots; index++, channel += 3) {
        int32_t red, green, blue;
        paint_radial_ramp(frame, lo + index, &red, &green, &blue);
        channel[0] = (int16_t) red;
        channel[1] = (int16_t) green;
        channel[2] = (int16_t) blue;
    }
    if (!PAINT_GRAIN(frame->recipe->grain)) return;
    uint16_t *luts = (uint16_t *) ((int16_t *) scratch + 3 * roots + 128 * 3);   /* red, blue, green: the level a biased sum >> 8 is, held to range */
    for (int32_t index = 0; index < PAINT_RADIAL_LUT_RB; index++) {
        const int32_t level = index - PAINT_RADIAL_BIAS, held = level < 0 ? 0 : level > 31 ? 31 : level;
        luts[index] = (uint16_t) (held << 11);
        luts[PAINT_RADIAL_LUT_RB + index] = (uint16_t) held;
    }
    for (int32_t index = 0; index < PAINT_RADIAL_LUT_G; index++) {
        const int32_t level = index - PAINT_RADIAL_BIAS, held = level < 0 ? 0 : level > 63 ? 63 : level;
        luts[2 * PAINT_RADIAL_LUT_RB + index] = (uint16_t) (held << 5);
    }
#if PAINT_PACKED_PAIRS
    frame->radial_packed = false;
    if (paint_packed_fits(frame)) paint_radial_packed_open(frame);
#endif
}

/* No grain: each root's four colours, one for each column phase, on a row whose phase is `phase` (row & 3), each made from the root's
 * ramp colour (no channels are kept: 8 B a root, not 14). A channel (0 to its 5-6-5 maximum, eight fraction bits) plus the threshold, which is under 256, carries into the
 * level above or not: the same pixel as paint_pack(), which this range never needs to clamp. */
/* @cost O(roots) per call, four of them a draw's pass */
static __attribute__((noinline)) void paint_radial_phase(paint_frame_t *frame, int32_t phase)
{
    int32_t round_by[4];
    for (int32_t column = 0; column < 4; column++)
        round_by[column] = PAINT_DITHERED(frame->recipe) ? PAINT_BAYER[phase * 4 + column] * 16 + 8 : 128;
    uint16_t *four = frame->radial;
    for (int32_t index = 0; index < frame->radial_n; index++, four += 4) {
        int32_t red, green, blue;
        paint_radial_ramp(frame, frame->radial_lo + index, &red, &green, &blue);
        const int32_t whole = (red >> 8) << 11 | (green >> 8) << 5 | (blue >> 8), red_part = red & 255, green_part = green & 255, blue_part = blue & 255;
        for (int32_t column = 0; column < 4; column++) {
            const int32_t by = round_by[column];
            four[column] = (uint16_t) (whole + (((red_part + by) >> 8) << 11) + (((green_part + by) >> 8) << 5) + ((blue_part + by) >> 8));
        }
    }
    frame->radial_phase = phase;
}

/* Grain: what the grain level `level` (0..31) adds to a channel at a column phase on a row whose phase is `phase` (row & 3): the
 * offset and the rounding threshold together, and the bias the clamp tables read, for red and blue (`first`) and for green,
 * which moves twice as far (`second`); and the colour of each such pixel past the ramp's end, the last root's channels. Each is
 * indexed by a plane's slot, level * 4 + column phase. */
/* @cost O(128) per call, four of them a draw's pass */
static __attribute__((noinline)) void paint_radial_offsets(paint_frame_t *frame, int32_t phase)
{
    int16_t *first = (int16_t *) frame->radial + 3 * frame->radial_n, *second = first + 128;
    uint16_t *tail = (uint16_t *) second + 128;
    const uint16_t *red_lut = tail + 128, *blue_lut = red_lut + PAINT_RADIAL_LUT_RB, *green_lut = blue_lut + PAINT_RADIAL_LUT_RB;
    const int16_t *far = (const int16_t *) frame->radial + 3 * (frame->radial_n - 1);
    for (int32_t column = 0; column < 4; column++) {
        const int32_t by = PAINT_DITHERED(frame->recipe) ? PAINT_BAYER[phase * 4 + column] * 16 + 8 : 128;
        for (int32_t level = 0; level < 32; level++) {
            const int32_t shift = paint_noise(frame, level), slot = level * 4 + column;
            first[slot] = (int16_t) (shift + by + (PAINT_RADIAL_BIAS << 8));
            second[slot] = (int16_t) (2 * shift + by + (PAINT_RADIAL_BIAS << 8));
#if PAINT_PACKED_PAIRS
            if (frame->radial_packed) {   /* three fields: the offsets (and a bias of 256) of red, green and blue */
                const uint32_t across = (uint32_t) (shift + by + 256), down = (uint32_t) (2 * shift + by + 256);
                paint_packed_words(frame)[slot] = across | down << 10 | across << 20;
            }
#endif
            tail[slot] = (uint16_t) (red_lut[(far[0] + first[slot]) >> 8] | green_lut[(far[1] + second[slot]) >> 8] | blue_lut[(far[2] + first[slot]) >> 8]);
        }
    }
    frame->radial_phase = phase;
    frame->tails_fresh = false;
}

/* The row's pixels inside the ramp (root below `reach`) are the box columns first..last; a row with `room` > 0 left under
 * `reach` squared after its own vertical distance has them, the columns whose half-pixel offset squared is under it. */
PAINT_PIXEL_PART void paint_radial_inside(const paint_frame_t *frame, int32_t room, int32_t *first, int32_t *last)
{
    *first = 0;
    *last = -1;
    if (room <= 0) return;
    const int32_t half = (int32_t) lumim_isqrt((uint32_t) room - 1u);
    *first = (frame->width - half) >> 1;       /* ceil((width - 1 - half) / 2) */
    *last = (frame->width - 1 + half) >> 1;
}

/* What a radial row's pixel of a root needs besides the root's table entry: with grain the tables of its row phase, the plane and
 * the row's shift into it. */
typedef struct { const int16_t *first, *second; const uint16_t *tail, *red, *blue, *green; const uint8_t *plane; uint32_t shift, mask;
#if PAINT_PACKED_PAIRS
                 const uint32_t *packed; const paint_radial_ent_t *entries; const int16_t *changes;
#endif
} paint_radial_ctx_t;   // namecheck: ok the existing type name

/* The pixel of box column `column` for the root whose table entry is `own`: its colour for the column's phase, or with grain
 * the root's channels with the grain (the plane's slot) and the rounding added, packed: paint_pixels' arithmetic. */
PAINT_PIXEL_PART uint16_t paint_radial_pixel(const paint_radial_ctx_t *ctx, const int16_t *own, int32_t column, const bool grain)
{
    if (!grain) return (uint16_t) own[column & 3];
    const int32_t slot = ctx->plane[((uint32_t) column + ctx->shift) & ctx->mask];
    const int32_t offset = ctx->first[slot];
    return (uint16_t) (ctx->red[(own[0] + offset) >> 8] | ctx->green[(own[1] + ctx->second[slot]) >> 8] | ctx->blue[(own[2] + offset) >> 8]);
}

/* A row's own vertical offset `*dy` (half pixels) and the indexes `*start` .. `*stop` of this call's pixels inside the ramp. */
PAINT_PIXEL_PART void paint_radial_span(const paint_frame_t *frame, int32_t column, int32_t row, int32_t count, int32_t *dy, int32_t *start, int32_t *stop)
{
    int32_t first, last;
    *dy = 2 * row - (frame->height - 1);
    paint_radial_inside(frame, frame->reach * frame->reach - *dy * *dy, &first, &last);
    const int32_t from = first - column, to = last + 1 - column;
    *start = from < 0 ? 0 : from > count ? count : from;
    *stop = to < *start ? *start : to > count ? count : to;
}

/* The table of row `row`'s phase (made now if it holds another's): the entries' first word, and with grain its tables in `ctx`. */
PAINT_PIXEL_PART const int16_t *paint_radial_tables(paint_frame_t *frame, int32_t row, const bool grain, paint_radial_ctx_t *ctx)
{
    const int16_t *table = frame->radial;
    if (frame->radial_phase != (row & 3)) {
        if (grain) paint_radial_offsets(frame, row & 3);
        else paint_radial_phase(frame, row & 3);
    }
    if (!grain) return table;
    ctx->first = table + 3 * frame->radial_n;
    ctx->second = ctx->first + 128;
    ctx->tail = (const uint16_t *) ctx->second + 128;
    ctx->red = ctx->tail + 128;
    ctx->blue = ctx->red + PAINT_RADIAL_LUT_RB;
    ctx->green = ctx->blue + PAINT_RADIAL_LUT_RB;
    ctx->plane = frame->grain_plane;
    ctx->shift = paint_grain_shift(frame, row);
    ctx->mask = frame->grain_mask;
#if PAINT_PACKED_PAIRS
    ctx->packed = frame->radial_packed ? paint_packed_words(frame) : NULL;
    if (ctx->packed) {
        ctx->entries = (const paint_radial_ent_t *) (ctx->packed + 128) - frame->radial_lo;
        ctx->changes = (const int16_t *) (ctx->entries + frame->radial_lo + frame->radial_n);
    }
#endif
    return table;
}

/* The pixels before `start` and from `stop`, past the ramp's end: four colours repeating (a store of two pixels), or with grain a copy of
 * the plane's tails, the colours of the table's `tail`. */
PAINT_PIXEL_PART void paint_radial_tails(paint_frame_t *frame, uint16_t *out, int32_t column, int32_t start, int32_t stop, int32_t count, const int16_t *far,
                                         const paint_radial_ctx_t *ctx, const bool grain)
{
    if (!grain) {
        if (start > 0) paint_fill_phases(out, start, column, (const uint16_t *) far);
        if (count > stop) paint_fill_phases(out + stop, count - stop, column + stop, (const uint16_t *) far);
        return;
    }
    if (start > 0) paint_tails_row(frame, ctx->tail, ctx->shift, column, start, out);
    if (count > stop) paint_tails_row(frame, ctx->tail, ctx->shift, column + stop, count - stop, out + stop);
}

/* The row is the same either side of the box's centre: its roots are stepped once for the pair of columns (r, width - 1 - r), r
 * on the left, where the root only falls. For the span of columns from..to: the first and last r (`*r_first`, `*r_last`) and the r
 * whose pair lies wholly inside it (`*pair_first` .. `*pair_last`, r under its mirror). */
PAINT_PIXEL_PART void paint_radial_columns(int32_t width, int32_t from, int32_t to, int32_t *r_first, int32_t *r_last, int32_t *pair_first, int32_t *pair_last)
{
    const int32_t left = (width - 1) >> 1, right = width >> 1, mirror_to = width - 1 - to, mirror_from = width - 1 - from;
    int32_t last = -1;
    if (from <= left) last = to < left ? to : left;
    if (to >= right) { const int32_t mirror = width - 1 - (from > right ? from : right); last = mirror > last ? mirror : last; }
    *r_first = from < mirror_to ? from : mirror_to;
    *r_last = last;
    *pair_first = from > mirror_to ? from : mirror_to;
    *pair_last = to < mirror_from ? to : mirror_from;
    if (*pair_last > (width - 2) >> 1) *pair_last = (width - 2) >> 1;
}

/* Column `r` and its mirror `width - 1 - r`, each if inside the span from..to, from the root's entry `own`. */
PAINT_PIXEL_PART void paint_radial_single(uint16_t *__restrict out, int32_t column, int32_t width, int32_t from, int32_t to, int32_t r,
                                          const int16_t *own, const paint_radial_ctx_t *ctx, const bool grain)
{
    const int32_t m = width - 1 - r;
    if ((uint32_t) (r - from) <= (uint32_t) (to - from)) out[r - column] = paint_radial_pixel(ctx, own, r, grain);
    if (m != r && (uint32_t) (m - from) <= (uint32_t) (to - from)) out[m - column] = paint_radial_pixel(ctx, own, m, grain);
}

/* The pairs of a sweep, columns r.. through pair_last and their mirrors, the root stepped by adds: `*square`, `*below`, `*step` and `*root` carry the stepping on. */
/* @cost O(pairs) per call; pairs <= 400 */
PAINT_PIXEL_PART void paint_radial_pairs(uint16_t *__restrict out, int32_t column, int32_t width, int32_t *rp, int32_t pair_last, const int16_t *base, int32_t stride,
                                         const paint_radial_ctx_t *ctx, const bool grain, int32_t dx, int32_t *square_p, int32_t *below_p, int32_t *step_p, int32_t *root_p)
{
    int32_t r = *rp, square = *square_p, below = *below_p, step = *step_p, root = *root_p;
    uint16_t *left_out = out + (r - column), *right_out = out + (width - 1 - r - column);
    int32_t m = width - 1 - r, increase = 4 * dx + 4;
    for (; r <= pair_last; r++, m--, left_out++, right_out--, increase += 8) {
        const int16_t *own = base + stride * root;
        *left_out = paint_radial_pixel(ctx, own, r, grain);
        *right_out = paint_radial_pixel(ctx, own, m, grain);
        square += increase;
        while (below > square) below -= step, step -= 2, root--;
    }
    *rp = r; *square_p = square; *below_p = below; *step_p = step; *root_p = root;
}

#if PAINT_PACKED_PAIRS
/* paint_radial_pairs on the packed fractions: each pixel is its root's levels plus the change its carries pick, from one sum. The plane is read in
 * runs that do not wrap, so the entries are pointers that step. */
/* @cost O(pairs) per call; pairs <= 400 */
PAINT_PIXEL_PART void paint_radial_packed_pairs(uint16_t *__restrict out, int32_t column, int32_t width, int32_t *next_column, int32_t pair_last, const paint_radial_ctx_t *tables,
                                                int32_t dx, int32_t *square, int32_t *below, int32_t *step, int32_t *root)
{
    int32_t left_column = *next_column, square_now = *square, below_now = *below, step_now = *step;
    uint16_t *left_out = out + (left_column - column), *right_out = out + (width - 1 - left_column - column);
    int32_t right_column = width - 1 - left_column, increase = 4 * dx + 4;
    const paint_radial_ent_t *entry = tables->entries + *root;
    uint32_t left = ((uint32_t) left_column + tables->shift) & tables->mask, right = ((uint32_t) right_column + tables->shift) & tables->mask;
    while (left_column <= pair_last) {
        int32_t run = pair_last - left_column + 1;
        if ((uint32_t) run > tables->mask + 1u - left) run = (int32_t) (tables->mask + 1u - left);
        if ((uint32_t) run > right + 1u) run = (int32_t) (right + 1u);
        const uint8_t *from_left = tables->plane + left, *from_right = tables->plane + right;
        for (int32_t index = run; index > 0; index--) {
            const uint32_t fractions = entry->fractions, levels = entry->levels;
            const int16_t *changes = tables->changes + entry->table;
            uint32_t sum = fractions + tables->packed[*from_left++];
            *left_out++ = (uint16_t) (levels + changes[((sum & 0x300C0300u) * 0x40404u) >> 26]);
            sum = fractions + tables->packed[*from_right--];
            *right_out-- = (uint16_t) (levels + changes[((sum & 0x300C0300u) * 0x40404u) >> 26]);
            square_now += increase;
            increase += 8;
            while (below_now > square_now) { below_now -= step_now; step_now -= 2; entry--; }
        }
        left_column += run;
        right_column -= run;
        left = (left + (uint32_t) run) & tables->mask;
        right = (right - (uint32_t) run) & tables->mask;
    }
    *next_column = left_column; *square = square_now; *below = below_now; *step = step_now; *root = (int32_t) (entry - tables->entries);
}
#endif

/* The pixels of columns from..to (box columns of this call's span inside the ramp) of a row at offset `dy`, root stepped by adds: the
 * pairs with both columns in the span, the rest one by one. `base` + stride * root is the table's entry of a root. */
/* @cost O(span) per call; span <= 800, the pairs half a step each */
PAINT_PIXEL_PART void paint_radial_sweep(uint16_t *__restrict out, int32_t column, int32_t width, int32_t dy, int32_t from, int32_t to,
                                         const int16_t *base, int32_t stride, const paint_radial_ctx_t *ctx, const bool grain)
{
    int32_t r, r_last, pair_first, pair_last;
    paint_radial_columns(width, from, to, &r, &r_last, &pair_first, &pair_last);
    int32_t dx = 2 * r - (width - 1), square = dx * dx + dy * dy, root = (int32_t) lumim_isqrt((uint32_t) square);
    int32_t below = root * root, step = 2 * root - 1;
    for (; r <= r_last && !(r >= pair_first && r <= pair_last); r++, dx += 2) {   /* before the pairs: one side of the pair */
        paint_radial_single(out, column, width, from, to, r, base + stride * root, ctx, grain);
        square += 4 * dx + 4;
        while (below > square) below -= step, step -= 2, root--;
    }
    if (r >= pair_first && r <= pair_last) {
#if PAINT_PACKED_PAIRS
        if (grain && ctx->packed) paint_radial_packed_pairs(out, column, width, &r, pair_last, ctx, dx, &square, &below, &step, &root);
        else
#endif
        if (grain) paint_radial_pairs(out, column, width, &r, pair_last, base, 3, ctx, true, dx, &square, &below, &step, &root);   /* the hot loop stays one kind a copy; the stride is a constant in each */
        else paint_radial_pairs(out, column, width, &r, pair_last, base, 4, ctx, false, dx, &square, &below, &step, &root);
        dx = 2 * r - (width - 1);
    }
    for (; r <= r_last; r++, dx += 2) {   /* after the pairs: the centre column and what is left */
        paint_radial_single(out, column, width, from, to, r, base + stride * root, ctx, grain);
        square += 4 * dx + 4;
        while (below > square) below -= step, step -= 2, root--;
    }
}

/* `count` pixels of row `row` from column `column` of a radial ramp, from the draw's table: the colours of the same ramp,
 * grain and rounding as paint_moving_row, which it stands in for within the table's rectangle. */
PAINT_PIXEL_PART void paint_radial_walk(paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint16_t *__restrict out, const bool grain)
{
    int32_t dy, start, stop;
    paint_radial_ctx_t radial = { NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0, 0
#if PAINT_PACKED_PAIRS
                                  , NULL, NULL, NULL
#endif
    };
    paint_radial_span(frame, column, row, count, &dy, &start, &stop);
    const int16_t *table = paint_radial_tables(frame, row, grain, &radial);
    const int32_t stride = grain ? 3 : 4;   /* the entry's 16-bit words: a grain row's channels, else its four colours */
    paint_radial_tails(frame, out, column, start, stop, count, table + stride * (frame->radial_n - 1), &radial, grain);   /* the entry past `reach` is the ramp's end */
    if (stop > start) paint_radial_sweep(out, column, frame->width, dy, column + start, column + stop - 1, table - stride * frame->radial_lo, stride, &radial, grain);
}

/* @cost O(count) per call; count <= 800, a root's stepping a pixel inside the ramp and none past it */
static void paint_radial_row(paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint16_t *out)
{
    paint_radial_walk(frame, column, row, count, out, PAINT_GRAIN(frame->recipe->grain) != 0);   /* one walk, the grain tested for each row */
}

/* `count` pixels of row `row` of the box from column `column`, opaque 5-6-5 into `out`: a row of one colour from its four
 * phases' colours, else the rows whose colour moves along them or is the grain's: the level table's by hash, a radial ramp from
 * the draw's table within its rectangle, a ramp across by its own row, or pixel by pixel in chunks; then the mark over it. */
/* @cost O(count) per call; count <= 800 */
static void paint_row(paint_frame_t *frame, int32_t column, int32_t row, int32_t count, uint16_t *out)
{
    uint16_t one[4];
    const uint16_t *four = paint_phases(frame, row, one);
    if (four) paint_fill_phases(out, count, column, four);
    else if (PAINT_WITH_GRAIN && frame->level_key != PAINT_LEVEL_OFF && frame->grain_plane) paint_level_row(frame, column, row, count, out);
    else if (PAINT_WITH_RADIAL && frame->radial && column >= frame->radial_box[0] && column + count - 1 <= frame->radial_box[2] && row >= frame->radial_box[1]
             && row <= frame->radial_box[3]) paint_radial_row(frame, column, row, count, out);
    else if (frame->linear_row || !PAINT_MOVES) paint_linear_row(frame, column, row, count, out);
    else paint_moving_row(frame, column, row, count, out);
#if PAINT_WITH_MARKS
    if (frame->recipe->mark) paint_mark_row(frame, column, row, count, out);
#endif
}
