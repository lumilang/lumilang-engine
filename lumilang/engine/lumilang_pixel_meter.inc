#pragma once
/* The pixel meter's engine side: LVGL's per-blend counts and the engine's own rows filed per refresh as the first, the
 * last and the running total, the display's flushed area beside them, the JSON of it, and the one-line counters the
 * drawing parts call, which are nothing when LUMILANG_PIXEL_METER is 0. A part of lumilang.c. @req MEA-8 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#if LUMILANG_PIXEL_METER
/* The host-tier LVGL patch 0020 (plugin/host/patches/lvgl): lv_draw_sw_blend() adds each call's area to its category's slot; a
 * `hint` that is not 0 is 1 + the category the engine names for the LVGL draws it is about to ask of it. */
extern uint64_t lv_pixel_meter_px[LUMILANG_PX_KINDS], lv_pixel_meter_calls[LUMILANG_PX_KINDS], lv_pixel_meter_flushed;
extern uint8_t lv_pixel_meter_hint;

static lumilang_pixel_meter_t s_pixel_meter;
static uint8_t s_pixel_meter_kind = LUMILANG_PX_POLY;    /* what lumilang_poly_raster.inc's span writers count their pixels as */

#define PIXEL_METER_PX(kind, count) do { if ((count) > 0) lv_pixel_meter_px[kind] += (uint64_t) (count); } while (0)   /* pixels written */
#define PIXEL_METER_CALL(kind) (lv_pixel_meter_calls[kind]++)                                               /* a fill, a node: set-up paid */
#define PIXEL_METER_ADD(kind, count) do { PIXEL_METER_CALL(kind); PIXEL_METER_PX(kind, count); } while (0)
#define PIXEL_METER_SPAN(count) PIXEL_METER_PX(s_pixel_meter_kind, count)
#define PIXEL_METER_KIND(kind) (s_pixel_meter_kind = (uint8_t) (kind))
#define PIXEL_METER_HINT(kind) (lv_pixel_meter_hint = (uint8_t) ((kind) + 1))
#define PIXEL_METER_UNHINT() (lv_pixel_meter_hint = 0)
/* A fill LVGL would have blended, filed as patch 0020 files its blend: under the caller's hint, else flat when opaque. */
#define PIXEL_METER_FILL(opacity, count) PIXEL_METER_ADD(lv_pixel_meter_hint ? lv_pixel_meter_hint - 1 : (opacity) == LV_OPA_COVER ? LUMILANG_PX_FLAT : LUMILANG_PX_BLEND, count)
#define PIXEL_METER_FLUSHED(area) (lv_pixel_meter_flushed += (uint64_t) lv_area_get_size(area))   /* the area a flush hands the port */
#define pixel_meter_begin() lumilang_pixel_meter_reset()

void lumilang_pixel_meter_reset(void)
{
    memset(&s_pixel_meter, 0, sizeof s_pixel_meter);
    s_pixel_meter.version = LUMILANG_PIXEL_METER_VERSION;
    memset(lv_pixel_meter_px, 0, sizeof lv_pixel_meter_px);
    memset(lv_pixel_meter_calls, 0, sizeof lv_pixel_meter_calls);
    lv_pixel_meter_flushed = 0;
}

const lumilang_pixel_meter_t *lumilang_pixel_meter(void)
{
    return &s_pixel_meter;
}

/* A refresh begins: what LVGL and the engine counted since the last one ended was no draw of this document. */
static void pixel_meter_refresh_start(lv_display_t *display)
{
    memset(lv_pixel_meter_px, 0, sizeof lv_pixel_meter_px);
    memset(lv_pixel_meter_calls, 0, sizeof lv_pixel_meter_calls);
    lv_pixel_meter_flushed = 0;
    s_pixel_meter.version = LUMILANG_PIXEL_METER_VERSION;
    s_pixel_meter.screen_px = (uint32_t) lv_display_get_horizontal_resolution(display) * (uint32_t) lv_display_get_vertical_resolution(display);
}

/* A refresh ends: one that rasterised or flushed something is a draw. */
/* @cost O(1) per refresh; bounded: LUMILANG_PX_KINDS (8) kinds */
static void pixel_meter_refresh_ready(void)
{
    lumilang_pixel_meter_draw_t draw = { .flushed_px = lv_pixel_meter_flushed };
    for (int kind = 0; kind < LUMILANG_PX_KINDS; kind++) {
        draw.px[kind] = lv_pixel_meter_px[kind];
        draw.calls[kind] = lv_pixel_meter_calls[kind];
        draw.raster_px += draw.px[kind];
        draw.raster_calls += draw.calls[kind];
    }
    if (!draw.raster_px && !draw.flushed_px) return;
    if (!s_pixel_meter.draws) s_pixel_meter.first = draw;
    s_pixel_meter.last = draw;
    s_pixel_meter.draws++;
    for (int kind = 0; kind < LUMILANG_PX_KINDS; kind++) {
        s_pixel_meter.total.px[kind] += draw.px[kind];
        s_pixel_meter.total.calls[kind] += draw.calls[kind];
    }
    s_pixel_meter.total.raster_px += draw.raster_px;
    s_pixel_meter.total.raster_calls += draw.raster_calls;
    s_pixel_meter.total.flushed_px += draw.flushed_px;
}

/* numerator / denominator as a decimal of three places, 0 when the denominator is 0. */
static void pixel_meter_ratio(char *out, size_t cap, uint64_t numerator, uint64_t denominator)
{
    uint64_t milli = denominator ? (numerator * 1000 + denominator / 2) / denominator : 0;
    snprintf(out, cap, "%llu.%03llu", (unsigned long long) (milli / 1000), (unsigned long long) (milli % 1000));
}

/* Appends to `out` at `*at`; a text that no longer fits runs `*at` past `cap`, which the callers return as 0. */
static void pixel_meter_put(char *out, size_t cap, size_t *at, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    int put = vsnprintf(*at < cap ? out + *at : NULL, *at < cap ? cap - *at : 0, format, args);
    va_end(args);
    *at += put > 0 ? (size_t) put : 0;
}

/* The estimate's prices, written by tools/pixel_meter_fit.py from tools/pixel-meter-prices.json; a test holds the two. */
/* pixel_meter_fit.py: prices begin */
/* C3-class instructions, 1/256 each, a pixel and a call of each kind; PIXEL_METER_REFRESH_INSTRUCTIONS a refresh's own. [I] */
static const uint32_t PIXEL_METER_PIXEL_PRICE[LUMILANG_PX_KINDS] = { 0, 0, 0, 52798, 7759, 4943, 0, 0 };
static const uint32_t PIXEL_METER_CALL_PRICE[LUMILANG_PX_KINDS] = { 937735, 937735, 937735, 0, 1381480, 937735, 937735, 937735 };
#define PIXEL_METER_REFRESH_INSTRUCTIONS 1113923u
#define PIXEL_METER_FRAME_INSTRUCTIONS 2500000u
/* pixel_meter_fit.py: prices end */
static const char *const PIXEL_METER_NAMES[LUMILANG_PX_KINDS] = { "flat", "blend", "masked", "kernel", "poly", "image", "text", "other" };

/* @cost O(1) per call; bounded: LUMILANG_PX_KINDS (8) kinds */
uint64_t lumilang_pixel_meter_estimate_instructions(const lumilang_pixel_meter_draw_t *draw, uint32_t refreshes)
{
    uint64_t scaled = 0;
    for (int kind = 0; kind < LUMILANG_PX_KINDS; kind++) scaled += draw->px[kind] * PIXEL_METER_PIXEL_PRICE[kind] + draw->calls[kind] * PIXEL_METER_CALL_PRICE[kind];
    return (scaled + 128) / 256 + PIXEL_METER_REFRESH_INSTRUCTIONS * (uint64_t) refreshes;
}

/* @cost O(1) per call; bounded: LUMILANG_PX_KINDS (8) kinds */
size_t lumilang_pixel_meter_draw_json(const lumilang_pixel_meter_draw_t *draw, uint32_t screen_px, uint32_t refreshes, char *out, size_t cap)
{
    char overdraw[24], versus[24], share[24], frames[24];
    uint64_t estimate = lumilang_pixel_meter_estimate_instructions(draw, refreshes);
    pixel_meter_ratio(overdraw, sizeof overdraw, draw->raster_px, screen_px);
    pixel_meter_ratio(versus, sizeof versus, draw->raster_px, draw->flushed_px);
    pixel_meter_ratio(share, sizeof share, draw->px[LUMILANG_PX_KERNEL], draw->raster_px);
    pixel_meter_ratio(frames, sizeof frames, estimate, PIXEL_METER_FRAME_INSTRUCTIONS);
    size_t at = 0;
    pixel_meter_put(out, cap, &at, "{\"raster_px\":%llu,\"raster_calls\":%llu", (unsigned long long) draw->raster_px,
                 (unsigned long long) draw->raster_calls);
    for (int kind = 0; kind < LUMILANG_PX_KINDS; kind++)
        pixel_meter_put(out, cap, &at, ",\"%s\":%llu,\"%s_calls\":%llu", PIXEL_METER_NAMES[kind], (unsigned long long) draw->px[kind],
                     PIXEL_METER_NAMES[kind], (unsigned long long) draw->calls[kind]);
    pixel_meter_put(out, cap, &at, ",\"flushed_px\":%llu,\"overdraw\":%s,\"vs_flushed\":%s,\"kernel_share\":%s,"
                 "\"est_instr\":%llu,\"est_frames\":%s}", (unsigned long long) draw->flushed_px, overdraw, versus, share,
                 (unsigned long long) estimate, frames);
    return at < cap ? at : 0;
}

/* @cost O(1) per call; bounded: three draws of LUMILANG_PX_KINDS (8) kinds */
size_t lumilang_pixel_meter_json(const lumilang_pixel_meter_t *meter, char *out, size_t cap)
{
    static const char *const names[3] = { "first", "last", "total" };
    const lumilang_pixel_meter_draw_t *draws[3] = { &meter->first, &meter->last, &meter->total };
    size_t at = 0;
    pixel_meter_put(out, cap, &at, "{\"v\":%u,\"screen_px\":%u,\"draws\":%u", (unsigned) meter->version,
                 (unsigned) meter->screen_px, (unsigned) meter->draws);
    for (int part = 0; part < 3; part++) {
        pixel_meter_put(out, cap, &at, ",\"%s\":", names[part]);
        size_t wrote = at < cap ? lumilang_pixel_meter_draw_json(draws[part], meter->screen_px, part == 2 ? meter->draws : 1, out + at, cap - at) : 0;
        if (!wrote) return 0;
        at += wrote;
    }
    pixel_meter_put(out, cap, &at, "}");
    return at < cap ? at : 0;
}
#else
#define PIXEL_METER_PX(kind, count) ((void) 0)
#define PIXEL_METER_CALL(kind) ((void) 0)
#define PIXEL_METER_ADD(kind, count) ((void) 0)
#define PIXEL_METER_SPAN(count) ((void) 0)
#define PIXEL_METER_KIND(kind) ((void) 0)
#define PIXEL_METER_HINT(kind) ((void) 0)
#define PIXEL_METER_UNHINT() ((void) 0)
#define PIXEL_METER_FILL(opacity, count) ((void) 0)
#define PIXEL_METER_FLUSHED(area) ((void) 0)
#define pixel_meter_refresh_start(display) ((void) 0)
#define pixel_meter_refresh_ready() ((void) 0)
#define pixel_meter_begin() ((void) 0)
#endif
