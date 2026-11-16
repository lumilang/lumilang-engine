#pragma once
/* @req MEA-8
 *
 * What one render costs, counted rather than timed, so the same input gives the same numbers on every run: the
 * fuzz targets (fuzz_lumilang.c's perf and estimate) and render_harness --counters read it. Host builds only.
 */
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "lvgl.h"

typedef enum {
    COST_INVALIDATED_PIXELS,   /* area asked to redraw, outside a refresh; overlapping asks counted each */
    COST_DRAWN_PIXELS,         /* area flushed */
    COST_FRAME_PIXELS_MAX,     /* the largest one frame flushed */
    COST_FRAMES,               /* refreshes that drew */
    COST_WORK_UNITS,           /* code edges executed, engine and LVGL: a fuzz perf build only, else 0 */
    COST_POOL_BUILT,           /* pool taken (free_size's drop) once drawn, against the screen before */
    COST_POOL_PEAK,            /* the most taken meanwhile, drawing included: the fuzz allocator only, else 0 */
    COST_HEAP_BUILT,           /* heap held once drawn, against the screen before, where records live: a counted heap only, else 0 */
    COST_HEAP_PEAK,            /* the most held meanwhile, drawing included */
    COST_POOL_ESTIMATE,        /* budget_check()'s charge for the document */
    COST_NODES,                /* widgets built: the caller's, from lumilang_report_t */
    COST_NODES_ESTIMATE,       /* widgets budget_check() counted */
    COST_LAYOUTS,              /* engine counters from here: lumilang_debug.h names each */
    COST_STATE_READS,
    COST_POINT_EVALS,
    COST_NUMBER_PARSES,
    COST_TRIG_RUNS,
    COST_CLASS_RESOLVES,
    COST_CLASS_PROBES,
    COST_EXPR_PROBES,
    COST_SCOPE_COMPILES,
    COST_RASTER_PIXELS,        /* pixels rasterised by every draw since the document was built (lumilang_pixel_meter, lumilang_debug.h): 0 in a build without LUMILANG_PIXEL_METER */
    COST_RASTER_CALLS,         /* the blend calls, polygon fills and kernel nodes that wrote them */
    COST_RASTER_KERNEL_PIXELS, /* of them, the per-pixel kernels' (ramp, grain, glow, shadow): the dear ones */
    COST_SCREEN_PIXELS,        /* the display's width x height: raster_pixels over it, per draw, is the overdraw */
    COST_COUNTERS
} cost_counter_t;

extern const char *const cost_counter_names[COST_COUNTERS];

/* Counts this display's invalidations and frames from now on; their bands come through cost_probe_flushed(). */
void cost_probe_attach(lv_display_t *display);
/* A band the display's flush sends, from its flush callback: LumiLang's frame sends no flush event. */
void cost_probe_flushed(const lv_area_t *area);
/* Starts a measurement: pixel and work counts zeroed, the engine's counters and the pool read. */
void cost_probe_begin(void);
/* Ends it: every counter, each the change since cost_probe_begin(). */
void cost_probe_end(uint64_t counts[COST_COUNTERS]);
/* One JSON object, no newline. */
void cost_probe_print(FILE *out, const uint64_t counts[COST_COUNTERS]);
/* FUZZ_LUMILANG_HOT=1: the functions that ran the most edges since cost_probe_begin(), as JSON; a perf build only. */
void cost_probe_print_hot(FILE *out, int count);
