#pragma once
/* The keypad's focus: which nodes are stops, in what order, and what a key's role does to them
 * (lumilang/SPEC.md 12 "Keys"). A part of lumilang.c. @req HW-33 @req UI-100 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif
#if LUMILANG_RECORDS
#if LUMILANG_RECORDS
#include "core/lv_group_private.h"   /* the group's focused slot, given up when a record takes focus */
#endif
#endif

static lv_group_t *s_focus;              /* the keypad's group; NULL on a board without keys */
#define LUMILANG_RING_IDLE_MS 10000
#define LUMILANG_HOLD_CUE_MS  300
#define LUMILANG_EPD_SETTLE_MS 250
#if LUMILANG_RECORDS
#define FOCUS_ID_MAX 48
#endif
static bool s_focus_anim;                /* scroll focus into view animated; not on e-paper */
static bool s_can_back;                  /* the board has a back route: a group needs no leave stop */
static struct {
    bool placing;                        /* inside a render: joins are recorded */
#if LUMILANG_RECORDS
    lv_obj_t *lay_first, *lay_match, *op_match;   /* a sheet's first stop and the one focus was on, and the opener */
#else
    lv_obj_t *first, *match, *lay_first, *lay_match, *op_match;   /* the render's own pick, a sheet's, and the opener */
#endif
    bool was_layer;                      /* focus was in a sheet before this render */
#if LUMILANG_RECORDS
    char want[FOCUS_ID_MAX];             /* the id focused before this render, when focus may return to it */
#else
    char want[48];                       /* the id focused before this render, when focus may return to it */
#endif
} s_fb;
static lv_obj_t *s_enter;                /* the group holder being walked, while focus is inside it */
static lv_obj_t *s_top;                  /* the shown sheet that confines focus, or NULL */
#if LUMILANG_RECORDS
static struct { focus_stop_t on; int32_t entry, step; } s_edit;   /* the slider or arc being edited */
static char s_opener[FOCUS_ID_MAX], s_prev_id[FOCUS_ID_MAX]; /* the node that opened the sheet, and the one focused before this move */
#else
static struct { lv_obj_t *o; int32_t entry, step; } s_edit;   /* the slider or arc being edited */
static char s_opener[48], s_prev_id[48]; /* the node that opened the sheet, and the one focused before this move */
#endif
static bool s_prev_layer;
#if LUMILANG_RECORDS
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

/* The one list the keys walk: the group's objects, then every record stop of the screen's trees. */
/* @cost O(trees x nodes) per call; as tree_focus_count */
static uint32_t stops_count(void) { return lv_group_get_obj_count(s_focus) + tree_focus_count(); }

/* @cost O(trees x nodes) per call; as tree_focus_at */
static focus_stop_t stop_at(uint32_t index)
{
    uint32_t objects = lv_group_get_obj_count(s_focus);
    return index < objects ? stop_obj(lv_group_get_obj_by_index(s_focus, index)) : tree_focus_at(index - objects);
}

#else
static lv_obj_t *s_cur;                  /* the focused node, which says what it was when it is deleted */
static struct { bool valid, layer, queued, back; lv_obj_t *holder; char id[48]; } s_lost;   /* the focused node a rebuild deleted */
#endif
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

#if LUMILANG_RECORDS
/* A record's holder is its sheet's container on the top layer; on a screen it has none. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static lv_obj_t *stop_holder(focus_stop_t stop)
{
    if (stop.obj) return layer_holder(stop.obj);
    return stop.tree && tree_contained(stop.tree) ? layer_holder(stop.tree->root) : NULL;
}

#endif
/* The navigation bar's holder (and the edge pill's): the one focus group the system draws. */
static bool is_group_holder(lv_obj_t *h)
{
    return h && !strncmp(node_id(h), "sys_nav", 7);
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

#if LUMILANG_RECORDS
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool stop_plain(focus_stop_t stop) { return stop.obj ? plain(stop.obj) : tree_focus_plain(stop); }

/* Whether the stop is `parent` or inside it: an object under it, a record of a tree on that screen. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool stop_on(focus_stop_t stop, lv_obj_t *parent)
{
    lv_obj_t *on = stop.obj ? stop.obj : tree_focus_root(stop);
    return on == parent || under(on, parent) || (!stop.obj && lv_obj_get_screen(on) == parent);
}

/* Whether the stop lies inside the group being walked: an object under its holder, a record of a tree it holds. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool stop_in_group(focus_stop_t stop)
{
    return stop.obj ? under(stop.obj, s_enter) : stop_holder(stop) == s_enter;
}

#endif
/* A stop is a member of the group the keys can reach now: inside the group being walked, else outside every
 * group, in the top shown sheet or on the screen; a group is one stop. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
#if LUMILANG_RECORDS
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool is_stop(focus_stop_t stop)
#else
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool is_stop(lv_obj_t *o)
#endif
#if LUMILANG_RECORDS
{
    if (!stop_ok(stop) || !stop_plain(stop)) return false;
    if (s_enter) return stop.obj == s_enter ? !s_can_back : stop_in_group(stop);
    lv_obj_t *h = stop_holder(stop);
    return is_group_holder(h) ? stop.obj == h : h == s_top;
}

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
#else
{
    if (!plain(o)) return false;
    if (s_enter) return o == s_enter ? !s_can_back : under(o, s_enter);
    lv_obj_t *h = layer_holder(o);
    return is_group_holder(h) ? o == h : h == s_top;
}
#endif

/* Where a node sits in the tree, as a number a key can be compared by: the screen, then sheets, then the bar. */
#define OKEY_DEPTH (LUMILANG_MAX_DEPTH + 4)
typedef struct { uint8_t cls, n; uint16_t at[OKEY_DEPTH + 1]; } okey_t;

#if LUMILANG_RECORDS
/* @cost O(depth x siblings) per call; depth <= LUMILANG_MAX_DEPTH, as tree_focus_path for a record */
static void okey_of(focus_stop_t stop, okey_t *k)
#else
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static void okey_of(lv_obj_t *o, okey_t *k)
#endif
{
#if LUMILANG_RECORDS
    lv_obj_t *o = stop.obj ? stop.obj : tree_focus_root(stop);
#endif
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
    k->cls = root == lv_screen_active() ? 0 : root == lv_layer_top() ? (is_group_holder(child) ? 2 : 1) : 3;
#if LUMILANG_RECORDS
    if (!stop.obj) k->n = (uint8_t) (k->n + tree_focus_path(stop, k->at + k->n, OKEY_DEPTH - k->n));   /* the record's place under its tree's object */
#endif
    if (o == s_enter && !s_can_back) k->at[k->n++] = 0xFFFF;   /* the leave stop comes last */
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

#if LUMILANG_RECORDS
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
#else
/* The stop `want` stops on from `f` in tree order, `dir` +1 or -1: wrapping, or clamped to the last one reached;
 * NULL when there is none. @cost O(want * group * depth * siblings) per key; a group of a few dozen */
static lv_obj_t *stop_from(lv_obj_t *f, int dir, int want, bool wrap)
{
    lv_obj_t *cur = f, *to = NULL;
    for (int step = 0; step < want; step++) {
        okey_t kc, kb, ke, k;
        okey_of(cur, &kc);
        lv_obj_t *best = NULL, *ext = NULL;
        for (uint32_t i = 0, n = lv_group_get_obj_count(s_focus); i < n; i++) {
            lv_obj_t *o = lv_group_get_obj_by_index(s_focus, i);
            if (o == cur || !is_stop(o)) continue;
            okey_of(o, &k);
            int c = okey_cmp(&k, &kc) * dir;
            if (c > 0 && (!best || okey_cmp(&k, &kb) * dir < 0)) { best = o; kb = k; }
            if (!ext || okey_cmp(&k, &ke) * dir < 0) { ext = o; ke = k; }
        }
        if (!best && wrap) best = ext;
        if (!best) break;
        to = cur = best;
    }
    return to;
}
#endif

#if LUMILANG_RECORDS
/* The weight of the stop at `to` from the one at `from` toward `role`: 13 * major^2 + minor^2 between the rectangles, -1 outside that half-plane. */
static int64_t stop_score(const lv_area_t *from, const lv_area_t *to, lumilang_key_role_t role)
{
    int32_t major = role == LUMILANG_KEY_RIGHT ? to->x1 - from->x2 : role == LUMILANG_KEY_LEFT ? from->x1 - to->x2
                  : role == LUMILANG_KEY_DOWN ? to->y1 - from->y2 : from->y1 - to->y2;
    if (major < 0) return -1;
    bool across = role == LUMILANG_KEY_LEFT || role == LUMILANG_KEY_RIGHT;
    int32_t minor = across ? (to->y1 + to->y2 - from->y1 - from->y2) / 2 : (to->x1 + to->x2 - from->x1 - from->x2) / 2;
    return 13 * (int64_t) major * major + (int64_t) minor * minor;
}

/* Android's FocusFinder weighting: the nearest stop in the half-plane of `r`, 13 * major^2 + minor^2
 * between rectangles; no wrap. @cost O(stops x trees x nodes) per key; stops = the group's objects and the record stops, as stop_at */
static focus_stop_t stop_toward(focus_stop_t f, lumilang_key_role_t r)
{
    lv_area_t a, b;
    stop_coords(f, &a);
    focus_stop_t best = stop_obj(NULL);
    int64_t best_score = 0;
    for (uint32_t i = 0, n = stops_count(); i < n; i++) {
        focus_stop_t o = stop_at(i);
        if (stop_is(o, f) || !is_stop(o)) continue;
        stop_coords(o, &b);
        int64_t score = stop_score(&a, &b, r);
        if (score < 0 || (stop_ok(best) && score >= best_score)) continue;
        best = o;
        best_score = score;
    }
    return best;
}
#else
/* Android's FocusFinder weighting: the nearest stop in the half-plane of `r`, 13 * major^2 + minor^2
 * between rectangles; no wrap. @cost O(group * depth) per key; a group of a few dozen */
static lv_obj_t *stop_toward(lv_obj_t *f, lumilang_key_role_t r)
{
    lv_area_t a, b;
    lv_obj_get_coords(f, &a);
    lv_obj_t *best = NULL;
    int64_t best_score = 0;
    bool horiz = r == LUMILANG_KEY_LEFT || r == LUMILANG_KEY_RIGHT;
    for (uint32_t i = 0, n = lv_group_get_obj_count(s_focus); i < n; i++) {
        lv_obj_t *o = lv_group_get_obj_by_index(s_focus, i);
        if (o == f || !is_stop(o)) continue;
        lv_obj_get_coords(o, &b);
        int32_t major = r == LUMILANG_KEY_RIGHT ? b.x1 - a.x2 : r == LUMILANG_KEY_LEFT ? a.x1 - b.x2
                      : r == LUMILANG_KEY_DOWN ? b.y1 - a.y2 : a.y1 - b.y2;
        if (major < 0) continue;
        int32_t minor = horiz ? (b.y1 + b.y2 - a.y1 - a.y2) / 2 : (b.x1 + b.x2 - a.x1 - a.x2) / 2;
        int64_t score = 13 * (int64_t) major * major + (int64_t) minor * minor;
        if (!best || score < best_score) {
            best = o;
            best_score = score;
        }
    }
    return best;
}
#endif

#if LUMILANG_RECORDS
/* Focus shows its node whole, and the start of the next row so a list reads as one: LVGL's minimal scroll, then
 * a sliver more. A list it scrolled rebuilds its rows after, which may delete `focused` (on_focused_deleted() sees it).
 * A record's scrollers move as an object's do. @cost O(depth x areas x areas) per move; depth <= LUMILANG_MAX_DEPTH, as tree_focus_show */
static void focus_show(focus_stop_t stop)
#else
/* Focus shows its node whole, and the start of the next row so a list reads as one: LVGL's minimal scroll, then
 * a sliver more. A list it scrolled rebuilds its rows after, which may delete `focused` (on_focused_deleted() sees it).
 * @cost O(depth) per move */
static void focus_show(lv_obj_t *focused)
#endif
{
    lv_anim_enable_t anim = s_focus_anim ? LV_ANIM_ON : LV_ANIM_OFF;
#if LUMILANG_RECORDS
    if (!stop.obj) {
        tree_focus_show(stop, s_focus_anim);
        lv_obj_t *host = tree_focus_host(stop);
        if (host) lv_obj_scroll_to_view_recursive(host, anim);   /* an island: the object scrollers above it */
        return;
    }
    lv_obj_t *focused_obj = stop.obj;
#endif
    list_resync_hold();                             /* LVGL's scroll reads `focused` after each level @req UI-100 */
#if LUMILANG_RECORDS
    lv_obj_scroll_to_view_recursive(focused_obj, anim);
    lv_obj_t *row = focused_obj, *a;
#else
    lv_obj_scroll_to_view_recursive(focused, anim);
    lv_obj_t *row = focused, *a;
#endif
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
    list_resync_release();
}

static struct { bool due, moving; } s_show;   /* focus moved and is not shown yet; a move of this file's is under way */

/* Never inside LVGL's focus change: it reads the focused node after its callback, and a rebuild frees it. */
/* @cost O(depth x areas x areas) per move; as focus_show */
static void focus_show_pending(void *unused)
{
    (void) unused;
#if LUMILANG_RECORDS
    focus_stop_t on = s_show.due && s_focus ? focused() : stop_obj(NULL);
#else
    lv_obj_t *focused = s_show.due && s_focus ? lv_group_get_focused(s_focus) : NULL;
#endif
    s_show.due = false;
#if LUMILANG_RECORDS
    if (stop_ok(on)) focus_show(on);
#else
    if (focused) focus_show(focused);
#endif
}

#if LUMILANG_RECORDS
/* The member whose id is `id`, or none; a stop only if `stop`, else also a bar button not entered yet; with `on`, only
 * one on that screen or sheet. */
/* @cost O(stops x trees x nodes) per call; stops = the group's objects and the record stops, as stop_at */
static focus_stop_t member_find(const char *id, bool stop, lv_obj_t *on)
#else
/* The group member whose id is `id`, or NULL; a stop only if `stop`, else also a bar button not entered yet. */
/* @cost O(group * depth) per call; a group of a few dozen */
static lv_obj_t *member_by_id(const char *id, bool stop)
#endif
{
#if LUMILANG_RECORDS
    char composed[FOCUS_ID_MAX];
    for (uint32_t i = 0, n = id[0] ? stops_count() : 0; i < n; i++) {
        focus_stop_t member = stop_at(i);
        if (on && !stop_on(member, on)) continue;
        if (!strcmp(stop_id(member, composed, sizeof composed), id) && (!stop || is_stop(member))) return member;
    }
#else
    for (uint32_t i = 0, n = lv_group_get_obj_count(s_focus); id[0] && i < n; i++) {
        lv_obj_t *o = lv_group_get_obj_by_index(s_focus, i);
        if (!strcmp(node_id(o), id) && (!stop || is_stop(o))) return o;
    }
#endif
#if LUMILANG_RECORDS
    return stop_obj(NULL);
#else
    return NULL;
#endif
}

#if LUMILANG_RECORDS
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
#else
/* @cost O(group * depth) per call; as member_by_id */
static lv_obj_t *stop_by_id(const char *id) { return member_by_id(id, true); }
#endif

static void focus_return(void *unused);

/* A rebuild deletes the focused node before it asks who had focus; this is how it still can. */
/* @cost O(depth) per delete; depth <= LUMILANG_MAX_DEPTH */
static void on_focused_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
#if LUMILANG_RECORDS
    if (o == s_edit.on.obj) s_edit.on = stop_obj(NULL);
#else
    if (o == s_edit.o) s_edit.o = NULL;
#endif
    if (o != s_cur) return;
    s_cur = NULL;
    if (s_lost.valid) return;                       /* LVGL hands focus on to rows that are deleted next: the first one counts */
    s_lost.valid = true;
    s_lost.holder = layer_holder(o);
    s_lost.layer = s_lost.holder && !is_group_holder(s_lost.holder);
    strlcpy(s_lost.id, node_id(o), sizeof s_lost.id);
    if (!s_lost.queued) {
        s_lost.queued = true;
        lv_async_call(focus_return, NULL);
    }
}

/* The focused node says when it is deleted; never called while a deletion hands focus on (its DELETE may be sent). */
static void focus_track(void)
{
#if LUMILANG_RECORDS
    lv_obj_t *focused_obj = s_focus ? focused().obj : NULL;
    if (focused_obj == s_cur) return;
#else
    lv_obj_t *focused = s_focus ? lv_group_get_focused(s_focus) : NULL;
    if (focused == s_cur) return;
#endif
    if (s_cur) lv_obj_remove_event_cb(s_cur, on_focused_deleted);
#if LUMILANG_RECORDS
    if (focused_obj) lv_obj_add_event_cb(focused_obj, on_focused_deleted, LV_EVENT_DELETE, NULL);
    s_cur = focused_obj;
#else
    if (focused) lv_obj_add_event_cb(focused, on_focused_deleted, LV_EVENT_DELETE, NULL);
    s_cur = focused;
#endif
}

/* A sheet takes focus from its opener, remembered here; closing gives it back (focus_end, focus_return). */
#if LUMILANG_RECORDS
/* @cost O(looks x entries x tracks x node_sets) per move; as tree_focus_take, else O(depth), depth <= LUMILANG_MAX_DEPTH */
static void focus_changed_to(focus_stop_t f)
{
    if (!stop_ok(f) || s_fb.placing) return;        /* focus_end() shows it: a scroll mid-build rebuilds a list @req UI-100 */
    if (s_lost.valid) return;                       /* handed on by a deletion, maybe to a node whose DELETE was sent: tracked after @req UI-100 */
    if (f.obj) tree_focus_take(stop_obj(NULL), false);   /* LVGL's own move onto an object: off the record */
    focus_track();
    lv_obj_t *h = stop_holder(f);
    if (!is_group_holder(h)) {                      /* the bar is beside the sheet and the screen, not a place the opener lives */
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
#if LUMILANG_RECORDS
    lv_indev_t *indev = lv_indev_active();
    lv_indev_type_t type = indev ? lv_indev_get_type(indev) : LV_INDEV_TYPE_NONE;
    return type == LV_INDEV_TYPE_KEYPAD || type == LV_INDEV_TYPE_ENCODER;
#else
    return false;   /* no record takes focus; the fake LVGL of the tests knows no encoder */
#endif
}

#if LUMILANG_RECORDS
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
#else
static void group_defocus(void) {}
#endif

#else
/* @cost O(depth) per move; depth <= LUMILANG_MAX_DEPTH */
static void focus_changed(lv_group_t *g)
{
    lv_obj_t *f = lv_group_get_focused(g);
    if (!f || s_fb.placing) return;                 /* focus_end() shows it: a scroll mid-build rebuilds a list @req UI-100 */
    if (s_lost.valid) return;                       /* handed on by a deletion, maybe to a node whose DELETE was sent: tracked after @req UI-100 */
    focus_track();
    lv_obj_t *h = layer_holder(f);
    if (!is_group_holder(h)) {                      /* the bar is beside the sheet and the screen, not a place the opener lives */
        if (h && !s_prev_layer) strlcpy(s_opener, s_prev_id, sizeof s_opener);
        s_prev_layer = h != NULL;
    }
    strlcpy(s_prev_id, node_id(f), sizeof s_prev_id);
    if (s_lost.back) return;                        /* not shown: that scroll would rebuild the rows again @req UI-100 */
    if (!s_show.due && !s_show.moving) lv_async_call(focus_show_pending, NULL);   /* LVGL's own move: a click, a refocus */
    s_show.due = true;
}

#endif
/* Focus on `node`, shown once LVGL's focus change is over. */
#if LUMILANG_RECORDS
/* @cost O(looks x entries x tracks x node_sets) per move; as tree_focus_take and focus_show */
static void focus_move(focus_stop_t node)
#else
/* @cost O(depth) per move; as focus_show */
static void focus_move(lv_obj_t *node)
#endif
{
    s_show.moving = true;
#if LUMILANG_RECORDS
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
#else
    if (node != lv_group_get_focused(s_focus)) lv_group_focus_obj(node);
    else if (s_cur != node) focus_changed(s_focus);   /* it took focus unseen, in a build or a deletion */
#endif
    s_show.moving = false;
    focus_show_pending(NULL);
}

/* Focus back on a node, inside its group when it has one. */
#if LUMILANG_RECORDS
/* @cost O(looks x entries x tracks x node_sets) per move; as focus_move */
static void focus_on(focus_stop_t o)
#else
/* @cost O(depth) per move; depth <= LUMILANG_MAX_DEPTH */
static void focus_on(lv_obj_t *o)
#endif
{
#if LUMILANG_RECORDS
    lv_obj_t *h = stop_holder(o);
    if (is_group_holder(h) && h != o.obj) s_enter = h;
#else
    lv_obj_t *h = layer_holder(o);
    if (is_group_holder(h) && h != o) s_enter = h;
#endif
    focus_move(o);
}

#if LUMILANG_RECORDS
/* The focused record's tree is going (its sheet closed or drawn again): as on_focused_deleted() for an object. */
/* @cost O(depth) per loss; as stop_holder */
static void focus_record_lost(focus_stop_t stop)
{
    if (!s_focus || s_lost.valid || !stop.tree) return;   /* a finger's field takes focus on a board with no keys too */
    char composed[FOCUS_ID_MAX];
    s_lost.valid = true;
    s_lost.holder = stop_holder(stop);
    s_lost.layer = s_lost.holder && !is_group_holder(s_lost.holder);
    strlcpy(s_lost.id, tree_focus_id(stop, composed, sizeof composed), sizeof s_lost.id);
    if (!s_lost.queued) {
        s_lost.queued = true;
        lv_async_call(focus_return, NULL);
    }
}
#endif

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
#if LUMILANG_RECORDS
    focus_stop_t o = stop_by_id(s_lost.id);
    s_lost.back = stop_ok(o);                          /* the scroll that rebuilt its rows showed it */
    if (!stop_ok(o) && s_lost.layer) o = member_find(s_opener, false, NULL);
    if (stop_ok(o)) focus_on(o);
#else
    lv_obj_t *o = stop_by_id(s_lost.id);
    s_lost.back = o != NULL;                           /* the scroll that rebuilt its rows showed it */
    if (!o && s_lost.layer) o = member_by_id(s_opener, false);
    if (o) focus_on(o);
#endif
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
    ring_paint();
#if LUMILANG_RECORDS
    tree_focus_repaint();
#endif
}

/* @cost O(looks x entries x tracks x node_sets) per cue; as tree_focus_repaint */
static void hold_cue_cb(lv_timer_t *t)
{
    lv_timer_pause(t);
    s_ring_hold = true;
    ring_paint();
#if LUMILANG_RECORDS
    tree_focus_repaint();
#endif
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
    ring_paint();
#if LUMILANG_RECORDS
    tree_focus_repaint();
#endif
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

/* A group holder (the navigation bar) is one stop: ACT enters it, BACK leaves. */
void lumilang_focus_group(lv_obj_t *holder)
{
    if (!s_focus || !holder || lv_obj_get_group(holder)) return;
    lv_group_add_obj(s_focus, holder);
    focus_ring(holder);
}

/* ------------------------------------------------------------ edit mode */

#if LUMILANG_RECORDS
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

#endif
/* @req UI-100: a step is a twentieth of the range. */
#if LUMILANG_RECORDS
/* @cost O(readings) per act; as stop_range; bounded: a binary search */
static int32_t edit_step_of(focus_stop_t stop)
#else
static int32_t edit_step_of(lv_obj_t *o)
#endif
{
    int32_t min, max;
#if LUMILANG_RECORDS
    stop_range(stop, &min, &max);
#else
    native_range(o, &min, &max);
#endif
    return LV_MAX(1, (max - min) / 20);
}

#if LUMILANG_RECORDS
/* @cost O(looks x entries x tracks x node_sets) per act; as stop_edited */
static void edit_enter(focus_stop_t stop)
#else
static void edit_enter(lv_obj_t *o)
#endif
{
#if LUMILANG_RECORDS
    s_edit.on = stop;
    s_edit.entry = stop_value(stop);
    s_edit.step = edit_step_of(stop);
    stop_edited(stop, true);
#else
    s_edit.o = o;
    s_edit.entry = native_value(o);
    s_edit.step = edit_step_of(o);
    lv_obj_add_state(o, LV_STATE_EDITED);
#endif
}

/* Commit tells the document the one value; cancel puts the entry value back and tells it nothing. */
/* @cost O(looks x entries x tracks x node_sets) per end; as stop_edited */
static void edit_end(bool commit)
{
#if LUMILANG_RECORDS
    focus_stop_t on = s_edit.on;
    s_edit.on = stop_obj(NULL);
    stop_edited(on, false);
    if (!commit) stop_value_set(on, s_edit.entry);
    else if (stop_value(on) != s_edit.entry && on.obj) lv_obj_send_event(on.obj, LV_EVENT_VALUE_CHANGED, NULL);
    else if (stop_value(on) != s_edit.entry) tree_focus_commit(on);
#else
    lv_obj_t *o = s_edit.o;
    s_edit.o = NULL;
    lv_obj_remove_state(o, LV_STATE_EDITED);
    if (!commit) native_value_set(o, s_edit.entry);
    else if (native_value(o) != s_edit.entry) lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, NULL);
#endif
}

/* @cost O(looks x entries x tracks x node_sets) per cancel; as edit_end */
void lumilang_focus_cancel_edit(void)
{
#if LUMILANG_RECORDS
    if (stop_ok(s_edit.on)) edit_end(false);
#else
    if (s_edit.o) edit_end(false);
#endif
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
#if LUMILANG_RECORDS
    int32_t min, max, v = stop_value(s_edit.on);
    stop_range(s_edit.on, &min, &max);
#else
    int32_t min, max, v = native_value(s_edit.o);
    native_range(s_edit.o, &min, &max);
#endif
    int32_t to = v + dir * s_edit.step * (r == LUMILANG_KEY_JUMP_NEXT || r == LUMILANG_KEY_JUMP_PREV ? 5 : 1);
    if (to > max) to = !s_can_back && v == max ? min : max;
    if (to < min) to = min;
#if LUMILANG_RECORDS
    stop_value_set(s_edit.on, to);
#else
    native_value_set(s_edit.o, to);
#endif
}

/* ------------------------------------------------------------------ keys */

/* BACK's first two rungs (edit mode, then a group); false leaves the rest to the system's back. */
#if LUMILANG_RECORDS
/* layers: Back asks the records first: a document's layers are records of its screen's tree (tree_layers_back()). */
#define layers_back() (tree_layers_back() || layers_back())
#endif

/* @cost O(looks x entries x tracks x node_sets) per back; as edit_end, focus_move and layers_back */
bool lumilang_focus_back(void)
{
#if LUMILANG_RECORDS
    focus_stop_t f = s_focus ? focused() : stop_obj(NULL);
#else
    lv_obj_t *f = s_focus ? lv_group_get_focused(s_focus) : NULL;
#endif
    if (lumilang_keyboard_back()) return true;   /* @req UI-106 */
#if LUMILANG_RECORDS
    if (stop_ok(s_edit.on)) {
        edit_end(false);
        return true;
    }
#else
    if (s_edit.o) {
        edit_end(false);
        return true;
    }
#endif
#if LUMILANG_RECORDS
    if (s_enter && stop_in_group(f)) {
        lv_obj_t *h = s_enter;
        s_enter = NULL;
        focus_move(stop_obj(h));
        return true;
    }
#else
    if (s_enter && f && under(f, s_enter)) {
        lv_obj_t *h = s_enter;
        s_enter = NULL;
        focus_move(h);
        return true;
    }
#endif
    return layers_back();   /* @req UI-111 */
}

/* @cost O(layers) per back; as layers_back */
bool lumilang_back(void)
{
    return lumilang_keyboard_back() || layers_back();
}

#if LUMILANG_RECORDS
/* The shown sheet of record stops nearest the top above index `at`, else `top`: it confines as a sheet of objects does. */
/* @cost O(trees x depth) per key; as layer_holder over the trees alive */
static lv_obj_t *record_sheet_top(lv_obj_t *top, int32_t at)
{
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next) {
        lv_obj_t *h = tree_contained(tree) && tree_live(tree) && tree_focus_any(tree) ? layer_holder(tree->root) : NULL;
        if (h && !is_group_holder(h) && shown(h) && lv_obj_get_index(h) > at) {
            top = h;
            at = lv_obj_get_index(h);
        }
    }
    return top;
}
#endif

/* The shown sheet nearest the top that holds a member, which confines the keys; the group walked, only while focus is in it. */
/* @cost O(group * depth) per key; a group of a few dozen */
#if LUMILANG_RECORDS
/* @cost O(group * depth) per key; a group of a few dozen */
static void scope_update(focus_stop_t f)
#else
/* @cost O(group * depth) per key; a group of a few dozen */
static void scope_update(lv_obj_t *f)
#endif
{
#if LUMILANG_RECORDS
    if (s_enter && !(f.obj == s_enter || stop_in_group(f))) s_enter = NULL;
#else
    if (s_enter && !(f == s_enter || under(f, s_enter))) s_enter = NULL;
#endif
    s_top = NULL;
    int32_t at = -1;
    for (uint32_t i = 0, n = lv_group_get_obj_count(s_focus); i < n; i++) {
        lv_obj_t *h = layer_holder(lv_group_get_obj_by_index(s_focus, i));
        if (h && !is_group_holder(h) && shown(h) && lv_obj_get_index(h) > at) {
            s_top = h;
            at = lv_obj_get_index(h);
        }
    }
#if LUMILANG_RECORDS
    s_top = record_sheet_top(s_top, at);
#endif
}

/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
#if LUMILANG_RECORDS
/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
static uint32_t act_on(focus_stop_t f)
{
    if (s_enter && f.obj == s_enter) {                /* the leave stop of a one-key board */
        s_enter = NULL;
        return 0;
    }
    if (f.obj && layer_holder(f.obj) == f.obj && is_group_holder(f.obj)) {   /* a group: walk into it */
        s_enter = f.obj;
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
#else
/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
static uint32_t act_on(lv_obj_t *f)
{
    if (s_enter && f == s_enter) {                    /* the leave stop of a one-key board */
        s_enter = NULL;
        return 0;
    }
    if (layer_holder(f) == f && is_group_holder(f)) { /* a group: walk into it */
        s_enter = f;
        lv_obj_t *to = stop_from(f, 1, 1, true);
        if (to && to != f) focus_move(to);
        return 0;
    }
    if (native_editable(f)) {
        edit_enter(f);
        return 0;
    }
    return LV_KEY_ENTER;
}
#endif

/* The stop a key moves focus to from `f`, or NULL. */
/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
#if LUMILANG_RECORDS
/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
static focus_stop_t key_target(focus_stop_t f, lumilang_key_role_t role)
#else
/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
static lv_obj_t *key_target(lv_obj_t *f, lumilang_key_role_t role)
#endif
{
    if (!is_stop(f)) {
        /* Focus under a sheet or out of its group: the key lands on what is reachable and acts on nothing hidden. */
        return stop_from(f, 1, 1, true);
    }
    if (role == LUMILANG_KEY_NEXT || role == LUMILANG_KEY_PREV) return stop_from(f, role == LUMILANG_KEY_NEXT ? 1 : -1, 1, true);
    if (role == LUMILANG_KEY_JUMP_NEXT || role == LUMILANG_KEY_JUMP_PREV) return stop_from(f, role == LUMILANG_KEY_JUMP_NEXT ? 1 : -1, 5, false);
#if LUMILANG_RECORDS
    return role >= LUMILANG_KEY_UP ? stop_toward(f, role) : stop_obj(NULL);
#else
    return role >= LUMILANG_KEY_UP ? stop_toward(f, role) : NULL;
#endif
}

/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
#if LUMILANG_RECORDS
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
#else
/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
uint32_t lumilang_focus_key(lumilang_key_role_t role)
{
    lv_obj_t *f = s_focus ? lv_group_get_focused(s_focus) : NULL;
    if (s_kb.sheet) {   /* the keyboard is up: the keys type @req UI-106 */
        lumilang_focus_ring(true);
        keyboard_key_role(role);
        return 0;
    }
    if (!f) return 0;
    lumilang_focus_ring(true);
    epd_hold_refresh();
    s_lost.valid = false;                             /* a deletion with no render after it is over by the next key */
    focus_track();
    scope_update(f);
    if (s_edit.o) {
        if (role == LUMILANG_KEY_ACT) edit_end(true);
        else edit_key(role);
        return 0;
    }
    if (role == LUMILANG_KEY_ACT && is_stop(f)) return act_on(f);
    lv_obj_t *to = key_target(f, role);
    if (to && to != f) focus_move(to);
    if (s_lost.valid) focus_return(NULL);             /* showing the stop scrolled a list, which built its rows again */
    return 0;
}
#endif

/* ------------------------------------------------------------- building */

static void focus_want(lv_obj_t *parent, uint64_t fp, bool record);

/* Focus may return to its id only in a rebuild of the same document, or of the same sheet. */
/* @cost O(depth) per render; depth <= LUMILANG_MAX_DEPTH */
static void focus_begin(lv_obj_t *parent, uint64_t fp, bool record)
{
    s_fb.placing = s_focus != NULL;
#if LUMILANG_RECORDS
    s_fb.lay_first = s_fb.lay_match = s_fb.op_match = NULL;
#else
    s_fb.first = s_fb.match = s_fb.lay_first = s_fb.lay_match = s_fb.op_match = NULL;
#endif
    s_fb.want[0] = '\0';
#if LUMILANG_RECORDS
    if (record) s_edit.on = stop_obj(NULL);
#else
    if (record) s_edit.o = NULL;
#endif
    focus_want(parent, fp, record);
}

typedef struct { bool layer, onscreen; lv_obj_t *holder; const char *id; } focus_was_t;

/* What focus is on, or was when a rebuild deleted it (s_lost). */
/* @cost O(depth) per render; depth <= LUMILANG_MAX_DEPTH */
static focus_was_t focus_was(void)
{
#if LUMILANG_RECORDS
    static char record_id[FOCUS_ID_MAX];
#endif
    if (s_lost.valid) return (focus_was_t) { s_lost.layer, !s_lost.layer, s_lost.holder, s_lost.id };
#if LUMILANG_RECORDS
    focus_stop_t f = s_focus ? focused() : stop_obj(NULL);
    if (!stop_ok(f)) return (focus_was_t) { false, false, NULL, "" };
    if (!f.obj) return (focus_was_t) { false, stop_on(f, lv_screen_active()), NULL, tree_focus_id(f, record_id, sizeof record_id) };
    lv_obj_t *holder = layer_holder(f.obj);
    return (focus_was_t) { holder && !is_group_holder(holder), lv_obj_get_screen(f.obj) == lv_screen_active(), holder, node_id(f.obj) };
#else
    lv_obj_t *focused = s_focus ? lv_group_get_focused(s_focus) : NULL;
    if (!focused) return (focus_was_t) { false, false, NULL, "" };
    lv_obj_t *holder = layer_holder(focused);
    return (focus_was_t) { holder && !is_group_holder(holder), lv_obj_get_screen(focused) == lv_screen_active(), holder, node_id(focused) };
#endif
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

/* Notes `stop`, a stop of a sheet, as the top sheet's first and, where focus was in a sheet, as the one it was on. */
/* @cost O(depth) per stop of a sheet built; depth <= LUMILANG_MAX_DEPTH, layer_holder's walk */
static void focus_note_sheet(lv_obj_t *stop, const char *id)
{
    if (!s_fb.lay_first || layer_holder(s_fb.lay_first) != layer_holder(stop)) {   /* a later sheet is on top of the one before: it confines */
        s_fb.lay_first = stop;
        s_fb.lay_match = NULL;
    }
    if (s_fb.was_layer && !s_fb.lay_match && !strcmp(id, s_fb.want)) s_fb.lay_match = stop;
}

/* Notes `o` as a candidate to take focus back. */
/* @cost O(depth) per node built; depth <= LUMILANG_MAX_DEPTH */
static void focus_note(lv_obj_t *o)
{
    lv_obj_t *h = layer_holder(o);
    const char *id = node_id(o);
#if !LUMILANG_RECORDS
    if (!s_fb.first) s_fb.first = o;
    if (!s_fb.match && s_fb.want[0] && !strcmp(id, s_fb.want)) s_fb.match = o;
#endif
    if (h && !is_group_holder(h)) focus_note_sheet(o, id);
    if (!s_fb.op_match && !strcmp(id, s_opener)) s_fb.op_match = o;
}

/* @cost O(group) per node built; a group of a few dozen */
static void focus_join(ctx_t *c, lv_obj_t *o)
{
    if (!s_focus || c->template_mode || lv_obj_get_group(o)) return;
    lv_obj_remove_flag(o, LV_OBJ_FLAG_SCROLL_ON_FOCUS);   /* focus_show() scrolls: LVGL's own reads `o` after a list rebuild @req UI-100 */
    lv_group_add_obj(s_focus, o);
    focus_ring(o);
    if (s_fb.placing) focus_note(o);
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
#if LUMILANG_RECORDS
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
#else
/* @cost O(group^2) per screen build: by-index reads; a group of a few dozen */
static lv_obj_t *focus_end_target(bool record)
{
    lv_obj_t *match = kept(s_fb.match), *lay_first = kept(s_fb.lay_first), *op_match = kept(s_fb.op_match);
    lv_obj_t *to = match ? match : kept(s_fb.first);
    if (record && lay_first) to = kept(s_fb.lay_match) ? s_fb.lay_match : lay_first;
    else if (record && s_fb.was_layer && op_match) to = op_match;
    return to;
}
#endif

/* A built screen takes focus and drops the old screen's nodes, so they never churn focus as they are deleted. */
/* @cost O(looks x entries x tracks x node_sets) per screen build; as focus_end_target, focus_on and focus_prune */
static void focus_end(lv_obj_t *parent, bool record)
{
    s_lost.valid = false;
    if (!s_fb.placing) return;
    s_fb.placing = false;
#if LUMILANG_RECORDS
    if (record) tree_focus_screen(parent);   /* the trees on this screen hold record stops */
    focus_stop_t to = focus_end_target(parent, record);
    if (stop_ok(to) && (s_fb.want[0] || !is_group_holder(parent))) focus_on(to);   /* the bar drawn again takes focus only to give it back */
    else if (stop_ok(focused())) focus_move(focused());
#else
    lv_obj_t *to = focus_end_target(record);
    if (to && (s_fb.want[0] || !is_group_holder(parent))) focus_on(to);   /* the bar drawn again takes focus only to give it back */
    else if (lv_group_get_focused(s_focus)) focus_move(lv_group_get_focused(s_focus));
#endif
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

#if LUMILANG_RECORDS
/* A part first shown brought stops (tree_show) while focus was on none: it goes to the first of them in tree order, as
 * LVGL's group gives it to the first object joined while it is empty, which is how a gate's stops take it. */
/* @cost O(stops x trees x nodes + looks x entries x tracks x node_sets) per patch that showed a part; as stop_first and focus_on */
static void focus_stops_came(void)
{
    if (!tree_focus_came() || !s_focus || stop_ok(focused())) return;
    focus_stop_t first = stop_first(lv_screen_active());
    if (stop_ok(first)) focus_on(first);
}
#endif
