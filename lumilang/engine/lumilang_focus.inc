#pragma once
/* The keypad's focus: which nodes are stops, in what order, and what a key's role does to them
 * (lumilang/SPEC.md 12 "Keys"). A part of lumilang.c. @req HW-33 @req UI-100 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

static lv_group_t *s_focus;              /* the keypad's group; NULL on a board without keys */
#define LUMILANG_RING_IDLE_MS 10000
#define LUMILANG_HOLD_CUE_MS  300
#define LUMILANG_EPD_SETTLE_MS 250
static bool s_focus_anim;                /* scroll focus into view animated; not on e-paper */
static bool s_can_back;                  /* the board has a back route: a group needs no leave stop */
static struct {
    bool placing;                        /* inside a render: joins are recorded */
    lv_obj_t *first, *match, *lay_first, *lay_match, *op_match;   /* the render's own pick, a sheet's, and the opener */
    bool was_layer;                      /* focus was in a sheet before this render */
    char want[48];                       /* the id focused before this render, when focus may return to it */
} s_fb;
static lv_obj_t *s_enter;                /* the group holder being walked, while focus is inside it */
static lv_obj_t *s_top;                  /* the shown sheet that confines focus, or NULL */
static struct { lv_obj_t *o; int32_t entry, step; } s_edit;   /* the slider or arc being edited */
static char s_opener[48], s_prev_id[48]; /* the node that opened the sheet, and the one focused before this move */
static bool s_prev_layer;
static lv_obj_t *s_cur;                  /* the focused node, which says what it was when it is deleted */
static struct { bool valid, layer, queued, back; lv_obj_t *holder; char id[48]; } s_lost;   /* the focused node a rebuild deleted */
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

/* A stop is a member of the group the keys can reach now: inside the group being walked, else outside every
 * group, in the top shown sheet or on the screen; a group is one stop. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool is_stop(lv_obj_t *o)
{
    if (!plain(o)) return false;
    if (s_enter) return o == s_enter ? !s_can_back : under(o, s_enter);
    lv_obj_t *h = layer_holder(o);
    return is_group_holder(h) ? o == h : h == s_top;
}

/* Where a node sits in the tree, as a number a key can be compared by: the screen, then sheets, then the bar. */
#define OKEY_DEPTH (LUMILANG_MAX_DEPTH + 4)
typedef struct { uint8_t cls, n; uint16_t at[OKEY_DEPTH + 1]; } okey_t;

/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static void okey_of(lv_obj_t *o, okey_t *k)
{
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

/* Focus shows its node whole, and the start of the next row so a list reads as one: LVGL's minimal scroll, then
 * a sliver more. A list it scrolled rebuilds its rows after, which may delete `focused` (on_focused_deleted() sees it).
 * @cost O(depth) per move */
static void focus_show(lv_obj_t *focused)
{
    lv_anim_enable_t anim = s_focus_anim ? LV_ANIM_ON : LV_ANIM_OFF;
    list_resync_hold();                             /* LVGL's scroll reads `focused` after each level @req UI-100 */
    lv_obj_scroll_to_view_recursive(focused, anim);
    lv_obj_t *row = focused, *a;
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
/* @cost O(depth) per move; as focus_show */
static void focus_show_pending(void *unused)
{
    (void) unused;
    lv_obj_t *focused = s_show.due && s_focus ? lv_group_get_focused(s_focus) : NULL;
    s_show.due = false;
    if (focused) focus_show(focused);
}

/* The group member whose id is `id`, or NULL; a stop only if `stop`, else also a bar button not entered yet. */
/* @cost O(group * depth) per call; a group of a few dozen */
static lv_obj_t *member_by_id(const char *id, bool stop)
{
    for (uint32_t i = 0, n = lv_group_get_obj_count(s_focus); id[0] && i < n; i++) {
        lv_obj_t *o = lv_group_get_obj_by_index(s_focus, i);
        if (!strcmp(node_id(o), id) && (!stop || is_stop(o))) return o;
    }
    return NULL;
}

/* @cost O(group * depth) per call; as member_by_id */
static lv_obj_t *stop_by_id(const char *id) { return member_by_id(id, true); }

static void focus_return(void *unused);

/* A rebuild deletes the focused node before it asks who had focus; this is how it still can. */
/* @cost O(depth) per delete; depth <= LUMILANG_MAX_DEPTH */
static void on_focused_deleted(lv_event_t *e)
{
    lv_obj_t *o = lv_event_get_target_obj(e);
    if (o == s_edit.o) s_edit.o = NULL;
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
    lv_obj_t *focused = s_focus ? lv_group_get_focused(s_focus) : NULL;
    if (focused == s_cur) return;
    if (s_cur) lv_obj_remove_event_cb(s_cur, on_focused_deleted);
    if (focused) lv_obj_add_event_cb(focused, on_focused_deleted, LV_EVENT_DELETE, NULL);
    s_cur = focused;
}

/* A sheet takes focus from its opener, remembered here; closing gives it back (focus_end, focus_return). */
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

/* Focus on `node`, shown once LVGL's focus change is over. */
/* @cost O(depth) per move; as focus_show */
static void focus_move(lv_obj_t *node)
{
    s_show.moving = true;
    if (node != lv_group_get_focused(s_focus)) lv_group_focus_obj(node);
    else if (s_cur != node) focus_changed(s_focus);   /* it took focus unseen, in a build or a deletion */
    s_show.moving = false;
    focus_show_pending(NULL);
}

/* Focus back on a node, inside its group when it has one. */
/* @cost O(depth) per move; depth <= LUMILANG_MAX_DEPTH */
static void focus_on(lv_obj_t *o)
{
    lv_obj_t *h = layer_holder(o);
    if (is_group_holder(h) && h != o) s_enter = h;
    focus_move(o);
}

/* The focused node was deleted and nothing rebuilt the screen after it (a list built its rows again, a sheet closed):
 * focus goes to the node of the same id, else a closed sheet's opener, once the deletion is over. */
/* @cost O(group * depth) per loss; a group of a few dozen */
static void focus_return(void *unused)
{
    (void) unused;
    s_lost.queued = false;
    if (!s_lost.valid) return;
    s_lost.valid = false;
    lv_obj_update_layout(lv_screen_active());          /* a list scrolled to the stop builds its rows on the layout after */
    lv_obj_t *o = stop_by_id(s_lost.id);
    s_lost.back = o != NULL;                           /* the scroll that rebuilt its rows showed it */
    if (!o && s_lost.layer) o = member_by_id(s_opener, false);
    if (o) focus_on(o);
    s_lost.back = false;
    focus_track();                                     /* what the deletion handed focus to, if nothing took it back */
}

/* The ring is shown by a key and hidden by a touch; where a finger can also point it hides after ten idle seconds. */
static lv_timer_t *s_ring_idle, *s_hold_cue;
static bool s_ring_idles;

static void ring_idle_cb(lv_timer_t *t)
{
    lv_timer_pause(t);
    lumilang_focus_ring(false);
}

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
}

static void hold_cue_cb(lv_timer_t *t)
{
    lv_timer_pause(t);
    s_ring_hold = true;
    ring_paint();
}

void lumilang_focus_ring_idles(bool on) { s_ring_idles = on; }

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

/* @req UI-100: a step is a twentieth of the range; on whole numbers a whole number of units, at least one. */
static int32_t edit_step_of(lv_obj_t *o)
{
    int32_t min, max;
    native_range(o, &min, &max);
    bound_range_t range = { min, max, native_shift(o) };
    int32_t unit = 1 << range.shift;
    return bound_is_whole(range) ? LV_MAX(1, (max - min) / unit / 20) * unit : LV_MAX(1, (max - min) / 20);
}

static void edit_enter(lv_obj_t *o)
{
    s_edit.o = o;
    s_edit.entry = native_value(o);
    s_edit.step = edit_step_of(o);
    lv_obj_add_state(o, LV_STATE_EDITED);
}

/* Commit tells the document the one value; cancel puts the entry value back and tells it nothing. */
static void edit_end(bool commit)
{
    lv_obj_t *o = s_edit.o;
    s_edit.o = NULL;
    lv_obj_remove_state(o, LV_STATE_EDITED);
    if (!commit) native_value_set(o, s_edit.entry);
    else if (native_value(o) != s_edit.entry) lv_obj_send_event(o, LV_EVENT_VALUE_CHANGED, NULL);
}

void lumilang_focus_cancel_edit(void)
{
    if (s_edit.o) edit_end(false);
}

/* One key in edit mode: next and up add a step, previous and down take one, a jump is five; with no previous
 * key (one key) next wraps at the top. */
static int edit_dir(lumilang_key_role_t r)
{
    if (r == LUMILANG_KEY_NEXT || r == LUMILANG_KEY_JUMP_NEXT || r == LUMILANG_KEY_UP || r == LUMILANG_KEY_RIGHT) return 1;
    return r == LUMILANG_KEY_PREV || r == LUMILANG_KEY_JUMP_PREV || r == LUMILANG_KEY_DOWN || r == LUMILANG_KEY_LEFT ? -1 : 0;
}

static void edit_key(lumilang_key_role_t r)
{
    int dir = edit_dir(r);
    if (!dir) return;
    int32_t min, max, v = native_value(s_edit.o);
    native_range(s_edit.o, &min, &max);
    int32_t to = v + dir * s_edit.step * (r == LUMILANG_KEY_JUMP_NEXT || r == LUMILANG_KEY_JUMP_PREV ? 5 : 1);
    to = bound_snap(to, (bound_range_t) { min, max, native_shift(s_edit.o) });
    if (to > max) to = !s_can_back && v == max ? min : max;
    if (to < min) to = min;
    native_value_set(s_edit.o, to);
}

/* ------------------------------------------------------------------ keys */

/* BACK's first two rungs (edit mode, then a group); false leaves the rest to the system's back. */
/* @cost O(depth) per key; depth <= LUMILANG_MAX_DEPTH */
/* @cost O(layers) per back; as layers_back */
bool lumilang_focus_back(void)
{
    lv_obj_t *f = s_focus ? lv_group_get_focused(s_focus) : NULL;
    if (lumilang_keyboard_back()) return true;   /* @req UI-106 */
    if (s_edit.o) {
        edit_end(false);
        return true;
    }
    if (s_enter && f && under(f, s_enter)) {
        lv_obj_t *h = s_enter;
        s_enter = NULL;
        focus_move(h);
        return true;
    }
    return layers_back();   /* @req UI-111 */
}

/* @cost O(layers) per back; as layers_back */
bool lumilang_back(void)
{
    return lumilang_keyboard_back() || layers_back();
}

/* The shown sheet nearest the top that holds a member, which confines the keys; the group walked, only while focus is in it. */
/* @cost O(group * depth) per key; a group of a few dozen */
static void scope_update(lv_obj_t *f)
{
    if (s_enter && !(f == s_enter || under(f, s_enter))) s_enter = NULL;
    s_top = NULL;
    int32_t at = -1;
    for (uint32_t i = 0, n = lv_group_get_obj_count(s_focus); i < n; i++) {
        lv_obj_t *h = layer_holder(lv_group_get_obj_by_index(s_focus, i));
        if (h && !is_group_holder(h) && shown(h) && lv_obj_get_index(h) > at) {
            s_top = h;
            at = lv_obj_get_index(h);
        }
    }
}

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

/* The stop a key moves focus to from `f`, or NULL. */
/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
static lv_obj_t *key_target(lv_obj_t *f, lumilang_key_role_t role)
{
    if (!is_stop(f)) {
        /* Focus under a sheet or out of its group: the key lands on what is reachable and acts on nothing hidden. */
        return stop_from(f, 1, 1, true);
    }
    if (role == LUMILANG_KEY_NEXT || role == LUMILANG_KEY_PREV) return stop_from(f, role == LUMILANG_KEY_NEXT ? 1 : -1, 1, true);
    if (role == LUMILANG_KEY_JUMP_NEXT || role == LUMILANG_KEY_JUMP_PREV) return stop_from(f, role == LUMILANG_KEY_JUMP_NEXT ? 1 : -1, 5, false);
    return role >= LUMILANG_KEY_UP ? stop_toward(f, role) : NULL;
}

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

/* ------------------------------------------------------------- building */

static void focus_want(lv_obj_t *parent, uint64_t fp, bool record);

/* Focus may return to its id only in a rebuild of the same document, or of the same sheet. */
/* @cost O(depth) per render; depth <= LUMILANG_MAX_DEPTH */
static void focus_begin(lv_obj_t *parent, uint64_t fp, bool record)
{
    s_fb.placing = s_focus != NULL;
    s_fb.first = s_fb.match = s_fb.lay_first = s_fb.lay_match = s_fb.op_match = NULL;
    s_fb.want[0] = '\0';
    if (record) s_edit.o = NULL;
    focus_want(parent, fp, record);
}

typedef struct { bool layer, onscreen; lv_obj_t *holder; const char *id; } focus_was_t;

/* What focus is on, or was when a rebuild deleted it (s_lost). */
/* @cost O(depth) per render; depth <= LUMILANG_MAX_DEPTH */
static focus_was_t focus_was(void)
{
    if (s_lost.valid) return (focus_was_t) { s_lost.layer, !s_lost.layer, s_lost.holder, s_lost.id };
    lv_obj_t *focused = s_focus ? lv_group_get_focused(s_focus) : NULL;
    if (!focused) return (focus_was_t) { false, false, NULL, "" };
    lv_obj_t *holder = layer_holder(focused);
    return (focus_was_t) { holder && !is_group_holder(holder), lv_obj_get_screen(focused) == lv_screen_active(), holder, node_id(focused) };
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

/* Notes `stop`, a stop of a sheet, as the sheet's first and, where focus was in a sheet, as the one it was on. */
static void focus_note_sheet(lv_obj_t *stop, const char *id)
{
    if (!s_fb.lay_first) s_fb.lay_first = stop;
    if (s_fb.was_layer && !s_fb.lay_match && !strcmp(id, s_fb.want)) s_fb.lay_match = stop;
}

/* Notes `o` as a candidate to take focus back. */
/* @cost O(depth) per node built; depth <= LUMILANG_MAX_DEPTH */
static void focus_note(lv_obj_t *o)
{
    lv_obj_t *h = layer_holder(o);
    const char *id = node_id(o);
    if (!s_fb.first) s_fb.first = o;
    if (!s_fb.match && s_fb.want[0] && !strcmp(id, s_fb.want)) s_fb.match = o;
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
/* @cost O(group^2) per screen build: by-index reads; a group of a few dozen */
static lv_obj_t *focus_end_target(bool record)
{
    lv_obj_t *match = kept(s_fb.match), *lay_first = kept(s_fb.lay_first), *op_match = kept(s_fb.op_match);
    lv_obj_t *to = match ? match : kept(s_fb.first);
    if (record && lay_first) to = kept(s_fb.lay_match) ? s_fb.lay_match : lay_first;
    else if (record && s_fb.was_layer && op_match) to = op_match;
    return to;
}

/* A built screen takes focus and drops the old screen's nodes, so they never churn focus as they are deleted. */
/* @cost O(group^2) per screen build; as focus_end_target */
static void focus_end(lv_obj_t *parent, bool record)
{
    s_lost.valid = false;
    if (!s_fb.placing) return;
    s_fb.placing = false;
    lv_obj_t *to = focus_end_target(record);
    if (to && (s_fb.want[0] || !is_group_holder(parent))) focus_on(to);   /* the bar drawn again takes focus only to give it back */
    else if (lv_group_get_focused(s_focus)) focus_move(lv_group_get_focused(s_focus));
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
