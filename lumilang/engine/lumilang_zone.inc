#pragma once
/* A widget's pressable area: `grab` and `zone.pad` widen it, an exclusion narrows it, a tap on the pad is routed. A part of lumilang.c. @req UI-64 @req UI-65 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_zone_math.h"

/* Never called: its user_data carries a stated `zone.pad` + 1, px. */
static void zone_pad_mark(lv_event_t *e)
{
    (void) e;
}

/* A tap or drag node's stated grab area; the default costs nothing until a
 * press asks zone_pad(). @req UI-64 */
static void apply_zone(ctx_t *c, lv_obj_t *o, lumiv_t zone)
{
    lumiv_t grow = lumiv_get(zone, LUMIK_PAD);
    if (!lumiv_ok(grow)) return;
    intptr_t px = length_of(c, grow, LUMIK_PAD, "zone", 0);
    lv_obj_add_event_cb(o, zone_pad_mark, LV_EVENT_DELETE, (void *) (px + 1));
}

/* A node that answers a press: a tap, a hold, a `set` or a drag. */
static bool zone_target(lv_obj_t *o)
{
    return event_dsc_of(o, on_tap) || event_dsc_of(o, on_hold) || event_dsc_of(o, on_set) || event_dsc_of(o, drag_cb);
}

static zone_box_t zone_box(const lv_area_t *a)
{
    return (zone_box_t) { a->x1, a->y1, a->x2, a->y2 };
}

/* A target's pad in px: the stated one, else enough to grow its shorter side to 7 mm. */
static int32_t zone_pad(lv_obj_t *o)
{
    lv_event_dsc_t *mark = event_dsc_of(o, zone_pad_mark);
    if (mark) return (int32_t) ((intptr_t) lv_event_dsc_get_user_data(mark) - 1);
    return (int32_t) zone_pad_auto(lv_obj_get_width(o), lv_obj_get_height(o), mm_to_px(7.0));
}

/* The pad zone_walk() grows a press target by; not zone.ring, which reshapes a drag's value. @req UI-65 */
bool lumilang_node_grab_area(lv_obj_t *obj, int32_t *pad)
{
    if (!zone_target(obj)) return false;
    *pad = zone_pad(obj);
    return true;
}

/* The visible target under `o` whose grab area holds p, nearest centre first. */
static void zone_walk(lv_obj_t *o, lv_point_t p, lv_obj_t **best, int64_t *d2)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    lv_area_t a;
    lv_obj_get_coords(o, &a);
    if (zone_target(o) && zone_holds(zone_box(&a), zone_pad(o), p.x, p.y) && lv_obj_is_visible(o)) {
        int64_t d = zone_d2(zone_box(&a), p.x, p.y);
        if (d < *d2) {
            *d2 = d;
            *best = o;
        }
    }
    for (uint32_t k = 0; k < lv_obj_get_child_count(o); k++) zone_walk(lv_obj_get_child(o, (int32_t) k), p, best, d2);
}

/* The move that puts a press on the target it meant: none for a press on a
 * target's drawn box; else into the nearest-centre target whose grab area holds
 * it, searched in the top-level node LVGL found (a sheet keeps its own), or the screen. */
static lv_point_t zone_shift(lv_point_t p)
{
    lv_obj_t *found = lv_indev_search_obj(lv_layer_top(), &p);
    if (!found) found = lv_indev_search_obj(lv_screen_active(), &p);
    lv_point_t none = { 0, 0 };
    lv_area_t a;
    if (found) lv_obj_get_coords(found, &a);
    if (found && zone_target(found) && zone_holds(zone_box(&a), 0, p.x, p.y)) return none;
    lv_obj_t *root = found ? found : lv_screen_active();
    while (root && lv_obj_get_parent(root) && lv_obj_get_parent(lv_obj_get_parent(root))) root = lv_obj_get_parent(root);
    lv_obj_t *best = NULL;
    int64_t d2 = INT64_MAX;
    if (root) zone_walk(root, p, &best, &d2);
    if (!best) return none;
    lv_point_t q = p;
    lv_obj_get_coords(best, &a);
    zone_clamp(zone_box(&a), &q.x, &q.y);
    return (lv_point_t) { q.x - p.x, q.y - p.y };
}

/* The port's own read, then this press's shift, held from press to release
 * so the finger's travel is untouched. @req UI-64 */
static lv_indev_read_cb_t s_zone_inner;
static lv_point_t s_zone_move;
static bool s_zone_down;

static void zone_read(lv_indev_t *in, lv_indev_data_t *d)
{
    s_zone_inner(in, d);
    bool down = d->state == LV_INDEV_STATE_PRESSED;
    if (down && !s_zone_down) s_zone_move = zone_shift(d->point);
    if (down || s_zone_down) {
        d->point.x += s_zone_move.x;
        d->point.y += s_zone_move.y;
    }
    s_zone_down = down;
}

/* Wraps the first pointer's read once, outermost of whatever wrapped it before. */
static void zone_install(void)
{
    lv_indev_t *in = NULL;
    while ((in = lv_indev_get_next(in)) && lv_indev_get_type(in) != LV_INDEV_TYPE_POINTER) {}
    if (!in || s_zone_inner || !lv_indev_get_read_cb(in)) return;
    s_zone_inner = lv_indev_get_read_cb(in);
    lv_indev_set_read_cb(in, zone_read);
}
