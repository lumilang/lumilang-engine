/* A test-only allocator seam for the host render harness: calls to lv_malloc() from the harness's own objects (lumilang.c, so the paint
 * kernel's draw blocks) pass through here when linked with -Wl,--wrap=lv_malloc,--wrap=lv_free (lumilang/test_paint_alloc.py).
 * LUMILANG_TEST_LV_FAIL_SIZE=N refuses every request of exactly N bytes; the blocks of that size are counted as they are handed out
 * and given back, and `@@LVFAIL asked=A failed=F live=L held=H` is printed at exit. LVGL's own calls inside its library are not wrapped.
 * LUMILANG_TEST_LV_LEAVE=N[,M...], with -Wl,--wrap=lv_mem_monitor: the first time a draw asks the pool's state N bytes of its largest
 * free block are left, the second time M, and so on, from before the answer to the end of the run; held=H counts the times. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "lvgl.h"
#include "lvgl_private.h"   /* lv_refr_get_disp_refreshing() */

void *__real_lv_malloc(size_t size);
void __real_lv_free(void *data);

enum { TRACKED = 8192 };
static size_t s_size;
static long s_asked, s_failed;
static void *s_live[TRACKED];
static int s_registered;
static int s_held;
static const char *s_leave;

void __real_lv_mem_monitor(lv_mem_monitor_t *monitor);

static void report(void);

static void start(void)
{
    if (s_registered) return;
    const char *text = getenv("LUMILANG_TEST_LV_FAIL_SIZE"), *watch = getenv("LUMILANG_TEST_LV_WATCH_SIZE");
    s_size = text ? (size_t) strtoul(text, NULL, 0) : watch ? (size_t) strtoul(watch, NULL, 0) : 0;
    s_leave = getenv("LUMILANG_TEST_LV_LEAVE");
    s_registered = 1;
    atexit(report);
}

static void report(void)
{
    int live = 0;
    for (int index = 0; index < TRACKED; index++) live += s_live[index] != NULL;
    fprintf(stderr, "@@LVFAIL asked=%ld failed=%ld live=%d held=%d\n", s_asked, s_failed, live, s_held);
}

void *__wrap_lv_malloc(size_t size)
{
    start();
    const int mine = s_size && size == s_size;
    if (mine) s_asked++;
    if (mine && getenv("LUMILANG_TEST_LV_FAIL_SIZE")) {
        s_failed++;
        return NULL;
    }
    void *block = __real_lv_malloc(size);
    for (int index = 0; mine && block && index < TRACKED; index++)
        if (!s_live[index]) { s_live[index] = block; break; }
    return block;
}

void __wrap_lv_free(void *data)
{
    for (int index = 0; data && index < TRACKED; index++)
        if (s_live[index] == data) { s_live[index] = NULL; break; }
    __real_lv_free(data);
}

void __wrap_lv_mem_monitor(lv_mem_monitor_t *monitor)
{
    start();
    __real_lv_mem_monitor(monitor);
    if (!s_leave || !*s_leave || !lv_refr_get_disp_refreshing()) return;
    char *rest;
    const size_t left = (size_t) strtoul(s_leave, &rest, 0);
    s_leave = *rest == ',' ? rest + 1 : rest;
    if (monitor->free_biggest_size > left && __real_lv_malloc(monitor->free_biggest_size - left)) s_held++;
    __real_lv_mem_monitor(monitor);
}
