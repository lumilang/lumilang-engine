/* POC, not for merge. The record path, a document's trees: built, laid out again, patched on a state change and
 * freed, and the choice of what a screen document is drawn from: records for an `id` that begins `tree` (the POC's
 * switch) or for a document the cover table covers whole, islands in one it covers in part, else objects. Included by
 * lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------- build, patch, free -- */

/* Every tree goes but those of a document being built beside the held one: the held document's records are about to
 * lose what they read. */
/* @cost O(trees x (nodes + looks)) per free; as tree_drop; nodes <= TREE_MAX */
static void tree_free(void)
{
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (tree->doc == s_doc_building && s_doc_building != s_doc_owned) continue;
        tree_drop(tree, true);
    }
}

/* A document whose `id` begins "tree" is drawn from records (the POC's switch, so one image runs both paths). */
static bool tree_wanted(lumiv_t doc)
{
    unsigned len = 0;
    const char *s = lumis_document_id(doc, &len);
    return s && len >= 4 && !memcmp(s, "tree", 4);
}

/* A document whose `id` begins "objects" is drawn from objects alone, whatever the mode: the other side of one image. */
static bool tree_unwanted(lumiv_t doc)
{
    unsigned len = 0;
    const char *s = lumis_document_id(doc, &len);
    return s && len >= 7 && !memcmp(s, "objects", 7);
}

/* A tree of its own on `parent`, the only lv_obj: NULL when the document holds a kind the POC does not draw or a
 * limit turned the build back, and the objects build it. */
/* @cost O(nodes x classes x items x keys + looks x entries x tracks x entries x sets) per build; as tree_add, tree_layout_all and tree_settle; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static lv_obj_t *tree_build(ctx_t *c, lv_obj_t *parent, lumiv_t root)
{
    tree_t *tree = tree_new(c->doc, parent, NULL);
    if (!tree) {
        tree_refused("memory");
        tree_refusal_logged();
        return NULL;
    }
    tree_t *was = tree_enter(tree);
    uint16_t scope = c->fs;
    bool built = tree_open(parent) && tree_add(c, root, TREE_NONE, -1) >= 0;
    if (built && s_tree_strict && tree_fills_a_hug()) {
        tree_reason_once("doc", "fill-in-hug");
        built = false;
    }
    c->fs = scope;
    c->cls_valid = false;
    if (!built) {
        tree_refusal_logged();
        tree_drop(tree, false);
        tree_leave(was);
        return NULL;
    }
    c->rep->nodes += s_tree.count;
    tree_layout_all();
    tree_settle(c);
    c->fs = scope;
    c->cls_valid = false;
    tree_dump_hooked();
    tree_root_hook(tree, parent);
    tree_leave(was);
    return parent;
}

/* The entered tree laid out again; what moved repaints where it was and where it is. An island asks its host for its
 * size again and repaints the host. */
/* @cost O(nodes x areas x areas) per relayout; as tree_layout_all, then every record once through tree_inv; areas <= TREE_INV_MAX */
static void tree_relayout(void)
{
#ifndef LUMILANG_LVGL_MOCK
    if (s_tree.host) {
        tree_island_lay();
        lv_obj_refresh_self_size(s_tree.host);
        percent_content_moved(s_tree.host);   /* a box above that hugs with shares is measured again, as for an object's text */
        tree_copy_moved();   /* compose: every copy of the island is stale */
        lv_obj_invalidate(s_tree.host);
        return;
    }
#endif
    lv_area_t *was = lumilang_malloc(sizeof(lv_area_t) * s_tree.count);
    for (uint16_t at = 0; was && at < s_tree.count; at++) tree_area(&s_tree.n[at], &was[at]);
    tree_layout_all();
    if (!was) tree_copy_moved();   /* compose: nothing to compare, every copy is stale */
    for (uint16_t at = 0; at < s_tree.count; at++) {
        lv_area_t now;
        tree_area(&s_tree.n[at], &now);
        if (was && !memcmp(&was[at], &now, sizeof now)) continue;
        tree_copy_touch(at);   /* compose: the copies holding what moved are stale */
        int32_t reach = LV_MAX(tree_shape_reach(at), tree_shadow_reach(at));   /* shapes: a line's caps or an arc's edge past its box; compose: a shadow's room */
        lv_area_increase(&now, reach, reach);
        if (was) {
            lv_area_increase(&was[at], reach, reach);
            tree_inv(&was[at]);
        }
        tree_inv(&now);
        if (!was) break;   /* no room to compare: the root's box, the whole screen */
    }
    free(was);
}

/* render_tree()'s choice. Records whole: the returned object. Else NULL and the objects, with islands where the mode
 * and the cover table allow. A tree left from a document no longer held, or on `parent`, goes first. */
/* @cost O(trees x nodes + nodes x (keys x rows + classes x items x keys) + looks x entries x tracks x entries x sets) per build; as tree_drop, tree_cover_document and tree_build; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static lv_obj_t *tree_or_objects(ctx_t *c, lv_obj_t *parent, lumiv_t doc, lumiv_t root, bool record)
{
    if (!lumiv_ok(root) || !record) return NULL;
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (tree->doc != s_doc_owned || tree->root == parent) tree_drop(tree, true);
    }
    s_tree_island_doc = NULL;
    tree_cover_reset();
    int mode = tree_mode();
    if (mode == TREE_MODE_OBJECTS || tree_unwanted(doc)) return NULL;
    if (tree_wanted(doc)) {
        s_tree_strict = false;
        return tree_build(c, parent, root);
    }
    if (mode < TREE_MODE_WHOLE) return NULL;
    s_tree_strict = true;
    lv_obj_t *whole = tree_cover_document(c, doc, root) ? tree_build(c, parent, root) : NULL;
    if (whole && !lumiv_ok(lumiv_get(doc, LUMIK_LAYERS))) return whole;   /* compose: a whole document's layers host islands, set below */
    if (mode == TREE_MODE_ISLANDS) {
        s_tree_island_doc = c->doc;
        tree_dump_hooked();
    }
    return whole;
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

/* Every record of the entered tree that reads the state, read again; what moved repaints, a size or a hidden that
 * moved lays the tree out again. */
/* @cost O(nodes x (classes + len + entries x tracks x entries x sets)) per patch; nodes <= TREE_MAX, as tree_paint, tree_text, tlook_binds and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_patch_one(lumiv_t state)
{
    ctx_t context = tree_ctx(), *c = &context;
    context.state = state;
    bool relayout = false;
    uint32_t now = lv_tick_get();
    for (uint16_t at = 0; at < s_tree.count; at++) {
        tree_node_t *r = &s_tree.n[at];
        if (!(r->flags & TF_DYN)) continue;
        lumiv_t node = lumiv_at_scope(c->doc, r->node, r->scope);
        scope_read_in(c, r->scope);
        repeat_scope_t frame = tree_frame_enter(c, at);   /* shapes: the repeat instance it was built in */
        bool moved = tree_paint(c, r, node);
        if (r->kind == TK_LABEL || r->kind == TK_BUTTON) moved |= tree_patch_text(c, r, node, &relayout);
        if (r->kind == TK_SLIDER && tree_value(c, r, node))
            tree_invalidate(r, LUMILANG_PX(lv_dpx(6)) + r->h);
        tree_kind_patch(c, at, node, state);   /* kinds: a group's bindings, a bar's or a slider's value */
        tree_compose_patch(c, at, node);   /* compose: the shadow a picked class states */
        if (tree_states(c, r, node)) moved = true;
        bool hidden_was = r->flags & TF_HIDDEN;   /* kinds: a record that hides or shows where it stays repaints */
        if (tree_hidden(c, r, node)) relayout = true;
        if (tree_layout_patch(c, r, node)) relayout = true;
        if (hidden_was != (bool) (r->flags & TF_HIDDEN)) tree_invalidate(r, tree_shape_reach(at));   /* shapes: with a line's caps or an arc's edge */
        if (r->look) tlook_binds(c, r, now);
        if (moved) tree_invalidate(r, 0);
        repeat_scope_swap(c, &frame);
    }
    tlook_states(now);
    if (relayout) tree_relayout();
}

/* A state change: every tree of the held document patched in its turn. */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as tree_patch_one over the trees alive */
static void tree_patch(lumiv_t state)
{
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
        tree_patch_one(state);
        tree_leave(was);
    }
}
