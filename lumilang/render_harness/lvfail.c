/* A test-only allocator seam for the host render harness: calls to lv_malloc() from the harness's own objects (lumilang.c, so the paint
 * kernel's draw blocks) pass through here when linked with -Wl,--wrap=lv_malloc,--wrap=lv_free (lumilang/test_paint_alloc.py).
 * LUMILANG_TEST_LV_FAIL_SIZE=N refuses every request of exactly N bytes; the blocks of that size are counted as they are handed out
 * and given back, and `@@LVFAIL asked=A failed=F live=L` is printed at exit. LVGL's own calls inside its library are not wrapped. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

void *__real_lv_malloc(size_t size);
void __real_lv_free(void *data);

enum { TRACKED = 8192 };
static size_t s_size;
static long s_asked, s_failed;
static void *s_live[TRACKED];
static int s_registered;

static void report(void)
{
    int live = 0;
    for (int index = 0; index < TRACKED; index++) live += s_live[index] != NULL;
    fprintf(stderr, "@@LVFAIL asked=%ld failed=%ld live=%d\n", s_asked, s_failed, live);
}

void *__wrap_lv_malloc(size_t size)
{
    if (!s_registered) {
        const char *text = getenv("LUMILANG_TEST_LV_FAIL_SIZE"), *watch = getenv("LUMILANG_TEST_LV_WATCH_SIZE");
        s_size = text ? (size_t) strtoul(text, NULL, 0) : watch ? (size_t) strtoul(watch, NULL, 0) : 0;
        s_registered = 1;
        atexit(report);
    }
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
