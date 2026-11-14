/* The LumiLang engine's host port (harness, render tools, wasm): the shim's settable heap, stderr. @req FMT-12 */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "esp_heap_caps.h"   /* plugin/host/shim: fake_heap_internal_free, fake_heap_spiram_free */
#include "esp_log.h"         /* plugin/host/shim: host_log_level */

#include "lumilang_port.h"
#include "lumilang_port_host.h"

/* The harness's level ($HOST_LOG); a bare parser test links no harness and logs warnings. */
#pragma weak host_log_level

size_t lumilang_cache_psram = SIZE_MAX;

/* Asked every time: a host test gives the board PSRAM and takes it away. */
bool lumilang_port_has_external_ram(void)
{
    return heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
}

/* lvglcmp's cmp_heap.c, where a binary counts LumiLang's own heap apart from the rest (the OS scenarios' room, CAP-6). */
void *cmp_heap_lumilang_realloc(void *block, size_t bytes) __attribute__((weak));

/* The shim's PSRAM is this heap too, so every class is one realloc(). */
void *lumilang_port_realloc(void *block, size_t bytes, lumilang_mem_class_t memory_class)
{
    (void) memory_class;
    return cmp_heap_lumilang_realloc ? cmp_heap_lumilang_realloc(block, bytes) : realloc(block, bytes);
}

size_t lumilang_port_mem_free(lumilang_mem_class_t memory_class)
{
    switch (memory_class) {
    case LUMILANG_MEM_CACHE:
        return lumilang_cache_psram;
    case LUMILANG_MEM_DOCUMENT:
        if (lumilang_port_has_external_ram()) return heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
        return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    default:
        return heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    }
}

size_t lumilang_port_mem_largest(lumilang_mem_class_t memory_class)
{
    return lumilang_port_mem_free(memory_class);
}

/* As a PSRAM board's; lumilang_cache_psram is what a test lowers to refuse one. */
lumilang_cache_policy_t lumilang_port_cache_policy(void)
{
    return (lumilang_cache_policy_t) { .enabled = true, .budget_bytes = 2u << 20, .memory_class = LUMILANG_MEM_CACHE };
}

static _Thread_local char thread_marker;

void *lumilang_port_thread_id(void)
{
    return &thread_marker;
}

/* The shim's ESP_LOGx line, `W (lumilang) text`, on stderr: stdout carries the harness's @@ lines. */
void lumilang_port_log(lumilang_log_level_t level, const char *tag, const char *format, ...)
{
    static const char letters[] = "?EWID";
    int limit = &host_log_level ? (int) host_log_level : ESP_LOG_WARN;
    if (limit < (int) level) return;
    va_list args;
    va_start(args, format);
    fprintf(stderr, "%c (%s) ", letters[level], tag);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}
