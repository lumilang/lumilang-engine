/* LVGL's pool in PSRAM, or LUMILANG_LV_POOL_INTERNAL bytes of internal RAM when the PSRAM does not start (CONFIG_LUMILANG_LV_POOL_PSRAM).
 * LVGL 9.6 reads this into lv_mem_core_builtin.c alone, through LV_MEM_POOL_INCLUDE. */
#pragma once
#include <stdlib.h>
#include "esp_heap_caps.h"
#include "esp_log.h"

#define LUMILANG_LV_POOL_INTERNAL 20480

static size_t s_lumilang_pool;

static inline void *lumilang_lv_pool_alloc(size_t bytes)
{
    void *pool = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_lumilang_pool = bytes;
    if (!pool) {
        if (bytes > LUMILANG_LV_POOL_INTERNAL) s_lumilang_pool = LUMILANG_LV_POOL_INTERNAL;
        pool = heap_caps_malloc(s_lumilang_pool, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        ESP_LOGE("lumilang", "No PSRAM for LVGL's %u byte pool: %u bytes of internal RAM", (unsigned) bytes, (unsigned) s_lumilang_pool);
    }
    if (!pool) {
        ESP_LOGE("lumilang", "No memory for LVGL's %u byte pool", (unsigned) s_lumilang_pool);
        abort();
    }
    return pool;
}

#define LV_MEM_POOL_ALLOC lumilang_lv_pool_alloc
/* lv_mem_init() calls this right after LV_MEM_POOL_ALLOC and names LV_MEM_SIZE: the pool's real size instead. */
#define lv_tlsf_create_with_pool(mem, bytes) (lv_tlsf_create_with_pool)(mem, s_lumilang_pool)
