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
    for (uint16_t at = 0; built && at < s_tree.count; at++) read += tree_built(&s_tree.n[at]) && !(s_tree.n[at].press_kind & TREE_PLACEHOLDER);   /* kinds: a placeholder is no node built, as build_placeholder() counts none */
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
    lv_area_t *was = lumilang_malloc((sizeof(lv_area_t) + sizeof(int16_t)) * s_tree.count);
    int16_t *length_was = was ? (int16_t *) (was + s_tree.count) : NULL;   /* behind the areas: each scroller's content length */
    for (uint16_t at = 0; was && at < s_tree.count; at++) {
        tree_area(&s_tree.n[at], &was[at]);
        length_was[at] = s_tree.n[at].extent;
    }
    tree_layout_all();
    if (!was) tree_copy_moved();   /* compose: nothing to compare, every copy is stale */
    for (uint16_t at = 0; at < s_tree.count; at++) {
        lv_area_t now;
        tree_area(&s_tree.n[at], &now);
        if (was && !memcmp(&was[at], &now, sizeof now)) {
            if (length_was[at] != s_tree.n[at].extent) tree_bar_invalidate(&s_tree.n[at]);   /* a scroller whose content grew or shrank where it stands: its bar's length */
            continue;
        }
        tree_copy_touch(at);   /* compose: the copies holding what moved are stale */
        int32_t reach = LV_MAX(tree_shape_reach(at), tree_shadow_reach(at));   /* shapes: a line's caps or an arc's edge past its box; compose: a shadow's room */
        reach = LV_MAX(reach, tlook_grow_of(&s_tree.n[at]) + tree_knob_draw_reach(&s_tree.n[at]));   /* looks: where a press look drew it grown */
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
    uint16_t hosts = s_tree_kinds.count, readings = s_tree_kinds.readings, clips = s_tree.clip_count;
#if LUMILANG_CACHE_PART   /* an image with no cache part keeps no copy (tree_copy_read) */
    uint16_t copies = s_tree.copy_count;
#endif
    bool read = tree_read(c, at, node, s_tree.n[s_tree.n[at].parent].kind);
    if (s_tree_kinds.count > hosts) tree_side_place(s_tree_kinds.host, sizeof s_tree_kinds.host[0], s_tree_kinds.count);
    if (s_tree_kinds.readings > readings) tree_side_place(s_tree_kinds.reading, sizeof s_tree_kinds.reading[0], s_tree_kinds.readings);
#if LUMILANG_CACHE_PART
    if (s_tree.copy_count > copies) tree_side_place(s_tree.copy, sizeof s_tree.copy[0], s_tree.copy_count);
#endif
    if (s_tree.clip_count > clips) tree_side_place(s_tree.clip, sizeof s_tree.clip[0], s_tree.clip_count);
    return read && tree_children(c, at, node);
}

/* Record `at`, hidden since the build, shows for the first time: read as the build would have (tree_show_read) in the
 * scope and repeat instance `patch` holds, with the size classes a later build has on the object path (gate_build());
 * then the records are fitted, its looks stand and its stops are marked. False: a limit, a picture or an eased value
 * turned it back, counted by name; the record stays hidden on this tree, the patch fails and the document is built again. */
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
    s_ease_missed = false;
    bool shown = tree_show_read(c, at, node);
    if (shown && s_ease_missed) {   /* kinds: an eased value's slot is made by a build alone (gate_build()'s "ease") */
        tree_refused("ease");
        shown = false;
    }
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


/* Whether what the layout reads of `r` differs from `was` and its layout block from `lay_was`. */
static bool tree_box_differs(const tree_node_t *r, const tree_node_t *was, const tree_lay_t *lay_was)
{
    if (memcmp(&r->w_spec, &was->w_spec, 6 * sizeof r->w_spec) || memcmp(r->pad, was->pad, 5 * sizeof r->pad[0])) return true;   /* the sizes and their bounds; the padding and the gap */
    if (r->justify != was->justify || r->align != was->align || r->grow != was->grow || r->font != was->font) return true;
    if (((r->flags ^ was->flags) & TF_WRAP) || r->lay != was->lay) return true;
    return r->lay && memcmp(&s_tree.lay[r->lay - 1], lay_was, sizeof *lay_was) != 0;
}

/* Whether what `r` paints differs from `was` and its paint block from `keys_was`; a fill's recipe is read in place and
 * is not compared: it counts as moved. */
static bool tree_keys_differ(const tree_node_t *r, const tree_node_t *was, const tree_paint_t *keys_was)
{
    if (tree_paint_differs(r, was->bg, was->color, was->bg_opa, was->font, was->radius) || r->paint != was->paint) return true;
    if (!r->paint) return false;
#if LUMILANG_FILL
    if (s_tree.paint[r->paint - 1].fill) return true;
#endif
    return memcmp(&s_tree.paint[r->paint - 1], keys_was, sizeof *keys_was) != 0;
}

/* A box's, a label's or a button's paint read from nothing, as a build reads it into a new record. */
/* @cost O(classes + nodes x tracks) per read; as tree_paint */
static void tree_repaint(ctx_t *c, tree_node_t *r, lumiv_t node)
{
    r->state &= (uint8_t) ~TST_OWN_COLOR;
    r->bg_opa = LV_OPA_TRANSP;
    r->font = 0;
    tree_paint(c, r, node);
}

/* Record `at`'s own keys read again as its build read them (tree_read), all but what its kind keeps beside it: its
 * sizes, spacing, paint and what layout reads, from the classes it has now. `*relayout`: a box input moved; `*painted`:
 * what it draws did. False: a kind whose build keeps more beside it (a picture, a value, a group, a ring), or a
 * layout the records do not lay out; the caller builds the document again. */
/* @cost O(classes x keys + children x (texts + instr)) per record; as tree_sizes, tree_paint and tree_layout_read */
static bool tree_reread(ctx_t *c, uint16_t at, lumiv_t node, bool *relayout, bool *painted)
{
    tree_node_t *r = &s_tree.n[at], was = *r;
    bool boxed = r->kind <= TK_BUTTON;   /* a line's or a polygon's paint is its line's (tree_line_patch) */
    if (!boxed && !TK_SHAPE_KIND(r->kind)) return false;
    tree_paint_t keys_was = r->paint ? s_tree.paint[r->paint - 1] : (tree_paint_t) { 0 };
    tree_lay_t lay_was = r->lay ? s_tree.lay[r->lay - 1] : (tree_lay_t) { 0 };
    if (r->lay) s_tree.lay[r->lay - 1] = (tree_lay_t) { .wrap_w = lay_was.wrap_w };
    int pkind = r->parent == TREE_NONE ? -1 : s_tree.n[r->parent].kind;
    r->flags &= (uint8_t) ~TF_WRAP;
    c->cls_valid = false;
    tree_sizes(c, r, node, pkind, r->parent == TREE_NONE);
    tree_spacing(c, r, node);
    if (boxed) tree_repaint(c, r, node);
    if (!tree_layout_read(c, r, node, pkind)) return false;
    r = &s_tree.n[at];
    bool moved = tree_box_differs(r, &was, &lay_was);
    *relayout |= moved;
    *painted = moved || tree_keys_differ(r, &was, &keys_was);
    return true;
}

/* The gate the last flip of this patch built again (tree_gate_flip), TREE_NONE before one: its records are as the
 * state has them, and are asked no more in this pass, as the object path builds a gate again once. */
static uint16_t s_tree_gate_done = TREE_NONE;

/* Whether record `at` is `top` or under it. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH */
static bool tree_within(uint16_t at, uint16_t top)
{
    for (; at != TREE_NONE; at = s_tree.n[at].parent)
        if (at == top) return true;
    return false;
}

/* Whether the record's object would hug its content on an axis as hugs_axis_of() reads its styles: a size of content,
 * which a `fill` along its parent's flow is too (a weight over a content size, resolve_size()), or the content floor a
 * stretch across a row or a col that hugs gets where it states no minimum (floor_axis()); never a cell a grid stretches. */
/* @cost O(depth) per call; as tree_hugs */
static bool tree_hugs_styled(const tree_node_t *r, bool horizontal)
{
    int16_t spec = horizontal ? r->w_spec : r->h_spec;
    if (spec == TS_HUG) return !tree_stretched(r, horizontal);
    if (spec != TS_FILL || r->parent == TREE_NONE) return false;
    const tree_node_t *parent = &s_tree.n[r->parent];
    if (parent->kind != TK_ROW && parent->kind != TK_COL) return false;
    return tree_flows_along(parent, horizontal) || (!(horizontal ? r->min_w : r->min_h) && tree_hugs(parent, horizontal));
}

/* What record `at` is to its children as a host of gates, the object path's kids_chain_of(): sized by itself on both
 * axes, or, where the record above it is such a host, by children none of which can stretch on an axis it hugs. */
/* @cost O(depth x children x copies x scopes) per call; depth <= LUMILANG_MAX_DEPTH, the records above it, as child_stretches_into */
static bool tree_chain(ctx_t *c, uint16_t at)
{
    const tree_node_t *r = &s_tree.n[at];
    bool hugs_w = tree_hugs_styled(r, true), hugs_h = tree_hugs_styled(r, false);
    if (!hugs_w && !hugs_h) return true;
    if (r->parent == TREE_NONE || !tree_chain(c, r->parent)) return false;
    lumiv_t node = lumiv_at_scope(c->doc, s_tree.n[at].node, s_tree.n[at].scope);
    LUMIV_FOREACH(child, lumiv_get(node, LUMIK_CHILDREN))
        if ((hugs_w && child_stretches_into(c, child, LUMIK_WIDTH)) || (hugs_h && child_stretches_into(c, child, LUMIK_HEIGHT))) return false;
    return true;
}

/* The record whose object is the gate a condition at record `at` belongs to (gate_open(), hosts_gates()): the nearest
 * of it and the records above it, the root apart, that stands in a box, a row, a column or a button which hosts gates
 * (tree_chain); TREE_NONE where none does and the condition is the screen's. */
/* @cost O(depth x depth x children x copies x scopes) per call; as tree_chain for each record above; depth <= LUMILANG_MAX_DEPTH */
static uint16_t tree_gate_of(ctx_t *c, uint16_t at)
{
    for (; s_tree.n[at].parent != TREE_NONE; at = s_tree.n[at].parent) {
        uint16_t host = s_tree.n[at].parent;
        int kind = s_tree.n[host].kind;
        if ((kind <= TK_COL || kind == TK_BUTTON) && !tree_grid(&s_tree.n[host]) && tree_chain(c, host)) return at;
    }
    return TREE_NONE;
}

/* The record after `at` and all under it, in drawing order; TREE_NONE past the last. */
/* @cost O(depth) per call; depth <= LUMILANG_MAX_DEPTH, the climb from a last child */
static uint16_t tree_past(uint16_t at)
{
    while (at != TREE_NONE && s_tree.n[at].next == TREE_NONE) at = s_tree.n[at].parent;
    return at == TREE_NONE ? TREE_NONE : s_tree.n[at].next;
}

/* One record of a gate built again: read again from the classes it has now (tree_reread), its picks kept anew, its
 * shadow and its line's classes with them; repainted where what it draws moved. False: it is not read again in place. */
/* @cost O(classes x keys + refs x program + children x texts) per record; as tree_reread, tree_picks_read and tree_line_patch */
static bool tree_gate_record(ctx_t *c, uint16_t at, bool *relayout)
{
    lumiv_t node = lumiv_at_scope(c->doc, s_tree.n[at].node, s_tree.n[at].scope);
    bool painted = false;
    scope_read_in(c, s_tree.n[at].scope);
    if (!tree_reread(c, at, node, relayout, &painted)) return false;
    tree_picks_read(c, &s_tree.n[at], node);
    tree_compose_patch(c, at, node);   /* compose: the shadow the classes it has now state */
    if (TK_SHAPE_KIND(s_tree.n[at].kind)) tree_line_patch(c, at, node, true);   /* shapes: its line's classes */
    if (painted) tree_invalidate(&s_tree.n[at], 0);
    return true;
}

/* A structural pick of record `at` moved. The object path builds the gate it belongs to again from the state
 * (gate_flip()): every record of that gate holding a structural pick is read again (tree_gate_record), the others'
 * classes standing as built; their texts, values and hidden parts are the patch's as ever. False: the condition is
 * the screen's (no gate, or a repeat's instance), or a record is not read again in place, and the document is built
 * again, as the object path builds the screen again. */
/* @cost O(depth x depth x children x copies x scopes + nodes x classes x keys + nodes x tracks x areas x areas) per flip; nodes = the gate's subtree, as tree_gate_of, tree_gate_record and tlook_native_rest; bounded: a native move's frame walks the subtree only on a text colour that moved */
static bool tree_gate_flip(ctx_t *c, uint16_t at, bool *relayout)
{
    uint16_t scope = c->fs, gate = c->in_repeat ? TREE_NONE : tree_gate_of(c, at), end = tree_past(gate);
    bool read = gate != TREE_NONE && !tree_route_up();   /* motion: with a route up gate_flip() refuses, and the screen is built again */
    for (uint16_t under = gate; read && under != end; under = tree_after(under)) {
        tlook_native_rest(&s_tree.n[under]);   /* looks: an object made anew has no native move in flight */
        if (tree_built(&s_tree.n[under]) && (s_tree.n[under].picks & 1)) read = tree_gate_record(c, under, relayout);
    }
    if (read) s_tree_gate_done = gate;
    if (read) tree_flows_built(gate);   /* motion: the lines of a gate built again start their flows over */
#if LUMILANG_TEST_COUNTERS
    if (!read && getenv("TREE_TRACE")) fprintf(stderr, "@@TPICK rec %u gate %u: built again\n", at, gate);
#endif
    scope_read_in(c, scope);
    c->cls_valid = false;
    return read;
}

/* Whether record `at` holds a structural pick the state has moved from the figure of its build, read in its scope
 * with the document's classes: what a gate built again would read anew. */
/* @cost O(refs x (program + keys)) per record; as tree_picks_fold */
static bool tree_pick_stale(ctx_t *c, uint16_t at)
{
    const tree_node_t *r = &s_tree.n[at];
    if (!tree_built(r) || !(r->picks & 1)) return false;
    scope_read_in(c, r->scope);
    return tree_picks_fold(c, patched(c, lumiv_at_scope(c->doc, r->node, r->scope), LUMIK_CLASS), 0, 0) != r->picks;
}

/* A `hidden` moved at record `at`, no gate of its own (a part under an arc, or in a box sized by what it holds): the
 * object path builds the gate above it again (lumip_check(), gate_flip()), every structural pick under it read anew. So
 * where a record of that gate, or of the tree with no gate, holds a stale pick, the gate is read again
 * (tree_gate_flip); with none the show or hide in place is that build. False: only a build takes it. */
/* @cost O(depth x depth x children x copies x scopes + nodes x (refs x program + classes x keys)) per flip; nodes = the gate's subtree, as tree_gate_of, tree_pick_stale and tree_gate_flip */
static bool tree_hidden_flip(ctx_t *c, uint16_t at, bool *relayout)
{
    uint16_t scope = c->fs, gate = c->in_repeat ? TREE_NONE : tree_gate_of(c, at), end = tree_past(gate);
    *relayout = true;
    if (tree_route_up()) return false;   /* motion: with a route up gate_flip() and gate_park() refuse: the document is built again */
    tree_flows_gate(at);   /* motion: a part whose build started a flow is not parked: its flows stop, and start over as it shows */
    if (gate == at) return true;   /* its own gate: parked or shown, each pick under it asked in its turn (tree_patch_classes) */
    bool stale = false;
    for (uint16_t under = gate == TREE_NONE ? 0 : gate; !stale && under != end; under = tree_after(under)) stale = tree_pick_stale(c, under);
    scope_read_in(c, scope);
    c->cls_valid = false;
    return !stale || tree_gate_flip(c, at, relayout);
}

/* Record `at`'s `hidden` read again and, where it moved, the gate it stands in asked (tree_hidden_flip). False: only a
 * build takes it. */
/* @cost O(texts + instr + depth x depth x children x copies x scopes + nodes x (refs x program + classes x keys)) per record; as tree_hidden and tree_hidden_flip */
static bool tree_hidden_patch(ctx_t *c, uint16_t at, lumiv_t node, bool *relayout)
{
    return !tree_hidden(c, &s_tree.n[at], node) || tree_hidden_flip(c, at, relayout);
}

/* A state change at a record not read yet: its `hidden` alone is read; turned off, the record shows for the first time
 * (tree_show), the tree is laid out again and the gate it stands in is asked (tree_hidden_flip). False: that show was
 * turned back, or only a build takes its gate. */
/* @cost O(texts + instr + nodes x classes x items x keys + records x anims) per record; as tree_hidden, tree_show and tree_hidden_flip; bounded: tree_show's looks are the shown subtree's */
static bool tree_patch_unbuilt(ctx_t *c, uint16_t at, lumiv_t node, uint32_t now, bool *relayout)
{
    if (!tree_hidden(c, &s_tree.n[at], node)) return true;
    *relayout = true;
    return tree_show(c, at, node, now) && tree_hidden_flip(c, at, relayout);
}

/* A state change at record `at`, what it reads of its classes. With no pick, or one that moves in place, its paint is
 * read again (`*moved`), a reshaping pick's box too (tree_reread). A structural pick is asked as the object path asks
 * its gate: held (`*held`: its classes stand as built) while hidden, which parks the gate, where this pass's flip read
 * it already, or where the comparison holds (tree_picks_hold); else its gate is built again (tree_gate_flip). False:
 * only a build takes it. */
/* @cost O(depth x depth x children x copies x scopes + nodes x classes x keys) per record; as tree_gate_flip, tree_paint, tree_reread and tree_picks_hold */
static bool tree_patch_classes(ctx_t *c, uint16_t at, lumiv_t node, bool *relayout, bool *held, bool *moved)
{
    tree_node_t *r = &s_tree.n[at];
    if (r->picks == TREE_PICKS_RESHAPE) return tree_reread(c, at, node, relayout, moved);
    if (!r->picks) {
        *moved = tree_paint(c, r, node);
        return true;
    }
    bool fresh = s_tree_gate_done != TREE_NONE && tree_within(at, s_tree_gate_done);
    *held = fresh || (r->flags & TF_HIDDEN) || tree_picks_hold(c, r, node);
    return *held || tree_gate_flip(c, at, relayout);
}

/* A state change at record `at`, whose node is `node`: what it reads of the state read again; what moved repaints, a
 * size or a hidden that moved asks for the tree to be laid out again (`*relayout`). */
/* @cost O(classes + len + entries x tracks x entries x sets) per record; as tree_paint, tree_text and tlook_binds; bounded: entries <= TREE_LOOK_ENTRIES, sets <= TREE_LOOK_SETS */
static void tree_patch_record(ctx_t *c, uint16_t at, lumiv_t node, lumiv_t state, uint32_t now, bool *relayout)
{
    tree_node_t *r = &s_tree.n[at];
    bool hidden_was = r->flags & TF_HIDDEN;   /* kinds: a record that hides or shows where it stays repaints */
    if (!tree_hidden_patch(c, at, node, relayout)) {   /* the gate above it is built again, and here only a build does that */
        s_bound_refused = true;
        return;
    }
    r = &s_tree.n[at];
    if (r->press_kind & TREE_PLACEHOLDER) {   /* kinds: a placeholder reads its `hidden` and nothing else */
        if (hidden_was != (bool) (r->flags & TF_HIDDEN)) tree_invalidate(r, 0);
        return;
    }
    bool held = false, moved = false;
    if (!tree_patch_classes(c, at, node, relayout, &held, &moved)) {
        s_bound_refused = true;
        return;
    }
    r = &s_tree.n[at];
    if (r->bound) moved |= tree_bound_patch(c, r, node, relayout);   /* values: the bound keys read again */
    if (r->kind == TK_LABEL || tree_captioned(r->kind)) moved |= tree_patch_text(c, r, node, relayout);
    if (r->kind == TK_SLIDER && tree_value(c, r, node))
        tree_invalidate(r, LUMILANG_PX(lv_dpx(6)) + r->h);
    tree_kind_patch(c, at, node, state, !held);   /* kinds: a group's bindings, a bar's or a slider's value */
    if (tree_states(c, r, node)) moved = true;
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
    classes_of(lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL), context.active);   /* a key a `when` patches is read patched, as the build read it */
    bool relayout = false;
    uint32_t now = lv_tick_get();
    uint16_t records = s_tree.count, looks = s_tree.n_look;
    s_tree_gate_done = TREE_NONE;
    for (uint16_t at = 0; at < records; at++) {
        if (!(s_tree.n[at].flags & TF_DYN)) continue;
        lumiv_t node = lumiv_at_scope(c->doc, s_tree.n[at].node, s_tree.n[at].scope);
        scope_read_in(c, s_tree.n[at].scope);
        repeat_scope_t frame = tree_frame_enter(c, at);   /* shapes: the repeat instance it was built in */
        if (tree_rows_moved(c, &s_tree.n[at], node)) s_bound_refused = true;   /* a list in place whose rows came or went: only a build adds them */
        else if (tree_built(&s_tree.n[at])) tree_patch_record(c, at, node, state, now, &relayout);
        else if (!tree_patch_unbuilt(c, at, node, now, &relayout)) s_bound_refused = true;
        repeat_scope_swap(c, &frame);
    }
    tlook_test_arm();   /* looks: the host's test hook, once the first build has its states */
    tlook_states(now);
    tree_looks_snap(looks);   /* what a first show added is new to the glass */
    if (relayout) tree_relayout();
}

/* motion: a frame of the sweep of the eased binding `binding` (ease_exec_cb()): every line record whose `rotate` is
 * that binding reads its turn again through the object path's own patch code, in its repeat instance, as ease_feed()
 * patches an object's LUMIP_VALUE_LINE_ROTATE entry. A line of another instance reads its own slot and stays. */
/* @cost O(trees x hosts x (frames + ptx x instr + texts)) per frame; hosts = each tree's hosted groups and lines, as tree_frame_enter and tree_line_patch */
static void tree_turns_eased(uint16_t binding)
{
    for (tree_t *tree = s_tree_list; tree; tree = tree->next) {
        if (tree->dead) continue;
        tree_t *was = tree_enter(tree);
        ctx_t context = tree_ctx(), *c = &context;
        context.state = s_state_owned ? lumiv_of(s_state_owned, luminode_root(s_state_owned)) : lumiv_none();
        classes_of(lv_display_get_horizontal_resolution(NULL), lv_display_get_vertical_resolution(NULL), context.active);   /* as tree_patch_one() reads */
        for (uint16_t host = 0; host < s_tree_kinds.count; host++) {
            uint16_t at = s_tree_kinds.host[host].record;
            if (!TK_SHAPE_KIND(s_tree_kinds.host[host].kind)) continue;
            lumiv_t node = lumiv_at_scope(c->doc, s_tree.n[at].node, s_tree.n[at].scope);
            scope_read_in(c, s_tree.n[at].scope);
            if (P(c, node, LUMIK_ROTATE).h != binding) continue;
            repeat_scope_t frame = tree_frame_enter(c, at);
            tree_line_patch(c, at, node, false);
            repeat_scope_swap(c, &frame);
        }
        tree_leave(was);
    }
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
