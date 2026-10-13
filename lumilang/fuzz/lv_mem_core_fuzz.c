/* @req DEV-21
 *
 * LVGL's allocator for the LumiLang fuzz targets (lumilang/fuzz/fuzz_lumilang.py): every lv_malloc() a real malloc(), so
 * AddressSanitizer sees each block's own bounds (inside the builtin TLSF pool an overrun lands in a neighbour
 * and ASan sees nothing), with the board's pool size still enforced and reported: lv_mem_monitor() answers as
 * the 96 KB pool would, and an allocation past it fails as it would there. No fragmentation is modelled, so
 * free_biggest_size is free_size; an allocation the board refuses for fragmentation alone passes here.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM

#define HDR 16   /* keeps the caller's block 16-aligned; holds its size */

static size_t s_used, s_max_used, s_cnt;

static size_t pool_size(void) { return LV_MEM_SIZE; }

void lv_mem_init(void) {}
void lv_mem_deinit(void) {}

lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes)
{
    (void) mem;
    (void) bytes;
    return NULL;
}

void lv_mem_remove_pool(lv_mem_pool_t pool) { (void) pool; }

static void *account(uint8_t *raw, size_t size)
{
    if (!raw) return NULL;
    memcpy(raw, &size, sizeof size);
    s_used += size;
    s_cnt++;
    if (s_used > s_max_used) s_max_used = s_used;
    return raw + HDR;
}

static size_t size_of(void *p)
{
    size_t n;
    memcpy(&n, (uint8_t *) p - HDR, sizeof n);
    return n;
}

void *lv_malloc_core(size_t size)
{
    if (size > pool_size() - s_used) return NULL;   /* the pool's own refusal */
    return account(malloc(size + HDR), size);
}

void lv_free_core(void *p)
{
    if (!p) return;
    s_used -= size_of(p);
    s_cnt--;
    free((uint8_t *) p - HDR);
}

void *lv_realloc_core(void *p, size_t new_size)
{
    if (!p) return lv_malloc_core(new_size);
    size_t old = size_of(p);
    if (new_size > old && new_size - old > pool_size() - s_used) return NULL;
    uint8_t *raw = realloc((uint8_t *) p - HDR, new_size + HDR);
    if (!raw) return NULL;
    s_used -= old;
    s_cnt--;
    return account(raw, new_size);
}

void lv_mem_monitor_core(lv_mem_monitor_t *m)
{
    memset(m, 0, sizeof *m);
    m->total_size = pool_size();
    m->free_size = pool_size() - s_used;
    m->free_biggest_size = m->free_size;
    m->free_cnt = 1;
    m->used_cnt = (uint32_t) s_cnt;
    m->max_used = s_max_used;
    m->used_pct = (uint8_t) (100 - (uint64_t) 100 * m->free_size / m->total_size);
}

lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }

#endif
