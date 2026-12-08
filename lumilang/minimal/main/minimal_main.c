/* LumiLang-minimal's program (MEA-22): LVGL's display with a stub flush, the LumiLang engine, and the document
 * minimal.lumi.json read from flash; it builds, draws, patches and taps it once and prints what each step cost. */
#include <stdio.h>
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "esp_heap_caps.h"
#include "../../../tools/bench_counter.h"
#include "lvgl.h"
#include "lumilang.h"
#include "lumilang_debug.h"
#include "lumilang_theme.h"

#define WIDTH 480
#define HEIGHT 480
#define BAND_ROWS 16
#define TAP_X 240   /* inside the button `plus` at 480x480, 150 dpi */
#define TAP_Y 110

extern const char document_start[] asm("_binary_minimal_lumi_json_start");
extern const char state_start[] asm("_binary_minimal_state_json_start");

static uint8_t s_band[WIDTH * BAND_ROWS * 2];
static uint32_t s_hash, s_tick_ms, s_events;
static bool s_print_rows;

/* The stub display: each band hashed (FNV-1a over its RGB565 bytes), and printed as runs of one colour when asked. */
static void flush_band(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    const uint16_t *colours = (const uint16_t *) pixels;
    int32_t width = lv_area_get_width(area);
    size_t bytes = (size_t) lv_area_get_size(area) * 2;
    for (size_t index = 0; index < bytes; index++) s_hash = (s_hash ^ pixels[index]) * 16777619u;
    for (int32_t y = area->y1; s_print_rows && y <= area->y2; y++) {
        const uint16_t *row = colours + (size_t) (y - area->y1) * (size_t) width;
        printf("@@ROW %d %d", (int) y, (int) area->x1);
        for (int32_t x = 0; x < width;) {
            int32_t run = 1;
            while (x + run < width && row[x + run] == row[x]) run++;
            printf(" %x*%d", row[x], (int) run);
            x += run;
        }
        printf("\n");
    }
    lv_display_flush_ready(display);
}

static uint32_t tick_ms(void) { return s_tick_ms; }

static void on_event(const lumilang_event_t *event) { (void) event; s_events++; }

typedef struct { size_t internal, external; } heap_t;

static heap_t heap_free(void)
{
    return (heap_t) { heap_caps_get_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_free_size(MALLOC_CAP_SPIRAM) };
}

static heap_t heap_lowest(void)
{
    return (heap_t) { heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL), heap_caps_get_minimum_free_size(MALLOC_CAP_SPIRAM) };
}

static heap_t s_start;

/* One step's line: its instructions, the frame's hash, and the heap and pool held after it, against the start. */
static void step_print(const char *name, uint32_t instructions)
{
    lv_mem_monitor_t pool;
    lv_mem_monitor(&pool);
    heap_t now = heap_free(), lowest = heap_lowest();
    printf("@@MINIMAL {\"step\":\"%s\",\"instructions\":%lu,\"hash\":\"%08lx\",\"internal_held\":%d,\"internal_peak\":%d,"
           "\"external_held\":%d,\"external_peak\":%d,\"pool_total\":%u,\"pool_used\":%u,\"pool_peak\":%u,\"stack_free_lowest\":%u,"
           "\"events\":%lu}\n",
           name, (unsigned long) instructions, (unsigned long) s_hash, (int) (s_start.internal - now.internal),
           (int) (s_start.internal - lowest.internal), (int) (s_start.external - now.external),
           (int) (s_start.external - lowest.external), (unsigned) pool.total_size, (unsigned) (pool.total_size - pool.free_size),
           (unsigned) pool.max_used, (unsigned) uxTaskGetStackHighWaterMark(NULL), (unsigned long) s_events);
    fflush(stdout);
}

static uint32_t frame(void)
{
    s_tick_ms += 33;
    s_hash = 2166136261u;
    uint32_t start = region_open();
    lumilang_refresh_now();
    return region_close(start, "MINIMAL", "frame");
}

void app_main(void)
{
    printf("@@MINIMAL {\"step\":\"boot\"}\n");   /* stdio's own buffers are taken before the start level */
    fflush(stdout);
    s_start = heap_free();
    heap_t lowest = heap_lowest();
    printf("@@MINIMAL {\"step\":\"start\",\"internal_free\":%u,\"internal_lowest\":%u,\"external_free\":%u,\"external_lowest\":%u}\n",
           (unsigned) s_start.internal, (unsigned) lowest.internal, (unsigned) s_start.external, (unsigned) lowest.external);
    lv_init();
    heap_t after_pool = heap_free();   /* lv_init() takes the pool's block where the pool is not LVGL's static array, and nothing else */
    printf("@@MINIMAL {\"step\":\"pool\",\"internal_block\":%u,\"external_block\":%u}\n",
           (unsigned) (s_start.internal - after_pool.internal), (unsigned) (s_start.external - after_pool.external));
    lv_tick_set_cb(tick_ms);
    lv_display_t *display = lv_display_create(WIDTH, HEIGHT);
    lv_display_set_flush_cb(display, flush_band);
    lv_display_set_buffers(display, s_band, NULL, sizeof s_band, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lumilang_theme_init();
    lumilang_set_dpi(150);
    lumilang_set_shape("rect");
    lumilang_set_scale(1.0f);
    lumilang_set_seed(1);
    lumilang_set_safe_inset(0);
    lumilang_set_bar_inset(0);
    lumilang_on_event(on_event);
    step_print("init", 0);

    lumilang_report_t report;
    uint32_t start = region_open();
    lumilang_err_t loaded = lumilang_load(document_start, state_start, &report);
    uint32_t built = region_close(start, "MINIMAL", "build");
    if (loaded != LUMILANG_OK) printf("@@MINIMAL {\"step\":\"refused\",\"error\":%d}\n", (int) loaded);
    step_print("build", built);
    step_print("draw", frame());

    start = region_open();
    lumilang_patch("{\"count\":4}", &report);
    uint32_t patched = region_close(start, "MINIMAL", "patch");
    step_print("patch", patched + frame());

    start = region_open();
    lumilang_input(TAP_X, TAP_Y, true, s_tick_ms);
    uint32_t pressed = region_close(start, "MINIMAL", "press");
    step_print("press", pressed + frame());
    s_tick_ms += 33;
    start = region_open();
    lumilang_input(TAP_X, TAP_Y, false, s_tick_ms);
    uint32_t lifted = region_close(start, "MINIMAL", "lift");
    step_print("tap", lifted + frame());

    for (int settling = 0; settling < 10; settling++) {   /* the press look eases back: a second of frames, then the screen is at rest */
        s_tick_ms += 67;
        (void) frame();
    }
    s_print_rows = true;   /* the whole screen once more, printed: the picture tools/lumilangmin.py saves and compares */
    lumilang_redraw();
    (void) frame();
    printf("@@MINIMAL {\"step\":\"done\",\"nodes\":%d}\n", (int) report.nodes);
    fflush(stdout);
    for (;;) vTaskDelay(1000);
}
