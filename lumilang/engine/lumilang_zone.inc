#pragma once
/* A widget's pressable area: the 7 mm grab floor, an object's grab pad, and the pointer read that flips a held widget at the
 * lift. Records pick a press's node themselves (lumilang_tree_input_zone.inc). A part of lumilang.c. @req UI-64 @req UI-65 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_zone_math.h"

static int16_t s_zone_floor;   /* the 7 mm grab floor in px, 0 until zone_floor() works it out */

/* A new load may have a new dpi: the next press works the floor out again. */
static void zone_floor_forget(void)
{
    s_zone_floor = 0;
}

/* The 7 mm floor in px, kept until the dpi moves. */
static int32_t zone_floor(void)
{
    if (!s_zone_floor) s_zone_floor = (int16_t) mm_milli_px(7000);
    return s_zone_floor;
}

/* An object's pad in px: enough to grow its shorter side to 7 mm; no object carries a stated pad or a shape. */
static int32_t zone_pad(lv_obj_t *o)
{
    return zone_pad_auto(lv_obj_get_width(o), lv_obj_get_height(o), zone_floor());
}

/* The pad a press target grows by; not zone.ring, which reshapes a drag's value. @req UI-65 */
bool lumilang_node_grab_area(lv_obj_t *obj, int32_t *pad)
{
    if (!press_answers(obj)) return false;
    *pad = zone_pad(obj);
    return true;
}

/* The port's own read; at the lift a gate a patch held flips (local_flip). */
static lv_indev_read_cb_t s_zone_inner;
static bool s_zone_down;

static void zone_read(lv_indev_t *in, lv_indev_data_t *d)
{
    s_zone_inner(in, d);
    bool down = d->state == LV_INDEV_STATE_PRESSED;
    if (!down && s_zone_down && s_flip_held) {
        lv_async_call(local_flip, NULL);
        s_flip_held = false;
    }
    s_zone_down = down;
}

/* Wraps the first pointer's read once, outermost of whatever wrapped it before. */
/* @cost O(devices) per load; devices: LVGL's input devices, a handful */
static void zone_install(void)
{
    zone_floor_forget();
    lv_indev_t *in = NULL;
    while ((in = lv_indev_get_next(in)) && lv_indev_get_type(in) != LV_INDEV_TYPE_POINTER) {}
    if (!in || s_zone_inner || !lv_indev_get_read_cb(in)) return;
    s_zone_inner = lv_indev_get_read_cb(in);
    lv_indev_set_read_cb(in, zone_read);
}

/* The last sample a port's pointer read handed over; nothing reads it until LumiLang dispatches its own presses. */
static struct { int32_t x, y; uint32_t ms; bool down; } s_touch_sample;

/* @req UI-113 */
void lumilang_touch_sample(int32_t x, int32_t y, bool down, uint32_t ms)
{
    s_touch_sample.x = x;
    s_touch_sample.y = y;
    s_touch_sample.ms = ms;
    s_touch_sample.down = down;
}
