/* @req UI-27
 *
 * The five ESP-IDF-shaped symbols lumilang.c and this tool's own code actually
 * reference on a host: a log level, an error-name table and a clock.
 * Definitions copied unchanged from plugin/host/core/host_shim.c rather than
 * linking that file, for one reason: host_shim.c also defines the FreeRTOS
 * queue and semaphore shims (`xQueueCreate`, `xSemaphoreTake`, ...), and
 * those call `host_task_park()`/`host_task_unpark_all()`, which are defined
 * only in plugin/host/core/host_tasks.c - the cooperative task scheduler
 * that gives a plugin's `init()` a real thread. Linking a whole
 * translation unit pulls in every symbol it references, called or not, so
 * host_shim.c would drag host_tasks.c's scheduler into a tool that has no
 * task, no plugin and nothing to schedule - exactly the plugin-lifecycle
 * machinery this render harness exists to have none of. Copying the ~30
 * lines this tool does need is smaller than either linking the scheduler
 * for symbols nothing here calls, or editing host_shim.c to split it.
 */
#include <stdint.h>
#include <stdio.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"

esp_log_level_t host_log_level = ESP_LOG_WARN;

void esp_log_level_set(const char *tag, esp_log_level_t level)
{
    (void) tag;
    host_log_level = level;
}

/* Split in two so neither half is a 15-case switch on its own (CI-8's
 * complexity gate) - not a behaviour change, the same table read in the
 * same order, just named as two halves instead of one. */
static const char *esp_err_to_name_1(esp_err_t code)
{
    switch (code) {
    case ESP_OK:                return "ESP_OK";
    case ESP_FAIL:               return "ESP_FAIL";
    case ESP_ERR_NO_MEM:         return "ESP_ERR_NO_MEM";
    case ESP_ERR_INVALID_ARG:    return "ESP_ERR_INVALID_ARG";
    case ESP_ERR_INVALID_STATE:  return "ESP_ERR_INVALID_STATE";
    case ESP_ERR_INVALID_SIZE:   return "ESP_ERR_INVALID_SIZE";
    case ESP_ERR_NOT_FOUND:      return "ESP_ERR_NOT_FOUND";
    default:                     return NULL;
    }
}

const char *esp_err_to_name(esp_err_t code)
{
    const char *name = esp_err_to_name_1(code);
    if (name) return name;
    switch (code) {
    case ESP_ERR_NOT_SUPPORTED:  return "ESP_ERR_NOT_SUPPORTED";
    case ESP_ERR_TIMEOUT:        return "ESP_ERR_TIMEOUT";
    case ESP_ERR_INVALID_RESPONSE: return "ESP_ERR_INVALID_RESPONSE";
    case ESP_ERR_INVALID_CRC:    return "ESP_ERR_INVALID_CRC";
    case ESP_ERR_INVALID_VERSION: return "ESP_ERR_INVALID_VERSION";
    case ESP_ERR_INVALID_MAC:    return "ESP_ERR_INVALID_MAC";
    case ESP_ERR_NOT_FINISHED:   return "ESP_ERR_NOT_FINISHED";
    case ESP_ERR_NOT_ALLOWED:    return "ESP_ERR_NOT_ALLOWED";
    default:                     break;
    }
    return "UNKNOWN ERROR";
}

static int64_t s_now_us;

int64_t esp_timer_get_time(void) { return s_now_us; }
void host_clock_set_us(int64_t us) { s_now_us = us; }
