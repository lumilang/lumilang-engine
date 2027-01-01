/* CAP-1: the circles LVGL's rounded masks are read from (patch 0007-circle-cache-kept) take a bounded part of its pool, in a frame and
 * between frames, give way to a new one the pool has no room for, and a pool too short for any leaves the shape out, not the panel. */
#include <string.h>

#include "draw/sw/lv_draw_sw_mask_private.h"
#include "lumilang_records_rig.h"
#include "lvgl.h"

void lv_draw_sw_mask_age(void);

enum { KEPT = 1536, SLACK = 16 * 16 };   /* the patch's limit; the pool's header and rounding of each of 16 tables */

static char counted[160];

static lv_mem_monitor_t pool(void)
{
    lv_mem_monitor_t now;
    lv_mem_monitor(&now);
    return now;
}

static long used(void) { const lv_mem_monitor_t now = pool(); return (long) (now.total_size - now.free_size); }

static lv_draw_sw_mask_radius_param_t corner(int32_t radius)
{
    lv_draw_sw_mask_radius_param_t mask;
    const lv_area_t box = { 0, 0, 2 * radius + 9, 2 * radius + 9 };
    lv_draw_sw_mask_radius_init(&mask, &box, radius, false);
    return mask;
}

/* The cover of row `y` of the mask's box, `width` pixels from its left edge. */
static lv_draw_sw_mask_res_t row_of(lv_draw_sw_mask_radius_param_t *mask, lv_opa_t *cover, int32_t y, int32_t width)
{
    memset(cover, 0xFF, (size_t) width);
    void *masks[2] = { mask, NULL };
    return lv_draw_sw_mask_apply(masks, cover, 0, y, width);
}

static void kept_tables_stay_under_the_limit(void)
{
    world();
    lv_draw_sw_mask_cleanup();
    const long before = used();
    long most = 0;
    for (int32_t radius = 8; radius <= 128; radius += 8) {
        lv_draw_sw_mask_radius_param_t mask = corner(radius);
        lv_draw_sw_mask_free_param(&mask);
        if (used() - before > most) most = used() - before;
    }
    lv_draw_sw_mask_age();
    snprintf(counted, sizeof counted, "%ld B at most, %ld B after the frame, limit %d", most, used() - before, KEPT);
    check("16 corner sizes of one frame, 6.6 KB of tables, hold no more than the limit", most > 0 && most <= KEPT + SLACK && used() - before <= KEPT + SLACK, counted);
    lv_draw_sw_mask_cleanup();
    snprintf(counted, sizeof counted, "%ld B", used() - before);
    check("a cleanup gives every table back", used() == before, counted);
}

static void a_table_in_use_is_kept(void)
{
    lv_opa_t first[300], again[300];
    lv_draw_sw_mask_radius_param_t held = corner(100);
    row_of(&held, first, 12, 210);
    for (int32_t radius = 60; radius <= 128; radius += 4) {
        lv_draw_sw_mask_radius_param_t mask = corner(radius);
        lv_draw_sw_mask_free_param(&mask);
    }
    lv_draw_sw_mask_age();
    row_of(&held, again, 12, 210);
    check("a table a shape still reads is not freed for others", !memcmp(first, again, 210), "");
    lv_draw_sw_mask_free_param(&held);
    lv_draw_sw_mask_radius_param_t large = corner(400);   /* over the limit alone */
    lv_draw_sw_mask_free_param(&large);
    lv_draw_sw_mask_age();
    lv_draw_sw_mask_cleanup();
}

/* Blocks that leave the pool no run of free bytes longer than about `room`. */
static void *held[64];
static int holds;
static void leave(size_t room)
{
    for (holds = 0; holds < 64 && pool().free_biggest_size > room + 64; holds++) {
        held[holds] = lv_malloc(pool().free_biggest_size - room - 32);
        if (!held[holds]) return;
    }
}

static void give_back(void) { while (holds > 0) lv_free(held[--holds]); }

static void a_short_pool_frees_idle_tables_first(void)
{
    lv_opa_t right[300], short_of[300];
    lv_draw_sw_mask_cleanup();
    lv_draw_sw_mask_radius_param_t mask = corner(60);   /* 366 B kept, 488 B while it is built */
    row_of(&mask, right, 5, 130);
    lv_draw_sw_mask_free_param(&mask);
    lv_draw_sw_mask_cleanup();

    for (int32_t radius = 70; radius <= 72; radius++) {   /* three idle ones */
        mask = corner(radius);
        lv_draw_sw_mask_free_param(&mask);
    }
    const long idle = used();
    leave(300);
    const long full = used();
    mask = corner(60);
    row_of(&mask, short_of, 5, 130);
    snprintf(counted, sizeof counted, "%ld B held, %ld B after the new one", full, used());
    check("a pool short of a new table frees the idle ones and draws the same corner", idle && mask.circle && !memcmp(right, short_of, 130) && used() < full, counted);
    lv_draw_sw_mask_free_param(&mask);
    lv_draw_sw_mask_cleanup();
    give_back();

    leave(300);
    const long none = used();
    mask = corner(60);
    const lv_draw_sw_mask_res_t covered = row_of(&mask, short_of, 5, 130);
    snprintf(counted, sizeof counted, "mask result %d, %ld B lost", (int) covered, used() - none);
    check("with no table to free the shape is left out and nothing is kept", covered == LV_DRAW_SW_MASK_RES_TRANSP && used() == none, counted);
    lv_draw_sw_mask_free_param(&mask);
    give_back();
    mask = corner(60);
    row_of(&mask, short_of, 5, 130);
    check("with room again the corner is back", mask.circle && !memcmp(right, short_of, 130), "");
    lv_draw_sw_mask_free_param(&mask);
    lv_draw_sw_mask_cleanup();
}

RUN_ALL(kept_tables_stay_under_the_limit, a_table_in_use_is_kept, a_short_pool_frees_idle_tables_first)
