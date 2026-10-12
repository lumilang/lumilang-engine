#pragma once
/* The host port's test knobs, beside the shim's fake_heap_* (plugin/host/shim/esp_heap_caps.h). @req FMT-12 */
#include <stddef.h>

/* The PSRAM a `cache` may take from, which a test lowers to refuse one (UI-94). */
extern size_t lumilang_cache_psram;
