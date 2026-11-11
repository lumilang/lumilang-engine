#pragma once
/* A widget's pressable area: `grab` and `zone.pad` widen it, an exclusion narrows it, a tap on the pad is routed. A part of lumilang.c. @req UI-64 @req UI-65 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#include "lumilang_zone_math.h"

/* A marker, not a handler: LVGL calls it on delete and it does nothing. zone_tag() finds it among an
 * object's descriptors; its user_data carries a stated `zone.pad` + 1, px. */
static void zone_pad_mark(lv_event_t *e)
{
    (void) e;
}

#if LUMILANG_RECORDS
/* One node whose area holds the press: `exact` its drawn box or hit shape, else only its grab pad. `ref` is the node as
 * its world names it: an object here, a record in lumilang_tree_input_zone.inc. */
typedef struct { const void *ref; bool exact, drag; } arb_t;

/* A world the one arbitration (arb_pick) runs over, objects (ZONE_OBJECTS) or records: a node's ancestry and its drawn box. */
typedef struct {
    bool (*above)(const void *ancestor, const void *ref);
    zone_box_t (*box)(const void *ref);
} arb_world_t;
#else
/* One node whose area holds the press: `exact` its drawn box or hit shape, else only its grab pad. */
typedef struct { lv_obj_t *o; bool exact, drag; } arb_t;
#endif

#define ARB_MAX 12
/* Past ARB_MAX nodes holding one point the press is left to LVGL's z-order, as it was before arbitration. */
static struct {
    arb_t    c[ARB_MAX];
    lv_point_t p;             /* the press */
    uint8_t  n;
    bool     full;
    int16_t  floor;           /* the 7 mm grab floor in px, 0 until zone_floor() works it out */
    int16_t  stated;          /* the largest pad any node has stated, never shrunk: zone_walk()'s span */
    lv_obj_t *sup[ARB_MAX];   /* losers whose CLICKABLE this press cleared; restored at its release */
    uint8_t  nsup;
} s_arb;

/* A tap or drag node's stated grab area; the default costs nothing until a
 * press asks zone_pad(). @req UI-64 */
/* @cost O(1) per call; bounded: one length_of() */
static void apply_zone(ctx_t *c, lv_obj_t *o, lumiv_t zone)
{
    lumiv_t grow = lumiv_get(zone, LUMIK_PAD);
    if (!lumiv_ok(grow)) return;
    int32_t px = length_of(c, grow, LUMIK_PAD, "zone", 0);
    s_arb.stated = (int16_t) LV_MAX(s_arb.stated, px);
    lv_obj_add_event_cb(o, zone_pad_mark, LV_EVENT_DELETE, (void *) ((intptr_t) px + 1));
}

static zone_box_t zone_box(const lv_area_t *a)
{
    return (zone_box_t) { a->x1, a->y1, a->x2, a->y2 };
}

/* What one pass over a node's event list says of its press: the first descriptor of each tag event_dsc_of() would find. */
typedef struct {
    bool answers, drag, polygon;
    lv_event_dsc_t *mark, *blob, *on3d;
} zone_kind_t;

/* One descriptor into k, the first of each tag kept. */
static void zone_tag(zone_kind_t *k, lv_event_dsc_t *d)
{
    lv_event_cb_t cb = event_dsc_cb(d);
    if (press_listener(cb)) {
        k->answers = true;
        k->drag = k->drag || (cb && cb == s_press.drag_callback);
    } else if (cb == zone_pad_mark) {
        if (!k->mark) k->mark = d;
    } else if (cb == hit_cb) {
        if (!k->blob) k->blob = d;
    } else if (cb == polygon_hit_cb) {
        k->polygon = true;
#ifndef LUMILANG_LVGL_MOCK
    } else if (cb == s3_hit_cb) {
        if (!k->on3d) k->on3d = d;
#endif
    }
}

/* @cost O(1) per call; bounded: a node's event callbacks, a handful lumilang adds */
static zone_kind_t zone_kind(lv_obj_t *o)
{
    zone_kind_t k = { false, false, false, NULL, NULL, NULL };
    uint32_t count = event_dsc_count(o);
    for (uint32_t index = 0; index < count; index++) {
        lv_event_dsc_t *d = event_dsc_at(o, index);
        if (d) zone_tag(&k, d);
    }
    return k;
}

/* A new load may have a new dpi: the next press works the floor out again. */
static void zone_floor_forget(void)
{
    s_arb.floor = 0;
}

/* The 7 mm floor in px, kept until the dpi moves. */
static int32_t zone_floor(void)
{
    if (!s_arb.floor) s_arb.floor = (int16_t) mm_milli_px(7000);
    return s_arb.floor;
}

/* A target's pad in px: the stated one, else enough to grow its shorter side to 7 mm. */
static int32_t zone_pad_of(lv_obj_t *o, const zone_kind_t *k, int32_t floor)
{
    if (k->blob) return 0;   /* the shape is its whole area */
    if (k->mark) return (int32_t) ((intptr_t) lv_event_dsc_get_user_data(k->mark) - 1);
    if (k->polygon) return 0;   /* a polygon grows only by a stated pad */
    return zone_pad_auto(lv_obj_get_width(o), lv_obj_get_height(o), floor);
}

static int32_t zone_pad(lv_obj_t *o)
{
    zone_kind_t k = zone_kind(o);
    return zone_pad_of(o, &k, zone_floor());
}

/* The pad zone_walk() grows a press target by; not zone.ring, which reshapes a drag's value. @req UI-65 */
bool lumilang_node_grab_area(lv_obj_t *obj, int32_t *pad)
{
    if (!press_answers(obj)) return false;
    *pad = zone_pad(obj);
    return true;
}

#if !LUMILANG_RECORDS   /* no outline_json without an object build */
/* A polygon target: its outline in px of its box, and the pad round it. */
/* @cost O(pts) per dump; pts <= LUMILANG_LINE_MAX_POINTS */
static void outline_json(lv_obj_t *obj, const line_draw_t *ld, FILE *out)
{
    fprintf(out, ",\"outline\":[");
    for (int i = 0; i < ld->n; i++) fprintf(out, "%s%d,%d", i ? "," : "", (int) ld->pt[i].x, (int) ld->pt[i].y);
    fprintf(out, "],\"pad\":%d", (int) zone_pad(obj));
}
#endif

/* A shaped node's pieces for the tree dump, in box units: [{"poly":[x,y,...]},{"circle":[cx,cy,r]},{"ellipse":[cx,cy,rx,ry]}]. */
/* @cost O(pieces x pts) per dump; pieces <= HIT_MAX_PIECES, pts <= HIT_MAX_VERTS */
void lumilang_node_hit_json(lv_obj_t *obj, FILE *out)
{
#if LUMILANG_RECORDS
    (void) obj; (void) out;   /* an object has no hit shape here; a record's is its own (tree_hit) */
#else
    const int16_t *q = hit_blob_of(obj);
    const line_draw_t *ld = hit_is_polygon(obj) ? line_draw_of(obj) : NULL;
    if (ld) outline_json(obj, ld, out);
    if (ld || !q) return;
    fputs(",\"hit\":[", out);
    for (int k = 0, left = *q++; k < left; k++) {
        int kind = q[0] & 15, n = q[0] >> 4, len = kind == HIT_POLY ? 2 * n : kind == HIT_CIRCLE ? 3 : 4;
        fprintf(out, "%s{\"%s\":[", k ? "," : "", kind == HIT_POLY ? "poly" : kind == HIT_CIRCLE ? "circle" : "ellipse");
        for (int i = 0; i < len; i++) fprintf(out, "%s%d", i ? "," : "", q[1 + i]);
        fputs("]}", out);
        q += 1 + len;
    }
    fputc(']', out);
#endif
}

/* Whether a 3D item's target shows its item at p. */
static bool zone_on3d(const zone_kind_t *k, lv_point_t p)
{
#ifndef LUMILANG_LVGL_MOCK
    return k->on3d && s_scene_hit && s_scene_hit(*(lumiv_t *) lv_event_dsc_get_user_data(k->on3d), p.x, p.y);
#else
    (void) k; (void) p;
    return false;
#endif
}

/* A drawn area holds p: `vis` (the box `a` cut by every ancestor's clip) and a 3D item where it shows, the hit shape's
 * pieces or a polygon target's outline. */
/* @cost O(pts) per candidate; as polygon_covers, pts <= LUMILANG_LINE_MAX_POINTS */
static bool zone_exact(lv_obj_t *o, const zone_kind_t *k, const lv_area_t *a, const lv_area_t *vis, lv_point_t p, bool on3d)
{
    bool in = zone_holds(zone_box(vis), 0, p.x, p.y);
    if (k->on3d) return in && on3d;   /* a 3D item's target: where the item shows, no pad */
    if (k->blob) return in && hit_test(lv_event_dsc_get_user_data(k->blob), lv_area_get_width(a), lv_area_get_height(a), p.x - a->x1, p.y - a->y1);
    if (k->polygon) return in && polygon_covers(o, p.x - a->x1, p.y - a->y1, 0);
    return in;
}

#ifndef LUMILANG_LVGL_MOCK
/* LVGL's own fields, read in place: a press asks them of every node it may land on. */
static bool zone_hidden(const lv_obj_t *o)
{
    return o->hidden;
}

static uint32_t zone_child_count(const lv_obj_t *o)
{
    return o->spec_attr ? o->spec_attr->child_cnt : 0;
}

static lv_obj_t *zone_child(const lv_obj_t *o, uint32_t index)
{
    return o->spec_attr->children[index];
}

/* Whether o draws through a transform layer, which moves what lv_obj_area_is_visible() cuts away. */
static bool zone_transformed(const lv_obj_t *o)
{
    return o->spec_attr && o->spec_attr->layer_type == LV_LAYER_TYPE_TRANSFORM;
}

/* The area o cuts its descendants' visible areas to, as lv_obj_area_is_visible() does. */
static zone_box_t zone_clip(const lv_obj_t *o)
{
    int32_t grow = o->overflow_visible && o->spec_attr ? o->spec_attr->ext_draw_size : 0;
    return (zone_box_t) { o->coords.x1 - grow, o->coords.y1 - grow, o->coords.x2 + grow, o->coords.y2 + grow };
}
#else
static bool zone_hidden(lv_obj_t *o) { return lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN); }
static uint32_t zone_child_count(lv_obj_t *o) { return lv_obj_get_child_count(o); }
static lv_obj_t *zone_child(lv_obj_t *o, uint32_t index) { return lv_obj_get_child(o, (int32_t) index); }
static bool zone_transformed(lv_obj_t *o) { (void) o; return true; }   /* the mock keeps no layers: never prune */
static zone_box_t zone_clip(lv_obj_t *o) { (void) o; return (zone_box_t) { 0, 0, -1, -1 }; }
#endif

/* One press's walk: the point, the 7 mm floor, and the pad no target exceeds (the largest stated one, or the floor). */
typedef struct { lv_point_t p; int32_t floor, span; } zone_press_t;

/* o, which answers a press, joins the candidates if its drawn area or grab pad holds p; `cut` as zone_walk()'s. */
/* @cost O(pieces x vertices) per candidate; <= HIT_MAX_PIECES x HIT_MAX_VERTS, or a polygon target's points */
static void zone_consider(lv_obj_t *o, const zone_kind_t *k, lv_point_t p, int32_t floor, const zone_box_t *cut)
{
    lv_area_t area, vis;
    lv_obj_get_coords(o, &area);
    vis = area;
    zone_box_t seen;
    if (cut ? !zone_meet(zone_box(&area), *cut, &seen) : !lv_obj_area_is_visible(o, &vis)) return;
    if (cut) vis = (lv_area_t) { seen.x1, seen.y1, seen.x2, seen.y2 };
    int32_t pad = zone_pad_of(o, k, floor);
    bool on3d = zone_on3d(k, p), exact = zone_exact(o, k, &area, &vis, p, on3d);
    if (!exact && (k->blob || k->on3d || !zone_holds(zone_box(&vis), pad, p.x, p.y)
                   || (k->polygon && !polygon_covers(o, p.x - area.x1, p.y - area.y1, pad)))) return;
    if (s_arb.n == ARB_MAX) s_arb.full = true;
    else s_arb.c[s_arb.n++] = (arb_t) { o, exact, k->drag };
}

/* Every node under `o` that answers a press and whose drawn area (cut by every ancestor's clip) or grab pad holds p, in draw
 * order (a later one is above). `cut` is the ancestors' clips met, NULL under a transform layer: a subtree whose cut grown by
 * `span` misses p is skipped, so `cut` must stay what lv_obj_area_is_visible() would cut. */
/* @cost O(nodes whose ancestors' clips grown by span hold p) per press; bounded: zone_consider runs only on a node whose clip holds the press; @req UI-114 */
static void zone_walk(lv_obj_t *o, const zone_press_t *press, const zone_box_t *cut)
{
    if (zone_hidden(o)) return;
    lv_point_t p = press->p;
    zone_box_t inside;
    if (cut && zone_transformed(o)) cut = NULL;
    if (cut && (!zone_meet(*cut, zone_clip(o), &inside) || !zone_holds(inside, press->span, p.x, p.y))) return;
    zone_kind_t k = zone_kind(o);
    if (k.answers) zone_consider(o, &k, p, press->floor, cut);
    uint32_t count = zone_child_count(o);
    for (uint32_t index = 0; index < count; index++) zone_walk(zone_child(o, index), press, cut ? &inside : NULL);
}

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, a node's ancestors */
#if LUMILANG_RECORDS
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, a node's ancestors */
static bool zone_is_above(const lv_obj_t *anc, const lv_obj_t *o)
#else
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, a node's ancestors */
static bool zone_is_above(lv_obj_t *anc, lv_obj_t *o)
#endif
{
    for (o = lv_obj_get_parent(o); o; o = lv_obj_get_parent(o))
        if (o == anc) return true;
    return false;
}

#if LUMILANG_RECORDS
static lv_obj_t *arb_obj(const arb_t *candidate) { return (lv_obj_t *) candidate->ref; }

/* @cost O(depth) per call; as zone_is_above */
static bool zone_above(const void *ancestor, const void *ref) { return zone_is_above(ancestor, ref); }

static zone_box_t zone_box_of(const void *ref)
{
    lv_area_t box;
    lv_obj_get_coords(ref, &box);
    return zone_box(&box);
}

static const arb_world_t ZONE_OBJECTS = { zone_above, zone_box_of };

/* Candidate `holder` of the `count` in `candidates` holds another one of its kind (`drag` -1: any) with this `exact`: the
 * inner one competes, not `holder`. */
/* @cost O(cands x depth) per candidate; cands <= ARB_MAX, depth <= LUMILANG_MAX_DEPTH, a node's ancestors (world->above) */
static bool arb_holds_one(const arb_t *candidates, int count, const arb_world_t *world, const arb_t *holder, bool exact, int drag)
{
    for (int other = 0; other < count; other++) {
        const arb_t *held = &candidates[other];
        if (held != holder && held->exact == exact && (drag < 0 || held->drag == holder->drag) && world->above(holder->ref, held->ref)) return true;
    }
    return false;
}
#else
/* Candidate `a` holds another one of its kind (`drag` -1: any) with this `exact`: the inner one competes, not `a`. */
/* @cost O(cands x depth) per candidate; cands <= ARB_MAX, depth as zone_is_above */
static bool zone_holds_one(const arb_t *a, bool exact, int drag)
{
    for (int j = 0; j < s_arb.n; j++) {
        const arb_t *b = &s_arb.c[j];
        if (b != a && b->exact == exact && (drag < 0 || b->drag == a->drag) && zone_is_above(a->o, b->o)) return true;
    }
    return false;
}
#endif

#if LUMILANG_RECORDS
/* The candidate that gets a press at (x, y) among the `count` in `candidates` with this `exact` and `drag` (-1: any), skipping
 * `except` and its ancestors and any that holds another such candidate: nearest centre (the box's, also for a shaped node), a
 * tie to the one drawn above. The objects' list and the records' (lumilang_tree_input_zone.inc) both come here. @req UI-57 */
/* @cost O(cands x cands x depth) per press; cands <= ARB_MAX, depth as arb_holds_one */
static const arb_t *arb_pick(const arb_t *candidates, int count, const arb_world_t *world, int32_t x, int32_t y, bool exact, int drag, const void *except)
{
    const arb_t *best = NULL;
    int64_t best_d2 = 0;
    for (int index = 0; index < count; index++) {
        const arb_t *candidate = &candidates[index];
        if (candidate->exact != exact || (drag >= 0 && candidate->drag != (drag == 1))) continue;
        if (except && (candidate->ref == except || world->above(candidate->ref, except))) continue;
        if (arb_holds_one(candidates, count, world, candidate, exact, drag)) continue;
        int64_t d2 = zone_d2(world->box(candidate->ref), x, y);
        if (!best || d2 <= best_d2) {
            best = candidate;
            best_d2 = d2;
        }
    }
    return best;
}

/* The objects' candidates of this press, arbitrated. */
/* @cost O(cands x cands x depth) per press; as arb_pick */
static const arb_t *zone_pick(bool exact, int drag, lv_obj_t *except)
{
    return arb_pick(s_arb.c, s_arb.n, &ZONE_OBJECTS, s_arb.p.x, s_arb.p.y, exact, drag, except);
}

#else
/* The candidate that gets the press among those with this `exact` and `drag` (-1: any), skipping `except`'s ancestors and any
 * that holds another such candidate: nearest centre (the box's, also for a shaped node), a tie to the one drawn above. @req UI-57 */
/* @cost O(cands x cands x depth) per press; cands <= ARB_MAX, depth as zone_is_above */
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

#endif
/* @cost O(losers) per deleted node; losers <= ARB_MAX */
static void zone_gone_cb(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    for (int i = 0; i < s_arb.nsup; i++)
        if (s_arb.sup[i] == o) s_arb.sup[i] = s_arb.sup[--s_arb.nsup];
}

/* The losers of the last press get their touch back. */
/* @cost O(losers) per release; losers <= ARB_MAX */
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

/* A press on tap-only `tap` over `target`'s drawn area: `tap`'s press events reach `target`'s drag as a container's child's reach
 * it by bubbling, and the drag's claim silences `tap`'s click and hold (press_answer). @req UI-57 */
static struct { lv_obj_t *tap, *target; void *handle; } s_handover;   /* handle: the target's document handle */

/* `tap`'s press events, forwarded to the drag under it. Not lv_indev_wait_release(): LVGL would stop sending PRESSING. */
/* @cost O(parts x moves + parts x locals + parts x depth x sheets + fp x names + groups x shapes x ptx x instr) per event; as drag_on, for the four press events only */
static void zone_handover_callback(lv_event_t *event)
{
    lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE) s_handover.tap = NULL;
    if (s_handover.target && (code == LV_EVENT_PRESSED || code == LV_EVENT_PRESSING || code == LV_EVENT_RELEASED || code == LV_EVENT_PRESS_LOST))
        s_press.drag_run(s_handover.target, code, s_handover.handle);
}

/* Called from the indev read, before LVGL dispatches the press. */
static void zone_handover_arm(lv_obj_t *tap, lv_obj_t *target)
{
    s_handover.tap = tap;
    s_handover.target = target;
    s_handover.handle = lv_event_dsc_get_user_data(event_dsc_of(target, s_press.drag_callback));
    lv_obj_add_event_cb(tap, zone_handover_callback, LV_EVENT_ALL, NULL);
}

static void zone_handover_off(void)
{
    if (s_handover.tap) lv_obj_remove_event_cb(s_handover.tap, zone_handover_callback);
    s_handover.tap = s_handover.target = NULL;
}

/* The top-level node LVGL found at `point` (a sheet keeps its own), or on the screen; a screen of one child that does not
 * answer gathers the same either way, so it skips LVGL's search. */
/* @cost O(depth) per press; depth <= LUMILANG_MAX_DEPTH, the found node's ancestors */
static lv_obj_t *zone_root_at(lv_point_t point)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_t *found = lv_indev_search_obj(lv_layer_top(), &point);
    if (!found && screen && (lv_obj_get_child_count(screen) > 1 || zone_kind(screen).answers)) found = lv_indev_search_obj(screen, &point);
    lv_obj_t *root = found ? found : screen;
    while (root && lv_obj_get_parent(root) && lv_obj_get_parent(lv_obj_get_parent(root))) root = lv_obj_get_parent(root);
    return root;
}

/* The press's candidates, gathered in the node zone_root_at() found. */
/* @cost O(depth) per press; depth <= LUMILANG_MAX_DEPTH, a node's ancestors, then zone_walk's own walk */
static void zone_gather(lv_point_t p)
{
    s_padded_polygon = NULL;
    lv_obj_t *root = zone_root_at(p);
    s_arb.n = 0;
    s_arb.full = false;
    s_arb.p = p;
    if (!root) return;
    zone_box_t cut = { INT32_MIN / 2, INT32_MIN / 2, INT32_MAX / 2, INT32_MAX / 2 }, *clip = &cut;
    for (lv_obj_t *above = lv_obj_get_parent(root); above; above = lv_obj_get_parent(above)) {
        if (zone_hidden(above)) return;   /* nothing under it shows */
        if (clip && (zone_transformed(above) || !zone_meet(cut, zone_clip(above), &cut))) clip = NULL;   /* lv_obj_area_is_visible() answers */
    }
    int32_t floor = zone_floor();   /* zone_pad_auto() grows a side by less */
    zone_press_t press = { p, floor, LV_MAX(s_arb.stated, floor) };
    zone_walk(root, &press, clip);
}

/* A drawn-area owner: the other drawn candidates lose the press until release, and a tap owner arms the handover to a drag
 * drawn under it. @req UI-57 */
/* @cost O(cands x cands x depth) per press; as zone_pick, zone_is_above */
static void zone_own(const arb_t *own)
{
    for (int i = 0; i < s_arb.n; i++)
#if LUMILANG_RECORDS
        if (s_arb.c[i].exact && s_arb.c[i].ref != own->ref && !zone_above(s_arb.c[i].ref, own->ref)) zone_suppress(arb_obj(&s_arb.c[i]));   /* a container's drag hears its child by bubbling */
    const arb_t *under = own->drag ? NULL : zone_pick(true, 1, arb_obj(own));
    if (under) zone_handover_arm(arb_obj(own), arb_obj(under));
#else
        if (s_arb.c[i].exact && s_arb.c[i].o != own->o && !zone_is_above(s_arb.c[i].o, own->o)) zone_suppress(s_arb.c[i].o);   /* a container's drag hears its child by bubbling */
    const arb_t *under = own->drag ? NULL : zone_pick(true, 1, own->o);
    if (under) zone_handover_arm(own->o, under->o);
#endif
}

/* A press held only by o's grab pad: a polygon's pad takes it where it is, a box's moves it into the box. @req UI-88 */
static lv_point_t zone_pad_win(lv_obj_t *won, lv_point_t at)
{
    lv_point_t q = at;
    if (hit_is_polygon(won)) {
        polygon_pad_for(won, zone_pad(won));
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
/* @cost O(cands x cands x depth) per press; as zone_pick */
static lv_point_t zone_shift(lv_point_t p)
{
    zone_gather(p);
    lv_point_t none = { 0, 0 };
    if (s_arb.full || !s_arb.n) return none;
    int top = -1;
    for (int i = 0; i < s_arb.n; i++) if (s_arb.c[i].exact) top = i;
    const arb_t *own = top >= 0 ? zone_pick(true, s_arb.c[top].drag, NULL) : zone_pick(false, -1, NULL);
    if (!own) return none;
#if LUMILANG_RECORDS
    if (top < 0) return zone_pad_win(arb_obj(own), p);
#else
    if (top < 0) return zone_pad_win(own->o, p);
#endif
    zone_own(own);
    return none;
}

/* The port's own read, then this press's shift, held from press to release
 * so the finger's travel is untouched. @req UI-64 */
static lv_indev_read_cb_t s_zone_inner;
static lv_point_t s_zone_move;
static bool s_zone_down;

/* @cost O(cands x cands x depth) per input read; as zone_shift, once a press */
static void zone_read(lv_indev_t *in, lv_indev_data_t *d)
{
    s_zone_inner(in, d);
    bool down = d->state == LV_INDEV_STATE_PRESSED;
    if (down && !s_zone_down) {
        zone_restore();
        zone_handover_off();
        s_zone_move = zone_shift(d->point);
    }
    if (!down) s_padded_polygon = NULL;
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
