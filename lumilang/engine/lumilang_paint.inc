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
#ifdef LUMILANG_LVGL_MOCK
#undef LUMILANG_FILL
#define LUMILANG_FILL 0   /* the mock has no draw events: lumilang.c's decisions are tested without a fill */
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
 * `cover` NULL is whole. A coverage that changes (a glow, a rounded edge) mixes dithered, so its levels never band. */
/* @cost O(count) per call; count <= PAINT_CHUNK */
static void paint_blend(uint16_t *destination, const uint16_t *fresh, const lv_opa_t *cover, int32_t count, lv_opa_t opacity, bool swap,
                        int32_t x, int32_t y)
{
    for (int32_t index = 0; index < count; index++) {
        lv_opa_t alpha = cover ? LV_OPA_MIX2(cover[index], opacity) : opacity;
        if (alpha <= LV_OPA_MIN) continue;
        uint32_t dither = cover ? (PAINT_BAYER[((y & 3) << 2) + ((x + index) & 3)] * 2u + 1u) * 0x200801U : 0;
        uint16_t under = swap ? (uint16_t) ((destination[index] >> 8) | (destination[index] << 8)) : destination[index];
        uint16_t mixed = alpha >= LV_OPA_MAX ? fresh[index] : rast_mix565d(fresh[index], under, alpha, dither);
        destination[index] = swap ? (uint16_t) ((mixed >> 8) | (mixed << 8)) : mixed;
    }
}

/* Row `y` of a layer LVGL will not let us write: runs of one colour and coverage, each one `lv_draw_rect()`. */
/* @cost O(w) per row, one LVGL task a run; w <= 800; bounded: the run scan shares the row's one sweep */
static void paint_row_runs(lv_layer_t *layer, const paint_frame_t *frame, const lv_area_t *box, int32_t x, int32_t y,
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

/* One row of the clip written into an RGB565 buffer: whole where the corner mask leaves it so. */
/* @cost O(w) per row; w <= 800; bounded: the chunk loop is the row's one sweep */
static void paint_row_direct(const paint_frame_t *frame, const rast_target_t *target, const lv_area_t *box, int32_t y,
                             const lv_opa_t *cover, lv_opa_t opacity)
{
    int32_t x = target->clip.x1, count = target->clip.x2 - x + 1;
    uint16_t *destination = (uint16_t *) (target->base + (size_t) (y - target->clip.y1) * (size_t) target->stride);
    bool swap = target->cf == LV_COLOR_FORMAT_RGB565_SWAPPED;
    if (!cover && opacity >= LV_OPA_MAX && !swap) {
        paint_row(frame, x - box->x1, y - box->y1, count, destination);
        return;
    }
    uint16_t fresh[PAINT_CHUNK];
    for (int32_t done = 0; done < count; done += PAINT_CHUNK) {
        int32_t span = count - done < PAINT_CHUNK ? count - done : PAINT_CHUNK;
        paint_row(frame, x + done - box->x1, y - box->y1, span, fresh);
        paint_blend(destination + done, fresh, cover ? cover + done : NULL, span, opacity, swap, x + done, y);
    }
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
static bool paint_row_cover(const paint_frame_t *frame, const lv_area_t *box, rast_clip_t *clip, lv_opa_t *glow_coverage,
                            int32_t x, int32_t y, int32_t count, lv_opa_t opacity, const lv_opa_t **cover)
{
    *cover = NULL;
    if (clip && (y < clip->rect.y1 + clip->rout || y > clip->rect.y2 - clip->rout)) {
        memset(clip->buf, LV_OPA_COVER, (size_t) count);
        lv_draw_sw_mask_res_t result = lv_draw_sw_mask_apply(clip->masks, clip->buf, x, y, count);
        if (result == LV_DRAW_SW_MASK_RES_TRANSP) return false;
        if (result == LV_DRAW_SW_MASK_RES_CHANGED) *cover = clip->buf;
    }
    if (glow_coverage) {
        const bool inks = PAINT_WITH_INKS && (frame->recipe->flags & PAINT_INKS);
        paint_glow_row(frame, x - box->x1, y - box->y1, count, glow_coverage);
        for (int32_t index = 0; (*cover || inks) && index < count; index++) {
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

/* `paint` over `box`, in the band the layer holds; rounded under LVGL's own corner mask by `radius`. A node's fill and
 * a light in a `shapes` group both draw here. */
/* @cost O(w x h) per draw; the clip's pixels, w <= 800, h <= 40 a band */
#if LUMILANG_RECORDS
static void paint_draw(lv_layer_t *layer, const paint_t *paint, const lv_area_t *box, int32_t radius, lv_opa_t opacity)
#else
static void paint_draw(lv_layer_t *layer, const paint_t *paint, const lv_area_t *box, int32_t radius)
#endif
{
#if LUMILANG_RECORDS
    opacity = LV_OPA_MIX2(layer->opa, opacity);
#else
    lv_opa_t opacity = LV_OPA_MIX2(layer->opa, paint->opacity);
#endif
    if (opacity <= LV_OPA_MIN) return;
    rast_target_t target;
    rast_clip_t clip_storage;
    rast_clip_t *clip = line_fill_clip_build(&clip_storage, radius, box);
    if (rast_target(layer, box, paint->stop[0], opacity, NULL, &target)) {
        paint_recipe_t recipe;
        paint_frame_t frame;
        paint_frame_open(&frame, &recipe, paint, box);
        bool direct = target.base && target.bpp == 2
                      && (target.cf == LV_COLOR_FORMAT_RGB565 || target.cf == LV_COLOR_FORMAT_RGB565_SWAPPED);
        int32_t full_count = target.clip.x2 - target.clip.x1 + 1;
        lv_opa_t *glow_coverage = recipe.light.glow ? lv_malloc((size_t) full_count) : NULL;
        const lv_opa_t blend = paint_cover_opacity(&recipe, glow_coverage, opacity);
        int32_t rows = 0;   /* rows the kernel ran: the meter counts the node once, not each row */
        for (int32_t y = target.clip.y1; y <= target.clip.y2; y++) {
            int32_t x = target.clip.x1, count = target.clip.x2 - x + 1;
            const lv_opa_t *cover;
            if (!paint_row_cover(&frame, box, clip, glow_coverage, x, y, count, opacity, &cover)) continue;
            if (direct) paint_row_direct(&frame, &target, box, y, cover, blend);
            else paint_row_runs(layer, &frame, box, x, y, count, cover, blend);
            rows++;
        }
        PIXEL_METER_CALL(LUMILANG_PX_KERNEL);
        if (direct) PIXEL_METER_PX(LUMILANG_PX_KERNEL, (int64_t) rows * full_count);   /* a runs row's pixels are LVGL's blends, hinted kernel */
        (void) rows;
        if (glow_coverage) lv_free(glow_coverage);
    }
    line_fill_clip_free(clip);
}

/* The node's box painted; drawn before the node's border and children, so they lie over it. */
/* @cost O(w x h) per draw; as paint_draw */
static void paint_draw_callback(lv_event_t *event)
{
    const paint_t *paint = lv_event_get_user_data(event);
    lv_obj_t *widget = lv_event_get_target_obj(event);
    lv_area_t box;
    lv_obj_get_coords(widget, &box);
    paint_draw(lv_event_get_layer(event), paint, &box, lv_obj_get_style_radius(widget, LV_PART_MAIN));
}

static paint_t *paint_of(lv_obj_t *widget) { return event_user_data(widget, paint_draw_callback); }

#if LUMILANG_CACHE_PART
/* Whether the fill alone hides what is under it: opaque and no glow; its box's corners and reach are the caller's. */
static bool paint_covers(const paint_t *paint) { return paint->opacity >= LV_OPA_MAX && !paint->recipe.light.glow; }

/* Whether the fill covers every pixel of its square box: then what lies under it never shows. A glow never does, so as
 * its own cached surface it is drawn over the one plain colour under it, or refused and named, never over nothing. */
static bool paint_opaque(lv_obj_t *widget)
{
    return paint_covers(paint_of(widget)) && !lv_obj_get_style_radius(widget, LV_PART_MAIN)
        && !lv_obj_get_ext_draw_size(widget);
}
#endif

static void paint_delete_callback(lv_event_t *event)
{
    free(lv_event_get_user_data(event));
}

/* ----------------------------------------------------- the node's keys --- */

/* Whether a class body states any of the fill's keys; a light's focus is one, so a class of its own still places it. */
/* @cost O(keys) per class; keys <= 48 (schema $defs/style) */
static bool fill_stated(lumiv_t body)
{
    LUMIV_FOREACH(value, body) {
        int key = lumiv_key(value);
        if ((key >= LUMIK_GRADIENT_SHAPE && key <= LUMIK_FILL_BLUR) || key == LUMIK_FILL_GLOW_AT) return true;
    }
    return false;
}

/* Whether a class, or any size class's patch of it, states a fill key: the node then paints itself. */
/* @cost O(keys) per class; keys <= 48, six patches */
static bool fill_states(lumiv_t style)
{
    lumiv_t when = lumiv_get(style, LUMIK_WHEN);
    if (fill_stated(style)) return true;
    for (int size_class = 0; lumiv_ok(when) && size_class < N_CLASSES; size_class++)
        if (fill_stated(lumiv_get(when, LUMIK_CLASS_FIRST + size_class))) return true;
    return false;
}

#if LUMILANG_RECORDS
/* A fill at its defaults, lumilang_calloc'd: a flat dithered `bg`, the ink `outline`, opaque; NULL with no memory. */
static paint_t *paint_new(void)
#else
static paint_t *paint_make(lv_obj_t *widget)
#endif
#if LUMILANG_RECORDS
{
    paint_t *paint = lumilang_calloc(1, sizeof *paint);
    if (!paint) return NULL;
    paint->recipe = (paint_recipe_t) { .stops = 1, .level = 25, .pitch = 6, .angle_step = 1, .alpha = 100, .count = 16, .via_at = 50,
                                   .flags = PAINT_DITHER };
    paint->stop[0] = paint->stop[1] = paint->stop[2] = token_by_id(LUMIVV_BG);
    paint->ink = token_by_id(LUMIVV_OUTLINE);
    paint->opacity = LV_OPA_COVER;
    return paint;
}

/* The node's fill, made at its first class that states one and drawn before the node's own box. */
static paint_t *paint_make(lv_obj_t *widget)
{
    paint_t *paint = paint_of(widget);
    if (paint) return paint;
    paint = paint_new();
    if (!paint) return NULL;
    lv_obj_add_event_cb(widget, paint_draw_callback, LV_EVENT_DRAW_MAIN_BEGIN, paint);
    lv_obj_add_event_cb(widget, paint_delete_callback, LV_EVENT_DELETE, paint);
    return paint;
}
#else
{
    paint_t *paint = paint_of(widget);
    if (paint) return paint;
    paint = lumilang_calloc(1, sizeof *paint);
    if (!paint) return NULL;
    paint->recipe = (paint_recipe_t) { .stops = 1, .level = 25, .pitch = 6, .angle_step = 1, .alpha = 100, .count = 16, .via_at = 50,
                                   .flags = PAINT_DITHER };
    paint->stop[0] = paint->stop[1] = paint->stop[2] = token_by_id(LUMIVV_BG);
    paint->ink = token_by_id(LUMIVV_OUTLINE);
    paint->opacity = LV_OPA_COVER;
    lv_obj_add_event_cb(widget, paint_draw_callback, LV_EVENT_DRAW_MAIN_BEGIN, paint);
    lv_obj_add_event_cb(widget, paint_delete_callback, LV_EVENT_DELETE, paint);
    return paint;
}
#endif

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

/* A class's fill keys onto the node's paint. */
static void apply_fill(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when)   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
{
    paint_t *paint = paint_make(o);
    if (paint) apply_fill_to(c, paint, st, when);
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

/* After every class: LVGL's own background would draw over the paint's edge and opacity, so the node has none. */
static void paint_settle(ctx_t *context, lv_obj_t *widget, lv_opa_t opacity)
{
    paint_t *paint = paint_of(widget);
    if (!paint) return;
    paint_settle_in(context, paint, opacity);
    lv_obj_set_style_bg_opa(widget, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_bg_color(widget, paint->stop[0], LV_PART_MAIN);
}

/* The ground a node's fill gives text over it: its two end stops; false when it is not a fill that hides what is under. */
bool lumilang_node_fill_ends(lv_obj_t *node, lv_color_t *near_stop, lv_color_t *far_stop)
{
    const paint_t *paint = paint_of(node);
    if (!paint || paint->opacity < LV_OPA_80) return false;
    *near_stop = paint->stop[0];
    *far_stop = paint->recipe.stops > 1 ? paint->stop[2] : paint->stop[0];
    return true;
}

#else   /* an image without fills: the keys are known and drawn as nothing */
typedef struct paint_s paint_t;

static paint_t *paint_of(lv_obj_t *widget) { (void) widget; return NULL; }
static inline bool paint_opaque(lv_obj_t *widget) { (void) widget; return false; }
static bool fill_states(lumiv_t style) { (void) style; return false; }
static void apply_fill(ctx_t *c, lv_obj_t *o, lumiv_t st, lumiv_t when) { (void) c; (void) o; (void) st; (void) when; }   // namecheck: ok lumilang/test_lumilang.py reads the paint path in this shape
static void paint_settle(ctx_t *context, lv_obj_t *widget, lv_opa_t opacity) { (void) context; (void) widget; (void) opacity; }
bool lumilang_node_fill_ends(lv_obj_t *node, lv_color_t *near_stop, lv_color_t *far_stop)
{
    (void) node; (void) near_stop; (void) far_stop;
    return false;
}
#endif
