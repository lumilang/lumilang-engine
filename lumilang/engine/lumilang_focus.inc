#pragma once
/* The keypad's focus: which nodes are stops, in what order, and what a key's role does to them
 * (lumilang/SPEC.md 12 "Keys"). A part of lumilang.c. @req HW-33 @req UI-100 */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

static bool s_keys;                      /* lumilang_focus_start() ran: the board has keys */
#define LUMILANG_RING_IDLE_MS 10000
#define LUMILANG_HOLD_CUE_MS  300
#define LUMILANG_EPD_SETTLE_MS 250
#define FOCUS_ID_MAX 48
static bool s_focus_anim;                /* scroll focus into view animated; not on e-paper */
static bool s_can_back;                  /* the board has a back route: a group needs no leave stop */
static struct {
    bool placing;                        /* inside a render: joins are recorded */
    char want[FOCUS_ID_MAX];             /* the id focused before this render, when focus may return to it */
} s_fb;
static tree_t *s_enter;                  /* the group layer's tree being walked, while focus is inside it */
static int8_t s_group = -1;              /* the layer that is one stop (lumilang_focus_group()), or -1 */
static int8_t s_top = -1;                /* the layer whose sheet confines focus, or -1 */
static struct { focus_stop_t on; int32_t entry, step; } s_edit;   /* the slider or arc being edited */
static uint32_t s_prev_key;               /* the id key (focus_key) of the node focused before this move */
/* The places focus went up into, each with the id key of the stop it came from; a place past the bound drops the lowest. */
static struct { uint8_t count; struct { int32_t place; uint32_t key; } at[LUMILANG_MAX_LAYERS]; } s_openers;
static struct { bool valid, queued, back; int8_t layer; int32_t place; char id[FOCUS_ID_MAX]; } s_lost;   /* the focused node a rebuild deleted: its place (0: the page), in a layer or -1 */

/* ------------------------------------------------------------------- stops */

static bool stop_ok(focus_stop_t stop) { return stop.tree != NULL; }
static bool stop_is(focus_stop_t a, focus_stop_t b) { return a.tree == b.tree && a.record == b.record; }

/* The record focus is on; none on a board without keys, where a finger's field may still hold one. */
static focus_stop_t focused(void) { return s_keys ? tree_focus_focused() : tree_focus_none(); }

/* The group layer's tree while its document is up, else NULL. */
/* @cost O(trees) per call; as layer_tree */
static tree_t *group_tree(void) { return s_group >= 0 ? layer_tree(s_group) : NULL; }

/* Whether the stop is a record of the group layer (the navigation bar), whose root record is the group's own stop. */
/* @cost O(trees) per call; as group_tree */
static bool in_group(focus_stop_t stop) { return stop.tree && stop.tree == group_tree(); }
/* @cost O(trees) per call; as in_group */
static bool is_group_stop(focus_stop_t stop) { return in_group(stop) && !stop.record; }

/* The one list the keys walk: every record stop of the trees alive, then the group layer's own. */
/* @cost O(trees x nodes) per call; as tree_focus_count */
static uint32_t stops_count(void) { return tree_focus_count() + (group_tree() != NULL); }

/* @cost O(trees x nodes) per call; as tree_focus_at */
static focus_stop_t stop_at(uint32_t index)
{
    focus_stop_t record = tree_focus_at(index);
    return stop_ok(record) ? record : (focus_stop_t) { group_tree(), 0 };   /* past the records: the group's own */
}

/* @lv-obj-del KL1 layer_holder,stop_holder,under: lv_obj_get_parent*3 -> stop_layer */
/* The layer whose sheet holds the stop's document, or -1: a screen's. */
/* @cost O(1) per call; as sheet_of */
static int stop_layer(focus_stop_t stop)
{
    const struct sheet_slot *sheet = stop.tree && stop.tree->root == s_layers.plane ? sheet_of(stop.tree->doc) : NULL;
    return sheet ? (int) (sheet - s_sheets) : -1;
}

/* The sheet the stop is on, as a layer's slot and its document's own layer's top record; 0 is a screen's page. */
/* @cost O(depth) per call; as tree_focus_layer_top */
static int32_t stop_place(focus_stop_t stop) { return stop.tree ? (stop_layer(stop) + 1) * 65536 + tree_focus_layer_top(stop) : 0; }

/* Whether the stop is a record of the screen `parent`; on the system layer, a record of the layer being built, not of
 * the layers already up there (the navigation bar). */
/* @lv-obj-del KL1 stop_on.arm: lv_obj_get_screen -> stop_on */
static bool stop_on(focus_stop_t stop, lv_obj_t *parent)
{
    if (parent == s_layers.plane) return s_layers.loading && stop.tree->doc == s_sheets[s_layers.loading - 1].p.doc;
    return tree_focus_root(stop) == parent;
}

/* Whether the stop is a record, not the root, of the group layer's tree being walked. */
static bool stop_in_group(focus_stop_t stop) { return stop.tree == s_enter && stop.record; }

/* A stop is a member of the group the keys can reach now: inside the group being walked, else outside every
 * group, in the top sheet or on the screen; a group is one stop. */
/* @cost O(trees) per call; as in_group */
/* @lv-obj-del FG1 plain: lv_obj_has_state -> is_stop */
static bool is_stop(focus_stop_t stop)
{
    if (!stop_ok(stop) || !tree_focus_plain(stop)) return false;
    if (s_enter) return is_group_stop(stop) ? !s_can_back : stop_in_group(stop);
    return in_group(stop) ? !stop.record : stop_layer(stop) == s_top;
}

/* Where a node sits in the tree, as a number a key can be compared by: the screen, then sheets, then the bar; within
 * one, the record's path from its tree's root. */
#define OKEY_DEPTH (LUMILANG_MAX_DEPTH + 1)
typedef struct { uint8_t cls, n; uint16_t at[OKEY_DEPTH + 1]; } okey_t;

/* @cost O(depth x siblings) per call; depth <= LUMILANG_MAX_DEPTH, as tree_focus_path */
/* @lv-obj-del KL1 okey_of.arm: lv_obj_get_parent*3 lv_obj_get_index -> okey_of */
static void okey_of(focus_stop_t stop, okey_t *k)
{
    k->cls = in_group(stop) ? 2 : tree_focus_root(stop) == lv_screen_active() ? 0 : 1;
    k->n = (uint8_t) tree_focus_path(stop, k->at, OKEY_DEPTH);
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
    focus_stop_t cur = f, to = tree_focus_none();
    for (int step = 0; step < want; step++) {
        okey_t kc, kb, ke, k;
        okey_of(cur, &kc);
        focus_stop_t best = tree_focus_none(), ext = tree_focus_none();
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
 * between rectangles; no wrap. @cost O(stops x trees x nodes) per key; stops = the record stops, as stop_at */
/* @lv-obj-del FO1 stop_toward.arm: lv_obj_get_coords*2 -> stop_toward */
/* @lv-obj-del FG1 stop_coords: lv_obj_get_coords -> stop_toward */
static focus_stop_t stop_toward(focus_stop_t f, lumilang_key_role_t r)
{
    lv_area_t a, b;
    tree_focus_coords(f, &a);
    focus_stop_t best = tree_focus_none();
    uint32_t best_score = 0;
    for (uint32_t i = 0, n = stops_count(); i < n; i++) {
        focus_stop_t o = stop_at(i);
        if (stop_is(o, f) || !is_stop(o)) continue;
        tree_focus_coords(o, &b);
        uint32_t score = stop_score(&a, &b, r);
        if (score == UINT32_MAX || (stop_ok(best) && score >= best_score)) continue;
        best = o;
        best_score = score;
    }
    return best;
}

static struct { bool due, moving; } s_show;   /* focus moved and is not shown yet; a move of this file's is under way */

/* Never inside LVGL's focus change: it reads the focused node after its callback, and a rebuild frees it. */
/* @cost O(depth x areas x areas) per move; as tree_focus_show */
/* @lv-obj-del FG1 focus_show: lv_obj_scroll_to_view_recursive*2 lv_obj_get_parent lv_obj_has_flag lv_obj_get_coords -> focus_show_pending */
/* @lv-obj-del FG1 focus_show: lv_obj_get_content_coords lv_obj_get_scroll_end lv_obj_get_scroll_y -> focus_show_pending */
/* @lv-obj-del FG1 focus_show: lv_obj_get_scroll_bottom lv_obj_get_scroll_top lv_obj_get_height lv_obj_scroll_by_bounded -> focus_show_pending */
/* @lv-obj-del FO1 focus_show: lv_obj_scroll_to_view_recursive -> focus_show_pending */
static void focus_show_pending(void *unused)
{
    (void) unused;
    focus_stop_t on = s_show.due ? focused() : tree_focus_none();
    s_show.due = false;
    if (stop_ok(on)) tree_focus_show(on, s_focus_anim);
}

/* An id's key: FNV-1a with the low bit set, 0 for no id; two ids of one document sharing a key would mix up a return. */
/* @cost O(len) per call */
static uint32_t focus_key(const char *id) { return id[0] ? lumim_fnv(LUMIM_FNV0, id, strlen(id)) | 1u : 0; }

/* The stop's id key. */
/* @cost O(depth + len) per call; as tree_focus_id */
static uint32_t stop_key(focus_stop_t stop)
{
    char composed[FOCUS_ID_MAX];
    return focus_key(tree_focus_id(stop, composed, sizeof composed));
}

/* The member whose id key is `key`, or none; a stop only if `stop`, else also a bar button not entered yet; with `on`,
 * only one on that screen or sheet. */
/* @cost O(stops x (trees x nodes + len)) per call; stops = the record stops, as stop_at */
static focus_stop_t member_find(uint32_t key, bool stop, lv_obj_t *on)
{
    for (uint32_t i = 0, n = key ? stops_count() : 0; i < n; i++) {
        focus_stop_t member = stop_at(i);
        if (on && !stop_on(member, on)) continue;
        if (stop_key(member) == key && (!stop || is_stop(member))) return member;
    }
    return tree_focus_none();
}

/* The first stop in tree order on `parent`: what a built screen or sheet hands focus to when it had none to return to. */
/* @cost O(stops x trees x nodes) per call; stops = the record stops, as stop_at */
static focus_stop_t stop_first(lv_obj_t *parent)
{
    focus_stop_t first = tree_focus_none();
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

/* The id key of the stop that opened `place`, or 0 (the page, or a place focus never went up into). */
/* @cost O(layers) per call; layers <= LUMILANG_MAX_LAYERS */
static uint32_t opener_of(int32_t place)
{
    for (int i = 0; place && i < s_openers.count; i++)
        if (s_openers.at[i].place == place) return s_openers.at[i].key;
    return 0;
}

/* Focus is in `place`: the places above it closed or were left; one it was never in was opened by the last stop. */
/* @cost O(layers) per move; layers <= LUMILANG_MAX_LAYERS */
static void opener_enter(int32_t place)
{
    int at = 0;
    while (place && at < s_openers.count && s_openers.at[at].place != place) at++;
    if (!place || at < s_openers.count) {
        s_openers.count = (uint8_t) (place ? at + 1 : 0);
        return;
    }
    if (s_openers.count == LUMILANG_MAX_LAYERS) memmove(&s_openers.at[0], &s_openers.at[1], sizeof s_openers.at[0] * --s_openers.count);
    s_openers.at[s_openers.count].place = place;
    s_openers.at[s_openers.count++].key = s_prev_key;
}

/* A sheet takes focus from its opener, remembered per sheet; closing gives it back (focus_end, focus_return). @req UI-100 */
/* @cost O(looks x entries x tracks x node_sets) per move; as tree_focus_take, else O(depth), depth <= LUMILANG_MAX_DEPTH */
static void focus_changed_to(focus_stop_t f)
{
    if (!stop_ok(f) || s_fb.placing) return;        /* focus_end() shows it: a scroll mid-build rebuilds a list @req UI-100 */
    if (s_lost.valid) return;                       /* handed on by a deletion, maybe to a node whose DELETE was sent: tracked after @req UI-100 */
    if (!in_group(f)) opener_enter(stop_place(f));  /* the bar is beside the sheet and the screen, not a place the opener lives */
    s_prev_key = stop_key(f);
    if (s_lost.back) return;                        /* not shown: that scroll would rebuild the rows again @req UI-100 */
    if (!s_show.due && !s_show.moving) lv_async_call(focus_show_pending, NULL);   /* LVGL's own move: a click, a refocus */
    s_show.due = true;
}

/* Whether this move is a key's: LVGL's FOCUS_KEY, which the ring is drawn on, as lv_obj's FOCUSED event decides it. */
static bool key_moves(void)
{
    lv_indev_t *indev = lv_indev_active();
    lv_indev_type_t type = indev ? lv_indev_get_type(indev) : LV_INDEV_TYPE_NONE;
    return type == LV_INDEV_TYPE_KEYPAD || type == LV_INDEV_TYPE_ENCODER;
}

/* Focus on `node`, then shown. */
/* @cost O(looks x entries x tracks x node_sets) per move; as tree_focus_take and tree_focus_show */
/* @lv-obj-del FG1 group_defocus: lv_obj_send_event lv_obj_invalidate -> focus_move */
static void focus_move(focus_stop_t node)
{
    s_show.moving = true;
    if (!stop_is(node, focused())) {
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

/* The focused record's tree is going (its sheet closed or drawn again); focus returns once that is over. */
/* @cost O(depth) per loss; as stop_place */
/* @lv-obj-del FG1 focus_track: lv_obj_remove_event_cb lv_obj_add_event_cb -> focus_record_lost */
/* @lv-obj-del FO1 focus_track: lv_obj_add_event_cb -> focus_record_lost */
static void focus_record_lost(focus_stop_t stop)
{
    if (!s_keys || s_lost.valid || !stop.tree) return;   /* a finger's field takes focus on a board with no keys too */
    char composed[FOCUS_ID_MAX];
    s_lost.valid = true;
    s_lost.layer = (int8_t) stop_layer(stop);
    s_lost.place = stop_place(stop);
    strlcpy(s_lost.id, tree_focus_id(stop, composed, sizeof composed), sizeof s_lost.id);
    if (!s_lost.queued) {
        s_lost.queued = true;
        lv_async_call(focus_return, NULL);
    }
}

/* The focused node was deleted and nothing rebuilt the screen after it (a list built its rows again, a sheet closed):
 * focus goes to the node of the same id, else a closed sheet's opener, once the deletion is over. */
/* @cost O(looks x entries x tracks x node_sets) per loss; as member_find and focus_on */
/* @lv-obj-del FQ1 focus_return.arm: lv_obj_update_layout -> focus_return */
static void focus_return(void *unused)
{
    (void) unused;
    s_lost.queued = false;
    if (!s_lost.valid) return;
    s_lost.valid = false;
    focus_stop_t o = member_find(focus_key(s_lost.id), true, NULL);            /* a record list's rows are its tree's, built without LVGL's layout */
    s_lost.back = stop_ok(o);                          /* the scroll that rebuilt its rows showed it */
    if (!stop_ok(o)) o = member_find(opener_of(s_lost.place), false, NULL);
    if (stop_ok(o)) focus_on(o);
    s_lost.back = false;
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

void lumilang_focus_start(bool animate, bool can_back)
{
    s_keys = true;
    s_focus_anim = animate;
    s_can_back = can_back;
}

/* @lv-obj-del NB1 lumilang_focus_group.arm: lv_obj_get_group -> lumilang_focus_group */
/* A group layer (the navigation bar) is one stop: ACT enters it, BACK leaves. */
/* @cost O(layers x len) per call; as layer_named */
void lumilang_focus_group(const char *layer) { s_group = (int8_t) layer_named(layer); }

/* ------------------------------------------------------------ edit mode */

/* @req UI-100: a step is a twentieth of the range. */
/* @cost O(readings) per act; as tree_focus_range; bounded: a binary search */
static int32_t edit_step_of(focus_stop_t stop)
{
    int32_t min, max;
    tree_focus_range(stop, &min, &max);
    return LV_MAX(1, (max - min) / 20);
}

/* @cost O(looks x entries x tracks x node_sets) per act; as tree_focus_edited */
/* @lv-obj-del FO1 edit_enter.arm: lv_obj_add_state -> edit_enter */
static void edit_enter(focus_stop_t stop)
{
    s_edit.on = stop;
    s_edit.entry = tree_focus_value(stop);
    s_edit.step = edit_step_of(stop);
    tree_focus_edited(stop, true);
}

/* Commit tells the document the one value; cancel puts the entry value back and tells it nothing. */
/* @cost O(looks x entries x tracks x node_sets) per end; as tree_focus_edited */
/* @lv-obj-del FO1 edit_end.arm: lv_obj_remove_state lv_obj_send_event -> edit_end */
static void edit_end(bool commit)
{
    focus_stop_t on = s_edit.on;
    s_edit.on = tree_focus_none();
    /* @lv-obj-del FE1 stop_edited,edit_end.arm: lv_obj_add_state lv_obj_remove_state lv_obj_send_event -> tree_focus_edited */
    tree_focus_edited(on, false);
    if (!commit) tree_focus_value_set(on, s_edit.entry);
    else if (tree_focus_value(on) != s_edit.entry) tree_focus_commit(on);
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

/* @cost O(readings + areas x areas) per key; as tree_focus_value_set */
static void edit_key(lumilang_key_role_t r)
{
    int dir = edit_dir(r);
    if (!dir) return;
    int32_t min, max, v = tree_focus_value(s_edit.on);
    tree_focus_range(s_edit.on, &min, &max);
    int32_t to = v + dir * s_edit.step * (r == LUMILANG_KEY_JUMP_NEXT || r == LUMILANG_KEY_JUMP_PREV ? 5 : 1);
    if (to > max) to = !s_can_back && v == max ? min : max;
    if (to < min) to = min;
    tree_focus_value_set(s_edit.on, to);
}

/* ------------------------------------------------------------------ keys */

/* BACK's first two rungs (edit mode, then a group); false leaves the rest to the system's back. */
/* @cost O(looks x entries x tracks x node_sets) per back; as edit_end, focus_move and tree_layers_back */
bool lumilang_focus_back(void)
{
    focus_stop_t f = focused();
    if (lumilang_keyboard_back()) return true;   /* @req UI-106 */
    if (stop_ok(s_edit.on)) {
        edit_end(false);
        return true;
    }
    if (s_enter && stop_in_group(f)) {
        focus_stop_t group = { s_enter, 0 };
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

/* The topmost layer up, beside the group's, whose sheet holds a stop; it confines the keys. -1 with none. */
/* @cost O(layers x (trees + nodes)) per key; layers <= LUMILANG_LAYERS, as layer_tree and tree_focus_any */
/* @lv-obj-del KL1 record_sheet_top: lv_obj_get_index*2 lv_obj_get_parent lv_obj_has_flag -> sheet_top */
static int8_t sheet_top(void)
{
    for (int layer = s_layers.count - 1; layer >= 0; layer--) {
        const tree_t *tree = layer == s_group ? NULL : layer_tree(layer);
        if (tree && tree_focus_any(tree)) return (int8_t) layer;
    }
    return -1;
}

/* The sheet nearest the top that holds a stop, which confines the keys; the group walked, only while focus is in it. */
/* @cost O(layers x (trees + nodes)) per key; as sheet_top */
/* @lv-obj-del FG1 scope_update.arm: lv_obj_get_index*2 -> scope_update */
static void scope_update(focus_stop_t f)
{
    if (s_enter && f.tree != s_enter) s_enter = NULL;
    s_top = sheet_top();
}

/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
static void act_on(focus_stop_t f)
{
    if (s_enter && is_group_stop(f)) {               /* the leave stop of a one-key board */
        s_enter = NULL;
        return;
    }
    if (is_group_stop(f)) {                           /* a group: walk into it */
        s_enter = f.tree;
        focus_stop_t to = stop_from(f, 1, 1, true);
        if (stop_ok(to) && !stop_is(to, f)) focus_move(to);
        return;
    }
    /* @lv-obj-del FE1 native_editable: lv_obj_is_editable -> tree_focus_editable */
    if (tree_focus_editable(f)) edit_enter(f);
    else tree_focus_act(f);                           /* pressed and released here: LVGL gets no ENTER */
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
    return role >= LUMILANG_KEY_UP ? stop_toward(f, role) : tree_focus_none();
}

/* @cost O(want x group x depth x siblings) per key; want <= 5, group a few dozen */
uint32_t lumilang_focus_key(lumilang_key_role_t role)
{
    focus_stop_t f = focused();
    if (lumilang_keyboard_open()) {   /* the keyboard is up: the keys type @req UI-106 */
        lumilang_focus_ring(true);
        keyboard_key_role(role);
        return 0;
    }
    if (!stop_ok(f)) return 0;
    lumilang_focus_ring(true);
    epd_hold_refresh();
    s_lost.valid = false;                             /* a deletion with no render after it is over by the next key */
    scope_update(f);
    if (stop_ok(s_edit.on)) {
        if (role == LUMILANG_KEY_ACT) edit_end(true);
        else edit_key(role);
        return 0;
    }
    if (role == LUMILANG_KEY_ACT && is_stop(f)) {
        act_on(f);
        return 0;
    }
    focus_stop_t to = key_target(f, role);
    if (stop_ok(to) && !stop_is(to, f)) focus_move(to);
    if (s_lost.valid) focus_return(NULL);             /* showing the stop scrolled a list, which built its rows again */
    return 0;
}

/* ------------------------------------------------------------- building */

static void focus_want(uint64_t fp, bool record);

/* Focus may return to its id only in a rebuild of the same document, or of the same sheet. */
/* @cost O(bytes) per render; as focus_want */
static void focus_begin(uint64_t fp, bool record)
{
    s_fb.placing = s_keys;
    s_fb.want[0] = '\0';
    if (record) s_edit.on = tree_focus_none();
    focus_want(fp, record);
}

typedef struct { int8_t layer; bool onscreen; const char *id; } focus_was_t;   /* `layer` -1: lost from no layer */

/* What focus is on, or was when a rebuild deleted it (s_lost). */
/* @cost O(bytes) per render; as tree_focus_id */
/* @lv-obj-del FO1 focus_was.arm: lv_obj_get_screen -> focus_was */
/* @lv-obj-del FG1 focus_was.arm: lv_obj_get_screen -> focus_was */
static focus_was_t focus_was(void)
{
    static char record_id[FOCUS_ID_MAX];
    if (s_lost.valid) return (focus_was_t) { s_lost.layer, s_lost.layer < 0, s_lost.id };
    focus_stop_t f = focused();
    if (!stop_ok(f)) return (focus_was_t) { -1, false, "" };
    return (focus_was_t) { -1, stop_on(f, lv_screen_active()), tree_focus_id(f, record_id, sizeof record_id) };
}

/* What focus was on, kept in s_fb.want when this build is where it may return: the same document, or its layer again. */
/* @cost O(bytes) per render; as focus_was */
static void focus_want(uint64_t fp, bool record)
{
    focus_was_t was = focus_was();
    if (record ? lumilang_doc_id() == fp && (was.onscreen || was.layer >= 0) : was.layer >= 0 && was.layer == s_layers.loading - 1) {
        strlcpy(s_fb.want, was.id, sizeof s_fb.want);
    }
}

/* The stop a built screen hands focus to: the one it had, else the opener of a sheet the build took, else its first. */
/* @cost O(stops x trees x nodes) per screen build; as member_find and stop_first */
static focus_stop_t focus_end_target(lv_obj_t *parent, int32_t place)
{
    focus_stop_t match = member_find(focus_key(s_fb.want), false, parent);
    if (!stop_ok(match)) match = member_find(opener_of(place), false, parent);
    return stop_ok(match) ? match : stop_first(parent);
}

/* A built screen takes focus. */
/* @cost O(looks x entries x tracks x node_sets) per screen build; as focus_end_target and focus_on */
/* @lv-obj-del FG1 focus_prune: lv_obj_get_screen -> focus_end */
static void focus_end(lv_obj_t *parent, bool record)
{
    int32_t place = s_lost.valid ? s_lost.place : 0;   /* the focused stop was on a sheet that went */
    s_lost.valid = false;
    if (!s_fb.placing) return;
    s_fb.placing = false;
    if (record) tree_focus_screen(parent);   /* the trees on this screen hold record stops */
    focus_stop_t to = focus_end_target(parent, place);
    bool group = s_layers.loading && s_layers.loading == s_group + 1;
    if (stop_ok(to) && (s_fb.want[0] || !group)) focus_on(to);   /* the bar drawn again takes focus only to give it back */
    else if (stop_ok(focused())) focus_move(focused());
}

/* A part first shown brought stops (tree_show) while focus was on none: it goes to the first of them in tree order, as
 * LVGL's group gives it to the first object joined while it is empty, which is how a gate's stops take it. */
/* @cost O(stops x trees x nodes + looks x entries x tracks x node_sets) per patch that showed a part; as stop_first and focus_on */
static void focus_stops_came(void)
{
    if (!tree_focus_came() || !s_keys || stop_ok(focused())) return;
    focus_stop_t first = stop_first(lv_screen_active());
    if (stop_ok(first)) focus_on(first);
}
