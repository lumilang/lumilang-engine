#pragma once
/* What a platform supplies to the LumiLang engine: link-time functions, no registration and no RAM.
 * The engine runs on the LVGL thread; its two cross-thread paths use C11 atomics, so a port owes no lock.
 * A build may name a header of port macros in LUMILANG_PORT_CONFIG (LUMILANG_LOG_MAX_LEVEL, LUMILANG_LOG_NUMBERED,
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
/* One line of the engine's log: `tag` names the module, `format` is printf's and `arguments` its values, the port ends the line. */
void lumilang_port_log(lumilang_log_level_t level, const char *tag, const char *format, va_list arguments)
    __attribute__((format(printf, 3, 0)));
/* LUMILANG_LOG's body; a site calling it directly skips the level gate (test_log_level.py). `inline` keeps the port out of a -O0 link. */
static inline __attribute__((format(printf, 3, 4))) void lumilang_log_with_tag(lumilang_log_level_t level, const char *tag,
                                                                            const char *format, ...)
{
    va_list arguments;
    va_start(arguments, format);
    lumilang_port_log(level, tag, format, arguments);
    va_end(arguments);
}

/* The most verbose level a build keeps: a site above it is gone from the image. A port with a compile-time level (ESP-IDF's
 * LOG_LOCAL_LEVEL) sets it in its config. */
#ifndef LUMILANG_LOG_MAX_LEVEL
#define LUMILANG_LOG_MAX_LEVEL LUMILANG_LOG_DEBUG
#endif
#define LUMILANG_LOG_LEVEL_E LUMILANG_LOG_ERROR
#define LUMILANG_LOG_LEVEL_W LUMILANG_LOG_WARN
#define LUMILANG_LOG_LEVEL_I LUMILANG_LOG_INFO
#define LUMILANG_LOG_LEVEL_D LUMILANG_LOG_DEBUG
/* Every line goes through lumilang_port_log(): a port keeps its native line format byte for byte there, once, not in each site. */
#define LUMILANG_LOG(letter, tag, format, ...) \
    do { if (LUMILANG_LOG_LEVEL_##letter <= LUMILANG_LOG_MAX_LEVEL) \
        lumilang_log_with_tag(LUMILANG_LOG_LEVEL_##letter, tag, format, ##__VA_ARGS__); } while (0)
/* 1: a warning prints `F<n>` and its values (tools/lumilanglog.py decodes it), not its text. */
#ifndef LUMILANG_LOG_NUMBERED
#define LUMILANG_LOG_NUMBERED 0
#endif
/* 1: the test seams (lumilang_s3_shade_hook, lumilang_line_debug_*) are compiled in; never in an image or the render harness. */
#ifndef LUMILANG_TEST_HOOKS
#define LUMILANG_TEST_HOOKS 0
#endif
/* 1: the counters only a test reads (lumilang_debug.h's lumilang_*_debug_* readers, lumilang_cache_fills) are kept; a board
 * image counts nothing (the ESP-IDF port config says 0). */
#ifndef LUMILANG_TEST_COUNTERS
#define LUMILANG_TEST_COUNTERS 1
#endif
/* 1: lumilang_set_exact_motion() can turn every coarse-while-moving cut off, for a phone's wallpaper; no firmware image sets it. */
#ifndef LUMILANG_EXACT_MOTION
#define LUMILANG_EXACT_MOTION 0
#endif
/* 1: the `cache` part (surfaces, backdrop copies, kept masks, scaled copies) is compiled in. An image whose lumilang_port_cache_policy()
 * never enables it (no external RAM) builds it out: the build sets 0 (lumilang/ports/esp-idf/lumilang/CMakeLists.txt). */
#ifndef LUMILANG_CACHE
#define LUMILANG_CACHE 1
#endif
