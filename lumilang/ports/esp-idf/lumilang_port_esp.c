/* The LumiLang engine's ESP-IDF port: heap_caps memory classes, the FreeRTOS task as the thread. @req FMT-12 */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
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

#if ESP_LOG_VERSION == 2
/* ESP-IDF's log v2 puts colour, letter, time, tag and newline round a message itself. */
void lumilang_port_log(lumilang_log_level_t level, const char *tag, const char *format, va_list arguments)
{
    if (LOG_LOCAL_LEVEL != ESP_LOG_NONE && _ESP_LOG_ENABLED(level))
        esp_log_va(ESP_LOG_CONFIG_INIT(level | ESP_LOG_CONFIGS_DEFAULT), tag, format, arguments);
}
#else
/* The engine's log line, byte for byte what ESP_LOGx prints under log v1 (esp_log.h's LOG_FORMAT: colour, letter, time, tag, text,
 * reset, newline), made here once and not at each of the engine's sites. One format goes to esp_log_va(), so the tag filter, the
 * vprintf hook and one write per line stay ESP-IDF's. */
#if !CONFIG_LOG_TIMESTAMP_SOURCE_RTOS
#error "lumilang_port_log() builds the log v1 line with the RTOS timestamp"
#endif
#define LOG_FORMAT_BYTES 112   /* the line's format: the longest message format is 62 bytes, a tag 5 */

void lumilang_port_log(lumilang_log_level_t level, const char *tag, const char *format, va_list arguments)
{
    static const char *const heads[] = { LOG_COLOR_E "E (%" PRIu32 ") ", LOG_COLOR_W "W (%" PRIu32 ") ",
                                         LOG_COLOR_I "I (%" PRIu32 ") ", LOG_COLOR_D "D (%" PRIu32 ") " };
    /* Under ESP_LOG_NONE no line is kept, and heads[level - 1] would index before the table. */
    if (LOG_LOCAL_LEVEL == ESP_LOG_NONE || !_ESP_LOG_ENABLED(level)) return;
    char line[LOG_FORMAT_BYTES];
    size_t used = (size_t) snprintf(line, sizeof line, heads[level - 1], esp_log_timestamp());
    const char *cursor = tag;
    for (; *cursor && used + 2 < sizeof line; cursor++) {   /* the tag is an argument in ESP_LOGx: a '%' in it stays text */
        if (*cursor == '%') line[used++] = '%';
        line[used++] = *cursor;
    }
    if (*cursor || snprintf(line + used, sizeof line - used, ": %s" LOG_RESET_COLOR "\n", format) >= (int) (sizeof line - used)) {
        ESP_LOGE(tag, "a log line of %u bytes or more is not printed: %.40s", (unsigned) sizeof line, format);
        return;
    }
    esp_log_va(ESP_LOG_CONFIG_INIT(level), tag, line, arguments);
}
#endif
