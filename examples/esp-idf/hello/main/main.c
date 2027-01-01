/* A LumiLang screen in a plain ESP-IDF program: show a design, feed it values, hear its taps, and take a new design
 * while the program runs. */
#include <stdio.h>
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "lvgl.h"

#include "display.h"
#include "receive.h"
#include "lumilang.h"
#include "lumilang_theme.h"

static const char *TAG = "hello";

/* hello.lumi.json, which main/CMakeLists.txt puts into the program. */
extern const char built_in[] asm("_binary_hello_lumi_json_start");

static unsigned s_taps;

static uint32_t milliseconds(void)
{
    return (uint32_t) (esp_timer_get_time() / 1000);
}

/* What this program knows, by name. A design shows any of it, {seconds} for example, and the program need not know which. */
static const char *values(void)
{
    static char json[96];
    snprintf(json, sizeof json, "{\"seconds\":%u,\"free_kb\":%u,\"taps\":%u,\"chip\":\"%s\"}", (unsigned) (milliseconds() / 1000),
             (unsigned) (heap_caps_get_free_size(MALLOC_CAP_8BIT) / 1024), s_taps, CONFIG_IDF_TARGET);
    return json;
}

/* Hands the values to the design on the screen; only what changed is drawn again. */
static void publish(void)
{
    lumilang_report_t report;
    lumilang_patch(values(), &report);
}

/* A design names what its button says ("hello.tap"); what that does is up to this program. */
static void on_event(const lumilang_event_t *event)
{
    if (event->kind != LUMILANG_EVENT_VERB) return;
    ESP_LOGI(TAG, "tap: %s", event->verb);
    s_taps++;
    publish();
}

static bool show(const char *design)
{
    lumilang_report_t report;
    lumilang_err_t error = lumilang_load(design, values(), &report);
    if (error == LUMILANG_OK) return true;
    ESP_LOGE(TAG, "design refused: %s", lumilang_err_name(error));   /* the engine has logged why */
    return false;
}

/* A design that arrived is kept only once it is on the screen, so a restart never begins with one that failed. */
static void show_received(const char *design)
{
    if (show(design)) {
        lumilang_refresh_now();
        if (design_keep(design)) ESP_LOGI(TAG, "new design on the screen, and kept");
        else ESP_LOGE(TAG, "new design shown, but not kept: it is gone after a restart");
    } else {
        design_keep(NULL);
        show(built_in);
        ESP_LOGI(TAG, "back to the built-in design");
    }
}

void app_main(void)
{
    /* LumiLang draws through LVGL, which wants a clock and a display. */
    lv_init();
    lv_tick_set_cb(milliseconds);
    display_start();

    lumilang_theme_init();
    LUMILANG_SCREEN_SET(dpi, DISPLAY_DPI);   /* a design gives its sizes in millimetres */
    lumilang_on_event(on_event);

    receive_start();
    const char *kept = design_kept();
    bool kept_shown = kept && show(kept);
    if (!kept_shown) show(built_in);
    ESP_LOGI(TAG, "showing the %s design", kept_shown ? "kept" : "built-in");

    /* LumiLang and LVGL are not thread-safe: everything that touches them runs in this one loop. */
    unsigned seconds = 0;
    for (;;) {
        static int x, y;   /* kept: a lifted finger is reported where it last was */
        bool down = display_touched(&x, &y);
        lumilang_input(x, y, down, milliseconds());

        const char *design = design_received();
        if (design) show_received(design);

        if (milliseconds() / 1000 != seconds) {
            seconds = milliseconds() / 1000;
            publish();
        }
        lv_timer_handler();   /* draws what changed */
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
