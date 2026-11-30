#pragma once
/* The frame-timing stamps a lab build's module reads (display-fleet-private: lumilang-mcp/debug/framebench). Unless
 * LUMILANG_FRAMEBENCH is defined, which PANEL_FRAMEBENCH alone does, every stamp is nothing: no CI or release image, no
 * render.wasm and no default host build holds one. @req MEA-12 */
#ifndef LUMILANG_FRAMEBENCH
#define LUMILANG_FRAMEBENCH 0
#endif

#if LUMILANG_FRAMEBENCH
#include <stdint.h>
/* Where in one frame a stamp is taken. A begin and its end bracket a span; `value` and `area` (an lv_area_t) say what the span covered. */
typedef enum {
    LUMILANG_FRAME_BEGIN,           /* refresh_frame_cb() entered */
    LUMILANG_FRAME_END,             /* refresh_frame_cb() left */
    LUMILANG_FRAME_LAYOUT_BEGIN,    /* a layout pass over the tree */
    LUMILANG_FRAME_LAYOUT_END,
    LUMILANG_FRAME_AREA,            /* a dirty area about to be drawn: `area` */
    LUMILANG_FRAME_BAND_BEGIN,      /* one band of it: `area` */
    LUMILANG_FRAME_DISPATCH_BEGIN,  /* the band's LVGL draw tasks start: `value` queued */
    LUMILANG_FRAME_DISPATCH_END,
    LUMILANG_FRAME_WAIT_BEGIN,      /* waiting for the previous flush: `value` 1 when one is pending */
    LUMILANG_FRAME_WAIT_END,
    LUMILANG_FRAME_FLUSH_BEGIN,     /* the port's flush callback: `value` 1 for the frame's last band, `area` */
    LUMILANG_FRAME_FLUSH_END,
    LUMILANG_FRAME_FLUSH_DONE,      /* the port says a flush reached the glass (an interrupt or a task): `value` 1 for the last band */
    LUMILANG_FRAME_SERVICE,         /* the UI task's control pass, once a loop */
    LUMILANG_FRAME_POINTS
} lumilang_frame_point_t;
/* NULL until the module's constructor sets it. */
extern void (*lumilang_frame_hook)(lumilang_frame_point_t point, uint32_t value, const void *area);   /* `area` is an lv_area_t: the module has LVGL, this header must not */
/* A bit per point a linked module reads, set by the lumilang component's build; the other stamps compile to nothing. */
#ifndef LUMILANG_FRAME_POINTS_READ
#define LUMILANG_FRAME_POINTS_READ (~0u)
#endif
#define LUMILANG_FRAME_STAMP(point, value, area) \
    do { if (((LUMILANG_FRAME_POINTS_READ) >> (point) & 1u) && lumilang_frame_hook) lumilang_frame_hook((point), (uint32_t) (value), (area)); } while (0)
/* The glass inside `area` (an lv_area_t) is drawn again by LumiLang's next frame. */
void lumilang_redraw_area(const void *area);
#else
#define LUMILANG_FRAME_STAMP(point, value, area) ((void) 0)
#endif
