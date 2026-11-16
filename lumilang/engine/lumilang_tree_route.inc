/* The record path, routes: what lumilang_route.inc's glue asks of the tree for a routed line (a record's,
 * lumilang_tree_shapes.inc): its ends found among the records by id, each kept as 1 + its index, an end's box and id, the
 * line's own box and its repaint. The router and its glue are lumilang_route.inc's and theme/lumilang_route.c's own code.
 * Included by lumilang_tree.inc after the values. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* Whether a route is up on a screen. The object path then builds the document again where a part shows or hides
 * (gate_flip() and gate_park() refuse: a route keeps the elements it found), and so do the records (tree_patch_record(),
 * tree_patch_unbuilt()). */
static bool tree_route_up(void) { return s_rt != NULL; }

/* A route's anchor as its record: 1 + its index in the line's tree, which a build keeps (a first show adds records at
 * the array's end); NULL for 0 or past the tree's records. */
static const tree_node_t *tree_route_record(uint16_t anchor)
{
    return anchor && anchor <= s_tree.count ? &s_tree.n[anchor - 1u] : NULL;
}

/* The end named `id` among the records of the line's tree: the first built, as an anchor; 0 none. */
/* @cost O(nodes x (depth + frames + len)) per end; as tree_named; once per end, which the glue keeps */
static uint16_t tree_route_find(const line_draw_t *line, const char *id, unsigned length)
{
    tree_t *was;
    tree_enter_of_host(line, &was);
    uint16_t found = tree_named(id, length, false);
    tree_leave(was);
    return found == TREE_NONE ? 0 : (uint16_t) (found + 1u);
}

/* An anchor's box: its record's in the line's tree; the line's own for 0. */
/* @cost O(trees x hosts) per call; as tree_enter_of_host and tree_line_box */
/* @lv-obj-del FR1 tree_route_box.arm,tree_route_screen,tree_route_repaint.arm: lv_obj_get_coords lv_obj_get_screen lv_obj_invalidate -> tree_route_box */
static void tree_route_box(const line_draw_t *line, uint16_t anchor, lv_area_t *box)
{
    if (!anchor) {
        tree_line_box(line, box);
        return;
    }
    tree_t *was;
    tree_enter_of_host(line, &was);
    const tree_node_t *record = tree_route_record(anchor);
    *box = (lv_area_t) { 0, 0, -1, -1 };
    if (record) tree_area(record, box);
    tree_leave(was);
}

/* An anchor's id: its record's as the names arena keeps it; NULL none. */
/* @cost O(trees x hosts + frames) per call; as tree_enter_of_host and tree_frame_enter */
static const char *tree_route_id(const line_draw_t *line, uint16_t anchor)
{
    tree_t *was;
    tree_enter_of_host(line, &was);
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

/* The line's repaint once its points were taken again: its record's box with the stroke's reach. */
/* @cost O(trees x hosts + depth + areas x areas) per call; as tree_line_repaint */
static void tree_route_repaint(const line_draw_t *line)
{
    tree_line_repaint(line, NULL);
}
