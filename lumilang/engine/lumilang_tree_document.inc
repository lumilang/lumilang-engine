/* POC, not for merge. The record path, a document's tree: built, laid out again, patched on a state change and
 * freed, and the switch that takes a document whose `id` begins `tree` to records instead of objects. Included by
 * lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------- build, patch, free -- */

/* @cost O(nodes + looks) per free; nodes <= TREE_MAX; bounded: tree_kinds_free frees each hosted group once, as shapes_free */
static void tree_free(void)
{
    tree_refr_own(false);
    tree_kinds_free();
    for (uint16_t i = 0; s_tree.n && i < s_tree.count; i++) free(s_tree.n[i].text);
    free(s_tree.n);
    for (uint16_t i = 0; i < s_tree.n_look; i++) free(s_tree.look[i]);
    free(s_tree.look);
    for (int i = 0; i < s_tree_n_icons; i++) icon_release(s_tree_icons[i]);
    s_tree_n_icons = 0;
    if (s_tree.timer) lv_timer_pause(s_tree.timer);
    s_tree = (tree_t) { .press = -1, .scroller = -1, .timer = s_tree.timer, .refreshes = s_tree.refreshes, .bands = s_tree.bands, .px = s_tree.px };
    lumilang_dump_records_fn = NULL;
}

/* A document whose `id` begins "tree" is drawn from records (the POC's switch, so one image runs both paths). */
static bool tree_wanted(lumiv_t doc)
{
    unsigned len = 0;
    lumiv_t id = lumiv_get(doc, LUMIK_ID);
    const char *s = lumiv_is_str(id) ? lumiv_span(id, &len) : NULL;
    return s && len >= 4 && !memcmp(s, "tree", 4);
}

/* The screen object is `parent`, the only lv_obj: NULL when the document holds a kind the POC does not draw. */
/* @cost O(nodes x classes x items x keys + looks x entries x tracks x entries x sets) per build; as tree_add, tree_layout_all, tlook_binds and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static lv_obj_t *tree_build(ctx_t *c, lv_obj_t *parent, lumiv_t root)
{
    tree_free();
    s_tree.cap = 8;
    s_tree.n = lumilang_malloc(sizeof(tree_node_t) * s_tree.cap);
    if (!s_tree.n) return NULL;
    s_tree.font = lv_obj_get_style_text_font(parent, LV_PART_MAIN);
    s_tree.color = lv_obj_get_style_text_color(parent, LV_PART_MAIN);
    lv_obj_t *probe = lv_obj_create(parent);   /* toy: main's containers keep the theme's gap; a record path owns its default */
    s_tree.theme_gap = (int16_t) lv_obj_get_style_pad_column(probe, LV_PART_MAIN);
    lv_obj_delete(probe);
    if (tree_add(c, root, TREE_NONE, -1) < 0) {
        LUMILOG(W, 194, "tree POC: a kind it does not draw, or more than %u nodes", TREE_MAX);
        tree_free();
        return NULL;
    }
    tree_node_t *fitted = lumilang_trim(s_tree.n, sizeof(tree_node_t) * s_tree.count);   /* the records, no room past them */
    if (fitted) {
        s_tree.n = fitted;
        s_tree.cap = s_tree.count;
    }
    c->rep->nodes += s_tree.count;
    tree_layout_all();
    uint32_t now = lv_tick_get();
    for (uint16_t i = 0; i < s_tree.count; i++)
        if (s_tree.n[i].look) tlook_binds(c, &s_tree.n[i], now);
    tlook_states(now);
    for (uint16_t i = 0; i < s_tree.n_look; i++)   /* a look on at the build snaps: nothing was on the glass before */
        for (uint8_t t = 0; t < s_tree.look[i]->n_tracks; t++) {
            tlook_track_t *track = &s_tree.look[i]->track[t];
            track->tween = false;
            track->drawn = track->to;
            tlook_put(&s_tree.n[s_tree.look[i]->rec], track->lp, track->to);
        }
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(parent, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(parent, tree_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESSED, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESSING, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_RELEASED, NULL);
    lv_obj_add_event_cb(parent, tree_press_cb, LV_EVENT_PRESS_LOST, NULL);
    s_tree.root = parent;
    s_tree.press = s_tree.scroller = -1;
    lumilang_dump_records_fn = tree_dump_json;
#if LUMILANG_TREE_REFR
    tree_refr_own(true);
    tree_timer_run();
#endif
    return parent;
}

/* The tree laid out again; what moved repaints where it was and where it is. */
/* @cost O(nodes x areas x areas) per relayout; as tree_layout_all, then every record once through tree_inv; areas <= TREE_INV_MAX */
static void tree_relayout(void)
{
    lv_area_t *was = lumilang_malloc(sizeof(lv_area_t) * s_tree.count);
    for (uint16_t i = 0; was && i < s_tree.count; i++) tree_area(&s_tree.n[i], &was[i]);
    tree_layout_all();
    for (uint16_t i = 0; i < s_tree.count; i++) {
        lv_area_t now;
        tree_area(&s_tree.n[i], &now);
        if (was && !memcmp(&was[i], &now, sizeof now)) continue;
        if (was) tree_inv(&was[i]);
        tree_inv(&now);
        if (!was) break;   /* no room to compare: the root's box, the whole screen */
    }
    free(was);
}

/* render_tree()'s choice: the records for a screen document that asks for them, else NULL and the objects. */
/* @cost O(nodes x classes x items x keys + looks x entries x tracks x entries x sets) per build; as tree_build; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static lv_obj_t *tree_or_objects(ctx_t *c, lv_obj_t *parent, lumiv_t doc, lumiv_t root, bool record)
{
    return lumiv_ok(root) && record && tree_wanted(doc) ? tree_build(c, parent, root) : NULL;
}

/* A label's or a button's text read again; a label whose size moved lays the tree out again. */
/* @cost O(len + bytes + depth) per record; as tree_text and tree_text_size */
static bool tree_patch_text(ctx_t *c, tree_node_t *r, lumiv_t node, bool *relayout)
{
    lv_point_t was = r->kind == TK_LABEL ? tree_text_size(r) : (lv_point_t) { 0, 0 };
    if (!tree_text(c, r, node)) return false;
    if (r->kind == TK_LABEL) {
        lv_point_t size = tree_text_size(r);
        *relayout |= was.x != size.x || was.y != size.y;
    }
    return true;
}

/* Every record that reads the state, read again; what moved repaints, a size or a hidden that moved lays the tree out again. */
/* @cost O(nodes x (classes + len + entries x tracks x entries x sets)) per patch; nodes <= TREE_MAX, as tree_paint, tree_text, tlook_binds and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_patch(lumiv_t state)
{
    if (!tree_active()) return;
    ctx_t context = tree_ctx(), *c = &context;
    context.state = state;
    bool relayout = false;
    uint32_t now = lv_tick_get();
    for (uint16_t i = 0; i < s_tree.count; i++) {
        tree_node_t *r = &s_tree.n[i];
        if (!(r->flags & TF_DYN)) continue;
        lumiv_t node = lumiv_at_scope(c->doc, r->node, r->scope);
        c->fs = LUMIS_INDEX(r->scope);
        bool moved = tree_paint(c, r, node);
        if (r->kind == TK_LABEL || r->kind == TK_BUTTON) moved |= tree_patch_text(c, r, node, &relayout);
        if (r->kind == TK_SLIDER && tree_value(c, r, node))
            tree_invalidate(r, LUMILANG_PX(lv_dpx(6)) + r->h);
        if (r->kind == TK_SHAPES) tree_group_patch(i, state);
        if ((r->kind == TK_BAR || r->kind == TK_SLIDER) && tree_reading_read(c, r, node))   /* kinds: a bound value on its own grid */
            tree_invalidate(r, r->kind == TK_SLIDER ? LUMILANG_PX(lv_dpx(6)) + LV_MIN(r->w, r->h) : 0);
        if (tree_states(c, r, node)) moved = true;
        bool hidden_was = r->flags & TF_HIDDEN;   /* kinds: a record that hides or shows where it stays repaints */
        if (tree_hidden(c, r, node)) relayout = true;
        if (hidden_was != (bool) (r->flags & TF_HIDDEN)) tree_invalidate(r, 0);
        if (r->look) tlook_binds(c, r, now);
        if (moved) tree_invalidate(r, 0);
    }
    tlook_states(now);
    if (relayout) tree_relayout();
}
