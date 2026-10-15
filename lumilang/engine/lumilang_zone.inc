#pragma once
/* A widget's pressable area: `grab` and `zone.pad` widen it, an exclusion narrows it, a tap on the pad is routed. A part of lumilang.c. @req UI-64 @req UI-65 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_zone_math.h"

/* Never called: its user_data carries a stated `zone.pad` in px, across in the low 16 bits and down in the next 16. */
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
    int32_t x, y;
    length_axes(c, grow, LUMIK_PAD, "zone", 0, &x, &y);
    lv_obj_add_event_cb(o, zone_pad_mark, LV_EVENT_DELETE, (void *) ((uintptr_t) (uint16_t) x | (uintptr_t) (uint16_t) y << 16));
}

static zone_box_t zone_box(const lv_area_t *a)
{
    return (zone_box_t) { a->x1, a->y1, a->x2, a->y2 };
}

/* A target's pad in px on each axis: the stated one, else enough to grow its side shorter in mm to 7 mm. @req HW-95 */
static zone_pad_t zone_pad(lv_obj_t *o)
{
    zone_pad_t none = { 0, 0 };
    lv_event_dsc_t *mark = event_dsc_of(o, zone_pad_mark);
    if (hit_blob_of(o)) return none;   /* the shape is its whole area */
    if (mark) {
        uintptr_t packed = (uintptr_t) lv_event_dsc_get_user_data(mark);
        return (zone_pad_t) { (int16_t) (packed & 0xffff), (int16_t) (packed >> 16 & 0xffff) };
    }
    if (hit_is_polygon(o)) return none;   /* a polygon grows only by a stated pad */
    return zone_pad_axes(lv_obj_get_width(o), lv_obj_get_height(o), mm_to_px(7.0, LENGTH_X), mm_to_px(7.0, LENGTH_Y));
}

/* The pad zone_walk() grows a press target by; not zone.ring, which reshapes a drag's value. @req UI-65 */
bool lumilang_node_grab_area(lv_obj_t *obj, int32_t *pad_x, int32_t *pad_y)
{
    if (!press_answers(obj)) return false;
    zone_pad_t pad = zone_pad(obj);
    *pad_x = pad.x;
    *pad_y = pad.y;
    return true;
}

/* One node whose area holds the press: `exact` its drawn box or hit shape, else only its grab pad. */
typedef struct { lv_obj_t *o; bool exact, drag; } arb_t;

#define ARB_MAX 12
/* Past ARB_MAX nodes holding one point the press is left to LVGL's z-order, as it was before arbitration. */
static struct {
    arb_t    c[ARB_MAX];
    lv_point_t p;             /* the press */
    uint8_t  n;
    bool     full;
    lv_obj_t *sup[ARB_MAX];   /* losers whose CLICKABLE this press cleared; restored at its release */
    uint8_t  nsup;
} s_arb;

/* A drawn area holds p: `vis` (the box `a` cut by every ancestor's clip) and a 3D item where it shows, the hit shape's
 * pieces or a polygon target's outline. */
static bool zone_exact(lv_obj_t *o, const lv_area_t *a, const lv_area_t *vis, lv_point_t p)
{
    zone_pad_t none = { 0, 0 };
    bool in = zone_holds(zone_box(vis), none, p.x, p.y), on3d;
    if (hit3d(o, p, &on3d)) return in && on3d;   /* a 3D item's target: where the item shows, no pad */
    const int16_t *blob = hit_blob_of(o);
    if (blob) return in && hit_test_aspect(blob, lv_area_get_width(a), lv_area_get_height(a), p.x - a->x1, p.y - a->y1, hit_aspect());
    if (hit_is_polygon(o)) return in && polygon_covers(o, p.x - a->x1, p.y - a->y1, none);
    return in;
}

/* Every node under `o` that answers a press and whose drawn area (cut by every ancestor's clip) or grab pad holds p, in draw order (a later one is above). */
static void zone_walk(lv_obj_t *o, lv_point_t p)
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return;
    lv_area_t area, vis;
    lv_obj_get_coords(o, &area);
    vis = area;
    if (press_answers(o) && lv_obj_area_is_visible(o, &vis)) {
        zone_pad_t pad = zone_pad(o);
        bool exact = zone_exact(o, &area, &vis, p), on3d;
        if (exact || (!hit_blob_of(o) && !hit3d(o, p, &on3d) && zone_holds(zone_box(&vis), pad, p.x, p.y)
                      && (!hit_is_polygon(o) || polygon_covers(o, p.x - area.x1, p.y - area.y1, pad)))) {
            if (s_arb.n == ARB_MAX) s_arb.full = true;
            else s_arb.c[s_arb.n++] = (arb_t) { o, exact, lumilang_node_is_drag(o) };
        }
    }
    for (uint32_t k = 0; k < lv_obj_get_child_count(o); k++) zone_walk(lv_obj_get_child(o, (int32_t) k), p);
}

static bool zone_is_above(lv_obj_t *anc, lv_obj_t *o)
{
    for (o = lv_obj_get_parent(o); o; o = lv_obj_get_parent(o))
        if (o == anc) return true;
    return false;
}

/* Candidate `a` holds another one of its kind (`drag` -1: any) with this `exact`: the inner one competes, not `a`. */
static bool zone_holds_one(const arb_t *a, bool exact, int drag)
{
    for (int j = 0; j < s_arb.n; j++) {
        const arb_t *b = &s_arb.c[j];
        if (b != a && b->exact == exact && (drag < 0 || b->drag == a->drag) && zone_is_above(a->o, b->o)) return true;
    }
    return false;
}

/* The candidate that gets the press among those with this `exact` and `drag` (-1: any), skipping `except`'s ancestors and any
 * that holds another such candidate: nearest centre (the box's, also for a shaped node), a tie to the one drawn above. @req UI-57 */
static const arb_t *zone_pick(bool exact, int drag, lv_obj_t *except)
{
    const arb_t *best = NULL;
    int64_t best_d2 = 0;
    for (int i = 0; i < s_arb.n; i++) {
        const arb_t *a = &s_arb.c[i];
        if (a->exact != exact || (drag >= 0 && a->drag != (drag == 1)) || (except && (a->o == except || zone_is_above(a->o, except)))) continue;
        if (zone_holds_one(a, exact, drag)) continue;
        lv_area_t box;
        lv_obj_get_coords(a->o, &box);
        int64_t d2 = zone_d2(zone_box(&box), s_arb.p.x, s_arb.p.y);
        if (!best || d2 <= best_d2) {
            best = a;
            best_d2 = d2;
        }
    }
    return best;
}

static void zone_gone_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    for (int i = 0; i < s_arb.nsup; i++)
        if (s_arb.sup[i] == o) s_arb.sup[i] = s_arb.sup[--s_arb.nsup];
}

/* The losers of the last press get their touch back. */
static void zone_restore(void)
{
    for (int i = 0; i < s_arb.nsup; i++) {
        lv_obj_remove_event_cb(s_arb.sup[i], zone_gone_cb);
        lv_obj_add_flag(s_arb.sup[i], LV_OBJ_FLAG_CLICKABLE);
    }
    s_arb.nsup = 0;
}

static void zone_suppress(lv_obj_t *o)
{
    if (!lv_obj_has_flag(o, LV_OBJ_FLAG_CLICKABLE)) return;
    lv_obj_remove_flag(o, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(o, zone_gone_cb, LV_EVENT_DELETE, NULL);
    s_arb.sup[s_arb.nsup++] = o;
}

static void drag_handover_arm(lv_obj_t *tap, lv_obj_t *target);

/* The press's candidates, gathered in the top-level node LVGL found (a sheet keeps its own), or on the screen. */
static void zone_gather(lv_point_t p)
{
    s_poly_pad = NULL;
    lv_obj_t *found = lv_indev_search_obj(lv_layer_top(), &p);
    if (!found) found = lv_indev_search_obj(lv_screen_active(), &p);
    lv_obj_t *root = found ? found : lv_screen_active();
    while (root && lv_obj_get_parent(root) && lv_obj_get_parent(lv_obj_get_parent(root))) root = lv_obj_get_parent(root);
    s_arb.n = 0;
    s_arb.full = false;
    s_arb.p = p;
    if (root) zone_walk(root, p);
}

/* A drawn-area owner: the other drawn candidates lose the press until release, and a tap owner arms the handover to a drag
 * drawn under it. @req UI-57 */
static void zone_own(const arb_t *own)
{
    for (int i = 0; i < s_arb.n; i++)
        if (s_arb.c[i].exact && s_arb.c[i].o != own->o && !zone_is_above(s_arb.c[i].o, own->o)) zone_suppress(s_arb.c[i].o);   /* a container's drag hears its child by bubbling */
    const arb_t *under = own->drag ? NULL : zone_pick(true, 1, own->o);
    if (under) drag_handover_arm(own->o, under->o);
}

/* A press held only by o's grab pad: a polygon's pad takes it where it is, a box's moves it into the box. @req UI-88 */
static lv_point_t zone_pad_win(lv_obj_t *won, lv_point_t at)
{
    lv_point_t q = at;
    if (hit_is_polygon(won)) {
        polygon_pad_for(won);
    } else {
        lv_area_t box;
        lv_obj_get_coords(won, &box);
        zone_clamp(zone_box(&box), &q.x, &q.y);
    }
    return (lv_point_t) { q.x - at.x, q.y - at.y };
}

/* The move that puts a press at p on its node. Drawn areas first: the nearest centre among the topmost one's kind (tap or
 * drag) owns it and the other drawn ones lose it until release; else the nearest grab pad, the press moved into its box.
 * A tap owner hands a moving press to a drag drawn under it. @req UI-57 @req UI-64 */
static lv_point_t zone_shift(lv_point_t p)
{
    zone_gather(p);
    lv_point_t none = { 0, 0 };
    if (s_arb.full || !s_arb.n) return none;
    int top = -1;
    for (int i = 0; i < s_arb.n; i++) if (s_arb.c[i].exact) top = i;
    const arb_t *own = top >= 0 ? zone_pick(true, s_arb.c[top].drag, NULL) : zone_pick(false, -1, NULL);
    if (!own) return none;
    if (top < 0) return zone_pad_win(own->o, p);
    zone_own(own);
    return none;
}

/* The port's own read, then this press's shift, held from press to release
 * so the finger's travel is untouched. @req UI-64 */
static lv_indev_read_cb_t s_zone_inner;
static lv_point_t s_zone_move;
static bool s_zone_down;

static void drag_handover_off(void);

static void zone_read(lv_indev_t *in, lv_indev_data_t *d)
{
    s_zone_inner(in, d);
    bool down = d->state == LV_INDEV_STATE_PRESSED;
    if (down && !s_zone_down) {
        zone_restore();
        drag_handover_off();
        s_zone_move = zone_shift(d->point);
    }
    if (!down) s_poly_pad = NULL;
    if (down || s_zone_down) {
        d->point.x += s_zone_move.x;
        d->point.y += s_zone_move.y;
    }
    if (!down && s_zone_down) {
        zone_restore();
        if (s_flip_held) lv_async_call(local_flip, NULL);
        s_flip_held = false;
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
