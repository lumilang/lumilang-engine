/* @req MEA-8
 *
 * cost_probe.h's counters. Pixels come from the display's own events, pool bytes from lv_mem_monitor(), the
 * engine's counts from lumilang_debug.h, heap bytes from cmp_heap.c where it is linked, and work units from fuzz_lumilang.py's perf build: there the engine and LVGL
 * are compiled with -fsanitize-coverage=trace-pc and each object's __sanitizer_cov_trace_pc renamed to
 * cost_probe_edge() (libFuzzer defines the original), so every edge executed is one call here.
 */
#include "cost_probe.h"

#include <stdlib.h>
#include <string.h>

#include "lumilang.h"
#include "lumilang_debug.h"
#include "../../panel/test/lvglcmp/cmp_heap.h"

const char *const cost_counter_names[COST_COUNTERS] = {
    "invalidated_pixels", "drawn_pixels", "frame_pixels_max", "frames", "work_units", "pool_built", "pool_peak",
    "heap_built", "heap_peak",
    "pool_estimate", "nodes", "nodes_estimate", "layouts", "state_reads", "point_evals", "number_parses",
    "trig_runs", "class_resolves", "class_probes", "expr_probes", "scope_compiles", "raster_pixels", "raster_calls",
    "raster_kernel_pixels", "screen_pixels",
};

/* lv_mem_core_fuzz.c's; absent where LVGL's own allocator runs, whose high-water mark cannot be reset. */
void fuzz_pool_peak_reset(void) __attribute__((weak));
/* cmp_heap.c's, which render_harness links with the allocator wrapped; absent from the fuzz targets. */
void cmp_heap_read(cmp_heap_t *out) __attribute__((weak));
void cmp_heap_mark(void) __attribute__((weak));
/* The sanitizer runtime's; absent outside a sanitizer build. */
void __sanitizer_symbolize_pc(void *address, const char *format, char *out, size_t size) __attribute__((weak));   // namecheck: ok the sanitizer runtime's name

static uint64_t s_invalidated, s_drawn, s_frame, s_frame_max, s_frames, s_edges;
static bool s_refreshing;
static uint64_t s_engine_before[COST_COUNTERS];
static size_t s_pool_before, s_heap_before;

/* The engine's cumulative counters, at the indices cost_counter_t gives them. */
static void engine_counts(uint64_t counts[COST_COUNTERS])
{
    uint32_t state_reads, point_evals;
    lumilang_eval_debug_counts(&state_reads, &point_evals);
    counts[COST_LAYOUTS] = lumilang_layout_debug_count();
    counts[COST_STATE_READS] = state_reads;
    counts[COST_POINT_EVALS] = point_evals;
    counts[COST_NUMBER_PARSES] = lumilang_eval_debug_parses();
    counts[COST_TRIG_RUNS] = lumilang_value_debug_trig_runs();
    counts[COST_CLASS_RESOLVES] = lumilang_class_debug_count();
    counts[COST_CLASS_PROBES] = lumilang_class_debug_probes();
    counts[COST_EXPR_PROBES] = lumilang_expr_debug_probes();
    counts[COST_SCOPE_COMPILES] = (uint64_t) lumilang_scope_debug_compiles();
}

static uint64_t area_pixels(const lv_area_t *area)
{
    return (uint64_t) lv_area_get_width(area) * (uint64_t) lv_area_get_height(area);
}

/* An invalidation inside a refresh is LVGL probing a band's rounding, not a request: skipped. */
static void display_event(lv_event_t *event)
{
    switch (lv_event_get_code(event)) {
    case LV_EVENT_INVALIDATE_AREA:
        if (!s_refreshing) s_invalidated += area_pixels(lv_event_get_param(event));
        break;
    case LV_EVENT_REFR_START:
        s_refreshing = true;
        s_frame = 0;
        break;
    case LV_EVENT_FLUSH_START:
        s_frame += area_pixels(lv_event_get_param(event));
        break;
    case LV_EVENT_REFR_READY:
        s_refreshing = false;
        s_drawn += s_frame;
        if (s_frame) s_frames++;
        if (s_frame > s_frame_max) s_frame_max = s_frame;
        break;
    default:
        break;
    }
}

void cost_probe_attach(lv_display_t *display)
{
    lv_display_add_event_cb(display, display_event, LV_EVENT_ALL, NULL);
}

/* ------------------------------------------------------------ work units -- */

#define HOT_SLOTS (1u << 15)
typedef struct {
    uintptr_t address;   /* a return address inside the instrumented function */
    uint64_t edges;
} hot_slot_t;
static hot_slot_t *s_hot;   /* HOT_SLOTS of them, allocated only under FUZZ_LUMILANG_HOT */
static int s_hot_on = -1;   /* -1: FUZZ_LUMILANG_HOT not read yet */

/* Hazard: compiled with trace-pc, this would count, and call, itself. */
void cost_probe_edge(void)
{
    s_edges++;
    if (s_hot_on < 1) return;
    uintptr_t address = (uintptr_t) __builtin_return_address(0);   /* 64 slots taken: its edges miss the table only */
    for (uint32_t probe = 0, slot = (uint32_t) (address >> 2) & (HOT_SLOTS - 1); probe < 64; probe++) {
        if (s_hot[slot].address == address || !s_hot[slot].address) {
            s_hot[slot].address = address;
            s_hot[slot].edges++;
            return;
        }
        slot = (slot + 1) & (HOT_SLOTS - 1);
    }
}

static int by_edges(const void *left, const void *right)
{
    uint64_t first = ((const hot_slot_t *) left)->edges, second = ((const hot_slot_t *) right)->edges;
    return first < second ? 1 : first > second ? -1 : 0;
}

void cost_probe_print_hot(FILE *out, int count)
{
    enum { SYMBOLISED = 400, NAME = 256 };
    static struct {
        char name[NAME];
        uint64_t edges;
    } functions[SYMBOLISED];
    int function_count = 0;
    if (!s_hot) {
        fputs("[]", out);
        return;
    }
    qsort(s_hot, HOT_SLOTS, sizeof s_hot[0], by_edges);
    for (int slot = 0; slot < SYMBOLISED && s_hot[slot].edges && __sanitizer_symbolize_pc; slot++) {
        char name[NAME];
        __sanitizer_symbolize_pc((void *) s_hot[slot].address, "%f %s", name, sizeof name);
        int found = 0;
        while (found < function_count && strcmp(functions[found].name, name)) found++;
        if (found == function_count) {
            snprintf(functions[function_count].name, NAME, "%s", name);
            functions[function_count++].edges = 0;
        }
        functions[found].edges += s_hot[slot].edges;
    }
    qsort(functions, (size_t) function_count, sizeof functions[0], by_edges);
    fputc('[', out);
    for (int index = 0; index < function_count && index < count; index++) {
        char *space = strchr(functions[index].name, ' ');
        if (space) *space = 0;
        fprintf(out, "%s{\"function\":\"%s\",\"file\":\"%s\",\"edges\":%llu}", index ? "," : "", functions[index].name,
                space ? space + 1 : "", (unsigned long long) functions[index].edges);
    }
    fputc(']', out);
}

/* ------------------------------------------------------------ measuring -- */

void cost_probe_begin(void)
{
    if (s_hot_on < 0) s_hot_on = getenv("FUZZ_LUMILANG_HOT") != NULL;
    s_invalidated = s_drawn = s_frame_max = s_frames = s_edges = 0;
    if (s_hot_on && !s_hot) s_hot = malloc(HOT_SLOTS * sizeof *s_hot);
    if (!s_hot) s_hot_on = 0;
    if (s_hot_on) memset(s_hot, 0, HOT_SLOTS * sizeof *s_hot);
    engine_counts(s_engine_before);
#if LUMILANG_PIXEL_METER
    lumilang_pixel_meter_reset();
#endif
    if (fuzz_pool_peak_reset) fuzz_pool_peak_reset();
    lv_mem_monitor_t monitor;
    lv_mem_monitor(&monitor);
    s_pool_before = monitor.total_size - monitor.free_size;
    if (cmp_heap_read) {
        cmp_heap_t heap;
        cmp_heap_mark();
        cmp_heap_read(&heap);
        s_heap_before = heap.live;
    }
}

void cost_probe_end(uint64_t counts[COST_COUNTERS])
{
    uint64_t edges = s_edges;   /* before anything below adds to it */
    memset(counts, 0, sizeof(uint64_t) * COST_COUNTERS);
    engine_counts(counts);
    for (int counter = COST_LAYOUTS; counter < COST_COUNTERS; counter++)
        if (counter != COST_SCOPE_COMPILES) counts[counter] -= s_engine_before[counter];   /* the document's own */
    lv_mem_monitor_t monitor;
    lv_mem_monitor(&monitor);
    size_t used = monitor.total_size - monitor.free_size;
    counts[COST_INVALIDATED_PIXELS] = s_invalidated;
    counts[COST_DRAWN_PIXELS] = s_drawn;
    counts[COST_FRAME_PIXELS_MAX] = s_frame_max;
    counts[COST_FRAMES] = s_frames;
    counts[COST_WORK_UNITS] = edges;
    counts[COST_POOL_BUILT] = used > s_pool_before ? used - s_pool_before : 0;
    if (fuzz_pool_peak_reset && monitor.max_used > s_pool_before)
        counts[COST_POOL_PEAK] = monitor.max_used - s_pool_before;
    if (cmp_heap_read) {
        cmp_heap_t heap;
        cmp_heap_read(&heap);
        counts[COST_HEAP_BUILT] = heap.live > s_heap_before ? heap.live - s_heap_before : 0;
        counts[COST_HEAP_PEAK] = heap.peak - s_heap_before;
    }
    size_t estimate;
    int estimate_nodes;
    lumilang_budget_debug_estimate(&estimate, &estimate_nodes);
    counts[COST_POOL_ESTIMATE] = estimate;
    counts[COST_NODES_ESTIMATE] = (uint64_t) estimate_nodes;
#if LUMILANG_PIXEL_METER
    const lumilang_pixel_meter_t *meter = lumilang_pixel_meter();
    counts[COST_RASTER_PIXELS] = meter->total.raster_px;
    counts[COST_RASTER_CALLS] = meter->total.raster_calls;
    counts[COST_RASTER_KERNEL_PIXELS] = meter->total.px[LUMILANG_PX_KERNEL];
    counts[COST_SCREEN_PIXELS] = meter->screen_px;
#endif
}

void cost_probe_print(FILE *out, const uint64_t counts[COST_COUNTERS])
{
    fputc('{', out);
    for (int counter = 0; counter < COST_COUNTERS; counter++)
        fprintf(out, "%s\"%s\":%llu", counter ? "," : "", cost_counter_names[counter],
                (unsigned long long) counts[counter]);
    fputc('}', out);
}
