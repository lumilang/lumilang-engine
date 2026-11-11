/* POC, not for merge. The record path's shape kinds and repeats. A `line` or a `polygon` the layout places is drawn by
 * the object path's line code (lumilang_line_*.inc: one line_draw_t with no object), which asks the record for its
 * box. An `arc` is drawn by lumilang_arc.inc's own ring code from a ring kept beside the record and its reading. A
 * `repeat` under a record adds its children once per instance through the object path's own walk; the instance a
 * run of records was built in is kept for their reads. Included after lumilang_tree_paint.inc. */
#ifndef LUMILANG_AMALGAMATION
#error "a lumilang_*.inc part is #included by lumilang.c, not compiled on its own"
#endif

#ifdef TREE_SHAPES_TYPES
/* The `repeat` instance records first..end-1 were built in, packed as a patch entry packs it (lumip_repeat_pack()); a nested
 * instance's run is listed before the run that holds it, as it was built. */
typedef struct { uint16_t first, end; int32_t packed; } tree_frame_t;

typedef struct {
    tree_frame_t *frame;
    uint16_t frames, frames_cap;
} tree_shapes_t;
#else

#define s_tree_shapes (s_tree.shapes)   /* the entered tree's */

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

/* How far record `at`'s shape paints past its box: a line's stroke caps and a turn's reach (line_ext_draw()), an
 * arc's knob edge blend (its REFR_EXT_DRAW_SIZE answer, 2 px less its padding); 0 for another kind. */
/* @cost O(trees x hosts) per call; as tree_line_of and line_ext_draw */
static int32_t tree_shape_reach(uint16_t at)
{
    const tree_node_t *r = &s_tree.n[at];
    if (r->kind == TK_ARC) return LV_MAX(2 - LV_MAX(LV_MAX(r->pad[0], r->pad[1]), LV_MAX(r->pad[2], r->pad[3])), 0);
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
    line_style_classes(c, line, node);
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
    if (s_tree_trial) return true;   /* a trial hosts nothing: the line refuses no document past here */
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
 * A `clip` lives on the parent box, a record (compose). */
/* @cost O(hosts + pts x rows x w) per draw; as tree_line_of and line_draw_in */
static void tree_draw_line(lv_layer_t *layer, uint16_t at, lv_color32_t recolor)
{
    line_draw_t *line = tree_line_of(at);
    if (!line) return;
    const tree_node_t *r = &s_tree.n[at];
    lv_area_t box, clip_area;
    const lv_area_t *clip_rect = NULL;
    tree_area(r, &box);
    int32_t clip_r = tree_clip_of(r->parent, &clip_area, &clip_rect);   /* compose: a record parent's `clip` */
    lv_color32_t recolor_was = layer->recolor;
    layer->recolor = recolor;
    /* line_draw_cb() strokes at the layer's opacity; a record's own looks fade it where no layer does */
    line_draw_in(line, layer, &box, tlook_layer_opa(layer, r), clip_r, clip_rect);
    layer->recolor = recolor_was;
}

/* --------------------------------------------------------------------------------------------------------- arcs -- */

/* What only an arc record has, outside the record: its ring (lumilang_arc.inc's), its track and sweep colours, and
 * whether it shows no value yet (lv_arc's unset sweep). Its value and range are its reading (tree_reading_t). */
typedef struct {
    arc_shape_t shape;
    lv_color_t track, sweep;
    bool unset;
} tree_arc_t;

/* One class's arc keys onto a record's ring, as apply_arc_style() lays them on an arc object through its setters: the
 * stroke's width, the knob, the sweep (`from` equal to `to` is the whole ring, turned to where it starts) and the mode. */
static void tree_arc_class(ctx_t *c, arc_shape_t *arc, lumiv_t style, lumiv_t when)
{
    lumiv_t value, from = patched_in(c, style, when, LUMIK_FROM), to = patched_in(c, style, when, LUMIK_TO);
    if (lumiv_ok(value = patched_in(c, style, when, LUMIK_ARC_WIDTH))) arc->width = (int16_t) LV_CLAMP(0, length_of(c, value, LUMIK_ARC_WIDTH, "style", 0), INT16_MAX);
    if (lumiv_ok(value = patched_in(c, style, when, LUMIK_ARC_KNOB))) arc->knob = lumiv_is_true(value);
    if (lumiv_ok(from) || lumiv_ok(to)) {
        int start = lumiv_is_num(from) ? lumiv_int(from, 0) : (int) arc->start, end = lumiv_is_num(to) ? lumiv_int(to, 0) : (int) arc->end;
        bool whole = start == end;
        arc->start = (int16_t) arc_angle_norm(whole ? 0 : start);
        arc->end = (int16_t) arc_angle_norm(whole ? 360 : end);
        if (whole) arc->rotation = (int16_t) (((start % 360) + 360) % 360);
    }
    if (lumiv_ok(value = patched_in(c, style, when, LUMIK_ARC_MODE))) {
        int mode = lumiv_vocab(value);
        arc->mode = (uint8_t) (mode == LUMIVV_REVERSE ? ARC_REVERSE : mode == LUMIVV_SYMMETRICAL ? ARC_SYMMETRICAL : ARC_NORMAL);
        arc->value = LV_CLAMP(arc->min, arc->value, arc->max);
    }
}

/* The node's classes laid over its ring in apply_styles()' order and its colours read as apply_paint_in() leaves them:
 * the last class stating `track-color` and `arc-color`, else the kind's defaults (apply_kind_part_styles()). True when
 * the ring or a colour moved. */
/* @cost O(classes) per call; classes <= 8 (LUMILANG_NODE_CLASSES), as tree_key */
static bool tree_arc_style(ctx_t *c, tree_arc_t *arc, lumiv_t node)
{
    tree_arc_t was = *arc;
    lumiv_t track = tree_key(c, node, LUMIK_TRACK_COLOR), sweep = tree_key(c, node, LUMIK_ARC_COLOR);
    arc->track = lumiv_ok(track) ? token_of(track) : token_by_id(LUMIVV_SURFACE_3);
    arc->sweep = lumiv_ok(sweep) ? token_of(sweep) : token_by_id(LUMIVV_ACCENT);
    for (int class_index = 0; class_index < c->n_cls; class_index++) {   /* resolved by tree_key */
        lumiv_t style = cls_node(c, class_index);
        tree_arc_class(c, &arc->shape, style, lumiv_get(style, LUMIK_WHEN));
    }
    return memcmp(&was, arc, sizeof was) != 0;
}

/* Record `at`'s ring, kept beside its reading: lv_arc's defaults, its classes over them. False: no room to keep it. */
/* @cost O(classes + reasons x len) per build; as tree_arc_style and tree_refused */
static bool tree_arc_build(ctx_t *c, uint16_t at, lumiv_t node)
{
    if (s_tree_trial) return true;   /* a trial hosts nothing: its reading has been asked */
    tree_arc_t *arc = lumilang_calloc(1, sizeof *arc);
    if (!arc || !tree_host_add(at, TK_ARC, arc)) {
        free(arc);
        tree_refused("memory");
        return false;
    }
    arc_shape_init(&arc->shape);
    arc->unset = !lumiv_ok(tree_reading_source(c, &s_tree.n[at], node, NULL));
    tree_arc_style(c, arc, node);
    return true;
}

/* A state change at record `at`: its classes laid over its ring again (a picked class); what moved repaints. */
/* @cost O(hosts + classes + areas x areas) per patch; as tree_host_of, tree_arc_style and tree_invalidate */
static void tree_arc_patch(ctx_t *c, uint16_t at, lumiv_t node)
{
    tree_arc_t *arc = tree_host_of(at);
    if (arc && tree_arc_style(c, arc, node)) tree_invalidate(&s_tree.n[at], tree_shape_reach(at));
}

/* Record `at`'s ring into `layer` in `box`: its reading's value on the range as the document gave it (high to low
 * stays so), drawn by arc_draw_in() in its colours under the looks' recolour and fade, the knob in the foreground. */
/* @cost O(hosts + readings + depth x tracks) per draw; as tree_host_of, tree_reading_of and tlook_fade; the strokes are lv_draw_arc's */
static void tree_draw_arc(lv_layer_t *layer, uint16_t at, const lv_area_t *box, tree_recolor_t rc)
{
    const tree_arc_t *block = tree_host_of(at);
    const tree_reading_t *reading = tree_reading_of(at);
    const tree_node_t *r = &s_tree.n[at];
    if (!block || !reading) return;
    arc_shape_t arc = block->shape;
    arc.min = reading->reversed ? reading->max : reading->min;
    arc.max = reading->reversed ? reading->min : reading->max;
    arc.shift = reading->shift;
    arc.value = block->unset ? ARC_UNSET : reading->value;
    lv_point_t centre;
    int32_t radius = arc_centre_in(box, r->pad[3], r->pad[1], r->pad[0], r->pad[2], &centre);
    lv_opa_t fade = tlook_fade(r, LV_OPA_COVER);
    lv_color_t color[3] = { tree_recolored(block->track, rc), tree_recolored(block->sweep, rc), tree_recolored(token_by_id(LUMIVV_FG), rc) };
    lv_opa_t opa[3] = { fade, fade, fade };
    arc_draw_in(&arc, layer, centre, radius, color, opa);
}

/* ------------------------------------------------------------------------------------------------------ repeats -- */

/* Records first..end-1 were built in the `repeat` instance `c` holds: kept for their later reads. False: no memory. */
static bool tree_frame_note(const ctx_t *c, uint16_t first, uint16_t end)
{
    tree_frame_t *frame = tree_block_add(&s_tree_shapes.frame, &s_tree_shapes.frames, &s_tree_shapes.frames_cap, sizeof *frame);
    if (frame) *frame = (tree_frame_t) { first, end, lumip_repeat_pack(c->repeat_i, c->repeat_total, c->repeat_binding.h) };
    return frame != NULL;
}

/* The `repeat` instance record `at` was built in put into `c` (none outside one; of nested instances the innermost,
 * listed first); what repeat_scope_swap() takes to leave it. */
/* @cost O(frames) per call; frames = the runs of records built in a repeat instance, <= TREE_MAX */
static repeat_scope_t tree_frame_enter(ctx_t *c, uint16_t at)
{
    for (uint16_t index = 0; index < s_tree_shapes.frames; index++)
        if (at >= s_tree_shapes.frame[index].first && at < s_tree_shapes.frame[index].end)
            return repeat_enter_packed(s_tree_shapes.frame[index].packed, c);
    return repeat_enter_packed(0, c);
}

static bool tree_add_repeat(ctx_t *c, lumiv_t rep, uint16_t at, int kind, uint16_t *last);

/* The trial tree_add() made of a hidden node closed: what the layout checks find in the subtree it read is kept for
 * the build's verdict (s_tree_keeps), then all it added goes but the record and its own layout block, which the
 * checks ask of a child: the records under it, their readings and repeat runs, the icons and inline pictures held.
 * The record is unread (TREE_UNBUILT) until it first shows. */
/* @cost O(nodes x children x depth + nodes x depth x depth + icons + blocks) per hidden node; nodes = its subtree, as tree_layout_keeps */
static void tree_trial_close(void)
{
    uint16_t at = (uint16_t) (s_tree_tried.record - 1u);
    tree_node_t *r = &s_tree.n[at];
    s_tree_tried.record = 0;
    s_tree_keeps |= tree_layout_keeps(at);
    for (uint16_t held = s_tree_tried.icons; held < s_tree.n_icons; held++) icon_release(s_tree.icons[held]);
    for (uint16_t held = s_tree_tried.blocks; held < s_tree.n_blocks; held++) image_block_release(s_tree.blocks[held]);
    s_tree.n_icons = s_tree_tried.icons;
    s_tree.n_blocks = s_tree_tried.blocks;
    s_tree_kinds.readings = s_tree_tried.readings;
    s_tree_shapes.frames = s_tree_tried.frames;
    s_tree.n_lay = LV_MAX(r->lay, s_tree_tried.lay);
    s_tree.count = (uint16_t) (at + 1u);
    r->first = TREE_NONE;
    r->pic = NULL;
    r->flags = s_tree_tried.flags;
    r->bound = TREE_UNBUILT;
}

/* One child of record `at` added as a record (a `repeat` child's children once per instance), linked after *last.
 * False: it refused the build. */
/* @cost O(count x nodes x classes x items x keys) per child; as tree_add, tree_add_repeat and tree_trial_close */
static bool tree_add_child(ctx_t *c, lumiv_t child, uint16_t at, int kind, uint16_t *last)
{
    if (lumiv_vocab(lumiv_get_out(child, LUMIK_TYPE)) == LUMIVV_REPEAT) return tree_add_repeat(c, child, at, kind, last);
    int added = tree_add(c, child, at, kind);
    if (added < 0) return false;
    if (s_tree_tried.record == added + 1) tree_trial_close();
    if (*last == TREE_NONE) s_tree.n[at].first = (uint16_t) added;
    else s_tree.n[*last].next = (uint16_t) added;
    *last = (uint16_t) added;
    return true;
}

/* A `repeat` child of record `at`: its children added as records under `at` once per instance, each instance's i,
 * total and binding swapped into `c` as build_repeat() has it and noted for the records' later reads; for a repeat of
 * component instances each child is read in the copy scope lumis_copy() made, as build_copies() reads it. The chain of
 * `at`'s children continues from *last. False: a child refused the build, or no memory to note an instance. */
/* @cost O(count x nodes x classes x items x keys) per repeat; count <= 255 (LUMILANG_REPEAT_MAX_COUNT), as tree_add_child */
static bool tree_add_repeat(ctx_t *c, lumiv_t rep, uint16_t at, int kind, uint16_t *last)
{
    lumiv_t kids = repeat_copy_children(c, rep, 0);
    if (lumiv_ok(kids)) {
        for (int32_t index = 0; lumiv_ok(kids); kids = repeat_copy_children(c, rep, ++index))
            LEVEL_FOREACH(child, kids) if (!tree_add_child(c, child, at, kind, last)) return false;
        return true;
    }
    repeat_walk_t walk;
    lumiv_t child = repeat_first(c, rep, &walk);
    while (lumiv_ok(child)) {
        uint16_t first = s_tree.count;
        if (!tree_add_child(c, child, at, kind, last) || !tree_frame_note(c, first, s_tree.count)) {
            c->repeat_path = walk.outer;   /* the walk left as repeat_next() leaves it at its end */
            repeat_scope_swap(c, &walk.rs);
            return false;
        }
        child = repeat_next(c, &walk, child);
    }
    return true;
}

static void tree_shapes_free(void)
{
    free(s_tree_shapes.frame);
    memset(&s_tree_shapes, 0, sizeof s_tree_shapes);
}
#endif

