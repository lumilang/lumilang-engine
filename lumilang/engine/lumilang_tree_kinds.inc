/* POC, not for merge. The record path, kinds that are more than a box. A shapes group is hosted by a record and has no
 * object: the group is lumilang_shapes.inc's own, built, laid out, updated and drawn by the code the object path runs,
 * and what that code asks its object (its boxes, its inherited text style, an area to repaint) the record answers
 * here. Included by lumilang_tree.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

/* ------------------------------------------------------------------------------------------------ hosted groups -- */

/* What only a shapes record has, outside the record: its group. In record order. */
typedef struct { uint16_t record; shapes_t *group; } tree_host_t;

static struct {
    tree_host_t *host;
    uint16_t count, cap;
    uint16_t building;   /* 1 + the record whose group is being built, which host[] does not hold yet; 0 none */
    bool drawing;        /* a group is laid out inside a draw: what its layout moved is in the pass being drawn */
    bool framing;        /* the owned refresh is reading its groups again: their areas go to its own list */
} s_tree_kinds;

/* @cost O(hosts) per call; hosts = the document's shapes groups, <= TREE_MAX; bounded: a binary search, log hosts steps */
static shapes_t *tree_group_of(uint16_t record)
{
    for (uint16_t low = 0, high = s_tree_kinds.count; low < high;) {
        uint16_t middle = (uint16_t) ((low + high) / 2u);
        if (s_tree_kinds.host[middle].record == record) return s_tree_kinds.host[middle].group;
        if (s_tree_kinds.host[middle].record < record) low = (uint16_t) (middle + 1u);
        else high = middle;
    }
    return NULL;
}

/* The record hosting `group`; while a group is built, the record it is built for. */
/* @cost O(hosts) per call; hosts = the document's shapes groups, <= TREE_MAX */
static const tree_node_t *tree_group_record(const shapes_t *group)
{
    for (uint16_t i = 0; i < s_tree_kinds.count; i++)
        if (s_tree_kinds.host[i].group == group) return &s_tree.n[s_tree_kinds.host[i].record];
    return s_tree_kinds.building ? &s_tree.n[s_tree_kinds.building - 1] : NULL;
}

/* lv_obj_get_coords() and lv_obj_get_content_coords() of a hosted group: its record's box, and that inside its padding. */
/* @cost O(hosts) per call; as tree_group_record */
static void tree_group_coords(const shapes_t *group, lv_area_t *outer, lv_area_t *content)
{
    const tree_node_t *r = tree_group_record(group);
    lv_area_t box = { 0, 0, -1, -1 };
    if (r) tree_area(r, &box);
    if (outer) *outer = box;
    if (content) *content = r ? (lv_area_t) { box.x1 + r->pad[3], box.y1 + r->pad[0], box.x2 - r->pad[1], box.y2 - r->pad[2] } : box;
}

/* lv_obj_invalidate_area() of a hosted group: the area cut by its record's box and every ancestor's, nothing while one
 * of them is hidden or while the group is being drawn. Into the owned refresh's list only from that refresh's own
 * frame step; anywhere else (a patch, LVGL's own refresh start) into LVGL's list, as the object's area goes, which
 * a refresh by LVGL draws and an owned refresh collects. */
/* @cost O(hosts + depth + areas x areas) per call; as tree_group_record and tree_inv; depth <= LUMILANG_MAX_DEPTH */
static void tree_group_invalidate(const shapes_t *group, const lv_area_t *area)
{
    if (s_tree_kinds.drawing) return;
    lv_area_t cut = *area, box;
    const tree_node_t *r = tree_group_record(group);
    if (!r) return;
    for (; r; r = r->parent == TREE_NONE ? NULL : &s_tree.n[r->parent]) {
        tree_area(r, &box);
        if (!tree_shown(r) || !lv_area_intersect(&cut, &cut, &box)) return;
    }
    if (s_tree_kinds.framing) tree_inv(&cut);
    else lv_inv_area(NULL, &cut);
}

/* The text font and colour a hosted group's texts inherit: its record's. */
/* @cost O(hosts + depth) per call; as tree_group_record and tree_font */
static const lv_font_t *tree_group_font(const shapes_t *group)
{
    return tree_font(tree_group_record(group));
}

/* @cost O(hosts) per call; as tree_group_record */
static lv_color_t tree_group_color(const shapes_t *group)
{
    const tree_node_t *r = tree_group_record(group);
    return r ? r->color : s_tree.color;
}

/* Record `at`'s group, built by shapes_make() with no object, so with no event and no patch entry of its own: the tree
 * draws, patches, moves and frees it. False: a camera scene, which this file does not host, or no room to keep the
 * group; the document is then drawn by objects. */
/* @cost O(shapes x (pts x count x instr + ptx x len) + binds x (texts + instr)) per build; as shapes_make */
static bool tree_group_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    if (lumiv_ok(lumiv_get_out(node, LUMIK_CAMERA))) return false;
    if (s_tree_kinds.count == s_tree_kinds.cap) {
        uint16_t cap = s_tree_kinds.cap ? (uint16_t) (s_tree_kinds.cap * 2u) : 4;
        tree_host_t *more = lumilang_realloc(s_tree_kinds.host, sizeof(tree_host_t) * cap);
        if (!more) return false;
        s_tree_kinds.host = more;
        s_tree_kinds.cap = cap;
    }
    bool dynamic = false;
    s_tree_kinds.building = (uint16_t) (at + 1u);
    shapes_t *group = shapes_make(c, NULL, node, &dynamic);
    s_tree_kinds.building = 0;
    if (!group) return true;   /* past a limit or out of memory, logged there: the record is its box, as the object is */
    s_tree_kinds.host[s_tree_kinds.count++] = (tree_host_t) { at, group };
    if (dynamic) s_tree.n[at].flags |= TF_DYN;
    if (group->tick) anim_every_frame(group, shapes_frame_cb);
    return true;
}

/* A shapes record's group into `layer`, whose clip is the record's box: laid out where the box's size moved, then
 * drawn, under the recolour the looks over it lay on the layer. */
/* @cost O(log hosts + shapes x pts x rows x w) per draw; as shapes_layout and shapes_draw */
static void tree_draw_group(lv_layer_t *layer, uint16_t at, lv_color32_t recolor)
{
    shapes_t *group = tree_group_of(at);
    if (!group) return;
    lv_color32_t recolor_was = layer->recolor;
    layer->recolor = recolor;
    s_tree_kinds.drawing = true;
    shapes_layout(group);
    shapes_draw(group, layer);
    s_tree_kinds.drawing = false;
    layer->recolor = recolor_was;
}

/* A state change, read by record `at`'s group: what moved repaints, as the group's patch entry has it. */
/* @cost O(log hosts + shapes x ptx x instr) per patch; as group_patch */
static void tree_group_patch(uint16_t at, lumiv_t state)
{
    shapes_t *group = tree_group_of(at);
    if (group) group_patch(group, state, NULL);
}

/* An ease slot's frame: the hosted groups it feeds read again at the next refresh, as ease_feed() has a group's patch
 * entry do. */
/* @cost O(hosts x binds) per frame; binds <= 8, as group_feeds */
static void tree_eased(uint16_t binding, uint16_t scope)
{
    for (uint16_t i = 0; i < s_tree_kinds.count; i++)
        if (group_feeds(s_tree_kinds.host[i].group, binding, scope)) shapes_pend(s_tree_kinds.host[i].group);
}

/* Before a refresh collects its areas: the groups `tick` or an ease moved this frame read again. LVGL's refresh does
 * that at REFR_START, which an owned refresh sends only with an area to draw. */
/* @cost O(groups x shapes x ptx x instr) per frame; as shapes_flush_pending */
static void tree_kinds_frame(void)
{
    if (!s_shapes_pending) return;
    s_tree_kinds.framing = true;
    shapes_flush_pending();
    s_tree_kinds.framing = false;
}

/* ---------------------------------------------------------------------------------------------------- instances -- */

/* An instance is its definition's root read in the instance's scope, as build_instance() has it, and that root may be
 * an instance again; any other node is itself. A record keeps the node and the scope it was read in, so every later
 * read of it (a patch, a look, a tap's `set`) is in that scope. */
/* @cost O(depth x scopes) per node; depth <= LUMILANG_MAX_DEPTH, scopes <= 2047 (lumis_find searches linearly) */
static lumiv_t tree_instance(const ctx_t *c, lumiv_t node)
{
    for (int depth = 0; depth < LUMILANG_MAX_DEPTH; depth++) {
        uint16_t scope = lumis_find(c->scopes, node.h, LUMIS_INDEX(node.s));
        if (!scope) return node;
        node = lumiv_at_scope(c->doc, c->scopes->s[scope].def, scope);
    }
    return node;
}

/* @cost O(hosts x dyn x ptx) per free; as shapes_free */
static void tree_kinds_free(void)
{
    for (uint16_t i = 0; i < s_tree_kinds.count; i++) shapes_free(s_tree_kinds.host[i].group);
    free(s_tree_kinds.host);
    memset(&s_tree_kinds, 0, sizeof s_tree_kinds);
}
