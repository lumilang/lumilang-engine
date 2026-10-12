/* The LumiLang engine's ESP-IDF port: heap_caps memory classes, the FreeRTOS task as the thread. @req FMT-12 */
#include <stdint.h>
#include <stdlib.h>

#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "lumilang.h"
#include "lumilang_port.h"

_Static_assert(LUMILANG_ERR_NO_MEM == ESP_ERR_NO_MEM && LUMILANG_ERR_INVALID_ARG == ESP_ERR_INVALID_ARG
               && LUMILANG_ERR_INVALID_STATE == ESP_ERR_INVALID_STATE && LUMILANG_ERR_INVALID_SIZE == ESP_ERR_INVALID_SIZE
               && LUMILANG_ERR_NOT_SUPPORTED == ESP_ERR_NOT_SUPPORTED
               && LUMILANG_ERR_INVALID_RESPONSE == ESP_ERR_INVALID_RESPONSE && LUMILANG_OK == ESP_OK,
               "lumilang_err_t codes are ESP-IDF's");

#define EXTERNAL_CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
#define INTERNAL_CAPS (MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT)

/* None on a PSRAM-tier board missing the part (SPIRAM_IGNORE_NOTFOUND); fixed from boot, so asked once. */
bool lumilang_port_has_external_ram(void)
{
    static int8_t there = -1;
    if (there < 0) there = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
    return there;
}

void *lumilang_port_realloc(void *block, size_t bytes, lumilang_mem_class_t memory_class)
{
    switch (memory_class) {
    case LUMILANG_MEM_CACHE:
        return heap_caps_realloc(block, bytes, EXTERNAL_CAPS);
    case LUMILANG_MEM_DOCUMENT:
        /* Plain realloc would move a block under CONFIG_SPIRAM_MALLOC_ALWAYSINTERNAL back inside. */
        return lumilang_port_has_external_ram() ? heap_caps_realloc(block, bytes, EXTERNAL_CAPS) : realloc(block, bytes);
    default:
        return heap_caps_realloc(block, bytes, INTERNAL_CAPS);
    }
}

static uint32_t caps_of(lumilang_mem_class_t memory_class)
{
    bool external = memory_class == LUMILANG_MEM_CACHE
                    || (memory_class == LUMILANG_MEM_DOCUMENT && lumilang_port_has_external_ram());
    return external ? MALLOC_CAP_SPIRAM : INTERNAL_CAPS;
}

size_t lumilang_port_mem_free(lumilang_mem_class_t memory_class)
{
    return heap_caps_get_free_size(caps_of(memory_class));
}

size_t lumilang_port_mem_largest(lumilang_mem_class_t memory_class)
{
    return heap_caps_get_largest_free_block(caps_of(memory_class));
}

/* 2 MB of PSRAM where the board has it; none without, since a cache never takes internal RAM (MEA-1). */
lumilang_cache_policy_t lumilang_port_cache_policy(void)
{
    return (lumilang_cache_policy_t) { .enabled = lumilang_port_has_external_ram(), .budget_bytes = 2u << 20,
                                    .memory_class = LUMILANG_MEM_CACHE };
}

void *lumilang_port_thread_id(void)
{
    return xTaskGetCurrentTaskHandle();
}

/* The engine logs through ESP_LOGx (lumilang_port_esp_config.h); this is the interface's fallback. */
void lumilang_port_log(lumilang_log_level_t level, const char *tag, const char *format, ...)
{
    va_list args;
    va_start(args, format);
    esp_log_writev((esp_log_level_t) level, tag, format, args);
    va_end(args);
}
