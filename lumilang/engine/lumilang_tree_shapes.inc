/* POC, not for merge. The record path, the shape kinds: a `line` or a `polygon` placed by the layout is drawn by the
 * object path's own line code (lumilang_line_*.inc: one line_draw_t with no object, built by build_line_shape_in(), styled
 * by apply_line_style_ld(), laid out, patched and drawn by the same functions), and what that code asks its object (its
 * box) the record answers here. The line is kept beside its record in the hosted list lumilang_tree_kinds.inc keeps for
 * shapes groups. Included by lumilang_tree.inc after lumilang_tree_kinds.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

static lv_opa_t tlook_fade(const tree_node_t *r, lv_opa_t opa);

/* -------------------------------------------------------------------------------------------------- hosted lines -- */

/* @cost O(hosts) per call; as tree_host_of; bounded: a binary search, log hosts steps */
static line_draw_t *tree_line_of(uint16_t record)
{
    return TK_SHAPE_KIND(s_tree.n[record].kind) ? tree_host_of(record) : NULL;
}

/* lv_obj_get_coords() of a line with no object: its record's box, in the tree that hosts it. lumilang_line_frame.inc
 * asks from a patch, an expression's frame and the draw, outside every tree. */
/* @cost O(trees x hosts) per call; as tree_enter_of_host and tree_host_record */
static void tree_line_box(const line_draw_t *line, lv_area_t *box)
{
    tree_t *was = tree_enter_of_host(line);
    const tree_node_t *r = tree_host_record(line);
    *box = (lv_area_t) { 0, 0, -1, -1 };
    if (r) tree_area(r, box);
    tree_leave(was);
}

/* How far record `at`'s line paints past its box: its stroke's caps and a turn's reach (line_ext_draw()). */
/* @cost O(trees x hosts) per call; as tree_line_of and line_ext_draw */
static int32_t tree_line_reach(uint16_t at)
{
    const line_draw_t *line = tree_line_of(at);
    return line ? line_ext_draw(line) : 0;
}

/* The node's classes laid over its line in apply_styles()' order, the node's own `style` last: stroke colour and
 * width, a polygon's fill (apply_line_style_ld(), which the object path's classes go through). True when a colour or
 * the width moved. */
/* @cost O(classes) per call; classes <= 8 (LUMILANG_NODE_CLASSES), as apply_line_style_ld */
static bool tree_line_style(ctx_t *c, line_draw_t *line, lumiv_t node)
{
    lv_color_t color = line->color, fill = line->fill_color;
    int32_t width = line->width;
    c->cls_valid = false;   /* a picked class reads the state */
    resolve_node_classes(c, node);
    for (int class_index = 0; class_index < c->n_cls; class_index++) {
        lumiv_t style = cls_node(c, class_index);
        apply_line_style_ld(c, line, style, lumiv_get(style, LUMIK_WHEN));
    }
    return !lv_color_eq(color, line->color) || !lv_color_eq(fill, line->fill_color) || width != line->width;
}

/* Whether a state change moves record `at`'s line: a point expression naming a state key (one naming `tick` runs
 * itself), a `rotate` or a needle's `value` bound to the state, as the object path's patch entries for them. */
/* @cost O(ptx x xnames) per build; ptx <= 64, xnames <= 8, as line_pt_expr_names */
static bool tree_line_dynamic(ctx_t *c, const line_draw_t *line, lumiv_t node)
{
    unsigned names = 0;
    for (uint8_t run = 0; run < line->n_pt_expr; run++) names |= line_pt_expr_names(&line->pt_expr[run].compile->e);
    if ((names & PT_NAMES_STATE) && !line->pt_expr_tick) return true;
    if (state_binding(P(c, node, LUMIK_ROTATE))) return true;
    return line->has_needle && state_binding(lumiv_get(P(c, node, LUMIK_NEEDLE), LUMIK_VALUE));
}

/* Record `at`'s line, built as build() builds one on an object: allocated for the node's points, its shape read
 * (points, a turn, a needle or ticks), its classes laid over it. False: no room to keep it, or a shape this file
 * does not host (a `route` finds its ends among objects, a `motion` flow and a `poc-trend` feed their line through
 * the object's patch entries); the document is then drawn by objects. */
/* @cost O(pts x (count x instr + xnames x names) + classes) per build; as build_line_shape_in and tree_line_style */
static bool tree_line_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    if (lumiv_ok(P(c, node, LUMIK_ROUTE)) || lumiv_ok(P(c, node, LUMIK_MOTION)) || lumiv_ok(P(c, node, LUMIK_POC_TREND))) return false;
    bool closed = s_tree.n[at].kind == TK_POLYGON;
    line_draw_t *line = line_draw_alloc(c, node, NULL, closed);
    if (!line || !tree_host_add(at, s_tree.n[at].kind, line)) {
        line_draw_free(line);
        tree_refused("memory");
        return false;
    }
    build_line_shape_in(c, NULL, node, closed, line);
    tree_line_style(c, line, node);
    s_tree.n[at].color = s_box.theme_text;   /* what a line's object carries, for the dump: the theme's text colour, not the parent's */
    s_tree.n[at].state |= TST_OWN_COLOR;
    if (tree_line_dynamic(c, line, node)) s_tree.n[at].flags |= TF_DYN;
    return true;
}

/* A state change at record `at`: its classes laid over its line again (a picked class), its state-bound points,
 * turn and needle read again, each through the object path's own patch code; what moved repaints. */
/* @cost O(classes + ptx x instr + texts) per patch; as tree_line_style, line_points_patch, rotate_value and line_needle_set */
static void tree_line_patch(ctx_t *c, uint16_t at, lumiv_t node)
{
    line_draw_t *line = tree_line_of(at);
    if (!line) return;
    int moved = 0;
    if (tree_line_style(c, line, node)) tree_invalidate(&s_tree.n[at], line_ext_draw(line));
    if (line->pt_expr && !line->pt_expr_tick) line_points_patch(line, c, &moved);
    lumiv_t turn = P(c, node, LUMIK_ROTATE);
    if (lumiv_ok(turn) && state_binding(turn)) {
        repeat_scope_t scope = line_scope_enter(line, c);
        float degrees = (float) rotate_value(c, turn, c->repeat_i, c->repeat_total, NULL);
        repeat_scope_swap(c, &scope);
        line_rotate_set(line, degrees, &moved);
    }
    lumiv_t reading = line->has_needle ? lumiv_get(P(c, node, LUMIK_NEEDLE), LUMIK_VALUE) : lumiv_none();
    if (state_binding(reading)) {
        bound_range_t range = bound_range_of(reading);
        line_needle_set(line, bound_reading(bound(c, reading), range, range.min));
    }
}

/* Record `at`'s line into `layer`, whose clip is the record's box grown by the line's reach: laid out where the box
 * moved and drawn by line_draw_in(), under the recolour the looks over it lay on the layer, faded as the record is.
 * A `clip` lives on the parent box: an island's host object (a record states none, the cover table has no row). */
/* @cost O(hosts + pts x rows x w) per draw; as tree_line_of and line_draw_in */
static void tree_draw_line(lv_layer_t *layer, uint16_t at, lv_color32_t recolor)
{
    line_draw_t *line = tree_line_of(at);
    if (!line) return;
    const tree_node_t *r = &s_tree.n[at];
    lv_area_t box, clip_area;
    const lv_area_t *clip_rect = NULL;
    tree_area(r, &box);
    int32_t clip_r = s_tree.host && r->parent == 0 ? line_parent_clip(s_tree.host, &clip_area, &clip_rect) : 0;
    lv_color32_t recolor_was = layer->recolor;
    layer->recolor = recolor;
    line_draw_in(line, layer, &box, tlook_fade(r, LV_OPA_COVER), clip_r, clip_rect);
    layer->recolor = recolor_was;
}

