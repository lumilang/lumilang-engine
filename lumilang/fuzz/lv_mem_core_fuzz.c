/* @req DEV-21
 *
 * LVGL's allocator for the LumiLang fuzz targets: a malloc() per block, so ASan sees each block's bounds (inside
 * TLSF an overrun lands in a neighbour unseen), within the board's 96 KB as lv_mem_monitor() reports it. Each
 * block is charged its TLSF size (charged()); fragmentation is not modelled, so an allocation the board refuses
 * for fragmentation alone passes here.
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "lvgl.h"

#if LV_USE_STDLIB_MALLOC == LV_STDLIB_CUSTOM

#define HDR 16   /* keeps the caller's block 16-aligned; holds its size */

static size_t s_used, s_max_used, s_count;

static size_t pool_size(void) { return LV_MEM_SIZE; }

/* A block's TLSF size (rounded up to a pointer, at least three), header left out: 2-4 % under what the real TLSF
 * takes per widget kind on a 64-bit host (render_harness --counters), so a cost over an estimate is real. @req MEA-8 */
static size_t charged(size_t size)
{
    size_t block = (size + sizeof(void *) - 1) & ~(sizeof(void *) - 1);
    return block < 3 * sizeof(void *) ? 3 * sizeof(void *) : block;
}

/* The high-water mark from now on: cost_probe.c's, per measured render. @req MEA-8 */
void fuzz_pool_peak_reset(void) { s_max_used = s_used; }

void lv_mem_init(void) {}
void lv_mem_deinit(void) {}

lv_mem_pool_t lv_mem_add_pool(void *mem, size_t bytes)
{
    (void) mem;
    (void) bytes;
    return NULL;
}

void lv_mem_remove_pool(lv_mem_pool_t pool) { (void) pool; }

bool lv_draw_sw_mask_reclaim(void);   /* patch 0007 */

static void *account(uint8_t *raw, size_t size)
{
    if (!raw) return NULL;
    memcpy(raw, &size, sizeof size);
    s_used += charged(size);
    s_count++;
    while (s_used > s_max_used && lv_draw_sw_mask_reclaim()) { }   /* the high water is what a draw needs: a short pool has the idle circles back */
    if (s_used > s_max_used) s_max_used = s_used;
    return raw + HDR;
}

static size_t size_of(void *block)
{
    size_t size;
    memcpy(&size, (uint8_t *) block - HDR, sizeof size);
    return size;
}

void *lv_malloc_core(size_t size)
{
    if (charged(size) > pool_size() - s_used) return NULL;   /* the pool's own refusal */
    return account(malloc(size + HDR), size);
}

void lv_free_core(void *block)
{
    if (!block) return;
    s_used -= charged(size_of(block));
    s_count--;
    free((uint8_t *) block - HDR);
}

void *lv_realloc_core(void *block, size_t new_size)
{
    if (!block) return lv_malloc_core(new_size);
    size_t old = charged(size_of(block)), grown = charged(new_size);
    if (grown > old && grown - old > pool_size() - s_used) return NULL;
    uint8_t *raw = realloc((uint8_t *) block - HDR, new_size + HDR);
    if (!raw) return NULL;
    s_used -= old;
    s_count--;
    return account(raw, new_size);
}

void lv_mem_monitor_core(lv_mem_monitor_t *monitor)
{
    memset(monitor, 0, sizeof *monitor);
    monitor->total_size = pool_size();
    monitor->free_size = pool_size() - s_used;
    monitor->free_biggest_size = monitor->free_size;
    monitor->free_cnt = 1;
    monitor->used_cnt = (uint32_t) s_count;
    monitor->max_used = s_max_used;
    monitor->used_pct = (uint8_t) (100 - (uint64_t) 100 * monitor->free_size / monitor->total_size);
}

lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }

#endif
