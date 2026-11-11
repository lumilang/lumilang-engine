/* POC, not for merge. The record path, routes: what lumilang_route.inc's glue asks of the tree for a routed line that has
 * no object (a record's, lumilang_tree_shapes.inc): its ends found among the records by id, each kept as a handle where
 * the glue keeps an object, a handle's box and id, the line's own box, the object its tree is drawn on and its
 * repaint. The router and its glue are lumilang_route.inc's and theme/lumilang_route.c's own code. Included by
 * lumilang_tree.inc after the values. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* Whether a route is up on a screen. The object path then builds the document again where a part shows or hides
 * (gate_flip() and gate_park() refuse: a route keeps the elements it found), and so do the records (tree_patch_record(),
 * tree_patch_unbuilt()). */
static bool tree_route_up(void) { return s_rt != NULL; }

/* A record as a route's anchor: 1 + its index in the line's tree, which a build keeps (a first show adds records at
 * the array's end); NULL past the tree's records. */
static const tree_node_t *tree_route_record(lv_obj_t *anchor)
{
    uintptr_t at = (uintptr_t) anchor - 1u;
    return anchor && at < s_tree.count ? &s_tree.n[at] : NULL;
}

/* find_by_id() among the records of the line's tree: the first in drawing order that is read (a part not shown yet has
 * no object either) and that the document calls `id`, as a handle; NULL none. */
/* @cost O(nodes x (depth + frames + len)) per end; nodes <= TREE_MAX, as tree_after, tree_frame_enter and tree_node_id; once per end, which the glue keeps */
static lv_obj_t *tree_route_find(const line_draw_t *line, const char *id, unsigned length)
{
    tree_t *was = tree_enter_of_host(line);
    ctx_t c = tree_ctx();
    uint16_t found = TREE_NONE;
    for (uint16_t at = 0; at != TREE_NONE && found == TREE_NONE; at = tree_after(at)) {
        if (!tree_built(&s_tree.n[at])) continue;
        char composed[XP_PREFIX + LUMILANG_INSTANCE_ID_LEN];
        repeat_scope_t frame = tree_frame_enter(&c, at);   /* a repeated record's instance, its id_N */
        const char *given = tree_node_id(&c, &s_tree.n[at], composed, sizeof composed);
        repeat_scope_swap(&c, &frame);
        if (strlen(given) == length && !memcmp(given, id, length)) found = at;
    }
    tree_leave(was);
    return found == TREE_NONE ? NULL : (lv_obj_t *) (uintptr_t) (found + 1u);
}

/* lv_obj_get_coords() of an anchor: its record's box in the line's tree; of the line itself for NULL. */
/* @cost O(trees x hosts) per call; as tree_enter_of_host and tree_line_box */
static void tree_route_box(const line_draw_t *line, lv_obj_t *anchor, lv_area_t *box)
{
    if (!anchor) {
        tree_line_box(line, box);
        return;
    }
    tree_t *was = tree_enter_of_host(line);
    const tree_node_t *record = tree_route_record(anchor);
    *box = (lv_area_t) { 0, 0, -1, -1 };
    if (record) tree_area(record, box);
    tree_leave(was);
}

/* lumilang_obj_id() of an anchor: its record's id as the names arena keeps it; NULL none. */
/* @cost O(trees x hosts + frames) per call; as tree_enter_of_host and tree_frame_enter */
static const char *tree_route_id(const line_draw_t *line, lv_obj_t *anchor)
{
    tree_t *was = tree_enter_of_host(line);
    const tree_node_t *record = tree_route_record(anchor);
    const char *id = NULL;
    if (record) {
        ctx_t c = tree_ctx();
        repeat_scope_t frame = tree_frame_enter(&c, (uint16_t) (record - s_tree.n));
        scope_read_in(&c, record->scope);
        id = node_id_of(&c, lumiv_at_scope(c.doc, record->node, record->scope));
        repeat_scope_swap(&c, &frame);
    }
    tree_leave(was);
    return id;
}

/* lv_obj_get_screen() of the line: the one object its tree is drawn on. */
/* @cost O(trees x hosts) per call; as tree_enter_of_host */
static lv_obj_t *tree_route_screen(const line_draw_t *line)
{
    tree_t *was = tree_enter_of_host(line);
    lv_obj_t *screen = s_tree.root;
    tree_leave(was);
    return screen;
}

/* lv_obj_invalidate() of the line once its points were taken again: its record's box with the stroke's reach. */
/* @cost O(trees x hosts + areas x areas) per call; as tree_enter_of_host and tree_invalidate */
static void tree_route_repaint(const line_draw_t *line)
{
    tree_t *was = tree_enter_of_host(line);
    const tree_node_t *record = tree_host_record(line);
    if (record) tree_invalidate(record, line_ext_draw(line));
    tree_leave(was);
}
