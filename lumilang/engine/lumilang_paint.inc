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
/* A `box` in a `shapes` group whose class states `fill-glow` is a light this kernel draws; 0 draws it flat, named. */
#if !defined(LUMILANG_LIGHTS) || !LUMILANG_FILL
#undef LUMILANG_LIGHTS
#define LUMILANG_LIGHTS (LUMILANG_FILL > 0)
#endif
#if LUMILANG_FILL < 2
#define PAINT_WITH_CONIC 0
#define PAINT_WITH_LINES 0
#define PAINT_WITH_STREAKS 0
#define PAINT_WITH_RINGS 0
#define PAINT_WITH_SPOKES 0
#define PAINT_WITH_DOTS 0
#endif

#if LUMILANG_FILL
#include "lumilang_paint_math.h"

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

/* One weight for the row, and no dither. */
/* @cost O(count) per call; count <= 800 */
static void paint_blend_plain(uint16_t *destination, const uint16_t *fresh, int32_t repeat, int32_t first, int32_t count, lv_opa_t opacity,
                              const uint32_t *phases)
{
    if (opacity <= LV_OPA_MIN) return;
    int32_t index = 0;
    if (opacity >= LV_OPA_MAX) {
        for (; index < count; index++) destination[index] = fresh[(first + index) & repeat];
        return;
    }
    const uint32_t weight = ((uint32_t) opacity + 4) >> 3;
    if (repeat != 3) {
        for (; index < count; index++) destination[index] = rast_mix_spread(rast_spread(fresh[(first + index) & repeat]), destination[index], weight, 0);
        return;
    }
    for (; index + 4 <= count; index += 4) {   /* phases[index & 3] is pixel `index`'s colour */
        destination[index] = rast_mix_spread(phases[0], destination[index], weight, 0);
        destination[index + 1] = rast_mix_spread(phases[1], destination[index + 1], weight, 0);
        destination[index + 2] = rast_mix_spread(phases[2], destination[index + 2], weight, 0);
        destination[index + 3] = rast_mix_spread(phases[3], destination[index + 3], weight, 0);
    }
    for (; index < count; index++) destination[index] = rast_mix_spread(phases[index & 3], destination[index], weight, 0);
}

/* Each pixel at its coverage under the opacity, dithered by its column's ordered threshold. */
/* @cost O(count) per call; count <= 800 */
static void paint_blend_covered(uint16_t *destination, const uint16_t *fresh, int32_t repeat, int32_t first, const lv_opa_t *cover, int32_t count,
                                lv_opa_t opacity, int32_t x, int32_t y, const uint32_t *phases)
{
    uint32_t rotated[4];   /* the dither of pixel `index` is rotated[index & 3] */
    for (int32_t phase = 0; phase < 4; phase++) rotated[phase] = (PAINT_BAYER[((y & 3) << 2) + ((x + phase) & 3)] * 2u + 1u) * 0x200801U;
    if (repeat == 3) {   /* four colours repeating: the spread forms made once */
        for (int32_t index = 0; index < count; index++) {
            const lv_opa_t alpha = LV_OPA_MIX2(cover[index], opacity);
            if (alpha <= LV_OPA_MIN) continue;
            if (alpha >= LV_OPA_MAX) destination[index] = fresh[(first + index) & 3];
            else destination[index] = rast_mix_spread(phases[index & 3], destination[index], ((uint32_t) alpha + 4) >> 3, rotated[index & 3]);
        }
        return;
    }
    for (int32_t index = 0; index < count; index++) {
        const lv_opa_t alpha = LV_OPA_MIX2(cover[index], opacity);
        if (alpha <= LV_OPA_MIN) continue;
        const uint16_t pixel = fresh[(first + index) & repeat];
        destination[index] = alpha >= LV_OPA_MAX ? pixel : rast_mix_spread(rast_spread(pixel), destination[index], ((uint32_t) alpha + 4) >> 3, rotated[index & 3]);
    }
}

/* The panel takes its pixels byte-swapped: each is swapped, mixed, swapped back. */
/* @cost O(count) per call; count <= 800 */
static void paint_blend_swapped(uint16_t *destination, const uint16_t *fresh, int32_t repeat, int32_t first, const lv_opa_t *cover, int32_t count,
                                lv_opa_t opacity, int32_t x, int32_t y)
{
    uint32_t dither[4] = { 0, 0, 0, 0 };   /* the row's ordered dither at each column phase */
    for (int32_t phase = 0; cover && phase < 4; phase++) dither[phase] = (PAINT_BAYER[((y & 3) << 2) + phase] * 2u + 1u) * 0x200801U;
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
                        lv_opa_t opacity, bool swap, int32_t x, int32_t y)
{
    uint32_t phases[4] = { 0, 0, 0, 0 };   /* four colours repeating: spread once, not at every pixel */
    for (int32_t phase = 0; repeat == 3 && phase < 4; phase++) phases[phase] = rast_spread(fresh[(first + phase) & 3]);
    if (swap) paint_blend_swapped(destination, fresh, repeat, first, cover, count, opacity, x, y);
    else if (cover) paint_blend_covered(destination, fresh, repeat, first, cover, count, opacity, x, y, phases);
    else paint_blend_plain(destination, fresh, repeat, first, count, opacity, phases);
}

/* Row `y` of a layer LVGL will not let us write: runs of one colour and coverage, each one `lv_draw_rect()`. */
/* @cost O(w) per row, one LVGL task a run; w <= 800; bounded: the run scan shares the row's one sweep */
static void paint_row_runs(lv_layer_t *layer, paint_frame_t *frame, const lv_area_t *box, int32_t x, int32_t y,
                           int32_t count, const lv_opa_t *cover, lv_opa_t opacity)
{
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

/* A row that is not written whole: made (all at once into the draw's row buffer `whole`, else a chunk at a time) and blended
 * into `destination` at its coverage and the opacity. */
/* @cost O(w) per row; w <= 800; bounded: the chunk loop is the row's one sweep */
static void paint_row_blended(paint_frame_t *frame, const lv_area_t *box, int32_t y, int32_t x, int32_t count, uint16_t *destination,
                              const lv_opa_t *cover, lv_opa_t opacity, bool swap, uint16_t *whole)
{
    uint16_t fresh[PAINT_CHUNK];
    if (whole) {   /* the draw's row buffer: the row made at once, not a chunk at a time */
        paint_row(frame, x - box->x1, y - box->y1, count, whole);
        paint_blend(destination, whole, -1, 0, cover, count, opacity, swap, x, y);
        return;
    }
    for (int32_t done = 0; done < count; done += PAINT_CHUNK) {
        int32_t span = count - done < PAINT_CHUNK ? count - done : PAINT_CHUNK;
        paint_row(frame, x + done - box->x1, y - box->y1, span, fresh);
        paint_blend(destination + done, fresh, -1, 0, cover ? cover + done : NULL, span, opacity, swap, x + done, y);
    }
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
    const uint16_t *four = kept || frame->recipe->mark ? NULL : paint_phases(frame, y - box->y1, one);   /* a mark goes over fresh pixels */
    if (kept || four) {   /* the whole row is there already: kept, or four colours by column phase */
        paint_blend(destination, kept ? kept : four, kept ? -1 : 3, kept ? 0 : x - box->x1, cover, count, opacity, swap, x, y);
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

/* The row's coverage: LVGL's corner mask where the row crosses it, folded with fill-glow's alpha when the fill states
 * one, one array either way; `glow_coverage` NULL (no glow) costs nothing past the mask. On two inks a glow is the ink where
 * its alpha under `opacity` passes the ordered threshold at the panel pixel, else nothing: a stipple, never a grey.
 * False (nothing in `*cover`) when the mask leaves the row fully transparent: the caller draws nothing. */
/* @cost O(w) per row; w <= 800; the mask's own cost plus, with glow, paint_glow_row's (same order as a radial ramp's) */
/* `*from` .. `*to`: the row's columns the glow can colour (all of them without a glow, or where its margin is not clear); `*cover` is read only there. */
static bool paint_row_cover(const paint_frame_t *frame, const lv_area_t *box, rast_clip_t *clip, lv_opa_t *glow_coverage,
                            int32_t x, int32_t y, int32_t count, lv_opa_t opacity, const lv_opa_t **cover, int32_t *from, int32_t *to)
{
    *cover = NULL;
    *from = 0;
    *to = count;
    if (clip && (y < clip->rect.y1 + clip->rout || y > clip->rect.y2 - clip->rout)) {
        memset(clip->buf, LV_OPA_COVER, (size_t) count);
        lv_draw_sw_mask_res_t result = lv_draw_sw_mask_apply(clip->masks, clip->buf, x, y, count);
        if (result == LV_DRAW_SW_MASK_RES_TRANSP) return false;
        if (result == LV_DRAW_SW_MASK_RES_CHANGED) *cover = clip->buf;
    }
    if (glow_coverage) {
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
static bool paint_row_repeats(const paint_recipe_t *recipe) { return recipe->ramp == PAINT_RAMP_LINEAR_X && !recipe->grain && !recipe->mark; }

/* The clip's rows, every fourth row a pass: a row writes only its own pixels, and a flat fill's level table (one a row phase)
 * is made at most four times a draw. A ramp across, with no grain or mark, is the same on every fourth row (the dither's
 * period): `kept` holds it, made once a pass, and the pass's other rows copy or blend it. Returns the rows drawn: the meter
 * counts the node once, not each row. */
/* @cost O(w x h) per draw; the clip's pixels, w <= 800, h <= 40 a band */
static int32_t paint_rows(lv_layer_t *layer, paint_frame_t *frame, const rast_target_t *target, const lv_area_t *box, rast_clip_t *clip,
                          lv_opa_t *glow_coverage, uint16_t *kept, bool kept_all, uint16_t *whole, bool direct, lv_opa_t opacity, lv_opa_t blend)
{
    int32_t rows = 0;
    const int32_t full = target->clip.x2 - target->clip.x1 + 1;
    if (kept && kept_all) paint_linear_rows(frame, target->clip.x1 - box->x1, full, kept);   /* the four rows, made in one sweep */
    for (int32_t pass = 0; pass < 4; pass++) {
        /* the pass's rows are all of one phase, so one of the four rows kept (made at once, or by the pass's first row) */
        const uint16_t *pass_kept = kept_all ? kept + (size_t) ((target->clip.y1 + pass - box->y1) & 3) * (size_t) full : kept;
        for (int32_t y = target->clip.y1 + pass, made = kept_all; y <= target->clip.y2; y += 4) {   /* made: the pass's kept row is there */
            int32_t x = target->clip.x1, count = target->clip.x2 - x + 1, from, to;
            const lv_opa_t *cover;
            if (!paint_row_cover(frame, box, clip, glow_coverage, x, y, count, opacity, &cover, &from, &to)) continue;
            if (kept && !made++) paint_row(frame, x - box->x1, y - box->y1, count, kept);
            if (to > from && direct) paint_row_direct(frame, target, box, y, x + from, to - from, cover ? cover + from : NULL, blend, pass_kept, whole);
            else if (to > from) paint_row_runs(layer, frame, box, x + from, y, to - from, cover ? cover + from : NULL, blend);
            rows++;
        }
    }
    return rows;
}

/* What a draw takes from the pool and gives back at its end: the glow's coverage row, the kept row or the four kept rows of a
 * ramp across, one row to make a blended row at once, a radial ramp's table. Each may be refused: the rows are then drawn
 * the plain way. */
typedef struct { lv_opa_t *glow; uint16_t *kept, *whole; void *radial; bool kept_all; } paint_scratch_t;

/* The radial ramp's table of the roots this clip reaches, where one pays: colours made once a draw, not a pixel. */
/* @cost O(roots) per draw */
static void paint_scratch_radial(paint_scratch_t *scratch, paint_frame_t *frame, const rast_target_t *target, const lv_area_t *box)
{
    if (!PAINT_WITH_RADIAL_TABLE) return;
    const int32_t x1 = target->clip.x1 - box->x1, y1 = target->clip.y1 - box->y1, x2 = target->clip.x2 - box->x1, y2 = target->clip.y2 - box->y1;
    int32_t lo, roots = paint_radial_roots(frame, x1, y1, x2, y2, &lo);
    if (roots && (scratch->radial = lv_malloc(paint_radial_bytes(frame, roots)))) paint_radial_open(frame, scratch->radial, lo, roots, x1, y1, x2, y2);
}

/* The rows the draw makes at once: the kept row(s) of a ramp across, or the row of a blended draw. */
/* @cost O(1) per draw */
static void paint_scratch_rows(paint_scratch_t *scratch, const paint_recipe_t *recipe, bool direct, int32_t full_count, lv_opa_t blend)
{
    const bool repeats = direct && !scratch->glow && paint_row_repeats(recipe);   /* a glow's rows differ in extent */
    scratch->kept_all = repeats && !(PAINT_WITH_INKS && (recipe->flags & PAINT_INKS));   /* all four rows, made once a draw */
    if (repeats) scratch->kept = lv_malloc((size_t) full_count * sizeof *scratch->kept * (scratch->kept_all ? 4u : 1u));
    if (direct && !scratch->kept && (blend < LV_OPA_MAX || scratch->glow)) scratch->whole = lv_malloc((size_t) full_count * sizeof *scratch->whole);   /* a blended row made at once */
}

/* Takes what the draw needs; `*blend` is the opacity its blended rows mix under (paint_cover_opacity of the coverage row it got). */
/* @cost O(roots) per draw */
static void paint_scratch_open(paint_scratch_t *scratch, paint_frame_t *frame, const paint_recipe_t *recipe, const rast_target_t *target, const lv_area_t *box,
                               bool direct, lv_opa_t opacity, lv_opa_t *blend)
{
    const int32_t full_count = target->clip.x2 - target->clip.x1 + 1;
    memset(scratch, 0, sizeof *scratch);
    scratch->glow = recipe->light.glow ? lv_malloc((size_t) full_count) : NULL;
    *blend = paint_cover_opacity(recipe, scratch->glow, opacity);
    paint_scratch_rows(scratch, recipe, direct, full_count, *blend);
    if (recipe->ramp == PAINT_RAMP_RADIAL && !(PAINT_WITH_INKS && (recipe->flags & PAINT_INKS))) paint_scratch_radial(scratch, frame, target, box);
}

static void paint_scratch_close(paint_scratch_t *scratch)
{
    if (scratch->glow) lv_free(scratch->glow);
    if (scratch->kept) lv_free(scratch->kept);
    if (scratch->whole) lv_free(scratch->whole);
    if (scratch->radial) lv_free(scratch->radial);
}

/* `paint` over `box`, in the band the layer holds; rounded under LVGL's own corner mask by `radius`. A node's fill and
 * a light in a `shapes` group both draw here. */
/* @cost O(w x h) per draw; the clip's pixels, w <= 800, h <= 40 a band */
static void paint_draw(lv_layer_t *layer, const paint_t *paint, const lv_area_t *box, int32_t radius)
{
    lv_opa_t opacity = LV_OPA_MIX2(layer->opa, paint->opacity);
    if (opacity <= LV_OPA_MIN) return;
    rast_target_t target;
    rast_clip_t clip_storage;
    rast_clip_t *clip = line_fill_clip_build(&clip_storage, radius, box);
    if (rast_target(layer, box, paint->stop[0], opacity, NULL, &target)) {
        paint_recipe_t recipe;
        paint_frame_t frame;
        paint_scratch_t scratch;
        paint_frame_open(&frame, &recipe, paint, box);
        bool direct = target.base && target.bpp == 2
                      && (target.cf == LV_COLOR_FORMAT_RGB565 || target.cf == LV_COLOR_FORMAT_RGB565_SWAPPED);
        int32_t full_count = target.clip.x2 - target.clip.x1 + 1;
        if (full_count < PAINT_LEVEL_MIN) frame.level_key = PAINT_LEVEL_OFF;   /* too narrow to pay for a level table */
        lv_opa_t blend;
        paint_scratch_open(&scratch, &frame, &recipe, &target, box, direct, opacity, &blend);
        int32_t rows = paint_rows(layer, &frame, &target, box, clip, scratch.glow, scratch.kept, scratch.kept && scratch.kept_all, scratch.whole, direct, opacity, blend);
        PIXEL_METER_CALL(LUMILANG_PX_KERNEL);
        if (direct) PIXEL_METER_PX(LUMILANG_PX_KERNEL, (int64_t) rows * full_count);   /* a runs row's pixels are LVGL's blends, hinted kernel */
        (void) rows;
        paint_scratch_close(&scratch);
    }
    line_fill_clip_free(clip);
}

/* Whether the fill alone hides what is under it: opaque and no glow; its box's corners and reach are the caller's. */
static bool paint_covers(const paint_t *paint) { return paint->opacity >= LV_OPA_MAX && !paint->recipe.light.glow; }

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

/* A fill at its defaults; NULL with no memory. */
static paint_t *paint_new(void)
{
    paint_t *paint = lumilang_malloc(sizeof *paint);
    if (paint) paint_reset(paint);
    return paint;
}

static int32_t fill_number(lumiv_t value, int32_t fallback, int32_t low, int32_t high)
{
    int32_t number = lumiv_ok(value) ? lumiv_int(value, fallback) : fallback;
    return number < low ? low : number > high ? high : number;
}

#if LUMILANG_FILL < 2
/* A kind this image does not carry: the ramp or mark is left out and counted; lumilangcheck refuses it against the caps. */
static void fill_left_out(ctx_t *context)
{
    LUMILOG(W, 167, "fill: this image draws ramps only; the conic ramp or pattern is dropped");
    context->rep->ignored_props++;
}
#endif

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
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_BACKGROUND_COLOR))) paint->stop[0] = token_of(value);
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_GRADIENT_TO))) {
        paint->stop[2] = token_of(value);
        paint->recipe.stops = 2;
    }
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_GRADIENT_VIA))) {
        paint->stop[1] = token_of(value);
        paint->recipe.stops = 3;
    }
    if (lumiv_ok(value = patched_in(c, st, when, LUMIK_FILL_COLOR))) paint->ink = token_of(value);
    paint->recipe.via_at = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_GRADIENT_VIA_AT), paint->recipe.via_at, 1, 99);
    apply_fill_glow(c, st, when, &paint->recipe.light);
}

/* A stated `gradient-shape`: radial or conic, else back to a plain ramp from one an earlier class gave. */
static void fill_ramp_shape(ctx_t *context, paint_recipe_t *recipe, int shape)
{
#if PAINT_WITH_CONIC
    (void) context;
#endif
    if (shape == LUMIVV_RADIAL) recipe->ramp = PAINT_RAMP_RADIAL;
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
    recipe->grain = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_GRAIN), recipe->grain, 0, 20);
    recipe->seed = (uint8_t) fill_number(patched_in(c, st, when, LUMIK_FILL_SEED), recipe->seed, 0, 255);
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

#else   /* an image without fills: the keys are known and drawn as nothing */
typedef struct paint_s paint_t;

static bool fill_key(int key) { (void) key; return false; }
#endif
