/* The record path, a document's tree: built whole or refused, laid out again, patched on a state change and freed.
 * Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------- build, patch, free -- */

/* Every tree goes but those of a document being built beside the held one: the held document's records are about to
 * lose what they read. */
/* @cost O(trees x (nodes + looks + icons + events + hosts x dyn x ptx)) per free; as tree_drop; nodes <= TREE_MAX */
static void tree_free(void)
{
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (tree->doc == s_doc_building && s_doc_building != s_doc_owned) continue;
        tree_drop(tree, true);
    }
}

/* A tree of its own on `parent`, the only lv_obj: NULL when a limit refused the build, its reason filed. */
/* @cost O(nodes x classes x items x keys + looks x entries x tracks x entries x sets) per build; as tree_add, tree_layout_all and tree_settle; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static lv_obj_t *tree_build(ctx_t *c, lv_obj_t *parent, lumiv_t root)
{
    tree_t *tree = tree_new(c->doc, parent);
    if (!tree) {
        tree_refused("memory");
        return NULL;
    }
    tree_t *was = tree_enter(tree);
    uint16_t scope = c->fs, read = 0;
    s_tree_keeps = 0;
    s_tree_tried.record = 0;
    bool built = tree_open(parent) && tree_add(c, root, TREE_NONE, -1) >= 0;
    if (!built && !s_tree_cover.count) tree_refused("unnamed");   /* a build that turns back is counted by a name, whatever turned it */
    const char *kept = built ? tree_layout_kept(s_tree_keeps | tree_layout_keeps(0)) : NULL;   /* layout: sizes the objects' own passes leave, in what is read and in what the trials read */
    for (uint16_t at = 0; built && at < s_tree.count; at++) read += tree_built(&s_tree.n[at]);
    if (kept) {
        tree_reason_once("doc", kept);
        built = false;
    }
    c->fs = scope;
    c->cls_valid = false;
    if (!built) {
        tree_drop(tree, false);
        tree_leave(was);
        return NULL;
    }
    c->rep->nodes += read;   /* a record not read yet is no node built, as a hidden node's object is none */
    tree_layout_all();
    tree_settle(c);
    c->fs = scope;
    c->cls_valid = false;
    tree_dump_hooked();
    tree_root_hook(tree, parent);
    tree_leave(was);
    return parent;
}

/* The entered tree laid out again; what moved repaints where it was and where it is. */
/* @cost O(nodes x areas x areas) per relayout; as tree_layout_all, then every record once through tree_inv; areas <= TREE_INV_MAX */
static void tree_relayout(void)
{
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

/* render_tree()'s build in the records-only build: the document whole from records on `parent`, or NULL with its
 * reasons filed (tree_reasons_text()): a sheet, a key or a kind the refusal table does not hold, a limit. The table is
 * walked once, before a record is built. A tree left from a document no longer held, or on `parent`, goes first. */
/* @cost O(trees x nodes + nodes x (keys x rows + classes x items x keys) + looks x entries x tracks x entries x sets) per build; as tree_drop, tree_cover_document and tree_build; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static lv_obj_t *tree_whole(ctx_t *c, lv_obj_t *parent, lumiv_t doc, lumiv_t root, bool record)
{
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (tree->doc != s_doc_owned || tree->root == parent) tree_drop(tree, true);
    }
    tree_cover_reset();
    if (!record || !lumiv_ok(root)) {
        tree_reason_once("doc", record ? "no-root" : "sheet");
        return NULL;
    }
    return tree_cover_document(c, doc, root) ? tree_build(c, parent, root) : NULL;
}

/* ------------------------------------------------------------------------------------------------ a first show -- */

/* What tree_show() reads in: record `at`'s own node, the entry it adds to a side list kept in record order moved to
 * its place there (its record lies before those of later records), then its children at the records' end. */
/* @cost O(nodes x classes x items x keys + hosts + readings + copies + clips) per show; nodes = the record's subtree, as tree_read, tree_children and tree_side_place */
static bool tree_show_read(ctx_t *c, uint16_t at, lumiv_t node)
{
    uint16_t hosts = s_tree_kinds.count, readings = s_tree_kinds.readings, copies = s_tree.copy_count, clips = s_tree.clip_count;
    bool read = tree_read(c, at, node, s_tree.n[s_tree.n[at].parent].kind);
    if (s_tree_kinds.count > hosts) tree_side_place(s_tree_kinds.host, sizeof s_tree_kinds.host[0], s_tree_kinds.count);
    if (s_tree_kinds.readings > readings) tree_side_place(s_tree_kinds.reading, sizeof s_tree_kinds.reading[0], s_tree_kinds.readings);
    if (s_tree.copy_count > copies) tree_side_place(s_tree.copy, sizeof s_tree.copy[0], s_tree.copy_count);
    if (s_tree.clip_count > clips) tree_side_place(s_tree.clip, sizeof s_tree.clip[0], s_tree.clip_count);
    return read && tree_children(c, at, node);
}

/* Record `at`, hidden since the build, shows for the first time: read as the build would have (tree_show_read) in the
 * scope and repeat instance `patch` holds, with the size classes a later build has on the object path (gate_build());
 * then the records are fitted, its looks stand and its stops are marked. False: a limit or a picture turned it back,
 * counted by name; the record stays hidden on this tree, the patch fails and the document is built again. */
/* @cost O(nodes x classes x items x keys + records x anims + looks x entries x tracks x entries x sets) per show; nodes = the record's subtree, records = the tree's, as tree_show_read, tlook_binds and tree_scrolls_moved; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static bool tree_show(const ctx_t *patch, uint16_t at, lumiv_t node, uint32_t now)
{
    if (s_tree.n[at].bound & TREE_SHOW_REFUSED) {
        s_tree.n[at].flags |= TF_HIDDEN;
        return false;
    }
    ctx_t context = *patch, *c = &context;
    c->record = true;   /* a tree is a screen's */
    c->cls_valid = false;
    classes_of(lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL), c->active);
    const tree_node_t *was = s_tree.n;
    uint16_t records = s_tree.count;
    unsigned refused = s_mem_refused;
    s_tree_showing = true;
    s_tree.n[at].bound &= (uint16_t) ~TREE_UNBUILT;
    bool shown = tree_show_read(c, at, node);
    if (shown && c->in_repeat && s_tree.count > records) shown = tree_frame_note(c, records, s_tree.count);   /* shapes: what came is read in the record's instance */
    s_tree_showing = false;
    tree_records_fit();
    if (s_tree.n != was) tree_scrolls_moved(was, records);
    if (shown && s_mem_refused != refused) tree_refused("memory");
    if (!shown || s_mem_refused != refused) {
        s_tree.n[at].flags |= TF_HIDDEN;
        s_tree.n[at].bound |= TREE_UNBUILT | TREE_SHOW_REFUSED;
        return false;
    }
    if (s_tree.n[at].look) tlook_binds(c, &s_tree.n[at], now);
    for (uint16_t added = records; added < s_tree.count; added++)
        if (s_tree.n[added].look) tlook_binds(c, &s_tree.n[added], now);
    tree_focus_shown(c, at, records);   /* focus: the stops among what came */
    return true;
}

/* A label's or a button's text read again; a label whose size moved lays the tree out again. */
/* @cost O(program + len + nodes x areas x areas) per record; as tree_text and tree_text_size */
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

/* A state change at a record not read yet: its `hidden` alone is read; turned off, the record shows for the first time
 * (tree_show), and the tree is laid out again. False: that show was turned back. */
/* @cost O(texts + instr + nodes x classes x items x keys + records x anims) per record; as tree_hidden and tree_show; bounded: tree_show's looks are the shown subtree's */
static bool tree_patch_unbuilt(ctx_t *c, uint16_t at, lumiv_t node, uint32_t now, bool *relayout)
{
    if (!tree_hidden(c, &s_tree.n[at], node)) return true;
    *relayout = true;
    return tree_show(c, at, node, now);
}

/* A state change at record `at`, whose node is `node`: what it reads of the state read again; what moved repaints, a
 * size or a hidden that moved asks for the tree to be laid out again (`*relayout`). */
/* @cost O(classes + len + entries x tracks x entries x sets) per record; as tree_paint, tree_text and tlook_binds; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_patch_record(ctx_t *c, uint16_t at, lumiv_t node, lumiv_t state, uint32_t now, bool *relayout)
{
    tree_node_t *r = &s_tree.n[at];
    bool moved = tree_paint(c, r, node);
    if (r->bound) moved |= tree_bound_patch(c, r, node, relayout);   /* values: the bound keys read again */
    if (r->kind == TK_LABEL || r->kind == TK_BUTTON) moved |= tree_patch_text(c, r, node, relayout);
    if (r->kind == TK_SLIDER && tree_value(c, r, node))
        tree_invalidate(r, LUMILANG_PX(lv_dpx(6)) + r->h);
    tree_kind_patch(c, at, node, state);   /* kinds: a group's bindings, a bar's or a slider's value */
    tree_compose_patch(c, at, node);   /* compose: the shadow a picked class states */
    if (tree_states(c, r, node)) moved = true;
    bool hidden_was = r->flags & TF_HIDDEN;   /* kinds: a record that hides or shows where it stays repaints */
    if (tree_hidden(c, r, node)) *relayout = true;
    if (tree_layout_patch(c, r, node)) *relayout = true;
    if (hidden_was != (bool) (r->flags & TF_HIDDEN)) tree_invalidate(r, tree_shape_reach(at));   /* shapes: with a line's caps or an arc's edge */
    if (r->look) tlook_binds(c, r, now);
    if (moved) tree_invalidate(r, 0);
}

/* Every record of the entered tree that reads the state, read again (tree_patch_record); one not read yet reads its
 * `hidden` and is read whole when that turns off (tree_patch_unbuilt). What a first show adds past the records there
 * were is as its build left it, its looks snapped as a build's are. */
/* @cost O(nodes x (classes + len + entries x tracks x entries x sets)) per patch; nodes <= TREE_MAX, as tree_patch_record, tree_patch_unbuilt and tlook_states; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_patch_one(lumiv_t state)
{
    ctx_t context = tree_ctx(), *c = &context;
    context.state = state;
    bool relayout = false;
    uint32_t now = lv_tick_get();
    uint16_t records = s_tree.count, looks = s_tree.n_look;
    for (uint16_t at = 0; at < records; at++) {
        if (!(s_tree.n[at].flags & TF_DYN)) continue;
        lumiv_t node = lumiv_at_scope(c->doc, s_tree.n[at].node, s_tree.n[at].scope);
        scope_read_in(c, s_tree.n[at].scope);
        repeat_scope_t frame = tree_frame_enter(c, at);   /* shapes: the repeat instance it was built in */
        if (tree_built(&s_tree.n[at])) tree_patch_record(c, at, node, state, now, &relayout);
        else if (!tree_patch_unbuilt(c, at, node, now, &relayout)) s_bound_refused = true;
        repeat_scope_swap(c, &frame);
    }
    tlook_test_arm();   /* looks: the host's test hook, once the first build has its states */
    tlook_states(now);
    tree_looks_snap(looks);   /* what a first show added is new to the glass */
    if (relayout) tree_relayout();
}

/* A state change: every tree of the held document patched in its turn. False: a record met a value only a build can
 * take (values), or a first show was turned back, and the caller builds the document again. */
/* @cost O(trees x nodes x (classes + len + entries x tracks x entries x sets)) per patch; as tree_patch_one over the trees alive */
static bool tree_patch(lumiv_t state)
{
    s_bound_refused = false;
    for (tree_t *tree = s_tree_list, *next; tree; tree = next) {
        next = tree->next;
        if (!tree_live(tree)) continue;
        tree_t *was = tree_enter(tree);
        tree_patch_one(state);
        tree_leave(was);
    }
    return !s_bound_refused;
}
