#pragma once
/* The keypad's focus: which nodes are stops, in what order, and what a key's role does to them
 * (lumilang/SPEC.md 12 "Keys"). A part of lumilang.c. @req HW-33 @req UI-100 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif
#include "core/lv_group_private.h"   /* the group's focused slot, given up when a record takes focus */

static lv_group_t *s_focus;              /* the keypad's group; NULL on a board without keys */
#define LUMILANG_RING_IDLE_MS 10000
#define LUMILANG_HOLD_CUE_MS  300
#define LUMILANG_EPD_SETTLE_MS 250
#define FOCUS_ID_MAX 48
static bool s_focus_anim;                /* scroll focus into view animated; not on e-paper */
static bool s_can_back;                  /* the board has a back route: a group needs no leave stop */
static struct {
    bool placing;                        /* inside a render: joins are recorded */
    lv_obj_t *lay_first, *lay_match, *op_match;   /* a sheet's first stop and the one focus was on, and the opener */
    bool was_layer;                      /* focus was in a sheet before this render */
    char want[FOCUS_ID_MAX];             /* the id focused before this render, when focus may return to it */
} s_fb;
static tree_t *s_enter;                  /* the group layer's tree being walked, while focus is inside it */
static int8_t s_group = -1;              /* the layer that is one stop (lumilang_focus_group()), or -1 */
static lv_obj_t *s_top;                  /* the shown sheet that confines focus, or NULL */
static struct { focus_stop_t on; int32_t entry, step; } s_edit;   /* the slider or arc being edited */
static char s_opener[FOCUS_ID_MAX], s_prev_id[FOCUS_ID_MAX]; /* the node that opened the sheet, and the one focused before this move */
static bool s_prev_layer;
static lv_obj_t *s_cur;                  /* the focused object, which says what it was when it is deleted */
static struct { bool valid, layer, queued, back; lv_obj_t *holder; char id[FOCUS_ID_MAX]; } s_lost;   /* the focused node a rebuild deleted */

/* ------------------------------------------------------------------- stops */

static focus_stop_t stop_obj(lv_obj_t *object) { return (focus_stop_t) { object, NULL, 0 }; }
static bool stop_ok(focus_stop_t stop) { return stop.obj || stop.tree; }
static bool stop_is(focus_stop_t a, focus_stop_t b) { return a.obj == b.obj && a.tree == b.tree && a.record == b.record; }

/* The stop focus is on: a record, else the group's object; none without a group. */
static focus_stop_t focused(void)
{
    focus_stop_t record = tree_focus_focused();
    if (stop_ok(record)) return record;
    return stop_obj(s_focus ? lv_group_get_focused(s_focus) : NULL);
}

/* The group layer's tree while its document is up, else NULL. */
/* @cost O(trees) per call; as layer_tree */
static tree_t *group_tree(void) { return s_group >= 0 ? layer_tree(s_group) : NULL; }

/* Whether the stop is a record of the group layer (the navigation bar), whose root record is the group's own stop. */
/* @cost O(trees) per call; as group_tree */
static bool in_group(focus_stop_t stop) { return !stop.obj && stop.tree && stop.tree == group_tree(); }
/* @cost O(trees) per call; as in_group */
static bool is_group_stop(focus_stop_t stop) { return in_group(stop) && !stop.record; }

/* The one list the keys walk: the group's objects, then every record stop of the screen's trees. */
/* @cost O(trees x nodes) per call; as tree_focus_count */
static uint32_t stops_count(void) { return lv_group_get_obj_count(s_focus) + tree_focus_count() + (group_tree() != NULL); }

/* @cost O(trees x nodes) per call; as tree_focus_at */
static focus_stop_t stop_at(uint32_t index)
{
    uint32_t objects = lv_group_get_obj_count(s_focus);
    if (index < objects) return stop_obj(lv_group_get_obj_by_index(s_focus, index));
    focus_stop_t record = tree_focus_at(index - objects);
    return stop_ok(record) ? record : (focus_stop_t) { NULL, group_tree(), 0 };   /* past the records: the group's own */
}

/* @cost O(depth) per key; depth <= LUMILANG_MAX_DEPTH */
static bool shown(lv_obj_t *o)
{
    for (; o; o = lv_obj_get_parent(o)) {
        if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    }
    return true;
}

/* The direct child of the top layer `o` sits in (a sheet's holder), or NULL. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static lv_obj_t *layer_holder(lv_obj_t *o)
{
    for (lv_obj_t *p; o && (p = lv_obj_get_parent(o)); o = p) {
        if (p == lv_layer_top()) return o;
    }
    return NULL;
}

/* A record's holder is its sheet's container on the top layer; on a screen it has none. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static lv_obj_t *stop_holder(focus_stop_t stop)
{
    if (stop.obj) return layer_holder(stop.obj);
    return stop.tree && tree_contained(stop.tree) ? layer_holder(stop.tree->root) : NULL;
}

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool under(lv_obj_t *o, lv_obj_t *anc)
{
    for (o = lv_obj_get_parent(o); o; o = lv_obj_get_parent(o)) {
        if (o == anc) return true;
    }
    return false;
}

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool plain(lv_obj_t *o)
{
    return shown(o) && !lv_obj_has_state(o, LV_STATE_DISABLED);
}

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool stop_plain(focus_stop_t stop) { return stop.obj ? plain(stop.obj) : tree_focus_plain(stop); }

/* Whether the stop is `parent` or inside it: an object under it, a record of a tree on that screen; on the system
 * layer, a record of the layer being built, not of the layers already up there (the navigation bar). */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool stop_on(focus_stop_t stop, lv_obj_t *parent)
{
    if (parent && parent == s_layers.plane) return !stop.obj && s_layers.into && stop.tree->doc == s_sheets[s_layers.into - 1].p.doc;
    lv_obj_t *on = stop.obj ? stop.obj : tree_focus_root(stop);
    return on == parent || under(on, parent) || (!stop.obj && lv_obj_get_screen(on) == parent);
}

/* Whether the stop lies inside the group being walked: an object under its holder, a record of a tree it holds. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool stop_in_group(focus_stop_t stop)
{
    return !stop.obj && stop.tree == s_enter && stop.record;
}

/* A stop is a member of the group the keys can reach now: inside the group being walked, else outside every
 * group, in the top shown sheet or on the screen; a group is one stop. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool is_stop(focus_stop_t stop)
{
    if (!stop_ok(stop) || !stop_plain(stop)) return false;
    if (s_enter) return is_group_stop(stop) ? !s_can_back : stop_in_group(stop);
    return in_group(stop) ? !stop.record : stop_holder(stop) == s_top;
}

/* @cost O(nodes x depth) per call; as tree_focus_coords */
static void stop_coords(focus_stop_t stop, lv_area_t *area)
{
    if (stop.obj) lv_obj_get_coords(stop.obj, area);
    else tree_focus_coords(stop, area);
}

/* The stop's id: an object's as it carries it, a record's composed into `out`. */
/* @cost O(classes) per call; as tree_focus_id */
static const char *stop_id(focus_stop_t stop, char *out, size_t cap)
{
    return stop.obj ? node_id(stop.obj) : tree_focus_id(stop, out, cap);
}

/* Where a node sits in the tree, as a number a key can be compared by: the screen, then sheets, then the bar. */
#define OKEY_DEPTH (LUMILANG_MAX_DEPTH + 4)
typedef struct { uint8_t cls, n; uint16_t at[OKEY_DEPTH + 1]; } okey_t;

/* @cost O(depth x siblings) per call; depth <= LUMILANG_MAX_DEPTH, as tree_focus_path for a record */
static void okey_of(focus_stop_t stop, okey_t *k)
{
    lv_obj_t *o = stop.obj ? stop.obj : tree_focus_root(stop);
    uint16_t rev[OKEY_DEPTH];
    int n = 0;
    lv_obj_t *child = o, *p;
    for (lv_obj_t *c = o; (p = lv_obj_get_parent(c)); c = p) {
        if (n < OKEY_DEPTH) rev[n++] = (uint16_t) lv_obj_get_index(c);
        child = c;
    }
    lv_obj_t *root = lv_obj_get_parent(child) ? lv_obj_get_parent(child) : o;
    k->n = (uint8_t) n;
    for (int i = 0; i < n; i++) k->at[i] = rev[n - 1 - i];
    k->cls = in_group(stop) ? 2 : root == lv_screen_active() ? 0 : root == lv_layer_top() ? 1 : 3;
    if (!stop.obj) k->n = (uint8_t) (k->n + tree_focus_path(stop, k->at + k->n, OKEY_DEPTH - k->n));   /* the record's place under its tree's object */
    if (is_group_stop(stop) && s_enter && !s_can_back) k->at[k->n++] = 0xFFFF;   /* the leave stop comes last */
}

/* @cost O(depth) per compare; depth <= LUMILANG_MAX_DEPTH + 2 */
static int okey_cmp(const okey_t *a, const okey_t *b)
{
    if (a->cls != b->cls) return a->cls < b->cls ? -1 : 1;
    for (int i = 0; i < a->n && i < b->n; i++) {
        if (a->at[i] != b->at[i]) return a->at[i] < b->at[i] ? -1 : 1;
    }
    return (int) a->n - (int) b->n;
}

/* The stop `want` stops on from `f` in tree order, `dir` +1 or -1: wrapping, or clamped to the last one reached;
 * none when there is none. @cost O(want * group * depth * siblings) per key; a group of a few dozen */
static focus_stop_t stop_from(focus_stop_t f, int dir, int want, bool wrap)
{
    focus_stop_t cur = f, to = stop_obj(NULL);
    for (int step = 0; step < want; step++) {
        okey_t kc, kb, ke, k;
        okey_of(cur, &kc);
        focus_stop_t best = stop_obj(NULL), ext = stop_obj(NULL);
        for (uint32_t i = 0, n = stops_count(); i < n; i++) {
            focus_stop_t o = stop_at(i);
            if (stop_is(o, cur) || !is_stop(o)) continue;
            okey_of(o, &k);
            int c = okey_cmp(&k, &kc) * dir;
            if (c > 0 && (!stop_ok(best) || okey_cmp(&k, &kb) * dir < 0)) { best = o; kb = k; }
            if (!stop_ok(ext) || okey_cmp(&k, &ke) * dir < 0) { ext = o; ke = k; }
        }
        if (!stop_ok(best) && wrap) best = ext;
        if (!stop_ok(best)) break;
        to = cur = best;
    }
    return to;
}

/* The weight of the stop at `to` from the one at `from` toward `role`: 13 * major^2 + minor^2 between the rectangles, each held
 * at 16383 px so the sum fits 32 bits; UINT32_MAX outside that half-plane. */
static uint32_t stop_score(const lv_area_t *from, const lv_area_t *to, lumilang_key_role_t role)
{
    int32_t major = role == LUMILANG_KEY_RIGHT ? to->x1 - from->x2 : role == LUMILANG_KEY_LEFT ? from->x1 - to->x2
                  : role == LUMILANG_KEY_DOWN ? to->y1 - from->y2 : from->y1 - to->y2;
    if (major < 0) return UINT32_MAX;
    bool across = role == LUMILANG_KEY_LEFT || role == LUMILANG_KEY_RIGHT;
    int32_t minor = across ? (to->y1 + to->y2 - from->y1 - from->y2) / 2 : (to->x1 + to->x2 - from->x1 - from->x2) / 2;
    uint32_t along = (uint32_t) LV_MIN(major, 16383), aside = (uint32_t) LV_MIN(LV_ABS(minor), 16383);
    return 13 * along * along + aside * aside;
}

/* Android's FocusFinder weighting: the nearest stop in the half-plane of `r`, 13 * major^2 + minor^2
 * between rectangles; no wrap. @cost O(stops x trees x nodes) per key; stops = the group's objects and the record stops, as stop_at */
/* @lv-obj-del FO1 stop_toward.arm: lv_obj_get_coords*2 -> stop_toward */
static focus_stop_t stop_toward(focus_stop_t f, lumilang_key_role_t r)
{
    lv_area_t a, b;
    stop_coords(f, &a);
    focus_stop_t best = stop_obj(NULL);
    uint32_t best_score = 0;
    for (uint32_t i = 0, n = stops_count(); i < n; i++) {
        focus_stop_t o = stop_at(i);
        if (stop_is(o, f) || !is_stop(o)) continue;
        stop_coords(o, &b);
        uint32_t score = stop_score(&a, &b, r);
        if (score == UINT32_MAX || (stop_ok(best) && score >= best_score)) continue;
        best = o;
        best_score = score;
    }
    return best;
}

/* Focus shows its node whole, and the start of the next row so a list reads as one: LVGL's minimal scroll, then
 * a sliver more. A list it scrolled rebuilds its rows after, which may delete `focused` (on_focused_deleted() sees it).
 * A record's scrollers move as an object's do. @cost O(depth x areas x areas) per move; depth <= LUMILANG_MAX_DEPTH, as tree_focus_show */
/* @lv-obj-del FO1 focus_show.arm: lv_obj_scroll_to_view_recursive -> focus_show */
static void focus_show(focus_stop_t stop)
{
    lv_anim_enable_t anim = s_focus_anim ? LV_ANIM_ON : LV_ANIM_OFF;
    if (!stop.obj) {
        tree_focus_show(stop, s_focus_anim);
        lv_obj_t *host = tree_focus_host(stop);
        if (host) lv_obj_scroll_to_view_recursive(host, anim);   /* an island: the object scrollers above it */
        return;
    }
    lv_obj_t *focused_obj = stop.obj;
    lv_obj_scroll_to_view_recursive(focused_obj, anim);
    lv_obj_t *row = focused_obj, *a;
    for (; !s_lost.valid && (a = lv_obj_get_parent(row)); row = a) {
        if (!lv_obj_has_flag(a, LV_OBJ_FLAG_SCROLLABLE)) continue;
        lv_area_t r, v;
        lv_point_t end;
        lv_obj_get_coords(row, &r);
        lv_obj_get_content_coords(a, &v);
        lv_obj_get_scroll_end(a, &end);
        int32_t ahead = end.y - lv_obj_get_scroll_y(a);   /* a running scroll's rest: a new one replaces it */
        r.y1 -= ahead;
        r.y2 -= ahead;
        int32_t bottom = lv_obj_get_scroll_bottom(a) - ahead, top = lv_obj_get_scroll_top(a) + ahead;
        int32_t cue = LV_MIN(lv_obj_get_height(row) / 3, mm_milli_px(2000));
        int32_t dy = 0;
        if (r.y2 >= v.y2 && bottom > 0) dy = -LV_MIN(cue, bottom);
        else if (r.y1 <= v.y1 && top > 0) dy = LV_MIN(cue, top);
        if (dy) lv_obj_scroll_by_bounded(a, 0, dy - ahead, anim);
    }
}

static struct { bool due, moving; } s_show;   /* focus moved and is not shown yet; a move of this file's is under way */

/* Never inside LVGL's focus change: it reads the focused node after its callback, and a rebuild frees it. */
/* @cost O(depth x areas x areas) per move; as focus_show */
static void focus_show_pending(void *unused)
{
    (void) unused;
    focus_stop_t on = s_show.due && s_focus ? focused() : stop_obj(NULL);
    s_show.due = false;
    if (stop_ok(on)) focus_show(on);
}

/* The member whose id is `id`, or none; a stop only if `stop`, else also a bar button not entered yet; with `on`, only
 * one on that screen or sheet. */
/* @cost O(stops x trees x nodes) per call; stops = the group's objects and the record stops, as stop_at */
static focus_stop_t member_find(const char *id, bool stop, lv_obj_t *on)
{
    char composed[FOCUS_ID_MAX];
    for (uint32_t i = 0, n = id[0] ? stops_count() : 0; i < n; i++) {
        focus_stop_t member = stop_at(i);
        if (on && !stop_on(member, on)) continue;
        if (!strcmp(stop_id(member, composed, sizeof composed), id) && (!stop || is_stop(member))) return member;
    }
    return stop_obj(NULL);
}

/* @cost O(stops x trees x nodes) per call; as member_find */
static focus_stop_t stop_by_id(const char *id) { return member_find(id, true, NULL); }

/* The first stop in tree order on `parent`: what a built screen or sheet hands focus to when it had none to return to. */
/* @cost O(stops x trees x nodes) per call; stops = the group's objects and the record stops, as stop_at */
static focus_stop_t stop_first(lv_obj_t *parent)
{
    focus_stop_t first = stop_obj(NULL);
    okey_t best, k;
    for (uint32_t i = 0, n = stops_count(); i < n; i++) {
        focus_stop_t member = stop_at(i);
        if (!stop_on(member, parent)) continue;
        okey_of(member, &k);
        if (!stop_ok(first) || okey_cmp(&k, &best) < 0) {
            first = member;
            best = k;
        }
    }
    return first;
}

static void focus_return(void *unused);

/* A rebuild deletes the focused node before it asks who had focus; this is how it still can. */
/* @cost O(depth) per delete; depth <= LUMILANG_MAX_DEPTH */
static void on_focused_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    if (o == s_edit.on.obj) s_edit.on = stop_obj(NULL);
    if (o != s_cur) return;
    s_cur = NULL;
    if (s_lost.valid) return;                       /* LVGL hands focus on to rows that are deleted next: the first one counts */
    s_lost.valid = true;
    s_lost.holder = layer_holder(o);
    s_lost.layer = s_lost.holder != NULL;
    strlcpy(s_lost.id, node_id(o), sizeof s_lost.id);
    if (!s_lost.queued) {
        s_lost.queued = true;
        lv_async_call(focus_return, NULL);
    }
}

/* The focused node says when it is deleted; never called while a deletion hands focus on (its DELETE may be sent). */
/* @lv-obj-del FO1 focus_track.arm: lv_obj_add_event_cb -> focus_track */
static void focus_track(void)
{
    lv_obj_t *focused_obj = s_focus ? focused().obj : NULL;
    if (focused_obj == s_cur) return;
    if (s_cur) lv_obj_remove_event_cb(s_cur, on_focused_deleted);
    if (focused_obj) lv_obj_add_event_cb(focused_obj, on_focused_deleted, LV_EVENT_DELETE, NULL);
    s_cur = focused_obj;
}

/* A sheet takes focus from its opener, remembered here; closing gives it back (focus_end, focus_return). */
/* @cost O(looks x entries x tracks x node_sets) per move; as tree_focus_take, else O(depth), depth <= LUMILANG_MAX_DEPTH */
static void focus_changed_to(focus_stop_t f)
{
    if (!stop_ok(f) || s_fb.placing) return;        /* focus_end() shows it: a scroll mid-build rebuilds a list @req UI-100 */
    if (s_lost.valid) return;                       /* handed on by a deletion, maybe to a node whose DELETE was sent: tracked after @req UI-100 */
    if (f.obj) tree_focus_take(stop_obj(NULL), false);   /* LVGL's own move onto an object: off the record */
    focus_track();
    lv_obj_t *h = stop_holder(f);
    if (!in_group(f)) {                             /* the bar is beside the sheet and the screen, not a place the opener lives */
        if (h && !s_prev_layer) strlcpy(s_opener, s_prev_id, sizeof s_opener);
        s_prev_layer = h != NULL;
    }
    char composed[FOCUS_ID_MAX];
    strlcpy(s_prev_id, stop_id(f, composed, sizeof composed), sizeof s_prev_id);
    if (s_lost.back) return;                        /* not shown: that scroll would rebuild the rows again @req UI-100 */
    if (!s_show.due && !s_show.moving) lv_async_call(focus_show_pending, NULL);   /* LVGL's own move: a click, a refocus */
    s_show.due = true;
}

/* LVGL's focus change of the group: an object took focus. */
/* @cost O(looks x entries x tracks x node_sets) per move; as focus_changed_to */
static void focus_changed(lv_group_t *g) { focus_changed_to(stop_obj(lv_group_get_focused(g))); }

/* Whether this move is a key's: LVGL's FOCUS_KEY, which the ring is drawn on, as lv_obj's FOCUSED event decides it. */
static bool key_moves(void)
{
    lv_indev_t *indev = lv_indev_active();
    lv_indev_type_t type = indev ? lv_indev_get_type(indev) : LV_INDEV_TYPE_NONE;
    return type == LV_INDEV_TYPE_KEYPAD || type == LV_INDEV_TYPE_ENCODER;
}

/* The group's object gives focus up for a record, as lv_group_focus_obj() has it do for another object. */
static void group_defocus(void)
{
    lv_obj_t *o = lv_group_get_focused(s_focus);
    if (!o) return;
    lv_group_set_editing(s_focus, false);
    lv_obj_send_event(o, LV_EVENT_DEFOCUSED, lv_indev_active());
    lv_obj_invalidate(o);
    s_focus->obj_focus = NULL;
}

/* Focus on `node`, shown once LVGL's focus change is over. */
/* @cost O(looks x entries x tracks x node_sets) per move; as tree_focus_take and focus_show */
static void focus_move(focus_stop_t node)
{
    s_show.moving = true;
    focus_stop_t f = focused();
    if (node.obj) {
        if (!stop_is(node, f)) {
            tree_focus_take(stop_obj(NULL), false);
            lv_group_focus_obj(node.obj);
        } else if (s_cur != node.obj) {
            focus_changed(s_focus);   /* it took focus unseen, in a build or a deletion */
        }
    } else if (!stop_is(node, f)) {
        group_defocus();
        tree_focus_take(node, key_moves());
        focus_changed_to(node);
    }
    s_show.moving = false;
    focus_show_pending(NULL);
}

/* Focus back on a node, inside its group when it has one. */
/* @cost O(looks x entries x tracks x node_sets) per move; as focus_move */
static void focus_on(focus_stop_t o)
{
    if (in_group(o) && o.record) s_enter = o.tree;
    focus_move(o);
}

/* The focused record's tree is going (its sheet closed or drawn again): as on_focused_deleted() for an object. */
/* @cost O(depth) per loss; as stop_holder */
static void focus_record_lost(focus_stop_t stop)
{
    if (!s_focus || s_lost.valid || !stop.tree) return;   /* a finger's field takes focus on a board with no keys too */
    char composed[FOCUS_ID_MAX];
    s_lost.valid = true;
    s_lost.holder = stop_holder(stop);
    s_lost.layer = s_lost.holder != NULL;
    strlcpy(s_lost.id, tree_focus_id(stop, composed, sizeof composed), sizeof s_lost.id);
    if (!s_lost.queued) {
        s_lost.queued = true;
        lv_async_call(focus_return, NULL);
    }
}

/* The focused node was deleted and nothing rebuilt the screen after it (a list built its rows again, a sheet closed):
 * focus goes to the node of the same id, else a closed sheet's opener, once the deletion is over. */
/* @cost O(looks x entries x tracks x node_sets) per loss; as stop_by_id and focus_on */
static void focus_return(void *unused)
{
    (void) unused;
    s_lost.queued = false;
    if (!s_lost.valid) return;
    s_lost.valid = false;
    lv_obj_update_layout(lv_screen_active());          /* a list scrolled to the stop builds its rows on the layout after */
    focus_stop_t o = stop_by_id(s_lost.id);
    s_lost.back = stop_ok(o);                          /* the scroll that rebuilt its rows showed it */
    if (!stop_ok(o) && s_lost.layer) o = member_find(s_opener, false, NULL);
    if (stop_ok(o)) focus_on(o);
    s_lost.back = false;
    focus_track();                                     /* what the deletion handed focus to, if nothing took it back */
}

/* The ring is shown by a key and hidden by a touch; where a finger can also point it hides after ten idle seconds. */
static lv_timer_t *s_ring_idle, *s_hold_cue;
static bool s_ring_idles;

/* @cost O(looks x entries x tracks x node_sets) per idle; as lumilang_focus_ring */
static void ring_idle_cb(lv_timer_t *t)
{
    lv_timer_pause(t);
    lumilang_focus_ring(false);
}

/* @cost O(looks x entries x tracks x node_sets) per change; as tree_focus_repaint */
void lumilang_focus_ring(bool show)
{
    if (show && s_ring_idles) {
        if (!s_ring_idle) s_ring_idle = lv_timer_create(ring_idle_cb, LUMILANG_RING_IDLE_MS, NULL);
        if (s_ring_idle) {
            lv_timer_reset(s_ring_idle);
            lv_timer_resume(s_ring_idle);
        }
    }
    if (show == s_ring_seen) return;
    s_ring_seen = show;
    tree_focus_repaint();
}

/* @cost O(looks x entries x tracks x node_sets) per cue; as tree_focus_repaint */
static void hold_cue_cb(lv_timer_t *t)
{
    lv_timer_pause(t);
    s_ring_hold = true;
    tree_focus_repaint();
}

void lumilang_focus_ring_idles(bool on) { s_ring_idles = on; }

/* @cost O(looks x entries x tracks x node_sets) per change; as tree_focus_repaint */
void lumilang_focus_hold(bool held)
{
    if (!s_focus_anim) return;                        /* e-paper: a cue that lands after the hold fired is noise */
    if (held && !s_hold_cue) s_hold_cue = lv_timer_create(hold_cue_cb, LUMILANG_HOLD_CUE_MS, NULL);
    if (held && s_hold_cue) {
        lv_timer_reset(s_hold_cue);
        lv_timer_resume(s_hold_cue);
    } else if (s_hold_cue) {
        lv_timer_pause(s_hold_cue);
    }
    if (held || !s_ring_hold) return;
    s_ring_hold = false;
    tree_focus_repaint();
}

/* E-paper: a burst of keys draws once, 250 ms after the last, so the screen refreshes for where focus came to rest. */
static lv_timer_t *s_epd_settle;

static void epd_settle_cb(lv_timer_t *t)
{
    lv_timer_pause(t);
    lv_display_t *d = lv_display_get_default();
    if (d) lv_timer_resume(lv_display_get_refr_timer(d));
}

static void epd_hold_refresh(void)
{
    lv_display_t *d = lv_display_get_default();
    lv_timer_t *refr = d ? lv_display_get_refr_timer(d) : NULL;
    if (s_focus_anim || !refr) return;
    if (!s_epd_settle) s_epd_settle = lv_timer_create(epd_settle_cb, LUMILANG_EPD_SETTLE_MS, NULL);
    if (!s_epd_settle) return;
    lv_timer_pause(refr);
    lv_timer_reset(s_epd_settle);
    lv_timer_resume(s_epd_settle);
}

bool lumilang_focus_start(lv_indev_t *keypad, bool animate, bool can_back)
{
    s_focus = lv_group_create();
    if (!s_focus) return false;
    s_focus_anim = animate;
    s_can_back = can_back;
    lv_group_set_focus_cb(s_focus, focus_changed);
    lv_indev_set_group(keypad, s_focus);
    return true;
}

/* @lv-obj-del NB1 lumilang_focus_group.arm: lv_obj_get_group -> lumilang_focus_group */
/* A group layer (the navigation bar) is one stop: ACT enters it, BACK leaves. */
/* @cost O(layers x len) per call; as layer_named */
void lumilang_focus_group(const char *layer) { s_group = (int8_t) layer_named(layer); }

/* ------------------------------------------------------------ edit mode */

/* A stop's value, range and edited state: an object's through its native kind, a record's through its tree. */
static bool stop_editable(focus_stop_t stop) { return stop.obj ? native_editable(stop.obj) : tree_focus_editable(stop); }
/* @cost O(readings) per call; as tree_focus_value; bounded: a binary search */
static int32_t stop_value(focus_stop_t stop) { return stop.obj ? native_value(stop.obj) : tree_focus_value(stop); }

/* @cost O(readings) per call; as tree_focus_range; bounded: a binary search */
static void stop_range(focus_stop_t stop, int32_t *min, int32_t *max)
{
    if (stop.obj) native_range(stop.obj, min, max);
    else tree_focus_range(stop, min, max);
}

/* @cost O(readings + areas x areas) per call; as tree_focus_value_set */
static void stop_value_set(focus_stop_t stop, int32_t value)
{
    if (stop.obj) native_value_set(stop.obj, value);
    else tree_focus_value_set(stop, value);
}

/* @cost O(looks x entries x tracks x node_sets) per change; as tree_focus_edited */
static void stop_edited(focus_stop_t stop, bool on)
{
    if (!stop.obj) tree_focus_edited(stop, on);
    else if (on) lv_obj_add_state(stop.obj, LV_STATE_EDITED);
    else lv_obj_remove_state(stop.obj, LV_STATE_EDITED);
}

/* @req UI-100: a step is a twentieth of the range. */
/* @cost O(readings) per act; as stop_range; bounded: a binary search */
static int32_t edit_step_of(focus_stop_t stop)
{
    int32_t min, max;
    stop_range(stop, &min, &max);
    return LV_MAX(1, (max - min) / 20);
}

/* @cost O(looks x entries x tracks x node_sets) per act; as stop_edited */
/* @lv-obj-del FO1 edit_enter.arm: lv_obj_add_state -> edit_enter */
static void edit_enter(focus_stop_t stop)
{
    s_edit.on = stop;
    s_edit.entry = stop_value(stop);
    s_edit.step = edit_step_of(stop);
    stop_edited(stop, true);
}

/* Commit tells the document the one value; cancel puts the entry value back and tells it nothing. */
/* @cost O(looks x entries x tracks x node_sets) per end; as stop_edited */
/* @lv-obj-del FO1 edit_end.arm: lv_obj_remove_state lv_obj_send_event -> edit_end */
static void edit_end(bool commit)
{
    focus_stop_t on = s_edit.on;
    s_edit.on = stop_obj(NULL);
    stop_edited(on, false);
    if (!commit) stop_value_set(on, s_edit.entry);
    else if (stop_value(on) != s_edit.entry && on.obj) lv_obj_send_event(on.obj, LV_EVENT_VALUE_CHANGED, NULL);
    else if (stop_value(on) != s_edit.entry) tree_focus_commit(on);
}

/* @cost O(looks x entries x tracks x node_sets) per cancel; as edit_end */
void lumilang_focus_cancel_edit(void)
{
    if (stop_ok(s_edit.on)) edit_end(false);
}

/* One key in edit mode: next and up add a step, previous and down take one, a jump is five; with no previous
 * key (one key) next wraps at the top. */
static int edit_dir(lumilang_key_role_t r)
{
    if (r == LUMILANG_KEY_NEXT || r == LUMILANG_KEY_JUMP_NEXT || r == LUMILANG_KEY_UP || r == LUMILANG_KEY_RIGHT) return 1;
    return r == LUMILANG_KEY_PREV || r == LUMILANG_KEY_JUMP_PREV || r == LUMILANG_KEY_DOWN || r == LUMILANG_KEY_LEFT ? -1 : 0;
}

/* @cost O(readings + areas x areas) per key; as stop_value_set */
static void edit_key(lumilang_key_role_t r)
{
    int dir = edit_dir(r);
    if (!dir) return;
    int32_t min, max, v = stop_value(s_edit.on);
    stop_range(s_edit.on, &min, &max);
    int32_t to = v + dir * s_edit.step * (r == LUMILANG_KEY_JUMP_NEXT || r == LUMILANG_KEY_JUMP_PREV ? 5 : 1);
    if (to > max) to = !s_can_back && v == max ? min : max;
    if (to < min) to = min;
    stop_value_set(s_edit.on, to);
}

/* ------------------------------------------------------------------ keys */

/* BACK's first two rungs (edit mode, then a group); false leaves the rest to the system's back. */
/* @cost O(looks x entries x tracks x node_sets) per back; as edit_end, focus_move and tree_layers_back */
bool lumilang_focus_back(void)
{
    focus_stop_t f = s_focus ? focused() : stop_obj(NULL);
    if (lumilang_keyboard_back()) return true;   /* @req UI-106 */
    if (stop_ok(s_edit.on)) {
        edit_end(false);
        return true;
    }
    if (s_enter && stop_in_group(f)) {
        focus_stop_t group = { NULL, s_enter, 0 };
        s_enter = NULL;
        focus_move(group);
        return true;
    }
    return tree_layers_back();   /* @req UI-111 */
}

/* @cost O(trees x (layers + keys + locals + fp x names)) per back; as tree_layers_back */
bool lumilang_back(void)
{
    return lumilang_keyboard_back() || tree_layers_back();
}

/* The shown sheet of record stops nearest the top above index `at`, else `top`: it confines as a sheet of objects does. */
/* @cost O(trees x depth) per key; as layer_holder over the trees alive */
static lv_obj_t *record_sheet_top(lv_obj_t *top, int32_t at)
{
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next) {
        lv_obj_t *h = tree_contained(tree) && tree_live(tree) && tree_focus_any(tree) ? layer_holder(tree->root) : NULL;
        if (h && shown(h) && lv_obj_get_index(h) > at) {
            top = h;
            at = lv_obj_get_index(h);
        }
    }
    return top;
}

/* The shown sheet nearest the top that holds a member, which confines the keys; the group walked, only while focus is in it. */
/* @cost O(group * depth) per key; a group of a few dozen */
static void scope_update(focus_stop_t f)
{
    if (s_enter && (f.obj || f.tree != s_enter)) s_enter = NULL;
    s_top = NULL;
    int32_t at = -1;
    for (uint32_t i = 0, n = lv_group_get_obj_count(s_focus); i < n; i++) {
        lv_obj_t *h = layer_holder(lv_group_get_obj_by_index(s_focus, i));
        if (h && shown(h) && lv_obj_get_index(h) > at) {
            s_top = h;
            at = lv_obj_get_index(h);
        }
    }
    s_top = record_sheet_top(s_top, at);
}

/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
static uint32_t act_on(focus_stop_t f)
{
    if (s_enter && is_group_stop(f)) {               /* the leave stop of a one-key board */
        s_enter = NULL;
        return 0;
    }
    if (is_group_stop(f)) {                           /* a group: walk into it */
        s_enter = f.tree;
        focus_stop_t to = stop_from(f, 1, 1, true);
        if (stop_ok(to) && !stop_is(to, f)) focus_move(to);
        return 0;
    }
    if (stop_editable(f)) {
        edit_enter(f);
        return 0;
    }
    if (!f.obj) {                                     /* a record: pressed and released here, no object for LVGL's ENTER */
        tree_focus_act(f);
        return 0;
    }
    return LV_KEY_ENTER;
}

/* The stop a key moves focus to from `f`, or NULL. */
/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
static focus_stop_t key_target(focus_stop_t f, lumilang_key_role_t role)
{
    if (!is_stop(f)) {
        /* Focus under a sheet or out of its group: the key lands on what is reachable and acts on nothing hidden. */
        return stop_from(f, 1, 1, true);
    }
    if (role == LUMILANG_KEY_NEXT || role == LUMILANG_KEY_PREV) return stop_from(f, role == LUMILANG_KEY_NEXT ? 1 : -1, 1, true);
    if (role == LUMILANG_KEY_JUMP_NEXT || role == LUMILANG_KEY_JUMP_PREV) return stop_from(f, role == LUMILANG_KEY_JUMP_NEXT ? 1 : -1, 5, false);
    return role >= LUMILANG_KEY_UP ? stop_toward(f, role) : stop_obj(NULL);
}

/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
uint32_t lumilang_focus_key(lumilang_key_role_t role)
{
    focus_stop_t f = s_focus ? focused() : stop_obj(NULL);
    if (lumilang_keyboard_open()) {   /* the keyboard is up: the keys type @req UI-106 */
        lumilang_focus_ring(true);
        keyboard_key_role(role);
        return 0;
    }
    if (!stop_ok(f)) return 0;
    lumilang_focus_ring(true);
    epd_hold_refresh();
    s_lost.valid = false;                             /* a deletion with no render after it is over by the next key */
    focus_track();
    scope_update(f);
    if (stop_ok(s_edit.on)) {
        if (role == LUMILANG_KEY_ACT) edit_end(true);
        else edit_key(role);
        return 0;
    }
    if (role == LUMILANG_KEY_ACT && is_stop(f)) return act_on(f);
    focus_stop_t to = key_target(f, role);
    if (stop_ok(to) && !stop_is(to, f)) focus_move(to);
    if (s_lost.valid) focus_return(NULL);             /* showing the stop scrolled a list, which built its rows again */
    return 0;
}

/* ------------------------------------------------------------- building */

static void focus_want(lv_obj_t *parent, uint64_t fp, bool record);

/* Focus may return to its id only in a rebuild of the same document, or of the same sheet. */
/* @cost O(depth) per render; depth <= LUMILANG_MAX_DEPTH */
static void focus_begin(lv_obj_t *parent, uint64_t fp, bool record)
{
    s_fb.placing = s_focus != NULL;
    s_fb.lay_first = s_fb.lay_match = s_fb.op_match = NULL;
    s_fb.want[0] = '\0';
    if (record) s_edit.on = stop_obj(NULL);
    focus_want(parent, fp, record);
}

typedef struct { bool layer, onscreen; lv_obj_t *holder; const char *id; } focus_was_t;

/* What focus is on, or was when a rebuild deleted it (s_lost). */
/* @cost O(depth) per render; depth <= LUMILANG_MAX_DEPTH */
/* @lv-obj-del FO1 focus_was.arm: lv_obj_get_screen -> focus_was */
static focus_was_t focus_was(void)
{
    static char record_id[FOCUS_ID_MAX];
    if (s_lost.valid) return (focus_was_t) { s_lost.layer, !s_lost.layer, s_lost.holder, s_lost.id };
    focus_stop_t f = s_focus ? focused() : stop_obj(NULL);
    if (!stop_ok(f)) return (focus_was_t) { false, false, NULL, "" };
    if (!f.obj) return (focus_was_t) { false, stop_on(f, lv_screen_active()), NULL, tree_focus_id(f, record_id, sizeof record_id) };
    lv_obj_t *holder = layer_holder(f.obj);
    return (focus_was_t) { holder != NULL, lv_obj_get_screen(f.obj) == lv_screen_active(), holder, node_id(f.obj) };
}

/* What focus was on, kept in s_fb.want when this build is where it may return. */
/* @cost O(depth) per render; depth <= LUMILANG_MAX_DEPTH */
static void focus_want(lv_obj_t *parent, uint64_t fp, bool record)
{
    focus_was_t was = focus_was();
    s_fb.was_layer = was.layer;
    if (record ? lumilang_doc_id() == fp && (was.onscreen || was.layer) : was.holder == parent) {
        strlcpy(s_fb.want, was.id, sizeof s_fb.want);
    }
}

static void focus_prune(lv_obj_t *parent);

/* `node` if the group still holds it, else NULL: a scroll since it was noted may have deleted it; compared, never read. */
/* @cost O(group) per call; a group of a few dozen */
static lv_obj_t *kept(lv_obj_t *node)
{
    for (uint32_t member = 0, count = lv_group_get_obj_count(s_focus); node && member < count; member++) {
        if (lv_group_get_obj_by_index(s_focus, member) == node) return node;
    }
    return NULL;
}

/* The stop a built screen hands focus to: the one it had, else its first; a sheet that is up takes it (the one that had it, else its first
 * stop), and one that closed gives it back to its opener. */
/* @cost O(stops x trees x nodes) per screen build; as member_find and stop_first */
static focus_stop_t focus_end_target(lv_obj_t *parent, bool record)
{
    lv_obj_t *lay_first = kept(s_fb.lay_first), *op_match = kept(s_fb.op_match);
    focus_stop_t match = member_find(s_fb.want, false, parent);
    focus_stop_t to = stop_ok(match) ? match : stop_first(parent);
    if (record && lay_first) to = stop_obj(kept(s_fb.lay_match) ? s_fb.lay_match : lay_first);
    else if (record && s_fb.was_layer && op_match) to = stop_obj(op_match);
    return to;
}

/* A built screen takes focus and drops the old screen's nodes, so they never churn focus as they are deleted. */
/* @cost O(looks x entries x tracks x node_sets) per screen build; as focus_end_target, focus_on and focus_prune */
static void focus_end(lv_obj_t *parent, bool record)
{
    s_lost.valid = false;
    if (!s_fb.placing) return;
    s_fb.placing = false;
    if (record) tree_focus_screen(parent);   /* the trees on this screen hold record stops */
    focus_stop_t to = focus_end_target(parent, record);
    bool group = s_layers.loading && s_layers.loading == s_group + 1;
    if (stop_ok(to) && (s_fb.want[0] || !group)) focus_on(to);   /* the bar drawn again takes focus only to give it back */
    else if (stop_ok(focused())) focus_move(focused());
    if (record) focus_prune(parent);
}

/* Drops the nodes of screens that are gone from the group. */
/* @cost O(group^2) per screen build: by-index reads; a group of a few dozen */
static void focus_prune(lv_obj_t *parent)
{
    for (uint32_t i = lv_group_get_obj_count(s_focus); i-- > 0;) {
        lv_obj_t *o = lv_group_get_obj_by_index(s_focus, i);
        lv_obj_t *on = lv_obj_get_screen(o);
        if (on != parent && on != lv_layer_top() && on != lv_layer_sys()) lv_group_remove_obj(o);
    }
}

/* A part first shown brought stops (tree_show) while focus was on none: it goes to the first of them in tree order, as
 * LVGL's group gives it to the first object joined while it is empty, which is how a gate's stops take it. */
/* @cost O(stops x trees x nodes + looks x entries x tracks x node_sets) per patch that showed a part; as stop_first and focus_on */
static void focus_stops_came(void)
{
    if (!tree_focus_came() || !s_focus || stop_ok(focused())) return;
    focus_stop_t first = stop_first(lv_screen_active());
    if (stop_ok(first)) focus_on(first);
}
