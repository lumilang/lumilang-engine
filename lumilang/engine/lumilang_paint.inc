#pragma once
/* A node's fill painted from its place in the box: ramps, grain and marks, drawn straight into the layer's buffer
 * beneath the node's own border and children. A part of lumilang.c. @req UI-134
 * @lumilang-cap fill_ramp if LUMILANG_FILL_RAMP @lumilang-cap fill_ramp if LUMILANG_FILL_FULL @lumilang-cap fill_pattern if LUMILANG_FILL_FULL */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* What this image carries of it: 0 no fill, 1 ramps (radial, a middle stop, dither, grain), 2 also the conic ramp and every
 * pattern. PANEL_FILL sets it (lumilang/ports/esp-idf); a host and the browser build 2. A document asking for more is
 * refused by lumilangcheck against the announced caps; a renderer without the kind leaves it out and counts it. */
#ifndef LUMILANG_FILL
#define LUMILANG_FILL 2
#endif
/* A `box` in a `shapes` group whose class states `fill-glow` is a light this kernel draws; 0 refuses it as part:fill-glow. */
#if !defined(LUMILANG_LIGHTS) || !LUMILANG_FILL
#undef LUMILANG_LIGHTS
#define LUMILANG_LIGHTS (LUMILANG_FILL > 0 && LUMILANG_FILL_GLOW)   /* else a shapes light is refused as part:fill-glow (shape_read_class) */
#endif
#if LUMILANG_FILL >= 2 && !LUMILANG_FILL_KEYS
#error "PANEL_FILL 2's conic ramp and patterns are fill keys: it needs LUMILANG_FILL_KEYS 1"
#endif
/* A class's fill keys read into a node's own paint_t (tree_paint_t's `fill`); else a fill is a `gradient-to` ramp alone (paint_ramp_make()). */
#define FILL_KEYS_READ (LUMILANG_FILL && LUMILANG_FILL_KEYS)
#if !LUMILANG_FILL_KEYS   /* a ramp is two stops, undithered */
#define PAINT_WITH_DITHER 0
#define PAINT_WITH_VIA 0
#endif
#if !LUMILANG_FILL_RADIAL
#define PAINT_WITH_RADIAL 0
#endif
#if !LUMILANG_FILL_GRAIN
#define PAINT_WITH_GRAIN 0
#endif
#if !LUMILANG_FILL_GLOW && !(LUMILANG_SHAPES && LUMILANG_LIGHTS)   /* a shapes light is a glow too */
#define PAINT_WITH_GLOW 0
#endif
#if !LUMILANG_EPAPER   /* colour glass alone: lumilang_theme_inks_only() is false, so no fill is drawn in two inks */
#define PAINT_WITH_INKS 0
#endif
#if LUMILANG_FILL < 2
#define PAINT_WITH_CONIC 0
#define PAINT_WITH_LINES 0
#define PAINT_WITH_STREAKS 0
#define PAINT_WITH_RINGS 0
#define PAINT_WITH_SPOKES 0
#define PAINT_WITH_DOTS 0
#endif

/* A two-stop ramp's far colour and its way, `direction` LV_GRAD_DIR_NONE for none: how a box, a bar's or slider's fill and a shapes box keep `gradient-to`. @req UI-170 */
LUMILANG_UNPADDED_BEGIN
typedef struct { lv_color_t to; uint8_t direction; } ramp_t;
LUMILANG_UNPADDED_END

#if LUMILANG_FILL
#include "lumilang_paint_math.h"
_Static_assert(sizeof(paint_recipe_t) == 16, "paint_recipe_t is compared whole: sixteen bytes, no padding");
_Static_assert(sizeof(paint_light_t) == 2, "paint_light_t is compared whole in shape_paint_t: two bytes, no padding");
#if defined(PIXEL_KERNELS_PIE)   /* the build links the PIE bodies: esp32s3 with CONFIG_PANEL_VECTOR_BODIES (panel/main/lvhook/lv_blend_pie.cmake) */
#include "pixel_kernels.h"
#define PAINT_BLEND_VECTOR 1   /* a covered row is mixed on the PIE unit (pixel_blend_cover_pie) from a row placed to the layer's alignment */
#ifndef PAINT_BLEND_VECTOR_MIN
#define PAINT_BLEND_VECTOR_MIN 24   /* the shortest row the vectors take: the glass crossover at every head phase (DEC-346) */
#endif
#define PAINT_BLEND_VECTOR_COVER 1   /* a byte of coverage a pixel, after the row */
#define PAINT_WHOLE_RUN 16   /* an opaque made row's fully covered run this long is made straight into the layer, not blended */
#define PAINT_BLEND_VECTOR_PAD 48    /* the row and the coverage each placed within 16 bytes of their buffer's start */
/* paint_blend_vector's placement: the row's start rounded up to 16 B (15), its phase (14), the coverage rounded up to 8 B (7) and its phase (7). */
_Static_assert(PAINT_BLEND_VECTOR_PAD >= 15 + 14 + 7 + 7, "the row buffer's pad holds the placement");
_Static_assert(PAINT_BLEND_VECTOR_MIN >= 15, "a row the vectors take has a whole group of 8 after its head");
#else
#define PAINT_BLEND_VECTOR 0
#define PAINT_BLEND_VECTOR_MIN 0
#define PAINT_BLEND_VECTOR_COVER 0
#define PAINT_BLEND_VECTOR_PAD 0
#endif
#include "paint_meter.h"
#ifdef LUMILANG_PAINT_CHECK
#include <assert.h>
#endif

/* The rectangles of a clip a fill is drawn in (tree_seen()) and where their draw is: the row phase (row & 3, from -1), the row, the next
 * rectangle. Phase by phase, as a clip whole is drawn: a radial ramp's table is made four times a draw, not four times a rectangle. */
/* `by_row` (a grain, whose level table is a row's): every rectangle's run on a row, then the next row; else a rectangle's rows of the phase at once. */
typedef struct { const lv_area_t *list; int32_t count, next, row, phase; bool by_row; } paint_parts_t;
#define PAINT_PARTS(list, count, by_row) { (list), (count), 0, INT32_MAX, -1, (by_row) }

/* What a node that states a fill keeps: 29 B (32 allocated) on a 32-bit target, and two event records. */
typedef struct {
    paint_recipe_t recipe;
    lv_color_t stop[3], ink;   /* near, middle, far */
    lv_opa_t opacity;              /* the fill's: the node's `background-opacity` */
} paint_t;

_Static_assert(LUMIK_FILL_BLUR == LUMIK_GRADIENT_SHAPE + 14, "a fill's first fifteen keys are in a row; fill-glow-at is read apart");

/* A colour LVGL draws from an RGB565 pixel. */
static lv_color_t paint_color_of(uint16_t pixel)
{
    uint8_t red = (uint8_t) (pixel >> 11), green = (uint8_t) ((pixel >> 5) & 63), blue = (uint8_t) (pixel & 31);
    return lv_color_make((uint8_t) (red << 3 | red >> 2), (uint8_t) (green << 2 | green >> 4), (uint8_t) (blue << 3 | blue >> 2));
}

/* `fresh` mixed into `destination`, the panel's pixels from (x, y), at each pixel's coverage under the node's opacity;
 * `cover` NULL is whole. The pixel `index` takes `fresh[(first + index) & repeat]`: a row of pixels (`repeat` -1), or four
 * colours repeating by column phase (`repeat` 3, `first` the box column; `phases` their spread forms, made once). A coverage that
 * changes (a glow, a rounded edge) mixes dithered, so its levels never band. */

/* The pixels of a word are mixed at the nearest level, not floored (LVGL's floor is half a level low): one multiply and one fold a pixel. */
typedef uint32_t __attribute__((may_alias)) paint_word_t;

/* The weighed colour `added` over the pixel in the low half of `under`, whose share is `rest` / 32: the pixel, in the low half. */
static inline __attribute__((always_inline)) uint32_t paint_mix_low(uint32_t added, uint32_t under, uint32_t rest)
{
    const uint32_t sum = ((added + (((under & 0xFFFFU) * 0x10001U) & RAST_SPREAD) * rest) >> 5) & RAST_SPREAD;
    return (sum * 0x10001U) >> 16;   /* the fields are apart, so the sum of the two halves folds them */
}

/* The same for the pixel in the high half of `under`: the pixel, in the high half. */
static inline __attribute__((always_inline)) uint32_t paint_mix_high(uint32_t added, uint32_t under, uint32_t rest)
{
    const uint32_t sum = ((added + (((under >> 16) * 0x10001U) & RAST_SPREAD) * rest) >> 5) & RAST_SPREAD;
    return (sum * 0x10001U) & 0xFFFF0000U;
}

/* A row's ordered thresholds by column phase from column `x` (the middle of a level when not `ordered`), times 0x200801: each RGB565
 * channel's add in the spread form, as every mix below takes it. */
/* @cost O(1) per row */
static inline __attribute__((always_inline)) void paint_row_thresholds(uint32_t out[4], int32_t x, int32_t y, bool ordered)
{
    for (int32_t phase = 0; phase < 4; phase++) out[phase] = (ordered ? PAINT_BAYER[((y & 3) << 2) + ((x + phase) & 3)] * 2u + 1u : 16u) * 0x200801U;
}

/* Four colours repeating, `count` pixels at `weight` / 32 of them. */
/* @cost O(count) per call; count <= 800; a few steps a row for the weighed colours */
__attribute__((noinline)) static void paint_blend_four(uint16_t *destination, const uint16_t *fresh, int32_t first, int32_t count, uint32_t weight, bool ordered, int32_t x, int32_t y)
{
    const uint32_t rest = 32 - weight;
    uint32_t added[4];   /* pixel `index`'s weighed colour and threshold is added[index & 3] */
    paint_row_thresholds(added, x, y, ordered);
    for (int32_t phase = 0; phase < 4; phase++) {
        const uint32_t colour = fresh[(first + phase) & 3];
        added[phase] += ((colour | colour << 16) & RAST_SPREAD) * weight;
    }
    int32_t index = 0;
    if (count > 0 && ((uintptr_t) destination & 2U)) {   /* the words below are whole */
        destination[0] = (uint16_t) paint_mix_low(added[0], destination[0], rest);
        index = 1;
    }
    paint_word_t *words = (paint_word_t *) __builtin_assume_aligned(destination + index, 4);
    const uint32_t added_first = added[index & 3], added_second = added[(index + 1) & 3], added_third = added[(index + 2) & 3], added_fourth = added[(index + 3) & 3];
    int32_t repeats = 0;   /* of the row's first eight words, those equal to the word four pixels back */
    for (int32_t word = 2; word < 10 && index + 4 * (word >> 1) + 4 <= count; word++) repeats += words[word] == words[word - 2];
    if (repeats >= 3) {
        uint32_t under_a = ~words[0], over_a = 0, under_b = ~words[1], over_b = 0;   /* the words four pixels back, as they were, and as mixed: the first misses, white included */
        for (; index + 4 <= count; index += 4, words += 2) {
            const uint32_t first_word = words[0], second_word = words[1];
            if (first_word != under_a) {
                under_a = first_word;
                over_a = paint_mix_low(added_first, first_word, rest) | paint_mix_high(added_second, first_word, rest);
            }
            if (second_word != under_b) {
                under_b = second_word;
                over_b = paint_mix_low(added_third, second_word, rest) | paint_mix_high(added_fourth, second_word, rest);
            }
            words[0] = over_a;
            words[1] = over_b;
        }
    }
    for (; index + 4 <= count; index += 4, words += 2) {
        const uint32_t first_word = words[0], second_word = words[1];
        words[0] = paint_mix_low(added_first, first_word, rest) | paint_mix_high(added_second, first_word, rest);
        words[1] = paint_mix_low(added_third, second_word, rest) | paint_mix_high(added_fourth, second_word, rest);
    }
    for (; index < count; index++) destination[index] = (uint16_t) paint_mix_low(added[index & 3], destination[index], rest);
}

/* The pixels of the pair `colours` (spread, weighed, with each one's threshold) over the pair `under`: the pair. */
static inline __attribute__((always_inline)) uint32_t paint_mix_two(uint32_t under, uint32_t colours, uint32_t weight, uint32_t threshold_low, uint32_t threshold_high, uint32_t rest)
{
    return paint_mix_low(((colours & 0xFFFFU) * 0x10001U & RAST_SPREAD) * weight + threshold_low, under, rest)
           | paint_mix_high(((colours >> 16) * 0x10001U & RAST_SPREAD) * weight + threshold_high, under, rest);
}

/* Of the first eight words of a row from pixel `index`, how many equal the word four pixels back over both colours. */
/* @cost O(1) per call; eight words */
static int32_t paint_row_repeats_in(const paint_word_t *words, const uint16_t *fresh, int32_t index, int32_t count)
{
    int32_t repeats = 0;
    for (int32_t word = 2; word < 10 && index + 4 * (word >> 1) + 4 <= count; word++) {
        const uint16_t *colours = fresh + index + 2 * word;
        repeats += (words[word] == words[word - 2]) & (colours[0] == colours[-4]) & (colours[1] == colours[-3]);
    }
    return repeats;
}

/* The words of a row from pixel `index` on, a word mixed once while it and its colours repeat the word four pixels back; the first pixel not mixed. */
/* @cost O(count) per call; count <= 800 */
static int32_t paint_blend_row_memo(uint16_t *destination, const uint16_t *fresh, int32_t index, int32_t count, uint32_t weight, const uint32_t *thresholds)
{
    const uint32_t rest = 32 - weight;
    paint_word_t *words = (paint_word_t *) __builtin_assume_aligned(destination + index, 4);
    const uint32_t threshold_first = thresholds[index & 3], threshold_second = thresholds[(index + 1) & 3], threshold_third = thresholds[(index + 2) & 3], threshold_fourth = thresholds[(index + 3) & 3];
    uint32_t under_a = ~words[0], over_a = 0, from_a = 0, under_b = ~words[1], over_b = 0, from_b = 0;   /* the words four pixels back: the destination, the mix, the colours; the first misses */
    /* The misses are unlikely: without that, GCC -O2 on xtensa mixes both words every iteration (34 against 11 instructions a pixel; test_blend_cost.py). */
    for (; index + 4 <= count; index += 4, words += 2) {
        const uint32_t first_word = words[0], second_word = words[1];
        const uint32_t first_colours = fresh[index] | (uint32_t) fresh[index + 1] << 16, second_colours = fresh[index + 2] | (uint32_t) fresh[index + 3] << 16;
        if (__builtin_expect(first_word != under_a || first_colours != from_a, 0)) {
            under_a = first_word;
            from_a = first_colours;
            over_a = paint_mix_two(first_word, first_colours, weight, threshold_first, threshold_second, rest);
        }
        if (__builtin_expect(second_word != under_b || second_colours != from_b, 0)) {
            under_b = second_word;
            from_b = second_colours;
            over_b = paint_mix_two(second_word, second_colours, weight, threshold_third, threshold_fourth, rest);
        }
        words[0] = over_a;
        words[1] = over_b;
    }
    return index;
}

/* A row of pixels, each its own colour, at `weight` / 32 over the destination: the same mix, the colour weighed a pixel, and a word of
 * two pixels over two colours both equal to those four pixels back is mixed once. A row of noise is mixed straight through. */
/* @cost O(count) per call; count <= 800 */
__attribute__((noinline)) static void paint_blend_row(uint16_t *destination, const uint16_t *fresh, int32_t count, uint32_t weight, bool ordered, int32_t x, int32_t y)
{
    const uint32_t rest = 32 - weight;
    uint32_t thresholds[4];   /* pixel `index`'s threshold, over the weighed colour, is thresholds[index & 3] */
    paint_row_thresholds(thresholds, x, y, ordered);
    int32_t index = 0;
    if (count > 0 && ((uintptr_t) destination & 2U)) {   /* the words below are whole */
        const uint32_t colour = fresh[0];
        destination[0] = (uint16_t) paint_mix_low(((colour | colour << 16) & RAST_SPREAD) * weight + thresholds[0], destination[0], rest);
        index = 1;
    }
    if (paint_row_repeats_in((const paint_word_t *) __builtin_assume_aligned(destination + index, 4), fresh, index, count) >= 3) index = paint_blend_row_memo(destination, fresh, index, count, weight, thresholds);
    paint_word_t *words = (paint_word_t *) __builtin_assume_aligned(destination + index, 4);
    for (; index + 2 <= count; index += 2, words++) *words = paint_mix_two(*words, fresh[index] | (uint32_t) fresh[index + 1] << 16, weight, thresholds[index & 3], thresholds[(index + 1) & 3], rest);
    for (; index < count; index++) {
        const uint32_t colour = fresh[index];
        destination[index] = (uint16_t) paint_mix_low(((colour | colour << 16) & RAST_SPREAD) * weight + thresholds[index & 3], destination[index], rest);
    }
}

/* One weight for the row; the threshold is the middle of a level, or ordered under a dither. */
/* @cost O(count) per call; count <= 800 */
static void paint_blend_plain(uint16_t *destination, const uint16_t *fresh, int32_t repeat, int32_t first, int32_t count, lv_opa_t opacity,
                              bool ordered, int32_t x, int32_t y)
{
    if (opacity <= LV_OPA_MIN) return;
#ifdef LUMILANG_PAINT_CHECK   /* the host renders set it: every corpus render checks it */
    assert(opacity < LV_OPA_MAX);   /* an opaque row is paint_row_direct()'s copy and never gets here */
#endif
    const uint32_t weight = ((uint32_t) opacity + 4) >> 3;
    if (repeat != 3) {
        paint_blend_row(destination, fresh + first, count, weight, ordered, x, y);
        return;
    }
    paint_blend_four(destination, fresh, first, count, weight, ordered, x, y);
}

/* The pixel of colour `front` (spread) mixed into `under` by `weight` / 32, `dither` the row's threshold in each channel: LVGL's mix with the threshold added before the shift. */
static inline __attribute__((always_inline)) uint16_t paint_mix_covered(uint32_t front, uint16_t under, uint32_t weight, uint32_t dither)
{
    const uint32_t back = (under * 0x10001U) & RAST_SPREAD, sum = ((((front - back) * weight + dither) >> 5) + back) & RAST_SPREAD;
    return (uint16_t) ((sum * 0x10001U) >> 16);
}

/* Each pixel at its coverage under the opacity, dithered by its column's ordered threshold. */
/* @cost O(count) per call; count <= 800 */
static inline __attribute__((always_inline)) void paint_blend_covered(uint16_t *destination, const uint16_t *fresh, int32_t repeat, int32_t first, const lv_opa_t *cover, int32_t count,
                                lv_opa_t opacity, int32_t x, int32_t y, const uint32_t *phases)
{
    uint32_t rotated[4];   /* the dither of pixel `index` is rotated[index & 3] */
    paint_row_thresholds(rotated, x, y, true);
    if (repeat == 3) {   /* four colours repeating: the spread forms made once */
        for (int32_t index = 0; index < count; index++) {
            const lv_opa_t alpha = LV_OPA_MIX2(cover[index], opacity);
            if (alpha <= LV_OPA_MIN) continue;
            if (alpha >= LV_OPA_MAX) destination[index] = fresh[(first + index) & 3];
            else destination[index] = paint_mix_covered(phases[index & 3], destination[index], ((uint32_t) alpha + 4) >> 3, rotated[index & 3]);
        }
        return;
    }
    for (int32_t index = 0; index < count; index++) {
        const lv_opa_t alpha = LV_OPA_MIX2(cover[index], opacity);
        if (alpha <= LV_OPA_MIN) continue;
        const uint32_t pixel = fresh[(first + index) & repeat];
        destination[index] = alpha >= LV_OPA_MAX ? (uint16_t) pixel : paint_mix_covered((pixel * 0x10001U) & RAST_SPREAD, destination[index], ((uint32_t) alpha + 4) >> 3, rotated[index & 3]);
    }
}

/* The panel takes its pixels byte-swapped: each is swapped, mixed, swapped back. */
/* @cost O(count) per call; count <= 800 */
static void paint_blend_swapped(uint16_t *destination, const uint16_t *fresh, int32_t repeat, int32_t first, const lv_opa_t *cover, int32_t count,
                                lv_opa_t opacity, bool ordered, int32_t x, int32_t y)
{
    uint32_t dither[4];   /* the row's threshold at each column phase: the middle of a level, as the plain rows, or ordered */
    paint_row_thresholds(dither, 0, y, cover || ordered);
    for (int32_t index = 0; index < count; index++) {
        lv_opa_t alpha = cover ? LV_OPA_MIX2(cover[index], opacity) : opacity;
        if (alpha <= LV_OPA_MIN) continue;
        uint16_t pixel = fresh[(first + index) & repeat];
        uint16_t under = (uint16_t) ((destination[index] >> 8) | (destination[index] << 8));
        uint16_t mixed = alpha >= LV_OPA_MAX ? pixel : rast_mix_spread(rast_spread(pixel), under, ((uint32_t) alpha + 4) >> 3, dither[(x + index) & 3]);
        destination[index] = (uint16_t) ((mixed >> 8) | (mixed << 8));
    }
}

/* @cost O(count) per call; count <= 800 */
static void paint_blend(uint16_t *destination, const uint16_t *fresh, int32_t repeat, int32_t first, const lv_opa_t *cover, int32_t count,
                        lv_opa_t opacity, bool swap, bool ordered, int32_t x, int32_t y)
{
    uint32_t phases[4] = { 0, 0, 0, 0 };   /* four colours repeating: spread once, not at every pixel */
    for (int32_t phase = 0; repeat == 3 && phase < 4; phase++) phases[phase] = rast_spread(fresh[(first + phase) & 3]);
    if (swap) paint_blend_swapped(destination, fresh, repeat, first, cover, count, opacity, ordered, x, y);
    else if (cover) paint_blend_covered(destination, fresh, repeat, first, cover, count, opacity, x, y, phases);
    else paint_blend_plain(destination, fresh, repeat, first, count, opacity, ordered, x, y);
}

#ifdef LUMILANG_FULL_COLOUR
_Static_assert(PIXEL_MIX_LEAST == LV_OPA_MIN, "lumilang_mix_math.h leaves a pixel where LVGL's blends do");
_Static_assert(PIXEL_MIX_WHOLE == LV_OPA_MAX, "the opacity from which a pixel is the colour alone is the library's");

/* `count` pixels of a layer with alpha at `row`: a run of opaque ones mixed by pixel_mix_row(), each other one composited as rast_span_888() has it. `pixels` NULL: the flat `colour`. */
/* @cost O(count) per row; count <= 800; bounded: the runs and their pixels share one sweep, and rast_span_888 is given one pixel */
static void paint_row_composited(uint8_t *row, int32_t count, lv_color_t colour, const uint16_t *pixels, const lv_opa_t *cover, lv_opa_t opacity)
{
    for (int32_t first = 0, run; first < count; first += run) {
        run = rast_opaque_run(row, first, count);
        if (row[(size_t) first * 4 + 3] == 0xff) {
            pixel_mix_row(row + (size_t) first * 4, run, rast_colour_word(colour), pixels ? pixels + first : NULL, cover ? cover + first : NULL, opacity);
            continue;
        }
        for (int32_t index = first; index < first + run; index++) {
            const lv_opa_t mixed = cover ? LV_OPA_MIX2(cover[index], opacity) : opacity, alpha = mixed >= LV_OPA_MAX ? LV_OPA_COVER : mixed;   /* 255 x 255 is whole, and stored as the pixel's alpha */
            if (alpha > LV_OPA_MIN) rast_span_888(row + (size_t) index * 4, 1, pixels ? paint_color_of(pixels[index]) : colour, alpha, 4, true);
        }
    }
}

/* Row `y` of a 32-bit layer: a flat fill's own colour, else the made row's RGB565 widened, mixed in at each pixel's coverage by pixel_mix_row(); a pixel with alpha of its own (a clear widget) composites. */
/* @cost O(w) per row; w <= 800; as pixel_mix_row, or paint_row_composited */
static void paint_row_native(paint_frame_t *frame, const rast_target_t *target, const lv_area_t *box, int32_t x, int32_t y, int32_t count,
                             const lv_opa_t *cover, lv_opa_t opacity)
{
    const paint_recipe_t *recipe = frame->recipe;
    const bool flat = recipe->ramp == PAINT_RAMP_FLAT && !PAINT_MARK(recipe) && !PAINT_GRAIN(recipe->grain) && !(recipe->flags & PAINT_INKS);
    uint16_t *pixels = flat ? NULL : lv_malloc((size_t) count * sizeof *pixels);
    if (!flat && !pixels) return;
    if (pixels) paint_row(frame, x - box->x1, y - box->y1, count, pixels);
    uint8_t *row = target->base + (size_t) (y - target->clip.y1) * target->stride + (size_t) (x - target->clip.x1) * 4;
    if (target->cf == LV_COLOR_FORMAT_ARGB8888) paint_row_composited(row, count, target->color, pixels, cover, opacity);
    else pixel_mix_row(row, count, rast_colour_word(target->color), pixels, cover, opacity);
    lv_free(pixels);
}
#endif

/* Row `y` of a layer LVGL will not let us write: runs of one colour and coverage, each one `lv_draw_rect()`. */
/* @cost O(w) per row, one LVGL task a run; w <= 800; bounded: the run scan shares the row's one sweep */
static void paint_row_runs(lv_layer_t *layer, paint_frame_t *frame, const rast_target_t *target, const lv_area_t *box, int32_t x, int32_t y,
                           int32_t count, const lv_opa_t *cover, lv_opa_t opacity)
{
#ifdef LUMILANG_FULL_COLOUR   /* a 32-bit layer: each pixel mixed in 8 bits where it lies, not one LVGL task a run (a glow's runs are one pixel) */
    if (target->base && target->bpp == 4) {
        paint_row_native(frame, target, box, x, y, count, cover, opacity);
        return;
    }
#endif
    (void) target;
    uint16_t *pixels = lv_malloc((size_t) count * sizeof *pixels);
    if (!pixels) return;
    paint_row(frame, x - box->x1, y - box->y1, count, pixels);
    for (int32_t start = 0, end; start < count; start = end) {
        lv_opa_t alpha = cover ? LV_OPA_MIX2(cover[start], opacity) : opacity;
        for (end = start + 1; end < count && pixels[end] == pixels[start] && (!cover || cover[end] == cover[start]); end++) {}
        if (alpha <= LV_OPA_MIN) continue;
        lv_draw_rect_dsc_t rectangle_style;
        lv_draw_rect_dsc_init(&rectangle_style);
        rectangle_style.bg_color = paint_color_of(pixels[start]);
        rectangle_style.bg_opa = alpha;
        lv_area_t run = { x + start, y, x + end - 1, y };
        PIXEL_METER_HINT(LUMILANG_PX_KERNEL);
        lv_draw_rect(layer, &rectangle_style, &run);
        PIXEL_METER_UNHINT();
    }
    lv_free(pixels);
}

#if PAINT_BLEND_VECTOR
/* `count` >= 8, past any head (paint_blend_vector takes PAINT_BLEND_VECTOR_MIN or more). `pixels` and `covers` placed to `destination`'s 16-byte phase: the head up to its boundary and the tail by paint_blend_covered, the
 * groups of 8 between on the PIE unit, which computes paint_mix_covered exactly (panel/test/blend_cost holds them equal). */
/* @cost O(count) per row; count <= 800 */
static __attribute__((noinline)) void paint_blend_placed(uint16_t *destination, const uint16_t *pixels, const lv_opa_t *covers, int32_t count, lv_opa_t opacity,
                                                         int32_t x, int32_t y)
{
    const int32_t head = (int32_t) ((-(uintptr_t) destination & 15) >> 1), groups = (count - head) >> 3, done = head + groups * 8;
    uint16_t lanes[32] __attribute__((aligned(16)));   /* red, green and blue dither and the opacity, 8 lanes each */
    uint32_t rotated[4];
    paint_row_thresholds(rotated, x + head, y, true);
    for (int32_t lane = 0; lane < 8; lane++) {
        const uint16_t level = (uint8_t) rotated[lane & 3];   /* the threshold itself is the low byte */
        lanes[lane] = (uint16_t) (level * 32);   /* red sits at bit 11: its sum is 32 times the others' */
        lanes[8 + lane] = lanes[16 + lane] = level;
        lanes[24 + lane] = opacity;
    }
    paint_blend(destination, pixels, -1, 0, covers, head, opacity, false, true, x, y);
    pixel_blend_cover_pie(destination + head, pixels + head, covers + head, (uint32_t) groups, lanes);
    paint_blend(destination + done, pixels + done, -1, 0, covers + done, count - done, opacity, false, true, x + done, y);
}

/* A covered row the vectors take: where it is and what is made into it. */
typedef struct {
    paint_frame_t *frame;
    const lv_area_t *box;
    int32_t x, y;
    uint16_t *destination, *whole;   /* the layer's row; the draw's row buffer (paint_scratch_rows) */
    const lv_opa_t *cover;
    const uint16_t *four;            /* four colours by column phase, or NULL: the row is made */
    lv_opa_t opacity;
} paint_vector_row_t;

/* Pixels `at` .. `at + count` of the row, made into the row buffer placed to the destination's 16-byte phase with their coverage, and
 * blended: on the PIE unit from PAINT_BLEND_VECTOR_MIN px, else by paint_blend. */
/* @cost O(count) per call; count <= 800 */
static __attribute__((noinline)) void paint_blend_span(const paint_vector_row_t *row, int32_t at, int32_t count)
{
    uint16_t *destination = row->destination + at;
    const int32_t x = row->x + at, column = x - row->box->x1;
    const uintptr_t phase = ((uintptr_t) destination & 15) >> 1, head = (-(uintptr_t) destination & 15) >> 1;
    uint16_t *pixels = (uint16_t *) (((uintptr_t) row->whole + 15) & ~(uintptr_t) 15) + phase;
    uint8_t *covers = (uint8_t *) (((uintptr_t) (pixels + count) + 7) & ~(uintptr_t) 7) + ((8 - head) & 7);
    if (row->four) paint_fill_phases(pixels, count, column, row->four);   /* four colours repeating by column phase */
    else paint_row(row->frame, column, row->y - row->box->y1, count, pixels);
    if (count < PAINT_BLEND_VECTOR_MIN) {
        paint_blend(destination, pixels, -1, 0, row->cover + at, count, row->opacity, false, true, x, row->y);
        return;
    }
    memcpy(covers, row->cover + at, (size_t) count);
    paint_blend_placed(destination, pixels, covers, count, row->opacity, x, row->y);
}

/* The fully covered run of a corner mask's row, `*first` .. `*last`; both `count` when it is shorter than PAINT_WHOLE_RUN. */
/* @cost O(count) per row; count <= 800 */
static inline void paint_row_inside(const lv_opa_t *cover, int32_t count, int32_t *first, int32_t *last)
{
    int32_t from = 0, to = count;
    while (from < count && cover[from] != LV_OPA_COVER) from++;
    while (to > from && cover[to - 1] != LV_OPA_COVER) to--;
    *first = to - from < PAINT_WHOLE_RUN ? count : from;
    *last = to - from < PAINT_WHOLE_RUN ? count : to;
}

/* Whether a made row writes its fully covered pixels whole: opaque, and not a glow's, whose cover is not one run. */
static inline bool paint_row_writes_whole(const paint_frame_t *frame, const uint16_t *four, lv_opa_t opacity)
{
    return !four && LV_OPA_MIX2(LV_OPA_COVER, opacity) >= LV_OPA_MAX && !PAINT_GLOW(frame->recipe->light.glow);
}

/* A covered row of PAINT_BLEND_VECTOR_MIN px or more of a draw whose rows take the vectors (paint_scratch_rows), through paint_blend_span.
 * The cover is one corner mask's (as paint_row_rounded takes it), so an opaque made row's fully covered run between its edges is made
 * straight into the layer, as the blend would write it, and only the edges are blended. */
/* @cost O(count) per row; count <= 800 */
static __attribute__((noinline)) void paint_blend_vector(paint_frame_t *frame, const lv_area_t *box, int32_t y, int32_t x, int32_t count, uint16_t *destination,
                               const lv_opa_t *cover, lv_opa_t opacity, uint16_t *whole, const uint16_t *four)
{
    const paint_vector_row_t row = { frame, box, x, y, destination, whole, cover, four, opacity };
    int32_t first = count, last = count;   /* the run made straight: none unless an opaque made row has one */
    if (paint_row_writes_whole(frame, four, opacity)) paint_row_inside(cover, count, &first, &last);
    if (first) paint_blend_span(&row, 0, first);
    if (last > first) paint_row(frame, x + first - box->x1, y - box->y1, last - first, destination + first);
    if (count > last) paint_blend_span(&row, last, count - last);
}

/* Whether the row went to the vectors: the draw's rows take them (decided once a draw), the row is covered and long enough. A refused row
 * costs these tests, not a call. */
/* @cost O(count) per row; count <= 800 */
static inline bool paint_vector_row(paint_frame_t *frame, const lv_area_t *box, int32_t y, int32_t x, int32_t count, uint16_t *destination,
                                    const lv_opa_t *cover, lv_opa_t opacity, uint16_t *whole, const uint16_t *four)
{
    if (!frame->vector_rows || !cover || count < PAINT_BLEND_VECTOR_MIN) return false;
    paint_blend_vector(frame, box, y, x, count, destination, cover, opacity, whole, four);
    return true;
}
#endif

#if !PAINT_BLEND_VECTOR
#define paint_vector_row(frame, box, y, x, count, destination, cover, opacity, whole, four) false
#endif

/* A row that is not written whole: made (all at once into the draw's row buffer `whole`, else a chunk at a time) and blended
 * into `destination` at its coverage and the opacity. */
/* @cost O(w) per row; w <= 800; bounded: the chunk loop is the row's one sweep */
static void paint_row_blended(paint_frame_t *frame, const lv_area_t *box, int32_t y, int32_t x, int32_t count, uint16_t *destination,
                              const lv_opa_t *cover, lv_opa_t opacity, bool swap, uint16_t *whole)
{
    uint16_t fresh[PAINT_CHUNK];
    if (whole) {   /* the draw's row buffer: the row made at once, not a chunk at a time */
        PAINT_METER_START(made);
        paint_row(frame, x - box->x1, y - box->y1, count, whole);
        PAINT_METER_STOP(made, PAINT_METER_ROWS_MADE);
        PAINT_METER_START(mixed);
        paint_blend(destination, whole, -1, 0, cover, count, opacity, swap, false, x, y);
        PAINT_METER_STOP(mixed, PAINT_METER_MIX_SCALAR);
        PAINT_METER_ADD(PAINT_METER_ROWS_MADE_CALLS, 1);
        PAINT_METER_ADD(PAINT_METER_MIX_SCALAR_CALLS, 1);
        PAINT_METER_ADD(PAINT_METER_MIX_SCALAR_PIXELS, count);
        return;
    }
    for (int32_t done = 0; done < count; done += PAINT_CHUNK) {
        int32_t span = count - done < PAINT_CHUNK ? count - done : PAINT_CHUNK;
        PAINT_METER_START(made);
        paint_row(frame, x + done - box->x1, y - box->y1, span, fresh);
        PAINT_METER_STOP(made, PAINT_METER_ROWS_MADE);
        PAINT_METER_START(mixed);
        paint_blend(destination + done, fresh, -1, 0, cover ? cover + done : NULL, span, opacity, swap, false, x + done, y);
        PAINT_METER_STOP(mixed, PAINT_METER_MIX_SCALAR);
        PAINT_METER_ADD(PAINT_METER_ROWS_MADE_CALLS, 1);
        PAINT_METER_ADD(PAINT_METER_MIX_SCALAR_CALLS, 1);
        PAINT_METER_ADD(PAINT_METER_MIX_SCALAR_PIXELS, span);
    }
}

/* Pixels `from` .. `to` of a row of four colours under its corner mask, opaque: whole where the mask is, else mixed at its coverage. */
/* @cost O(to - from) per row; to <= 800 */
static inline __attribute__((always_inline)) void paint_cover_run(uint16_t *destination, const uint16_t *four, const uint32_t *phases, const uint32_t *rotated,
                                                                  const lv_opa_t *cover, lv_opa_t opacity, int32_t from, int32_t to, int32_t column)
{
    for (int32_t index = from; index < to; index++) {
        const lv_opa_t alpha = LV_OPA_MIX2(cover[index], opacity);
        if (alpha <= LV_OPA_MIN) continue;
        if (alpha >= LV_OPA_MAX) destination[index] = four[(column + index) & 3];
        else destination[index] = paint_mix_covered(phases[index & 3], destination[index], ((uint32_t) alpha + 4) >> 3, rotated[index & 3]);
    }
}

/* A row of four colours under the corner mask, opaque: the pixels the mask leaves whole are written, only the edges blended; one radius mask leaves them one run (convex). */
/* @cost O(w) per row; w <= 800 */
static __attribute__((noinline)) void paint_row_rounded(uint16_t *destination, const uint16_t *four, int32_t column, const lv_opa_t *cover, int32_t count, lv_opa_t opacity, int32_t x, int32_t y)
{
    int32_t first = 0, last = count;
    while (first < count && cover[first] != LV_OPA_COVER) first++;
    while (last > first && cover[last - 1] != LV_OPA_COVER) last--;
    uint32_t phases[4], rotated[4];   /* pixel `index`'s colour and dither are phases[index & 3], rotated[index & 3] */
    paint_row_thresholds(rotated, x, y, true);
    for (int32_t phase = 0; phase < 4; phase++) phases[phase] = rast_spread(four[(column + phase) & 3]);
    paint_cover_run(destination, four, phases, rotated, cover, opacity, 0, first, column);
    if (first < last) paint_fill_phases(destination + first, last - first, column + first, four);
    paint_cover_run(destination, four, phases, rotated, cover, opacity, last, count, column);
}

/* Whether a row's cover is one corner mask's over an opaque fill: not a glow's, which is not one run. */
static inline bool paint_row_is_rounded(const paint_frame_t *frame, const lv_opa_t *cover, lv_opa_t opacity, bool swap)
{
    return cover && opacity >= LV_OPA_MAX && !swap && !PAINT_GLOW(frame->recipe->light.glow);
}

/* One row of the clip written into an RGB565 buffer: whole where the corner mask leaves it so. */
/* @cost O(w) per row; w <= 800; bounded: the chunk loop is the row's one sweep */
static void paint_row_direct(paint_frame_t *frame, const rast_target_t *target, const lv_area_t *box, int32_t y, int32_t x, int32_t count,
                             const lv_opa_t *cover, lv_opa_t opacity, const uint16_t *kept, uint16_t *whole)
{
    uint16_t *destination = (uint16_t *) (target->base + (size_t) (y - target->clip.y1) * (size_t) target->stride) + (x - target->clip.x1);
    bool swap = target->cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    if (!cover && opacity >= LV_OPA_MAX && !swap) {
        if (kept) memcpy(destination, kept, (size_t) count * sizeof *destination);
        else paint_row(frame, x - box->x1, y - box->y1, count, destination);
        return;
    }
    uint16_t one[4];
    const uint16_t *four = kept || PAINT_MARK(frame->recipe) ? NULL : paint_phases(frame, y - box->y1, one);   /* a mark goes over fresh pixels */
    if (four && paint_row_is_rounded(frame, cover, opacity, swap)) {
        paint_row_rounded(destination, four, x - box->x1, cover, count, opacity, x, y);
        return;
    }
    if (paint_vector_row(frame, box, y, x, count, destination, cover, opacity, whole, four)) return;   /* esp32s3: on the PIE unit */
    if (kept || four) {   /* the whole row is there already: kept, or four colours by column phase */
        paint_blend(destination, kept ? kept : four, kept ? -1 : 3, kept ? 0 : x - box->x1, cover, count, opacity, swap, PAINT_DITHERED(frame->recipe), x, y);
        return;
    }
    paint_row_blended(frame, box, y, x, count, destination, cover, opacity, swap, whole);
}

/* The colours a draw paints with: the node's stops as RGB565, the ink last. */
static void paint_frame_open(paint_frame_t *frame, paint_recipe_t *recipe, const paint_t *paint, const lv_area_t *box)
{
    uint16_t stop[3] = { lv_color_to_u16(paint->stop[0]), lv_color_to_u16(paint->stop[1]), lv_color_to_u16(paint->stop[2]) };
    *recipe = paint->recipe;
    if (lumilang_theme_inks_only()) recipe->flags |= PAINT_INKS;
    paint_frame_make(frame, recipe, stop, lv_color_to_u16(paint->ink), lv_area_get_width(box), lv_area_get_height(box));
}

/* `*from` .. `*to` less the fully clear coverage at both ends, when `trim`: outside a rounded corner, nothing to make; `*from` stays even. */
/* @cost O(w) per row; w <= 800 */
static inline __attribute__((always_inline)) void paint_row_clear_ends(const lv_opa_t *coverage, int32_t *from, int32_t *to, bool trim)
{
    if (!trim) return;
    while (*to > *from && !coverage[*to - 1]) (*to)--;
    while (*from < *to && !coverage[*from]) (*from)++;
    *from &= ~1;   /* an even step: the row's pixels keep their pairs' alignment */
}

/* The row's coverage: LVGL's corner mask where the row crosses it, folded with fill-glow's alpha when the fill states
 * one, one array either way; `glow_coverage` NULL (no glow) costs nothing past the mask. On two inks a glow is the ink where
 * its alpha under `opacity` passes the ordered threshold at the panel pixel, else nothing: a stipple, never a grey.
 * False (nothing in `*cover`) when the mask leaves the row fully transparent: the caller draws nothing. */
/* @cost O(w) per row; w <= 800; the mask's own cost plus, with glow, paint_glow_row's (same order as a radial ramp's) */
/* `*from` .. `*to`: the row's columns the glow can colour (all of them without a glow, or where its margin is not clear); `*cover` is read only there. */
static bool paint_row_cover(const paint_frame_t *frame, const lv_area_t *box, rast_clip_t *clip, lv_opa_t *glow_coverage,
                            int32_t x, int32_t y, int32_t count, lv_opa_t opacity, const lv_opa_t **cover, int32_t *from, int32_t *to, bool trim)
{
    *cover = NULL;
    *from = 0;
    *to = count;
    if (clip && (y < clip->rect.y1 + clip->rout || y > clip->rect.y2 - clip->rout)) {
        memset(clip->buf, LV_OPA_COVER, (size_t) count);
        lv_draw_sw_mask_res_t result = lv_draw_sw_mask_apply(clip->masks, clip->buf, x, y, count);
        if (result == LV_DRAW_SW_MASK_RES_TRANSP) return false;
        if (result == LV_DRAW_SW_MASK_RES_CHANGED) *cover = clip->buf, paint_row_clear_ends(clip->buf, from, to, trim);
    }
    if (PAINT_WITH_GLOW && glow_coverage) {   /* the scratch's glow is read back after a call: the build's own answer folds it */
        const bool inks = PAINT_WITH_INKS && (frame->recipe->flags & PAINT_INKS);
        paint_glow_row(frame, x - box->x1, y - box->y1, count, glow_coverage, from, to);
        for (int32_t index = *from; (*cover || inks) && index < *to; index++) {
            lv_opa_t alpha = *cover ? LV_OPA_MIX2((*cover)[index], glow_coverage[index]) : glow_coverage[index];
            if (inks) alpha = LV_OPA_MIX2(alpha, opacity) > PAINT_BAYER[((y & 3) << 2) + ((x + index) & 3)] * 16 + 8 ? 255 : 0;
            glow_coverage[index] = alpha;
        }
        *cover = glow_coverage;
    }
    return true;
}

/* The opacity a row's cover is blended under: on two inks a glow's cover is already the ink or nothing under the opacity, and blending it again would be a grey. */
/* @cost O(1) per node */
static lv_opa_t paint_cover_opacity(const paint_recipe_t *recipe, const lv_opa_t *glow_coverage, lv_opa_t opacity)
{
    return PAINT_WITH_INKS && glow_coverage && (recipe->flags & PAINT_INKS) ? LV_OPA_COVER : opacity;
}

/* Whether a row is the same on every fourth row: a ramp across with no grain or mark. */
static bool paint_row_repeats(const paint_recipe_t *recipe) { return recipe->ramp == PAINT_RAMP_LINEAR_X && !PAINT_GRAIN(recipe->grain) && !PAINT_MARK(recipe); }

/* Whether a fill costs enough a pixel for the pixels it skips to pay (PROFILE: a flat or down ramp 1.6 to 1.9 Ir, the rest 10 to 105):
 * the cover walk's question (tree_draw_fill()) and the row trim's (paint_row_clear_ends()). */
static inline __attribute__((always_inline)) bool paint_dear(const paint_recipe_t *recipe)
{
    return (recipe->ramp != PAINT_RAMP_FLAT && recipe->ramp != PAINT_RAMP_LINEAR_Y) || PAINT_MARK(recipe) || PAINT_GRAIN(recipe->grain) || PAINT_GLOW(recipe->light.glow);
}

/* Whether a draw's rows lose their clear ends (paint_row_clear_ends()): only a corner mask clears them, and only a dear fill pays for
 * the look; a kept row is laid from the clip's left, its clear ends made. */
static inline __attribute__((always_inline)) bool paint_trims(const rast_clip_t *clip, const uint16_t *kept, const paint_recipe_t *recipe)
{
    return clip && !kept && paint_dear(recipe);
}

/* The clip's rows, every fourth row a pass: a row writes only its own pixels, and a flat fill's level table (one a row phase)
 * is made at most four times a draw. A ramp across, with no grain or mark, is the same on every fourth row (the dither's
 * period): `kept` holds it, made once a pass, and the pass's other rows copy or blend it. Returns the rows drawn: the meter
 * counts the node once, not each row. */
/* `passes`: 4 for a clip whole, 1 for a piece of one (paint_part_next()), whose rows are of one phase. */
/* @cost O(w x h) per draw; the clip's pixels, w <= 800, h <= 40 a band; bounded: passes <= 4, each row is drawn in one */
static int32_t paint_rows(lv_layer_t *layer, paint_frame_t *frame, const rast_target_t *target, const lv_area_t *box, rast_clip_t *clip,
                          lv_opa_t *glow_coverage, uint16_t *kept, bool kept_all, uint16_t *whole, bool direct, lv_opa_t opacity, lv_opa_t blend, int32_t passes)
{
    int32_t rows = 0;
    const int32_t full = target->clip.x2 - target->clip.x1 + 1;
    if (kept && kept_all) paint_linear_rows(frame, target->clip.x1 - box->x1, full, kept);   /* the four rows, made in one sweep */
    const bool trim = paint_trims(clip, kept, frame->recipe);
    for (int32_t pass = 0; pass < passes; pass++) {
        /* the pass's rows are all of one phase, so one of the four rows kept (made at once, or by the pass's first row) */
        const uint16_t *pass_kept = kept_all ? kept + (size_t) ((target->clip.y1 + pass - box->y1) & 3) * (size_t) full : kept;
        for (int32_t y = target->clip.y1 + pass, made = kept_all; y <= target->clip.y2; y += 4) {   /* made: the pass's kept row is there */
            int32_t x = target->clip.x1, count = target->clip.x2 - x + 1, from, to;
            const lv_opa_t *cover;
            if (!paint_row_cover(frame, box, clip, glow_coverage, x, y, count, opacity, &cover, &from, &to, trim)) continue;
            if (kept && !made++) paint_row(frame, x - box->x1, y - box->y1, count, kept);
            if (to > from && direct) paint_row_direct(frame, target, box, y, x + from, to - from, cover ? cover + from : NULL, blend, pass_kept, whole);
            else if (to > from) paint_row_runs(layer, frame, target, box, x + from, y, to - from, cover ? cover + from : NULL, blend);
            rows++;
        }
    }
    return rows;
}

/* What a draw takes from the pool and gives back at its end: the glow's coverage row, the kept row or the four kept rows of a
 * ramp across, one row to make a blended row at once, a radial ramp's table, a grain's noise plane. Each may be refused: the rows
 * are then drawn the plain way, the same pixels. */
typedef struct { lv_opa_t *glow; uint16_t *kept, *whole; void *radial, *plane; bool kept_all; } paint_scratch_t;

/* The draw's tables: the grain's noise plane, where the draw's pixels pay for it (with the colours of its tails, a copy a row, where rows are made of
 * them: a radial table's or a flat fill's), and the radial ramp's table of the roots this clip reaches, where one pays and the grain has its plane:
 * colours made once a draw, not a pixel. A radial grain table pays at any size: its rows without the plane cost three times as much. */
/* @cost O(roots + entries) per draw; entries <= 2048 */
static void paint_scratch_tables(paint_scratch_t *scratch, paint_frame_t *frame, const rast_target_t *target, const lv_area_t *box, bool radial)
{
    const int32_t x1 = target->clip.x1 - box->x1, y1 = target->clip.y1 - box->y1, x2 = target->clip.x2 - box->x1, y2 = target->clip.y2 - box->y1;
    int32_t first_root = 0, roots = radial ? paint_radial_roots(frame, x1, y1, x2, y2, &first_root) : 0;
    const bool tails = roots || (frame->recipe->ramp == PAINT_RAMP_FLAT && frame->level_key != PAINT_LEVEL_OFF);
    if (paint_grain_wanted(frame, roots ? INT32_MAX : (x2 - x1 + 1) * (y2 - y1 + 1)) && (scratch->plane = lv_malloc(paint_grain_bytes(frame, tails))))
        paint_grain_open(frame, scratch->plane, tails);
    if (roots && !(PAINT_GRAIN(frame->recipe->grain) && !frame->grain_tails) && (scratch->radial = lv_malloc(paint_radial_bytes(frame, roots))))
        paint_radial_open(frame, scratch->radial, first_root, roots, x1, y1, x2, y2);
}

/* esp32s3, decided once a draw: its rows take the vectors when some row is covered (a corner mask, a glow) and wide enough, and is blended
 * or made along the row (an opaque flat fill's covered rows are paint_row_rounded's); only then the row buffer has their room. */
/* @cost O(1) per draw */
static inline bool paint_rows_vector(const paint_recipe_t *recipe, bool direct, bool covered, bool glow, int32_t full_count, lv_opa_t blend)
{
    return PAINT_BLEND_VECTOR && direct && covered && full_count >= PAINT_BLEND_VECTOR_MIN && (blend < LV_OPA_MAX || glow || (recipe->ramp | PAINT_MARK(recipe) | PAINT_GRAIN(recipe->grain)));
}

/* The rows the draw makes at once: the kept row(s) of a ramp across, or the row of a blended draw. */
/* @cost O(1) per draw */
static __attribute__((noinline)) void paint_scratch_rows(paint_scratch_t *scratch, paint_frame_t *frame, const paint_recipe_t *recipe, bool direct, int32_t full_count, lv_opa_t blend,
                               bool covered)
{
    const bool repeats = direct && !scratch->glow && paint_row_repeats(recipe);   /* a glow's rows differ in extent */
    scratch->kept_all = repeats && !(PAINT_WITH_INKS && (recipe->flags & PAINT_INKS));   /* all four rows, made once a draw */
    if (repeats) scratch->kept = lv_malloc((size_t) full_count * sizeof *scratch->kept * (scratch->kept_all ? 4u : 1u));
    const bool vector = paint_rows_vector(recipe, direct, covered, scratch->glow, full_count, blend);
    if (direct && !scratch->kept && (blend < LV_OPA_MAX || scratch->glow || vector))   /* a blended row made at once */
        scratch->whole = lv_malloc((size_t) full_count * (sizeof *scratch->whole + (size_t) vector * PAINT_BLEND_VECTOR_COVER) + (size_t) vector * PAINT_BLEND_VECTOR_PAD);
    frame->vector_rows = vector && scratch->whole;
}

/* Takes what the draw needs; `*blend` is the opacity its blended rows mix under (paint_cover_opacity of the coverage row it got). */
/* @cost O(roots) per draw */
static void paint_scratch_open(paint_scratch_t *scratch, paint_frame_t *frame, const paint_recipe_t *recipe, const rast_target_t *target, const lv_area_t *box,
                               bool direct, bool masked, lv_opa_t opacity, lv_opa_t *blend)
{
    const int32_t full_count = target->clip.x2 - target->clip.x1 + 1;
    memset(scratch, 0, sizeof *scratch);
    scratch->glow = PAINT_GLOW(recipe->light.glow) ? lv_malloc((size_t) full_count) : NULL;
    *blend = paint_cover_opacity(recipe, scratch->glow, opacity);
    /* a row has a cover only under a corner mask or a glow (paint_row_cover); a byte-swapped panel's rows are mixed one by one */
    const bool covered = (masked || scratch->glow) && target->cf != LV_COLOR_FORMAT_RGB565_SWAPPED;
    paint_scratch_rows(scratch, frame, recipe, direct, full_count, *blend, covered);
    const bool radial = PAINT_WITH_RADIAL && recipe->ramp == PAINT_RAMP_RADIAL && !(PAINT_WITH_INKS && (recipe->flags & PAINT_INKS));
    if (radial || PAINT_GRAIN(recipe->grain)) paint_scratch_tables(scratch, frame, target, box, radial);
}

static void paint_scratch_close(paint_scratch_t *scratch)
{
    if (scratch->glow) lv_free(scratch->glow);
    if (scratch->kept) lv_free(scratch->kept);
    if (scratch->whole) lv_free(scratch->whole);
    if (scratch->radial) lv_free(scratch->radial);
    if (scratch->plane) lv_free(scratch->plane);
}

/* The rectangle of `parts` alone on their row in `clip` (-1: none, or several), and in `*until` the last row before another starts. */
/* @cost O(count) per call; count <= TREE_SEEN_MAX */
static int32_t paint_part_alone(const lv_area_t *clip, const paint_parts_t *parts, int32_t *until)
{
    int32_t alone = -1, found = 0;
    *until = clip->y2;
    for (int32_t at = 0; at < parts->count; at++) {
        const lv_area_t *one = &parts->list[at];
        if (one->x1 > clip->x2 || one->x2 < clip->x1 || one->y2 < parts->row) continue;
        if (one->y1 > parts->row) *until = LV_MIN(*until, one->y1 - 1);
        else found++, alone = at;
    }
    return found == 1 ? alone : -1;
}

/* The next piece of `parts` in `clip`, as `piece`, whose rows of the phase the caller's one pass draws: a rectangle from its first row of the
 * phase, or by row one row of a rectangle, and of a rectangle alone on its rows those down to where another starts; false when none is left. It is given no target: one whose address a call takes
 * is read again on every row (aurora +16,512 Ir on the host). */
/* @cost O(h x count) per draw; h <= 40 a band, count <= TREE_SEEN_MAX: each row is passed once a draw, each rectangle once a row */
static __attribute__((noinline)) bool paint_part_next(const lv_area_t *clip, paint_parts_t *parts, lv_area_t *piece)
{
    for (;; parts->next = 0) {
        if (parts->row > clip->y2) {   /* the next phase's first row */
            if (++parts->phase > 3) return false;
            parts->row = clip->y1 + ((parts->phase - clip->y1) & 3);
            continue;
        }
        if (!parts->by_row) {
            while (parts->next < parts->count) {
                if (!lv_area_intersect(piece, clip, &parts->list[parts->next++])) continue;
                piece->y1 += (parts->phase - piece->y1) & 3;
                if (piece->y1 <= piece->y2) return true;
            }
            parts->row = INT32_MAX;   /* the phase is drawn */
            continue;
        }
        int32_t until, alone = parts->next ? -1 : paint_part_alone(clip, parts, &until);
        if (alone >= 0) {
            const lv_area_t *one = &parts->list[alone];
            *piece = (lv_area_t) { LV_MAX(one->x1, clip->x1), parts->row, LV_MIN(one->x2, clip->x2), LV_MIN(until, one->y2) };
            parts->row += ((piece->y2 - parts->row) / 4 + 1) * 4;
            return true;
        }
        while (parts->next < parts->count) {
            const lv_area_t *one = &parts->list[parts->next++];
            const int32_t x1 = LV_MAX(one->x1, clip->x1), x2 = LV_MIN(one->x2, clip->x2);
            if (parts->row < one->y1 || parts->row > one->y2 || x1 > x2) continue;
            *piece = (lv_area_t) { x1, parts->row, x2, parts->row };
            return true;
        }
        parts->row += 4;
    }
}

#ifdef LUMILANG_PAINT_CHECK
/* That a fill with a kept row, laid from the clip's left, is given no parts (tree_draw_fill_seen()). */
static void paint_parts_check(const paint_parts_t *parts, const uint16_t *kept) { assert(!parts || !kept); }
#endif

/* `part` as `whole` with the clip `piece` of its own and its first pixel there. In line: a target whose address a call takes is read again on every row. */
static inline __attribute__((always_inline)) void paint_part_target(const rast_target_t *whole, const lv_area_t *piece, rast_target_t *part)
{
    part->clip = *piece;
    if (whole->base) part->base = whole->base + (size_t) (piece->y1 - whole->clip.y1) * (size_t) whole->stride + (size_t) (piece->x1 - whole->clip.x1) * (size_t) whole->bpp;
}

#ifdef LUMILANG_FULL_COLOUR
/* @req APP-28 A plain two-stop ramp over its whole box on a layer of 8 bits a channel, drawn by LVGL's gradient: the kernel's rows are RGB565 and would band. Only the Android build defines the macro. */
/* @cost O(w x h) per draw as LVGL's gradient; bounded: one rectangle */
static bool paint_ramp_exact(lv_layer_t *layer, const paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, int32_t radius, const paint_parts_t *parts)
{
    const lv_opa_t opacity = LV_OPA_MIX2(layer->opa, paint->opacity);
    if (opacity <= LV_OPA_MIN) return false;
    const paint_recipe_t *recipe = &paint->recipe;
    const bool linear = recipe->ramp == PAINT_RAMP_LINEAR_X || recipe->ramp == PAINT_RAMP_LINEAR_Y;
    if (parts || !linear || recipe->stops != 2 || PAINT_GRAIN(recipe->grain) || PAINT_MARK(recipe) || PAINT_GLOW(recipe->light.glow) || recipe->blur
        || (recipe->flags & PAINT_INKS) || lv_color_format_get_size(layer->color_format) < 3 || !lv_area_is_equal(box, ramp)) return false;
    lv_draw_rect_dsc_t rectangle;
    lv_draw_rect_dsc_init(&rectangle);
    rectangle.bg_color = paint->stop[0];
    rectangle.bg_opa = opacity;
    rectangle.radius = radius;
    rectangle.bg_grad.dir = recipe->ramp == PAINT_RAMP_LINEAR_X ? LV_GRAD_DIR_HOR : LV_GRAD_DIR_VER;
    rectangle.bg_grad.stops_count = 2;
    rectangle.bg_grad.stops[0] = (lv_grad_stop_t) { .color = paint->stop[0], .opa = LV_OPA_COVER, .frac = 0 };
    rectangle.bg_grad.stops[1] = (lv_grad_stop_t) { .color = paint->stop[2], .opa = LV_OPA_COVER, .frac = 255 };
    lv_draw_rect(layer, &rectangle, box);
    return true;
}
#endif

#if LUMILANG_FRAME_LIST
_Static_assert((int) PAINT_MARK_DITHER == (int) FRAME_MARK_LAST && (int) PAINT_INKS == (int) FRAME_PAINT_INKS && (int) PAINT_RAMP_CONIC == (int) FRAME_RAMP_LAST,
               "the list and its shader number the marks and ramps as lumilang_paint_math.h does");

/* Whether the host's frame list took this paint: the kernel then draws nothing. @req CAP-15 */
static bool paint_listed(lv_layer_t *layer, const paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, int32_t radius)
{
    const paint_recipe_t *stated = &paint->recipe;
    const lv_opa_t opacity = LV_OPA_MIX2(layer->opa, paint->opacity);
    if (opacity <= LV_OPA_MIN) return true;   /* the kernel draws nothing either */
    const lumilang_frame_paint_t listed = { stated->ramp, stated->mark, stated->stops, stated->flags | (lumilang_theme_inks_only() ? PAINT_INKS : 0), stated->grain, stated->light.glow,
                                         stated->light.at, stated->via_at, stated->blur, stated->seed, stated->level, stated->pitch, stated->angle_step, stated->jitter,
                                         stated->alpha, stated->count, opacity,
                                         { lv_color_to_u32(paint->stop[0]) & 0xFFFFFF, lv_color_to_u32(paint->stop[1]) & 0xFFFFFF, lv_color_to_u32(paint->stop[2]) & 0xFFFFFF },
                                         lv_color_to_u32(paint->ink) & 0xFFFFFF };
    return lumilang_frame_paint(layer, &listed, box, ramp, radius);
}
#endif
#ifdef LUMILANG_FULL_COLOUR
#define paint_draw_in paint_draw_kernel   /* the Android build tries paint_ramp_exact() first; the kernel's own text is the chips' */
#endif
/* `paint` over `box`, in the band the layer holds, its ramp laid over `ramp` (`box` for a fill whole); rounded under LVGL's own corner mask by `radius`. A node's fill and
 * a light in a `shapes` group both draw here. `parts` (NULL for the clip whole): the rectangles of the clip to draw, all under the one set-up; never for a
 * ramp across (paint_row_repeats()), whose kept rows are laid from the clip's left. */
/* @cost O(w x h) per draw; the clip's pixels, w <= 800, h <= 40 a band; bounded: the parts lie in the clip and do not overlap, count <= TREE_SEEN_MAX */
static void paint_draw_in(lv_layer_t *layer, const paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, int32_t radius, paint_parts_t *parts)
{
    lv_opa_t opacity = LV_OPA_MIX2(layer->opa, paint->opacity);
    if (opacity <= LV_OPA_MIN) return;
    if (!LUMILANG_FILL_KEYS) parts = NULL;   /* only a node's fill (tree_draw_fill_seen()) is drawn in parts */
    rast_target_t target;
    rast_clip_t clip_storage;
    rast_clip_t *clip = line_fill_clip_build(&clip_storage, radius, box);
    if (rast_target(layer, box, paint->stop[0], opacity, NULL, &target)) {
        paint_recipe_t recipe;
        paint_frame_t frame;
        paint_scratch_t scratch;
        paint_frame_open(&frame, &recipe, paint, ramp);
        bool direct = target.base && target.bpp == 2
                      && (target.cf == LV_COLOR_FORMAT_RGB565 || target.cf == LV_COLOR_FORMAT_RGB565_SWAPPED);
        int32_t full_count = target.clip.x2 - target.clip.x1 + 1;
        if (full_count < PAINT_LEVEL_MIN && PAINT_GRAIN(recipe.grain)) frame.level_key = PAINT_LEVEL_OFF;   /* too narrow to pay for a grain's 32 levels; one level is cheaper than the pixels of a narrow row */
        lv_opa_t blend;
        paint_scratch_open(&scratch, &frame, &recipe, &target, ramp, direct, clip != NULL, opacity, &blend);
        /* the clip whole, or its parts: paint_rows() is made once, inline here */
#ifdef LUMILANG_PAINT_CHECK
        paint_parts_check(parts, scratch.kept);
#endif
        rast_target_t part = target;
        lv_area_t piece;
        int32_t drawn = 0, passes = 4;   /* the pixels of the rows drawn, for the meter: <= 800 x 480; the passes of a clip whole */
        while (!parts || paint_part_next(&target.clip, parts, &piece)) {
            if (parts) paint_part_target(&target, &piece, &part), passes = 1;   /* the piece's rows of the phase are one pass */
            drawn += paint_rows(layer, &frame, &part, ramp, clip, scratch.glow, scratch.kept, scratch.kept && scratch.kept_all, scratch.whole, direct, opacity, blend, passes)
                    * (part.clip.x2 - part.clip.x1 + 1);
            if (!parts) break;
        }
        PIXEL_METER_CALL(LUMILANG_PX_KERNEL);
        if (direct) PIXEL_METER_PX(LUMILANG_PX_KERNEL, (int64_t) drawn);   /* a runs row's pixels are LVGL's blends, hinted kernel */
        (void) drawn;
        paint_scratch_close(&scratch);
    }
    line_fill_clip_free(clip);
}

#ifdef LUMILANG_FULL_COLOUR
#undef paint_draw_in
/* @cost O(w x h) per draw; as paint_draw_kernel or one LVGL gradient */
static void paint_draw_in(lv_layer_t *layer, const paint_t *paint, const lv_area_t *box, const lv_area_t *ramp, int32_t radius, paint_parts_t *parts)
{
#if LUMILANG_FRAME_LIST
    if (paint_listed(layer, paint, box, ramp, radius)) return;
#endif
    if (!paint_ramp_exact(layer, paint, box, ramp, radius, parts)) paint_draw_kernel(layer, paint, box, ramp, radius, parts);
}
#endif

#if LUMILANG_FILL_KEYS
/* @cost O(w x h) per draw; as paint_draw_in */
static void paint_draw(lv_layer_t *layer, const paint_t *paint, const lv_area_t *box, int32_t radius) { paint_draw_in(layer, paint, box, box, radius, NULL); }

/* Whether the fill alone hides what is under it: opaque and no glow; its box's corners and reach are the caller's. */
static bool paint_covers(const paint_t *paint) { return paint->opacity >= LV_OPA_MAX && !PAINT_GLOW(paint->recipe.light.glow); }
#endif

/* ----------------------------------------------------- the node's keys --- */

/* Whether a key is one of the fill's; a light's focus is one, so a class of its own still places it. */
static bool fill_key(int key) { return (key >= LUMIK_GRADIENT_SHAPE && key <= LUMIK_FILL_BLUR) || key == LUMIK_FILL_GLOW_AT; }

/* `paint` at a fill's defaults: a flat dithered `bg`, the ink `outline`, opaque. */
static void paint_reset(paint_t *paint)
{
    memset(paint, 0, sizeof *paint);
    paint->recipe = (paint_recipe_t) { .stops = 1, .level = 25, .pitch = 6, .angle_step = 1, .alpha = 100, .count = 16, .via_at = 50,
                                   .flags = PAINT_DITHER };
    paint->stop[0] = paint->stop[1] = paint->stop[2] = token_by_id(LUMIVV_BG);
    paint->ink = token_by_id(LUMIVV_OUTLINE);
    paint->opacity = LV_OPA_COVER;
}

#if LUMILANG_FILL_KEYS
/* A fill at its defaults; NULL with no memory. */
static paint_t *paint_new(void)
{
    paint_t *paint = lumilang_malloc(sizeof *paint);
    if (paint) paint_reset(paint);
    return paint;
}
#endif

/* A two-stop ramp of `from` to `to`, down or across, as LVGL's gradient drew it: banded, the rounding to the nearest level and no noise added. @req UI-170 */
/* @cost O(1) per call */
static void paint_ramp_make(paint_t *paint, lv_color_t from, const ramp_t *ramp, lv_opa_t opacity)
{
    paint_reset(paint);
    paint->recipe.ramp = ramp->direction == LV_GRAD_DIR_VER ? PAINT_RAMP_LINEAR_Y : PAINT_RAMP_LINEAR_X;
    paint->recipe.stops = 2;
    paint->recipe.flags &= (uint8_t) ~PAINT_DITHER;
    paint->stop[0] = from;
    paint->stop[1] = paint->stop[2] = ramp->to;
    paint->opacity = opacity;
}

/* A two-stop ramp over `extent` drawn within `box`, rounded by `radius`, at exactly `opacity`: the layer's own is not mixed in. Out of line: inlined at its three callers it costs more than the call. */
/* @cost O(w x h) per draw; as paint_draw */
static __attribute__((noinline)) void paint_ramp_draw(lv_layer_t *layer, lv_color_t from, const ramp_t *ramp, lv_opa_t opacity, const lv_area_t *box, const lv_area_t *extent,
                            int32_t radius)
{
    paint_t paint;
    paint_ramp_make(&paint, from, ramp, opacity);
    const lv_opa_t layer_opacity = layer->opa;
    layer->opa = LV_OPA_COVER;
    paint_draw_in(layer, &paint, box, extent, radius, NULL);
    layer->opa = layer_opacity;
}

/* A two-stop ramp over the whole of `box` on a layer paint_draw() cannot write (a bar's ARGB8888 one): one rectangle a run of one colour. */
/* @cost O(w) or O(h) per call; w <= 800; bounded: the run scan shares the colour list's one sweep, one rectangle a run, at most 63 runs */
static void paint_ramp_strips(lv_layer_t *layer, lv_color_t from, const ramp_t *ramp, lv_opa_t opacity, const lv_area_t *box)
{
    paint_t paint;
    paint_ramp_make(&paint, from, ramp, opacity);
    paint_recipe_t recipe;
    paint_frame_t frame;
    paint_frame_open(&frame, &recipe, &paint, box);
    const bool across = recipe.ramp == PAINT_RAMP_LINEAR_X;
    const int32_t count = across ? lv_area_get_width(box) : lv_area_get_height(box);
    uint16_t *colours = lv_malloc((size_t) count * sizeof *colours);
    if (!colours) return;
    if (across) paint_row(&frame, 0, 0, count, colours);
    else for (int32_t row = 0; row < count; row++) paint_row(&frame, 0, row, 1, colours + row);
    for (int32_t start = 0, end; start < count; start = end) {
        for (end = start + 1; end < count && colours[end] == colours[start]; end++) {}
        lv_draw_rect_dsc_t strip;
        lv_draw_rect_dsc_init(&strip);
        strip.bg_color = paint_color_of(colours[start]);
        strip.bg_opa = opacity;
        const lv_area_t run = across ? (lv_area_t) { box->x1 + start, box->y1, box->x1 + end - 1, box->y2 }
                                     : (lv_area_t) { box->x1, box->y1 + start, box->x2, box->y1 + end - 1 };
        lv_draw_rect(layer, &strip, &run);
    }
    lv_free(colours);
}

static int32_t fill_number(lumiv_t value, int32_t fallback, int32_t low, int32_t high)
{
    int32_t number = lumiv_ok(value) ? lumiv_int(value, fallback) : fallback;
    return number < low ? low : number > high ? high : number;
}

#if LUMILANG_FILL < 2 && LUMILANG_FILL_KEYS
/* A kind this image does not carry: the ramp or mark is left out and counted; lumilangcheck refuses it against the caps. */
static void fill_left_out(ctx_t *context)
{
    LUMILOG(W, 167, "fill: this image draws ramps only; the conic ramp or pattern is dropped");
    context->rep->ignored_props++;
}
#endif

/* A part of a fill this image leaves out, stated by a class: the build refuses it as part:<name> (UI-208). An image with
 * every part compiles the reads it did before the parts. */
#define FILL_PART_LEFT_OUT(stated, name) ((void) ((stated) && (s_part_left_out = (name))))

#if LUMILANG_FILL_KEYS   /* else a class stating a fill key is refused as part:fill-keys (tree_class_paints()) */

/* A class's `fill-glow` and `fill-glow-at` over `light`, a node's or a shapes light's, held to their ranges (0 at: the
 * centre). Without lights a node's glow stays centred. */
/* @cost O(1) per class; bounded: two keys read */
static void apply_fill_glow(ctx_t *c, lumiv_t st, lumiv_t when, paint_light_t *light)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    light->glow = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_GLOW), light->glow, 0, 100);
#if LUMILANG_LIGHTS
    light->at = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_GLOW_AT), light->at, 0, 99);
#endif
}

/* A class's stops and ink onto the node's paint, a later class's over an earlier one's. */
/* @cost O(1) per class; bounded: five keys read */
static void apply_fill_stops(ctx_t *c, paint_t *paint, lumiv_t st, lumiv_t when)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    lumiv_t value;
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_BACKGROUND_COLOR))) paint->stop[0] = color_of(c, value);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_GRADIENT_TO))) {
        paint->stop[2] = color_of(c, value);
        paint->recipe.stops = 2;
    }
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_GRADIENT_VIA))) {
        paint->stop[1] = color_of(c, value);
        paint->recipe.stops = 3;
    }
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_FILL_COLOR))) paint->ink = color_of(c, value);
    paint->recipe.via_at = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_GRADIENT_VIA_AT), paint->recipe.via_at, 1, 99);
#if LUMILANG_FILL_GLOW
    apply_fill_glow(c, st, when, &paint->recipe.light);
#else
    FILL_PART_LEFT_OUT(fill_number(patched_in(c, st, when, LUMIK_FILL_GLOW), 0, 0, 100) > 0, "fill-glow");
#endif
}

/* A stated `gradient-shape`: radial or conic, else back to a plain ramp from one an earlier class gave. */
static void fill_ramp_shape(ctx_t *context, paint_recipe_t *recipe, int shape)
{
#if PAINT_WITH_CONIC
    (void) context;
#endif
#if LUMILANG_FILL_RADIAL
    if (shape == LUMIVV_RADIAL) recipe->ramp = PAINT_RAMP_RADIAL;
#else
    if (shape == LUMIVV_RADIAL) FILL_PART_LEFT_OUT(true, "fill-radial");
#endif
#if PAINT_WITH_CONIC
    else if (shape == LUMIVV_CONIC) recipe->ramp = PAINT_RAMP_CONIC;
#else
    else if (shape == LUMIVV_CONIC) fill_left_out(context);
#endif
    else if (recipe->ramp > PAINT_RAMP_LINEAR_Y) recipe->ramp = PAINT_RAMP_LINEAR_X;
}

/* The ramp's axis and shape, and its dither. */
/* @cost O(1) per class; bounded: four keys read */
static void apply_fill_ramp(ctx_t *c, paint_t *paint, lumiv_t st, lumiv_t when)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    paint_recipe_t *recipe = &paint->recipe;
    lumiv_t value;
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_GRADIENT_DIRECTION)))
        recipe->ramp = lumiv_vocab(value) == LUMIVV_TO_BOTTOM ? PAINT_RAMP_LINEAR_Y : PAINT_RAMP_LINEAR_X;
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_GRADIENT_SHAPE))) fill_ramp_shape(c, recipe, lumiv_vocab(value));
    if (recipe->stops < 2) recipe->ramp = PAINT_RAMP_FLAT;
    else if (recipe->ramp == PAINT_RAMP_FLAT) recipe->ramp = PAINT_RAMP_LINEAR_X;
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_FILL_DITHER)))
        recipe->flags = lumiv_is_true(value) ? (uint8_t) (recipe->flags | PAINT_DITHER) : (uint8_t) (recipe->flags & ~PAINT_DITHER);
}

/* The mark named by `fill-pattern`; an image without it counts it left out. */
static void fill_mark_named(ctx_t *context, paint_recipe_t *recipe, lumiv_t value)
{
#if LUMILANG_FILL >= 2
    static const struct { int keyword; uint8_t mark; } MARKS[] = {
        { LUMIVV_LINES, PAINT_MARK_LINES }, { LUMIVV_GRID, PAINT_MARK_GRID }, { LUMIVV_STREAKS, PAINT_MARK_STREAKS },
        { LUMIVV_RINGS, PAINT_MARK_RINGS }, { LUMIVV_SPOKES, PAINT_MARK_SPOKES }, { LUMIVV_DOTS, PAINT_MARK_DOTS },
        { LUMIVV_DITHER, PAINT_MARK_DITHER },
    };
    int pattern = lumiv_vocab(value);
    (void) context;
    for (unsigned index = 0; index < sizeof MARKS / sizeof MARKS[0]; index++)
        if (MARKS[index].keyword == pattern) recipe->mark = MARKS[index].mark;
#else
    (void) recipe; (void) value;
    fill_left_out(context);
#endif
}

/* Grain and the marks: how many, how wide, which way, how far apart. */
/* @cost O(1) per class; bounded: ten keys read */
static void apply_fill_marks(ctx_t *c, paint_t *paint, lumiv_t st, lumiv_t when)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    paint_recipe_t *recipe = &paint->recipe;
    lumiv_t value;
#if LUMILANG_FILL_GRAIN
    recipe->grain = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_GRAIN), recipe->grain, 0, 20);
#else
    FILL_PART_LEFT_OUT(fill_number(patched_in(c, st, when, LUMIK_FILL_GRAIN), 0, 0, 20) > 0, "fill-grain");
#endif
#if PAINT_WITH_GRAIN || PAINT_WITH_MARKS
    recipe->seed = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_SEED), recipe->seed, 0, 255);
#endif
#if PAINT_WITH_MARKS   /* else no mark is drawn, so nothing reads how one is laid */
    recipe->level = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_LEVEL), recipe->level, 1, 99);
    recipe->alpha = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_ALPHA), recipe->alpha, 1, 100);
    recipe->jitter = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_JITTER), recipe->jitter, 0, 100);
    recipe->count = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_COUNT), recipe->count, 2, 128);
    recipe->angle_step = (uint8_t) (fill_number(patched_in(c, st, when, LUMIK_FILL_ANGLE), recipe->angle_step * 45, 0, 135) / 45);
    recipe->blur = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_BLUR), recipe->blur, 0, 100);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_FILL_PITCH))) {
        int32_t pitch = length_of(c, value, LUMIK_FILL_PITCH, "style", recipe->pitch);
        recipe->pitch = (uint8_t) (pitch < 2 ? 2 : pitch > 64 ? 64 : pitch);
    }
#endif
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_FILL_PATTERN))) fill_mark_named(c, recipe, value);
}

/* A class's fill keys onto `paint`, read without the node's object. */
static void apply_fill_to(ctx_t *c, paint_t *paint, lumiv_t st, lumiv_t when)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    apply_fill_stops(c, paint, st, when);
    apply_fill_ramp(c, paint, st, when);
    apply_fill_marks(c, paint, st, when);
}

/* After every class: the fill keeps the node's `background-opacity`; a third stop on two inks is named. */
static void paint_settle_in(ctx_t *context, paint_t *paint, lv_opa_t opacity)
{
    paint->opacity = opacity;
    if (lumilang_theme_inks_only() && paint->recipe.stops > 2) {
        LUMILOG(W, 168, "fill: this panel has two inks; the middle stop is dropped");
        context->rep->ignored_props++;
    }
}

#endif

#else   /* an image without fills: the keys are known and drawn as nothing, a ramp as the flat colour (ramp_drawn()) */
typedef struct paint_s paint_t;

static bool fill_key(int key) { (void) key; return false; }
#define paint_ramp_draw(layer, from, ramp, opacity, box, extent, radius) ((void) 0)
#define paint_ramp_strips(layer, from, ramp, opacity, box) ((void) 0)
#endif

/* Whether this image draws a two-stop ramp: it carries fills, and the panel has a value between its inks. */
static bool ramp_drawn(void) { return LUMILANG_FILL > 0 && !lumilang_theme_inks_only(); }
