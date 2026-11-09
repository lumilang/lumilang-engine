#pragma once
/* What a platform supplies to the LumiLang engine: link-time functions, no registration and no RAM.
 * The engine runs on the LVGL thread; its two cross-thread paths use C11 atomics, so a port owes no lock.
 * A build may name a header of port macros in LUMILANG_PORT_CONFIG (LUMILANG_LOG, LUMILANG_LOG_NUMBERED,
 * LUMILANG_TEST_HOOKS, LUMILANG_TEST_COUNTERS); left out, each takes the default below. @req FMT-12 */
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>

#ifdef LUMILANG_PORT_CONFIG
#include LUMILANG_PORT_CONFIG
#endif

/* Where a block lives. DOCUMENT: external RAM when the board has it, else internal. CACHE: external RAM
 * only (a port with none answers 0 and NULL). INTERNAL: what the radio, TLS and LVGL draw from. */
typedef enum { LUMILANG_MEM_DOCUMENT, LUMILANG_MEM_CACHE, LUMILANG_MEM_INTERNAL } lumilang_mem_class_t;

/* realloc() into `memory_class`; NULL leaves `block` untouched. Every block is released with free(). */
void *lumilang_port_realloc(void *block, size_t bytes, lumilang_mem_class_t memory_class);
size_t lumilang_port_mem_free(lumilang_mem_class_t memory_class);
/* The largest block one allocation could take; a heap that cannot tell answers lumilang_port_mem_free(). */
size_t lumilang_port_mem_largest(lumilang_mem_class_t memory_class);
bool lumilang_port_has_external_ram(void);
/* What the engine may spend on caches of drawn pixels (`cache` surfaces, pre-scaled images): a platform decision,
 * asked once at the first use; lumilang_set_cache_policy() changes it at runtime. */
typedef struct {
    bool enabled;
    size_t budget_bytes;                /* every cache together */
    lumilang_mem_class_t memory_class;     /* where the pixels live */
} lumilang_cache_policy_t;
lumilang_cache_policy_t lumilang_port_cache_policy(void);
/* Any value the calling thread alone answers; the engine recognises its own (UI) thread by it. */
void *lumilang_port_thread_id(void);

typedef enum { LUMILANG_LOG_ERROR = 1, LUMILANG_LOG_WARN, LUMILANG_LOG_INFO, LUMILANG_LOG_DEBUG } lumilang_log_level_t;
/* One line of the engine's log: `tag` names the module, `format` is printf's, the port ends the line. */
void lumilang_port_log(lumilang_log_level_t level, const char *tag, const char *format, ...)
    __attribute__((format(printf, 3, 4)));

/* A port with a native logger defines LUMILANG_LOG in its config and keeps its line format byte for byte. */
#ifndef LUMILANG_LOG
#define LUMILANG_LOG_LEVEL_E LUMILANG_LOG_ERROR
#define LUMILANG_LOG_LEVEL_W LUMILANG_LOG_WARN
#define LUMILANG_LOG_LEVEL_I LUMILANG_LOG_INFO
#define LUMILANG_LOG_LEVEL_D LUMILANG_LOG_DEBUG
#define LUMILANG_LOG(letter, tag, format, ...) lumilang_port_log(LUMILANG_LOG_LEVEL_##letter, tag, format, ##__VA_ARGS__)
#endif
/* 1: a warning prints `F<n>` and its values (tools/lumilanglog.py decodes it), not its text. */
#ifndef LUMILANG_LOG_NUMBERED
#define LUMILANG_LOG_NUMBERED 0
#endif
/* 1: the test seams (lumilang_s3_shade_hook) are compiled in; never on a shipped image. */
#ifndef LUMILANG_TEST_HOOKS
#define LUMILANG_TEST_HOOKS 0
#endif
/* 1: the counters only a test reads (lumilang_debug.h's lumilang_*_debug_* readers, lumilang_cache_fills) are kept; a board
 * image counts nothing (the ESP-IDF port config says 0). */
#ifndef LUMILANG_TEST_COUNTERS
#define LUMILANG_TEST_COUNTERS 1
#endif
