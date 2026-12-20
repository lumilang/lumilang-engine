/* POC, not for merge. The record path, scroll: which scroller a moving press takes and when, how far a move carries
 * it, a snapping scroller's one page per press, the sweep after the lift, the bar's opacity while scrolled and a
 * col's scrollbar. The rules are lv_indev_scroll.c's for a scroller as apply_scroll() sets one: no chain, and no
 * momentum or elastic end unless it states `overscroll: bounce` and does not snap. Included by lumilang_tree_input.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#define TREE_BAR_FADE_MS 80   /* a scroll bar fading in or out */

/* ------------------------------------------------------------------------------------------------------- scroll -- */

static struct {
    lv_point_t sum;      /* the finger's travel since the press, then what the scroller took of it */
    int32_t low, high;   /* a snapping scroller's travel this press: one page either way */
    int32_t start;       /* the offset the scroll began at */
} s_tree_scroll;
static bool s_tree_scroll_held;   /* lumilang_scroll_hold(): no scroller takes the press */

/* The scroller gives past its ends and coasts after a flick: `overscroll: bounce`, and no snap. @req UI-198 */
_Static_assert(LV_INDEV_DEF_SCROLL_ELASTIC_FACTOR > 0, "a bouncing scroller divides its travel by the factor");
#define tree_bounces(record) (TREE_OVERSCROLL && ((record)->justify & TREE_OVERSCROLL) && !(record_get_press_kind(record) & TIN_SNAP))
/* The scroller states `on.pull` and does not snap: a drag towards its start takes it with no room, and a lift past tree_pull_reach() pulls. @req UI-207 */
#define tree_pulls(record) (TREE_PULL && ((record)->justify & TREE_PULL) && !(record_get_press_kind(record) & TIN_SNAP))

/* How far past its start a lift pulls: 5 mm, a quarter of 20 mm of finger, SwipeRefreshLayout's 64 dp at half rate; an eighth of a short view. */
static int32_t tree_pull_reach(const tree_node_t *record)
{
    return LV_MAX(LV_MIN(mm_milli_px(5000), (tree_scroll_down(record) ? record->h : record->w) / 8), 1);
}

static int32_t tree_scroll_line(const tree_node_t *r) { return tree_scroll_down(r) ? r->y + tree_inset(r, 0) : r->x + tree_inset(r, 3); }

/* `scroll-snap: child`: every child is a rest position. */
static void tree_scroll_read(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    lumiv_t snap = P(c, node, LUMIK_SCROLL_SNAP);
    if ((r->flags & (TF_SCROLL_X | TF_SCROLL_Y)) && lumiv_is_str(snap) && lumiv_vocab(snap) == LUMIVV_CHILD) record_set_press_kind(r, (uint8_t) (record_get_press_kind(r) | TIN_SNAP));
}

/* The content out of sight before and after the view across or down, `axis` the record's offset and content length
 * there: lv_obj_get_scroll_left() and _right(), or _top() and _bottom(). */
static void tree_room(const tree_node_t *record, bool down, const tree_scroll_t *axis, int32_t *before, int32_t *after)
{
    int32_t view = (down ? record->h : record->w) - tree_pad_sum(record, !down);   /* less the border too: the layout's content box */
    *before = axis->scroll;
    *after = axis->extent - axis->scroll - view;
}

/* The room along the axis a drag moves. */
static void tree_scroll_room(const tree_node_t *record, int32_t *before, int32_t *after) { tree_room(record, tree_scroll_down(record), &record->slot.scroller, before, after); }

/* A snapping scroller's rest positions in turn, each from its content's start: a paged list's page starts, a view
 * apart (virt_view_pages() turns a page per view), else its shown children's starts. */
typedef struct { const tree_node_t *r; uint16_t child; int page, pages; int32_t view, first; } tree_rests_t;

/* @cost O(LUMILANG_VIRT_MAX) per call; as tree_virt_measured */
static tree_rests_t tree_rests(const tree_node_t *r)
{
    const tree_virt_t *v = tree_virt_measured(r);
    lumilang_virt_state_t vt = { 0 };
    if (v && v->pub.paged) vt = tree_virt_state(v, r);
    return (tree_rests_t) { r, r->first, 0, LV_MAX(vt.page_count, v && v->pub.paged), vt.viewport, tree_scroll_line(r) - record_get_scroll(r) };
}

/* @cost O(children) per walk, a call each; children <= TREE_MAX, the scroller's own, or its pages <= 64 (LUMILANG_EACH_LIMIT_MAX) */
static __attribute__((noinline)) bool tree_rest(tree_rests_t *rests, int32_t *offset)   /* inlined into both callers it costs flash */
{
    if (rests->pages) {
        *offset = rests->page * rests->view;
        return rests->page++ < rests->pages;
    }
    for (; rests->child != TREE_NONE; rests->child = s_tree.n[rests->child].next) {
        const tree_node_t *kid = &s_tree.n[rests->child];
        if ((kid->flags & TF_HIDDEN) || tree_floats_in_place(kid)) continue;   /* `at` takes a child out of the flow: no page */
        *offset = (tree_scroll_down(rests->r) ? kid->y : kid->x) - rests->first;
        rests->child = kid->next;
        return true;
    }
    return false;
}

/* find_snap_point_x() and _y() for a START snap: how far to scroll to rest on the rest position (tree_rest()) nearest
 * the view's start among those that, moved by `shift`, begin within [min, max]; LV_COORD_MAX none. */
/* @cost O(children) per call; as tree_rest; bounded: each tree_rest() goes on from the child the last one stopped at, so the walk reads each child once */
static int32_t tree_snap_point(const tree_node_t *r, int32_t min, int32_t max, int32_t shift)
{
    int32_t nearest = LV_COORD_MAX, line = tree_scroll_line(r), offset;
    tree_rests_t rests = tree_rests(r);
    while (tree_rest(&rests, &offset)) {
        int32_t at = rests.first + offset + shift;
        if (at >= min && at <= max && LV_ABS(at - line) < LV_ABS(nearest)) nearest = at - line;
    }
    return nearest == LV_COORD_MAX ? LV_COORD_MAX : -nearest;
}

/* The room a press can find the scroller by: a snapping one counts pages left either way (has_more_snap_points()). */
/* @cost O(children) per call; as tree_snap_point */
static void tree_scroll_ends(const tree_node_t *r, int32_t *before, int32_t *after)
{
    tree_scroll_room(r, before, after);
    if (!(record_get_press_kind(r) & TIN_SNAP)) return;
    int32_t line = tree_scroll_line(r);
    *after = tree_snap_point(r, line + 1, LV_COORD_MAX, 0) == LV_COORD_MAX ? -1 : 1;
    *before = tree_snap_point(r, LV_COORD_MIN, line - 1, 0) == LV_COORD_MAX ? -1 : 1;
}

/* The premise: between patches the boxes stand where tree_layout() puts them (a fixed point), so the offset's change is all a step moves. */
/* @cost O(nodes + areas x areas) per move; as tree_scroll_carry and tree_invalidate; a list realised as it scrolls binds its slots again (tree_virt_window()) and is laid out */
static void tree_scroll_put(tree_node_t *r, int32_t offset)
{
    if (!LUMILANG_SCROLL) return;   /* the part is left out */
    if (offset == record_get_scroll(r)) return;
    int32_t moved = record_get_scroll(r);
    record_set_scroll(r, (int16_t) tree_clamp(INT16_MIN, offset, INT16_MAX));
    moved -= record_get_scroll(r);
    uint16_t at = (uint16_t) (r - s_tree.n);
    if (tree_virt_of(at)) {   /* a list realised as it scrolls: its window's items in its slots, then laid out */
        s_tree_looks.window(NULL, at);
        tree_layout(at);
    } else {
        tree_scroll_carry(at, tree_scroll_down(r) ? 0 : moved, tree_scroll_down(r) ? moved : 0);
    }
    tree_invalidate(&s_tree.n[at], 0);
}

/* `offset` held to the scroller's range, as LVGL holds an object's scroll; the farthest it goes. */
/* @cost O(nodes + areas x areas) per move; as tree_scroll_put */
static int32_t tree_scroll_to(tree_node_t *scroller, int32_t offset)
{
    int32_t before, after;
    tree_scroll_room(scroller, &before, &after);
    int32_t end = LV_MAX(before + after, 0);
    tree_scroll_put(scroller, tree_clamp(0, offset, end));
    return end;
}

/* @cost O(nodes + areas x areas) per frame; as tree_scroll_put */
/* LVGL's animation timer runs a sweep or a fade outside every tree: the one holding the record is entered. */
static void tree_sweep_step(void *record, int32_t value)
{
    tree_t *was = tree_enter_of(record);
    tree_scroll_put(record, -value);
    tree_leave(was);
}

/* @cost O(areas x areas) per frame; as tree_invalidate */
static void tree_bar_step(void *record, int32_t level)
{
    (void) level;
    tree_t *was = tree_enter_of(record);
    tree_invalidate(record, 0);
    tree_leave(was);
}

/* A scrollbar's opacity now: `rest`, opaque while scrolled (the default theme's scrolled bar), and between the two the
 * theme's transition as trans_anim_cb() mixes it; lv_anim_get() walks LVGL's running animations. */
static lv_opa_t tree_bar_opacity(const tree_node_t *r, lv_opa_t rest)
{
    int32_t to = r->state & TST_SCROLLED ? LV_OPA_COVER : rest;
    const lv_anim_t *fade = lv_anim_get((void *) r, tree_bar_step);
    if (!fade) return (lv_opa_t) to;
    int32_t from = (int32_t) (intptr_t) fade->user_data, level = tree_clamp(0, fade->current_value, 255);
    if (level == 255) return (lv_opa_t) to;
    return (lv_opa_t) (level ? from + (((to - from) * level) >> 8) : from);
}

/* LVGL's SCROLLED state on a record, as SCROLL_BEGIN sets and SCROLL_END clears it: the bar crosses to its new opacity
 * from the one it shows. */
/* @cost O(areas x areas) per change; as tree_invalidate */
static void tree_scrolled(tree_node_t *r, bool on)
{
    if (!LUMILANG_SCROLL) return;   /* the part is left out */
    if (!(r->state & TST_SCROLLED) == !on) return;
    lv_opa_t rest = lumilang_theme_inks_only() ? LV_OPA_COVER : LV_OPA_70, from = tree_bar_opacity(r, rest);
    r->state = (uint8_t) (on ? r->state | TST_SCROLLED : r->state & ~TST_SCROLLED);
    lv_anim_delete(r, tree_bar_step);
    if (from != (on ? LV_OPA_COVER : rest)) {
        lv_anim_t fade;
        lv_anim_init(&fade);
        lv_anim_set_var(&fade, r);
        lv_anim_set_duration(&fade, TREE_BAR_FADE_MS);
        lv_anim_set_values(&fade, 0, 255);
        lv_anim_set_exec_cb(&fade, tree_bar_step);
        lv_anim_set_path_cb(&fade, lv_anim_path_linear);
        lv_anim_set_user_data(&fade, (void *) (intptr_t) from);
        lv_anim_start(&fade);
    }
    tree_invalidate(r, 0);
}

/* A sweep that ran has ended or was replaced: LVGL's SCROLL_END (scroll_end_cb()). */
/* @cost O(areas x areas) per sweep; as tree_scrolled */
static void tree_sweep_gone(lv_anim_t *sweep)
{
    if (!sweep->start_cb_called) return;
    tree_t *was = tree_enter_of(sweep->var);
    tree_scrolled(sweep->var, false);
    tree_leave(was);
}

/* Sweep first, then fade (a sweep's end starts one): LVGL holds both by the record's address, and a sweep frame writes its slot, a button's caption once the scroll is off. */
/* @cost O(anims + areas x areas) per call; as lv_anim_delete and tree_sweep_gone */
static void tree_scroll_off(tree_node_t *r)
{
    lv_anim_delete(r, tree_sweep_step);
    lv_anim_delete(r, tree_bar_step);
    r->state &= (uint8_t) ~TST_SCROLLED;
}

/* Where the scroller comes to rest: a running sweep's end, else where it is (lv_obj_get_scroll_end()). */
static int32_t tree_sweep_end(tree_node_t *r)
{
    lv_anim_t *sweep = lv_anim_get(r, tree_sweep_step);
    return sweep ? -sweep->end_value : record_get_scroll(r);
}

/* The offset swept to `to` as lv_obj_scroll_by() animates one: half the display a second, 200 to 400 ms, easing out;
 * scrolled from here on, and a sweep this one replaces ends first (its SCROLL_END follows this one's SCROLL_BEGIN). */
/* @cost O(nodes + areas x areas) per sweep; its first step, as tree_scroll_put, and tree_scrolled */
static void tree_sweep(tree_node_t *r, int32_t to)
{
    if (!LUMILANG_SCROLL) return;   /* the part is left out */
    if (to == record_get_scroll(r) || !tree_scrolls(r)) return;   /* a patch took the scroll away under a finger: its lift sweeps nowhere */
    /* @lv-obj-del FW1 tree_sweep.arm: lv_obj_get_display -> lv_display_get_default */
    lv_display_t *display = lv_display_get_default();
    int32_t side = tree_scroll_down(r) ? lv_display_get_vertical_resolution(display) : lv_display_get_horizontal_resolution(display);
    lv_anim_t sweep;
    lv_anim_init(&sweep);
    lv_anim_set_var(&sweep, r);
    lv_anim_set_duration(&sweep, lv_anim_speed_clamped((uint32_t) side >> 1, 200, 400));
    lv_anim_set_values(&sweep, -record_get_scroll(r), -to);
    lv_anim_set_exec_cb(&sweep, tree_sweep_step);
    lv_anim_set_path_cb(&sweep, lv_anim_path_ease_out);
    lv_anim_set_deleted_cb(&sweep, tree_sweep_gone);
    tree_scrolled(r, true);
    lv_anim_start(&sweep);
}

/* scroll_area_into_view() with no snap, for record `f` in scroller `a` once the scrollers between them have moved it
 * `ahead`: how far `a`'s content moves so that `f` shows whole inside its padding and border; 0 where it does, where it
 * is larger than the view at both ends, or where the scroller has no such room. */
static int32_t tree_view_move(const tree_node_t *a, const tree_node_t *f, int32_t ahead)
{
    bool down = tree_scroll_down(a);
    int32_t near_diff = (down ? a->y + tree_inset(a, 0) - f->y : a->x + tree_inset(a, 3) - f->x) - ahead;
    int32_t far_diff = (down ? f->y + f->h - (a->y + a->h - tree_inset(a, 2)) : f->x + f->w - (a->x + a->w - tree_inset(a, 1))) + ahead;
    int32_t before, after;
    tree_scroll_room(a, &before, &after);
    if (near_diff >= 0 && far_diff >= 0) return 0;
    if (near_diff > 0) return before - near_diff < 0 ? 0 : near_diff;
    return far_diff > 0 && after - far_diff >= 0 ? -far_diff : 0;
}

/* The record scrollers above `record` bring it into view, innermost first, each by scroll_area_into_view()'s move, a sweep
 * under way ended first: swept, or at once (`now`), each laid out before the next asks. A snapping scroller is left
 * where it is. The innermost that moved; -1 none. */
/* @cost O(depth x (nodes + areas x areas)) per call; depth <= LUMILANG_MAX_DEPTH, as tree_sweep and tree_scroll_put */
static int tree_into_view(const tree_node_t *record, bool now)
{
    if (!LUMILANG_SCROLL) return -1;   /* the part is left out */
    lv_point_t ahead = { 0, 0 };
    int moved = -1;
    for (uint16_t at = record->parent; at != TREE_NONE; at = s_tree.n[at].parent) {
        tree_node_t *a = &s_tree.n[at];
        if (!tree_scrolls(a) || (record_get_press_kind(a) & TIN_SNAP)) continue;
        bool down = tree_scroll_down(a);
        int32_t move = tree_view_move(a, record, down ? ahead.y : ahead.x);
        lv_anim_delete(a, tree_sweep_step);
        if (move && moved < 0) moved = at;
        if (now) {
            tree_scroll_put(a, record_get_scroll(a) - move);
            continue;
        }
        if (down) ahead.y += move;
        else ahead.x += move;
        tree_sweep(a, record_get_scroll(a) - move);
    }
    return moved;
}

/* A pressed button, slider or toggle comes into view, as LVGL's click focus brought its object (LV_OBJ_FLAG_SCROLL_ON_FOCUS):
 * lv_obj_scroll_to_view_recursive() with its animation over the record scrollers
 * above the press's record, each swept by scroll_area_into_view()'s move, a sweep under way ended first; a scroller
 * further up counts what those below it are about to move. A snapping scroller is left where it is. */
/* @cost O(depth x (nodes + areas x areas)) per press; depth <= LUMILANG_MAX_DEPTH, as tree_sweep */
static void tree_press_into_view(int target)
{
    const tree_node_t *f = target >= 0 ? &s_tree.n[target] : NULL;
    if (f && (f->kind == TK_BUTTON || f->kind == TK_SLIDER || f->kind == TK_TOGGLE)) tree_into_view(f, false);
}

/* Whether the scroller's slot holds the axis `down`, a two-way one's taking it and its block the other, its sweep
 * stopped where it is as a press stops one (indev_proc_press()); a list realised as it scrolls keeps its own axis. */
/* @cost O(LUMILANG_VIRT_MAX) per call; as tree_virt_of, once a press reaches the slop */
static bool tree_scroll_axis(tree_node_t *record, bool down)
{
    if (tree_scroll_down(record) == down) return true;
    if (!tree_scrolls_both(record) || tree_virt_of((uint16_t) (record - s_tree.n))) return false;
    lv_anim_delete(record, tree_sweep_step);   /* it moves the slot's axis */
    tree_lay_t *lay = &s_tree.lay[record_get_layout(record) - 1];
    tree_scroll_t held = record->slot.scroller;
    record->slot.scroller = lay->other;
    lay->other = held;
    record->justify ^= TREE_SLOT_ACROSS;
    return true;
}

/* A drag towards the start of a scroller that pulls takes it, room or none. */
static bool tree_pull_takes(const tree_node_t *record, bool across) { return tree_pulls(record) && (across ? s_tree_scroll.sum.x : s_tree_scroll.sum.y) > 0; }

/* lv_indev_find_scroll_obj(): from the press's record up, the first scroller ends the search (no chain); it takes the
 * press if the travel reached the slop leaning along an axis it scrolls, it has room or pages left there, and no drag
 * holds that axis. */
/* @cost O(depth + children) per move; depth <= LUMILANG_MAX_DEPTH, as tree_is_above, tree_scroll_ends and tree_scroll_axis */
static int tree_scroll_find(void)
{
    bool across = LV_ABS(s_tree_scroll.sum.x) > LV_ABS(s_tree_scroll.sum.y);
    int from = s_tree_input.target;
    if (from < 0 || (s_tree.scroller >= 0 && tree_is_above(from, s_tree.scroller))) from = s_tree.scroller;
    const tree_node_t *r = from >= 0 ? &s_tree.n[from] : NULL;
    while (r && !tree_scrolls(r)) r = tree_parent(r);
    if (!r || LV_ABS(across ? s_tree_scroll.sum.x : s_tree_scroll.sum.y) < tree_slop()) return -1;
    int scroller = (int) (r - s_tree.n);
    if (!tree_scroll_axis(&s_tree.n[scroller], !across) || tree_drag_blocks(scroller, across)) return -1;
    int32_t before, after;
    tree_scroll_ends(r, &before, &after);
    return before > 0 || after > 0 || tree_pull_takes(r, across) ? scroller : -1;
}

/* The scroller has the finger: the travel counts from here, a snapping scroller is held to the pages beside it
 * (init_scroll_limits(), which leaves a side open when the page at rest is the nearest it finds there), and the
 * pressed look goes off the target. */
/* @cost O(children + areas x areas + looks x entries x tracks x entries x sets) per scroll; as tree_snap_point, tree_scrolled and tree_pressed; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_scroll_begin(int scroller)
{
    tree_node_t *r = &s_tree.n[scroller];
    bool snaps = record_get_press_kind(r) & TIN_SNAP;
    int32_t edge = tree_scroll_down(r) ? r->y : r->x, past = tree_scroll_down(r) ? 1 : 0;
    s_tree_scroll.sum = (lv_point_t) { 0, 0 };
    s_tree_scroll.low = snaps ? tree_snap_point(r, edge + past, LV_COORD_MAX, 0) : LV_COORD_MIN;
    s_tree_scroll.high = snaps ? tree_snap_point(r, LV_COORD_MIN, edge - past, 0) : LV_COORD_MAX;
    if (s_tree_scroll.low == LV_COORD_MAX || s_tree_scroll.low == 0) s_tree_scroll.low = LV_COORD_MIN;
    if (s_tree_scroll.high == 0) s_tree_scroll.high = LV_COORD_MAX;
    s_tree_scroll.start = tree_sweep_end(r);
    s_tree.scroller = (int16_t) scroller;
    s_tree.dragging = true;
    tree_scrolled(r, true);
    tree_pressed(-1);
}

/* `diff` held to this press's pages (scroll_limit_diff()). */
static int32_t tree_scroll_limit(int32_t taken, int32_t diff)
{
    if (taken + diff < s_tree_scroll.low) diff = s_tree_scroll.low - taken;
    if (taken + diff > s_tree_scroll.high) diff = s_tree_scroll.high - taken;
    return diff;
}

/* One read's travel on the scroller, elastic_diff()'s: a bouncing one past an end takes a quarter of it (LV_INDEV_DEF_SCROLL_ELASTIC_FACTOR,
 * rounded away from 0) and the lift brings it back; any other stops at its ends. */
/* @cost O(nodes + areas x areas) per move; as tree_scroll_put */
static void tree_scroll_move(lv_point_t vect)
{
    tree_node_t *r = &s_tree.n[s_tree.scroller];
    bool down = tree_scroll_down(r);
    int32_t diff = down ? vect.y : vect.x, taken = down ? s_tree_scroll.sum.y : s_tree_scroll.sum.x, before, after;
    tree_scroll_room(r, &before, &after);
    int32_t room = diff > 0 ? before : after;
    if (tree_bounces(r)) {
        if (before < 0 || after < 0) diff = (diff + (diff > 0 ? LV_INDEV_DEF_SCROLL_ELASTIC_FACTOR / 2 : -LV_INDEV_DEF_SCROLL_ELASTIC_FACTOR / 2)) / LV_INDEV_DEF_SCROLL_ELASTIC_FACTOR;
    } else if (diff && room <= 0) diff = 0;
    else if (diff && room - diff < 0) diff = room;
    diff = tree_scroll_limit(taken, diff);
    tree_scroll_put(r, record_get_scroll(r) - diff);
    if (down) s_tree_scroll.sum.y += diff;
    else s_tree_scroll.sum.x += diff;
}

/* How far the release speed along one axis carries a scroll, lv_indev_scroll_throw_predict()'s sum: the moves of the
 * last 99 ms, each less the older it is, then that speed losing LV_INDEV_DEF_SCROLL_THROW % a step. */
/* @cost O(moves + steps) per lift; moves = POINTER_MOVES, steps <= 200 (a speed in px falls by a tenth a step) */
static int32_t pointer_throw(bool vertical)
{
    if (!LUMILANG_SCROLL) return 0;   /* the part is left out */
    int32_t speed = 0, sum = 0;
    for (int slot = 0; slot < POINTER_MOVES; slot++) {
        int32_t age = (int32_t) (s_pointer.ms - s_pointer.moved_ms[slot]), move = vertical ? s_pointer.moves[slot].y : s_pointer.moves[slot].x;
        if (age < 99) speed += age <= 0 ? move : move * (512 - (512 * age) / 99) / 512;
    }
    for (; speed; speed = speed * (100 - LV_INDEV_DEF_SCROLL_THROW) / 100) sum += speed;
    return sum;
}

/* A moving press: until a scroller has it the travel adds up and one is looked for; then every read moves it, and a
 * sweep it was in (a press that brought a button into view) ends on the read after the scroller took the press. */
/* @cost O(depth + children + nodes + areas x areas + looks x entries x tracks x entries x sets) per move; as tree_scroll_find, tree_scroll_begin and tree_scroll_move; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_scroll_on_move(void)
{
    if (s_tree.dragging && s_tree.scroller >= 0) lv_anim_delete(&s_tree.n[s_tree.scroller], tree_sweep_step);   /* indev_proc_press() stops its scroll object's sweep at every read */
    lv_point_t vect = s_pointer.move;
    if (!vect.x && !vect.y) return;
    if (!s_tree.dragging) {
        s_tree_scroll.sum.x += vect.x;
        s_tree_scroll.sum.y += vect.y;
        int scroller = s_tree_scroll_held ? -1 : tree_scroll_find();
        if (scroller < 0) return;
        tree_scroll_begin(scroller);
    } else if (s_tree.scroller < 0) return;   /* the page that held the scroller was hidden: the press stays a spent drag, no record to read */
    tree_scroll_move(vect);
}

/* snap_one_page() on records: `target` held to the rest position (tree_rest()) nearest `start` and its two neighbours. */
/* @cost O(children) per lift; as tree_snap_point, two walks; bounded: each tree_rest() goes on from the child the last one stopped at */
static int32_t tree_one_page(const tree_node_t *r, int32_t start, int32_t target)
{
    int32_t page = start, nearest = INT32_MAX, below = INT32_MIN, above = INT32_MAX, offset;
    for (int pass = 0; pass < 2; pass++)
        for (tree_rests_t rests = tree_rests(r); tree_rest(&rests, &offset);) {
            if (!pass && LV_ABS(offset - start) < nearest) {
                nearest = LV_ABS(offset - start);
                page = offset;
            }
            if (pass && offset < page && offset > below) below = offset;
            if (pass && offset > page && offset < above) above = offset;
        }
    return tree_clamp(below, target, above);
}

/* The lift of a scroll. Without a snap a scroller carried past its end sweeps back, and a bouncing one that was thrown coasts to where the
 * release speed would carry it, held to its content; the scroller it pulled, else -1. With one it sweeps to the page
 * nearest where the release speed would carry it (lv_indev_scroll_throw_handler()), held to one page from where the
 * press found it and to the content (snap_drag_event()). The pointer's SCROLL_END ends the scrolled state under the
 * first sweep; only the sweep that corrects the page keeps it. */
/* @cost O(children + nodes + areas x areas) per lift; as tree_snap_point, tree_one_page, tree_sweep and tree_scrolled */
static int tree_scroll_lift(void)
{
    tree_node_t *r = &s_tree.n[s_tree.scroller];
    bool down = tree_scroll_down(r);
    int32_t before, after;
    tree_scroll_room(r, &before, &after);
    if (!(record_get_press_kind(r) & TIN_SNAP)) {
        int pulled = tree_pulls(r) && -record_get_scroll(r) >= tree_pull_reach(r) ? s_tree.scroller : -1;
        int32_t thrown = tree_bounces(r) ? pointer_throw(down) : 0;
        if (thrown) tree_sweep(r, tree_clamp(0, record_get_scroll(r) - thrown, LV_MAX(before + after, 0)));
        else if (before < 0 && after > 0) tree_sweep(r, 0);
        else if (after < 0 && before > 0) tree_sweep(r, record_get_scroll(r) + after);
        tree_scrolled(r, false);
        return pulled;
    }
    int32_t thrown = pointer_throw(down);
    thrown = tree_scroll_limit(down ? s_tree_scroll.sum.y : s_tree_scroll.sum.x, thrown);
    int32_t travel = thrown + tree_snap_point(r, LV_COORD_MIN, LV_COORD_MAX, thrown);
    int32_t end = travel ? record_get_scroll(r) - travel : tree_sweep_end(r);
    int32_t target = tree_one_page(r, s_tree_scroll.start, end);
    target = tree_clamp(0, target, LV_MAX(before + after, 0));   /* a rest position past the content's end: held to the content */
    if (target == end) {
        if (travel) tree_sweep(r, end);
        tree_scrolled(r, false);
        return -1;
    }
    lv_anim_delete(r, tree_sweep_step);
    tree_sweep(r, target);
    return -1;
}

/* A bar of a scroller carried past an end stays on its track [low, high], no shorter than `least`
 * (lv_obj_get_scrollbar_area()). */
static void tree_bar_hold(int32_t low, int32_t high, int32_t least, int32_t *from, int32_t *to)
{
    if (*from < low) {
        *from = low;
        *to = LV_MAX(*to, low + least);
    }
    if (*to > high) {
        *to = high;
        *from = LV_MIN(*from, high - least);
    }
}

/* The bar of a scroller on the axis `down`, lv_obj_get_scrollbar_area()'s with the default theme's pad 7: 1.5 mm
 * thick down (apply_scroll()), 5 dp across; across measures its content without the border; false: none. */
static bool tree_scrollbar(const tree_node_t *record, bool down, lv_area_t *bar)
{
    const tree_scroll_t *axis = tree_axis(record, down);
    int32_t size = down ? record->h : record->w, before = axis->scroll;
    int32_t pads = down ? tree_pad_sum(record, false) : record_get_side_padding(record, 1) + record_get_side_padding(record, 3);
    int32_t travel = axis->extent + pads - size, after = travel - before;
    if (down ? before <= 0 && after <= 0 : travel <= 0) return false;
    int32_t space = tree_bar_space(record), least = LV_DPX(10), track = size - 2 * space;
    int32_t length = LV_MIN(LV_MAX(track * size / LV_MAX(size + travel, 1), least), size), spare = track - length;
    int32_t start = (down ? record->y : record->x) + space, end = start + track - 1;
    int32_t from = start, to = end - 1;   /* an offset past both ends, travel <= 0 down: the track less its last pixel, as it was drawn */
    if (travel > 0) {
        from = start + spare - spare * after / travel;
        to = from + length - 1;
        tree_bar_hold(start, end, least, &from, &to);
    }
    int32_t outer = (down ? record->x + record->w : record->y + record->h) - 1 - space, inner = outer + 1 - tree_bar_thick(down);
    *bar = down ? (lv_area_t) { inner, from, outer, to } : (lv_area_t) { from, inner, to, outer };
    return true;
}

/* The lane a scroller's bar runs in (tree_draw_scrollbar(), tree_scrollbar()) repaints: its content's length
 * moved, as lv_obj_scrollbar_invalidate() repaints an object's; one that scrolls both ways repaints whole. */
/* @cost O(areas x areas) per call; as tree_inv */
static void tree_bar_invalidate(const tree_node_t *r)
{
    lv_area_t lane;
    tree_area(r, &lane);
    int32_t space = tree_bar_space(r);
    if (!(r->flags & TF_SCROLL_Y)) lane.y1 = lane.y2 + 1 - space - tree_bar_thick(false);
    else if (!(r->flags & TF_SCROLL_X)) lane.x1 = lane.x2 + 1 - space - tree_bar_thick(true);
    tree_inv(&lane);
}

/* kinds: how far a placeholder's object scrolls each way: LVGL's default object scrolls, and its card's padding and
 * border leave less room than its 24 px (lv_obj_get_scroll_bottom() with no child). */
static int32_t tree_placeholder_over(const tree_node_t *r) { return 2 * (s_box.card_pad + s_box.card_border) - r->w; }

/* kinds: a placeholder's two scrollbars, lv_obj_get_scrollbar_area()'s for an object at rest that scrolls both ways:
 * the default theme's pad 7 and width 5 in its own colour (s_box keeps it), each bar's track kept clear of
 * the other bar. */
/* @cost O(depth x tracks) per draw; as tlook_fade */
static TREE_LEAF void tree_draw_placeholder_bars(lv_layer_t *layer, const tree_node_t *record)
{
    int32_t over = tree_placeholder_over(record);
    if (over <= 0) return;
    int32_t space = LUMILANG_PX(LV_DPX_CALC(LV_DPI_DEF, 7)), thick = LUMILANG_PX(LV_DPX_CALC(LV_DPI_DEF, 5)), least = LV_DPX(10);
    int32_t track = record->w - 2 * space - thick;
    int32_t from = space, to = from + LV_MIN(LV_MAX(track * record->w / (record->w + over), least), record->w) - 1;
    tree_bar_hold(space, record->w - 1 - thick - space, least, &from, &to);
    lv_draw_rect_dsc_t paint;
    lv_draw_rect_dsc_init(&paint);
    paint.bg_color = s_box.card_bar;
    paint.bg_opa = tlook_fade(record, s_box.card_bar_opa);
    paint.radius = LV_RADIUS_CIRCLE;
    int32_t far = record->w - space - thick;
    lv_area_t across = { record->x + from, record->y + far, record->x + to, record->y + far + thick - 1 }, down = { record->x + far, record->y + from, record->x + far + thick - 1, record->y + to };
    lv_draw_rect(layer, &paint, &across);
    lv_draw_rect(layer, &paint, &down);
}

/* The records were moved in memory (a first show added to them, tree_show): a scroller's sweep and its bar's fade
 * under way, which LVGL keeps by their record's address, follow their records from `was`, where the first `count` lay. */
/* @cost O(nodes x anims) per move; nodes = the records there were, anims = LVGL's running animations, asked for each scroller */
static void tree_scrolls_moved(const tree_node_t *was, uint16_t count)
{
    for (uint16_t at = 0; at < count; at++) {
        if (!(s_tree.n[at].flags & (TF_SCROLL_X | TF_SCROLL_Y))) continue;
        void *lay = (void *) ((uintptr_t) was + at * sizeof(tree_node_t));
        lv_anim_t *sweep = lv_anim_get(lay, tree_sweep_step), *fade = lv_anim_get(lay, tree_bar_step);
        if (sweep) sweep->var = &s_tree.n[at];
        if (fade) fade->var = &s_tree.n[at];
    }
}
