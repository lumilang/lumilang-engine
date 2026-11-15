/* POC, not for merge. The record path, the keypad's focus: which records are stops, their place in tree order, their
 * box and id for lumilang_focus.inc's one stop list, the focused record's states (TST_FOCUSED, TST_EDITED and the key that
 * put it there), the ring drawn in the paint with lumilang_style.inc's ring_width() and ring_band_in(), a key's act on a
 * button record and a slider record's edit mode. Included twice by lumilang_tree.inc: the focused record and its ring
 * (TREE_FOCUS_STATE) before paint, the rest after input. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_FOCUS_STATE
/* ----------------------------------------------------------------------------------- the focused record (focus) -- */

/* A stop the keys can reach: a record of a tree. */
typedef struct { tree_t *tree; uint16_t record; } focus_stop_t;

/* The one record focus is on, whether a key put it there (LV_STATE_FOCUS_KEY: the ring shows) and the screen's tree
 * whose stops are on the list (focus_end's). */
static struct { tree_t *tree; uint16_t record; bool key, came; const tree_t *page; } s_tree_focus;   /* came: a first show marked a stop (tree_focus_shown) */

static bool tree_focus_ringed(uint16_t at)
{
    return s_tree_focus.tree == s_tree_now && s_tree_focus.record == at && s_tree_focus.key && s_ring_seen;
}

/* The record's rounding the ring follows, as the object's style radius: a bar's or a slider's is its track's (round
 * unless it states a `border-radius`, tree_draw_reading), any other's its own. */
/* @cost O(readings) per call; as tree_reading_of; bounded: a binary search */
static int32_t tree_focus_radius(uint16_t at)
{
    const tree_node_t *r = &s_tree.n[at];
    if (r->kind != TK_SLIDER && r->kind != TK_BAR) return record_get_radius(r);
    const tree_reading_t *reading = tree_reading_of(at);
    return reading && reading->own_radius ? record_get_radius(r) : LV_RADIUS_CIRCLE;
}

/* Whether a record draws anything of its own: a leaf, or a container with a fill. */
static bool tree_paints(const tree_node_t *r) { return (r->kind > TK_SPACER && r->kind != TK_REPEAT) || record_get_background_opacity(r) > LV_OPA_MIN; }

/* The box record `at` shows on the glass: its own, or for a container that paints nothing (a layer's root that only
 * places the bar), what the shown records under it paint; false when they paint nothing. */
/* @cost O(nodes x depth) per call; nodes <= TREE_MAX, depth <= LUMILANG_MAX_DEPTH */
static bool tree_face(uint16_t at, lv_area_t *box)
{
    tree_area(&s_tree.n[at], box);
    if (tree_paints(&s_tree.n[at])) return true;
    bool any = false;
    for (uint16_t under = 0; under < s_tree.count; under++) {
        const tree_node_t *r = &s_tree.n[under];
        uint16_t up = r->parent;
        bool counts = under != at && tree_shown(r) && tree_paints(r);
        for (; counts && up != at && up != TREE_NONE; up = s_tree.n[up].parent)
            counts = tree_shown(&s_tree.n[up]) && !tree_paints(&s_tree.n[up]);   /* a painting record above holds it */
        if (!counts || up != at) continue;
        lv_area_t part;
        tree_area(r, &part);
        if (any) lv_area_join(box, box, &part);
        else *box = part;
        any = true;
    }
    return any;
}

/* @lv-obj-del NB1 focus_ring,ring_paint: lv_obj_add_style*2 lv_obj_add_event_cb lv_obj_report_style_change*2 -> tree_draw_ring */
/* The focus ring on record `at`, as the ring style draws it on an object: `fg` (recoloured as its fill is), inside the
 * box its press look grew (outline_pad is minus the width), 1.2 mm while edited; over the record's own fill and under
 * what its kind draws, so on a bar or a slider after its track (`on_track`), where the object's outline follows its bg. */
/* @cost O(readings) per draw; as tree_focus_radius; bounded: a binary search */
static void tree_draw_ring(lv_layer_t *layer, uint16_t at, const lv_area_t *box, int32_t grow, lv_color_t fg, bool on_track)
{
    const tree_node_t *r = &s_tree.n[at];
    if (on_track != (r->kind == TK_SLIDER || r->kind == TK_BAR || r->kind == TK_TOGGLE || r->kind == TK_INPUT) || !tree_focus_ringed(at)) return;   /* controls: a toggle's too, under its track's fill and its knob; a field's over its edge */
    lv_draw_rect_dsc_t ring;
    lv_draw_rect_dsc_init(&ring);
    ring.base.layer = layer;
    ring.bg_opa = LV_OPA_TRANSP;
    ring.radius = tree_focus_radius(at);
    ring.outline_width = ring_width(r->state & TST_EDITED);
    ring.outline_pad = -ring.outline_width;
    ring.outline_color = fg;
    lv_area_t grown = *box;
    if (!tree_paints(r)) tree_face(at, &grown);   /* a group's ring: round what its layer shows */
    lv_area_increase(&grown, grow, grow);
    lv_draw_rect(layer, &ring, &grown);
}

/* @lv-obj-del NB1 ring_band_draw: lv_obj_has_state lv_obj_get_style_outline_width lv_obj_get_style_outline_opa -> tree_draw_ring_band */
/* @lv-obj-del NB1 ring_band_draw: lv_obj_get_style_radius lv_obj_get_coords -> tree_draw_ring_band */
/* @lv-obj-del RG1 ring_fill: lv_obj_get_parent lv_obj_get_style_bg_opa lv_obj_get_style_bg_color -> tree_draw_ring_band */
/* On 1-bit glass, the paper band inside the ring, after the record's children: the fill
 * it shows against is its own, its nearest ancestor record's, else the tree's ground, else the page. Shrinks the
 * caller's `box` to the band (ring_band_in()): call it after the record's last use of the box. */
/* @cost O(depth) per draw of the focused record; depth <= LUMILANG_MAX_DEPTH */
static TREE_LEAF void tree_draw_ring_band(lv_layer_t *layer, uint16_t at, lv_area_t *box)
{
    if (lumilang_theme_cfg()->display != LUMILANG_DISPLAY_MONO) return;
    const tree_node_t *record = &s_tree.n[at], *painted = record;
    while (painted && record_get_background_opacity(painted) < LV_OPA_50) painted = painted->parent == TREE_NONE ? NULL : &s_tree.n[painted->parent];
    lv_color_t fill;
    lv_area_t ground;
    if (painted) fill = record_get_background(painted);
    else if (tree_ground(&fill, &ground) < LV_OPA_50) fill = token_by_id(LUMIVV_BG);
    ring_band_in(layer, box, tree_focus_radius(at), ring_width(record->state & TST_EDITED), fill);
}
#else
/* --------------------------------------------------------------------------------------------------- stops (focus) -- */

/* Whether a record is a keypad stop, as focus_join() makes an object one: a tap or a hold it sets, a slider bound with no
 * value (control_bound) and an arc bound so, a slider, an arc or a toggle with `on.change` (a toggle takes the press without). */
/* @cost O(classes) per record; as P */
static bool tree_focus_stop_node(ctx_t *c, const tree_node_t *r)
{
    if ((r->flags & (TF_TAP | TF_HOLD)) && r->kind != TK_TOGGLE) return true;
    if (r->kind != TK_SLIDER && r->kind != TK_ARC && r->kind != TK_TOGGLE) return false;   /* an arc: one bound with no value */
    lumiv_t node = lumiv_at_scope(c->doc, r->node, r->scope);
    scope_read_in(c, r->scope);
    c->cls_valid = false;
    if (lumiv_ok(lumiv_get(P(c, node, LUMIK_ON), LUMIK_CHANGE))) return true;
    return r->kind != TK_TOGGLE && !lumiv_ok(P(c, node, LUMIK_VALUE)) && lumiv_ok(lumiv_get(node, LUMIK_BIND));
}

/* Record `at` marked a stop (TIN_STOP) where it is one; a record not read yet is none until it first shows. */
/* @cost O(classes) per record; as tree_focus_stop_node */
static void tree_focus_stop(ctx_t *c, uint16_t at)
{
    if (tree_repeat_stops(c, at)) return;   /* repeat: a TK_REPEAT's stops are (record, k), k-major */
    if (tree_built(&s_tree.n[at]) && tree_focus_stop_node(c, &s_tree.n[at]) && tree_reached(at)) record_set_press_kind(&s_tree.n[at], (uint8_t) (record_get_press_kind(&s_tree.n[at]) | TIN_STOP));   /* layers: only what the keys reach */
}

/* The entered tree's stops marked from record `from` on. */
/* @cost O(nodes x classes) per build; as tree_focus_stop */
static void tree_focus_stops(ctx_t *c, uint16_t from)
{
    for (uint16_t at = from; at < s_tree.count; at++) tree_focus_stop(c, at);
}

/* A first show's stops marked: record `at`'s and those from `from` on; whether one came is kept for focus (tree_focus_came). */
/* @cost O(nodes x classes) per show; as tree_focus_stops */
static void tree_focus_shown(ctx_t *c, uint16_t at, uint16_t from)
{
    tree_focus_stop(c, at);
    tree_focus_stops(c, from);
    s_tree_focus.came |= (record_get_press_kind(&s_tree.n[at]) & TIN_STOP) != 0;
    for (uint16_t added = from; added < s_tree.count; added++) s_tree_focus.came |= (record_get_press_kind(&s_tree.n[added]) & TIN_STOP) != 0;
}

/* Whether a first show marked a stop since this was last asked. */
static bool tree_focus_came(void)
{
    bool came = s_tree_focus.came;
    s_tree_focus.came = false;
    return came;
}

static focus_stop_t tree_focus_none(void) { return (focus_stop_t) { NULL, 0 }; }

/* @lv-obj-del TF1 tree_focus_holds.arm: lv_obj_get_screen -> tree_focus_holds */
/* Whether a tree's stops are on the list: alive, with records, the screen's tree focus_end named, or a layer's held. */
static bool tree_focus_holds(const tree_t *tree)
{
    if (tree_contained(tree)) return tree_live(tree);
    return !tree->dead && tree->n && tree == s_tree_focus.page;
}

/* The tree a build just made for `doc`: not live yet, as its document is adopted after focus_end. */
/* @cost O(trees) per call; trees = the trees alive */
static const tree_t *tree_focus_built(const luminode_doc_t *doc)
{
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next)
        if (tree->doc == doc && !tree->dead && tree->n) return tree;
    return NULL;
}

/* Whether the tree holds a stop: a sheet of them confines focus as a sheet of objects does (scope_update). */
/* @cost O(nodes) per call; nodes <= TREE_MAX */
static bool tree_focus_any(const tree_t *tree)
{
    for (uint16_t at = 0; at < tree->count; at++)
        if (record_get_press_kind(&tree->n[at]) & TIN_STOP) return true;
    return false;
}

/* @cost O(trees x nodes) per call; trees = the trees alive, nodes <= TREE_MAX each */
static uint32_t tree_focus_count(void)
{
    uint32_t count = 0;
    for (const tree_t *tree = s_tree_list; tree; tree = tree->next)
        for (uint16_t at = 0; tree_focus_holds(tree) && at < tree->count; at++)
            if (record_get_press_kind(&tree->n[at]) & TIN_STOP) count++;
    return count;
}

/* The `index`th record stop, trees newest first and records in tree order; none past the last. */
/* @cost O(trees x nodes) per call; as tree_focus_count */
static focus_stop_t tree_focus_at(uint32_t index)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next)
        for (uint16_t at = 0; tree_focus_holds(tree) && at < tree->count; at++)
            if ((record_get_press_kind(&tree->n[at]) & TIN_STOP) && !index--) return (focus_stop_t) { tree, at };
    return tree_focus_none();
}

/* @lv-obj-del TF1 tree_focus_plain.arm: lv_obj_is_hidden -> none */
/* plain(): shown with every record above it, and not disabled. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_focus_plain(focus_stop_t stop)
{
    const tree_node_t *records = stop.tree->n;
    for (const tree_node_t *r = &records[stop.record]; r; r = r->parent == TREE_NONE ? NULL : &records[r->parent])
        if (!tree_shown(r)) return false;
    return !(records[stop.record].state & TST_DISABLED);
}

/* The record's place under its tree's object, as okey_of() numbers an object's: each record's index among its siblings
 * from the object down, the root record the object's first. The count written, at most `room`. */
/* @cost O(depth x siblings) per call; depth <= LUMILANG_MAX_DEPTH */
static int tree_focus_path(focus_stop_t stop, uint16_t *out, int room)
{
    const tree_node_t *records = stop.tree->n;
    uint16_t reversed[LUMILANG_MAX_DEPTH + 1];
    int count = 0;
    for (uint16_t at = stop.record; at != TREE_NONE && count < room && count <= LUMILANG_MAX_DEPTH; at = records[at].parent) {
        uint16_t parent = records[at].parent, index = 0;
        for (uint16_t sibling = parent == TREE_NONE ? at : records[parent].first; sibling != TREE_NONE && sibling != at; sibling = records[sibling].next) index++;
        reversed[count++] = index;
    }
    for (int step = 0; step < count; step++) out[step] = reversed[count - 1 - step];
    return count;
}

/* The top record of the document's own layer the record is in, under a scrim beside the root (tree_layers_add); 0: none. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static uint16_t tree_focus_layer_top(focus_stop_t stop)
{
    uint16_t at = stop.record;
    while (stop.tree->n[at].parent != TREE_NONE) at = stop.tree->n[at].parent;
    return at;
}

/* @cost O(nodes x depth) per call; as tree_face */
static void tree_focus_coords(focus_stop_t stop, lv_area_t *area)
{
    tree_t *was = tree_enter(stop.tree);
    tree_face(stop.record, area);
    tree_leave(was);
}

/* @cost O(bytes) per call; as tree_node_id */
static const char *tree_focus_id(focus_stop_t stop, char *out, size_t cap)
{
    tree_t *was = tree_enter(stop.tree);
    ctx_t c = tree_ctx();
    tree_node_id(&c, &s_tree.n[stop.record], out, cap);
    tree_leave(was);
    return out;
}

/* The focused record, or none. */
static focus_stop_t tree_focus_focused(void)
{
    return s_tree_focus.tree ? (focus_stop_t) { s_tree_focus.tree, s_tree_focus.record } : tree_focus_none();
}

/* A focused or edited state set or cleared on a record: its looks move (tree_state_set) and its box repaints for the ring. */
/* @cost O(looks x entries x tracks x node_sets) per change; as tree_state_set */
static void tree_focus_state(focus_stop_t stop, uint8_t state, bool on)
{
    tree_t *was = tree_enter(stop.tree);
    tree_state_set(stop.record, state, on);
    tree_invalidate(&s_tree.n[stop.record], 0);
    tree_leave(was);
}

/* Focus on record `stop` (none: off every record), by a key when `key`, which is what the ring shows on. */
/* @cost O(looks x entries x tracks x node_sets) per move; as tree_focus_state */
static void tree_focus_take(focus_stop_t stop, bool key)
{
    focus_stop_t had = tree_focus_focused();
    if (had.tree && !(had.tree == stop.tree && had.record == stop.record)) tree_focus_state(had, TST_FOCUSED | TST_EDITED, false);
    s_tree_focus.tree = stop.tree;
    s_tree_focus.record = stop.record;
    s_tree_focus.key = stop.tree && key;
    if (stop.tree) tree_focus_state(stop, TST_FOCUSED, true);
}

/* The ring's look changed (shown, hidden, a held key): the focused record repaints. */
/* @cost O(looks x entries x tracks x node_sets) per change; as tree_focus_state */
static void tree_focus_repaint(void)
{
    focus_stop_t on = tree_focus_focused();
    if (on.tree) tree_focus_state(on, 0, false);
}

/* The screen's tree whose stops are on the list, at a screen's build; focus off a record of any other tree, a layer's
 * too (focus_prune's drop). */
/* @cost O(looks x entries x tracks x node_sets) per screen build; as tree_focus_take */
/* @lv-obj-del TF1 tree_focus_screen: lv_obj_get_screen -> tree_focus_page */
static void tree_focus_page(const tree_t *page)
{
    s_tree_focus.page = page;
    if (s_tree_focus.tree && s_tree_focus.tree != page) tree_focus_take(tree_focus_none(), false);
}

/* ACT on a record: pressed and released as LVGL's ENTER presses the focused object, then its tap's `set` fires and its
 * one-shots play (tree_fire), unless it is disabled, as a key does nothing on a disabled object. */
/* @cost O(keys + locals + fp x names + groups x shapes x ptx x instr + looks x entries x tracks x node_sets) per act; as tree_fire and tree_pressed */
static void tree_focus_act(focus_stop_t stop)
{
    tree_t *was = tree_enter(stop.tree);
    ctx_t c = tree_ctx();
    const tree_node_t *r = &s_tree.n[stop.record];
    bool fires = (r->flags & TF_TAP) && !(r->state & TST_DISABLED);
    tree_pressed((int16_t) stop.record);
    tree_pressed(-1);
    if (fires) tree_fire(&c, r, LUMIK_TAP);
    tree_leave(was);
}

/* A stop `f` in snapping scroller `a` (`scroll-snap: child`): out of view along the flow (`down`), it rests with its start
 * at the view's start, as scroll_area_into_view() rests a START snap; in view it stays. */
/* @cost O(children + nodes + areas x areas) per move; as tree_sweep_end and tree_scroll_to */
static void tree_focus_snap(tree_node_t *a, const tree_node_t *f, bool down)
{
    int32_t ahead = tree_sweep_end(a) - record_get_scroll(a);
    int32_t to = (down ? f->y - (a->y + record_get_side_padding(a, 0)) : f->x - (a->x + record_get_side_padding(a, 3))) - ahead;
    int32_t past = (down ? f->y + f->h - (a->y + a->h - record_get_side_padding(a, 2)) : f->x + f->w - (a->x + a->w - record_get_side_padding(a, 1))) - ahead;
    if (to < 0 || past > 0) tree_scroll_to(a, record_get_scroll(a) + to);
}

/* lv_obj_scroll_to_view_recursive() over record scrollers, which scroll along one axis: each scrolling ancestor moves
 * until the record shows whole (scroll_area_into_view without a snap; a snapping scroller is left where it is), at
 * once, or swept (`animate`), each counting what the sweeps below it are about to move. */
/* @cost O(depth x (nodes + areas x areas)) per move; depth <= LUMILANG_MAX_DEPTH, as tree_scroll_put and tree_sweep */
static void tree_focus_into_view(const tree_node_t *focused, bool animate)
{
    lv_point_t ahead = { 0, 0 };
    for (uint16_t at = focused->parent; at != TREE_NONE; at = s_tree.n[at].parent) {
        tree_node_t *a = &s_tree.n[at];
        if (!tree_scrolls(a)) continue;
        bool down = tree_scroll_down(a);
        if (record_get_press_kind(a) & TIN_SNAP) {
            tree_focus_snap(a, focused, down);
            continue;
        }
        int32_t *along = down ? &ahead.y : &ahead.x;
        int32_t near_diff = (down ? a->y + record_get_side_padding(a, 0) - focused->y : a->x + record_get_side_padding(a, 3) - focused->x) - *along;
        int32_t far_diff = (down ? focused->y + focused->h - (a->y + a->h - record_get_side_padding(a, 2)) : focused->x + focused->w - (a->x + a->w - record_get_side_padding(a, 1))) + *along;
        int32_t before, after, move = 0;
        tree_scroll_room(a, &before, &after);
        if (near_diff > 0 && before - near_diff >= 0) move = near_diff;
        else if (near_diff <= 0 && far_diff > 0 && after - far_diff >= 0) move = -far_diff;
        if (animate) {
            *along += move;
            tree_sweep(a, record_get_scroll(a) - move);
            continue;
        }
        lv_anim_delete(a, tree_sweep_step);
        if (move) tree_scroll_put(a, record_get_scroll(a) - move);
    }
}

/* focus_show()'s sliver: a vertical record scroller also shows the start of the next row, so a list reads as one
 * (lv_obj_scroll_by_bounded, a running sweep's rest replaced). */
/* @cost O(depth x (nodes + areas x areas)) per move; depth <= LUMILANG_MAX_DEPTH, as tree_scroll_put and tree_sweep */
static void tree_focus_sliver(uint16_t record, bool animate)
{
    for (uint16_t row = record, at = s_tree.n[record].parent; at != TREE_NONE; row = at, at = s_tree.n[at].parent) {
        tree_node_t *a = &s_tree.n[at];
        if (!tree_scrolls(a) || !tree_scroll_down(a)) continue;
        const tree_node_t *r = &s_tree.n[row];
        int32_t before, after;
        tree_scroll_room(a, &before, &after);
        int32_t ahead = tree_sweep_end(a) - record_get_scroll(a);
        int32_t bottom = after - ahead, top = before + ahead;
        int32_t row_y1 = r->y - ahead, row_y2 = r->y + r->h - 1 - ahead, view_y1 = a->y + record_get_side_padding(a, 0), view_y2 = a->y + a->h - 1 - record_get_side_padding(a, 2);
        int32_t cue = LV_MIN(r->h / 3, mm_milli_px(2000)), dy = 0;
        if (row_y2 >= view_y2 && bottom > 0) dy = -LV_MIN(cue, bottom);
        else if (row_y1 <= view_y1 && top > 0) dy = LV_MIN(cue, top);
        if (dy) (animate ? tree_sweep : tree_scroll_put)(a, -tree_clamp(-LV_MAX(before + after, 0), -record_get_scroll(a) + dy - ahead, 0));
    }
}

/* focus_show() over records: the record scrolled into view, then the sliver, both swept where `animate`. */
/* @cost O(depth x (nodes + areas x areas)) per move; as tree_focus_into_view and tree_focus_sliver */
static void tree_focus_show(focus_stop_t stop, bool animate)
{
    tree_t *was = tree_enter(stop.tree);
    tree_focus_into_view(&s_tree.n[stop.record], animate);
    tree_focus_sliver(stop.record, animate);
    tree_leave(was);
}

/* ------------------------------------------------------------------------------------------- edit mode (focus) -- */

/* @lv-obj-del FA1 native_is: lv_obj_check_type -> tree_focus_editable */
/* @lv-obj-del WG1 native_look_made,native_range_set: lv_obj_check_type*12 lv_obj_is_editable lv_obj_report_style_change -> tree_focus_editable */
static bool tree_focus_editable(focus_stop_t stop) { return stop.tree->n[stop.record].kind == TK_SLIDER || stop.tree->n[stop.record].kind == TK_ARC; }

/* @lv-obj-del NV1 native_event,native_kind_of,native_holds_value,native_value: lv_obj_event_base lv_obj_get_class -> tree_focus_value */
/* The record's value and range on its bound grid (tree_reading_t). */
/* @cost O(readings) per call; as tree_reading_of; bounded: a binary search */
static int32_t tree_focus_value(focus_stop_t stop)
{
    tree_t *was = tree_enter(stop.tree);
    const tree_reading_t *reading = tree_reading_of(stop.record);
    int32_t value = reading ? reading->value : 0;
    tree_leave(was);
    return value;
}

/* @cost O(readings) per call; as tree_reading_of; bounded: a binary search */
static void tree_focus_range(focus_stop_t stop, int32_t *min, int32_t *max)
{
    tree_t *was = tree_enter(stop.tree);
    const tree_reading_t *reading = tree_reading_of(stop.record);
    *min = reading ? reading->min : 0;
    *max = reading ? reading->max : 100;
    tree_leave(was);
}

/* The slider record shows `value`, held to its range, writing nothing, as lv_slider_set_value() shows an object's: the
 * edit's commit writes. */
/* @cost O(readings + areas x areas) per call; as tree_reading_of and tree_invalidate; bounded: a binary search */
static void tree_focus_value_set(focus_stop_t stop, int32_t value)
{
    tree_t *was = tree_enter(stop.tree);
    tree_reading_t *reading = tree_reading_of(stop.record);
    const tree_node_t *r = &s_tree.n[stop.record];
    if (reading && reading->value != value) {
        reading->value = tree_clamp(reading->min, value, reading->max);
        if (r->kind == TK_ARC && tree_host_of(stop.record)) ((tree_arc_t *) tree_host_of(stop.record))->unset = false;   /* controls: it shows a value now */
        tree_invalidate(r, LUMILANG_PX(lv_dpx(6)) + LV_MIN(r->w, r->h));
    }
    tree_leave(was);
}

/* @cost O(looks x entries x tracks x node_sets) per change; as tree_focus_state */
static void tree_focus_edited(focus_stop_t stop, bool on) { tree_focus_state(stop, TST_EDITED, on); }

/* The edited value written to the record's `bind`, as bind_changed() writes an object's, and a slider's `on.change`
 * reported, as on_change() reports an object's: edit_end() sends both the one VALUE_CHANGED. */
/* @cost O(readings + locals + fp x names + groups x shapes x ptx x instr) per commit; as tree_reading_of and bind_write */
static void tree_focus_commit(focus_stop_t stop)
{
    tree_t *was = tree_enter(stop.tree);
    ctx_t c = tree_ctx();
    const tree_node_t *r = &s_tree.n[stop.record];
    const tree_reading_t *reading = tree_reading_of(stop.record);
    if (reading) bind_write(lumiv_get(lumiv_at_scope(c.doc, r->node, r->scope), LUMIK_BIND), reading->value, reading->shift);
    tree_fire(&c, &s_tree.n[stop.record], LUMIK_CHANGE);   /* read again: the write's patch may have moved the records */
    tree_leave(was);
}
#endif
